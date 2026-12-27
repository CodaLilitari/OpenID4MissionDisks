#include "enhancements.hpp"
#include "stage.hpp"
#include "launcher/disk_catalog.hpp"
#include "launcher/paths.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <string_view>

namespace fs = std::filesystem;

namespace id4 {
namespace {

constexpr size_t MiB = 1024 * 1024;
constexpr size_t maxPixels = 8 * MiB;
constexpr size_t maxFrames = 8 * MiB;

uint32_t little(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

bool validKey(const std::string& key) {
    return key.size() == 40 && key.find_first_not_of("0123456789abcdef") == key.npos;
}

struct Shape {
    uint32_t type, width, height;

    bool matches(const CastMember& cm) const {
        if (type == 1) {
            const auto& b = cm.bitmap;
            return cm.type == CastType::Bitmap && !b.pixels.empty() &&
                   int(width) == 2 * b.width && int(height) == 2 * b.height;
        }
        return cm.type == CastType::Sound && width == hdFrames(cm.sound);
    }
};
using Inventory = std::map<std::string, std::map<uint32_t, Shape>>;

// Stream only records for this exact projector. No paths or code are read
// from the archive. Import validation (movie == nullptr) checks every CRC.
bool readPack(const std::string& path, MovieData* movie, const Enhancements& options,
              Inventory& inventory, std::string& error) {
    std::ifstream file(nativePath(path), std::ios::binary | std::ios::ate);
    if (!file) {
        error = "Could not open the HD pack.";
        return false;
    }
    const auto length = file.tellg();
    error = "Invalid or incomplete ID4 HD pack.";
    if (length < 12 || length > std::streamoff(512 * MiB)) return false;
    file.seekg(0);
    auto read = [&](uint8_t* p, size_t n) {
        return !!file.read(reinterpret_cast<char*>(p), std::streamsize(n));
    };
    std::array<uint8_t, 60> h{};
    if (!read(h.data(), 12) || std::string_view(reinterpret_cast<char*>(h.data()), 8) != "ID4HD01\n")
        return false;
    const uint32_t count = little(h.data() + 8);
    if (!count || count > 4096) return false;

    for (uint32_t i = 0; i < count; ++i) {
        if (!read(h.data(), h.size())) return false;
        const std::string key(reinterpret_cast<char*>(h.data()), 40);
        const uint32_t slot = little(h.data() + 40), type = little(h.data() + 44);
        const uint32_t w = little(h.data() + 48), height = little(h.data() + 52);
        const bool texture = type == 1;
        const Shape shape{type, w, height};
        if (!validKey(key) || !slot || slot > 65535 || (!texture && type != 2) ||
            !w || !height || !inventory[key].emplace(slot, shape).second) return false;
        if (texture) {
            if ((w | height) & 1 || uint64_t(w) * height > maxPixels) return false;
        } else if (height != kHdRate || w > maxFrames) return false;
        const size_t bytes = texture ? size_t(w) * height * 3 : size_t(w) * 2;
        if (length - file.tellg() < std::streamoff(bytes)) return false;
        if (movie && (movie->sha1Hex != key || !(texture ? options.textures : options.audio))) {
            if (!file.seekg(std::streamoff(bytes), std::ios::cur)) return false;
            continue;
        }
        std::vector<uint8_t> data(bytes);
        if (!read(data.data(), bytes) ||
            crc32Bytes(data.data(), bytes, crc32Bytes(h.data(), 56)) != little(h.data() + 56))
            return false;
        if (!movie) continue;
        auto it = movie->cast.find(int(slot));
        if (it == movie->cast.end()) return false;
        auto& cm = it->second;
        if (!shape.matches(cm)) {
            error = std::string(texture ? "HD texture does not match the cast size at slot "
                                        : "HD audio does not match the cast duration at slot ") + std::to_string(slot);
            return false;
        }
        if (texture) {
            auto& bm = cm.bitmap;
            bm.hdPixels.resize(bytes / 3);
            for (size_t j = 0; j < bm.hdPixels.size(); ++j)
                bm.hdPixels[j] = uint32_t(data[3*j]) << 16 | uint32_t(data[3*j+1]) << 8 | data[3*j+2];
        } else {
            auto& s = cm.sound;
            s.hdSamples.resize(w);
            for (size_t j = 0; j < w; ++j)
                s.hdSamples[j] = int16_t(uint16_t(data[2*j]) | uint16_t(data[2*j+1]) << 8);
        }
    }
    if (file.tellg() != length) return false;
    error.clear();
    return true;
}

bool writeWav(const fs::path& path, const std::vector<int16_t>& samples, uint32_t rate) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    auto put16 = [&](uint16_t n) { f.put(char(n)); f.put(char(n >> 8)); };
    auto put32 = [&](uint32_t n) { put16(uint16_t(n)); put16(uint16_t(n >> 16)); };
    const auto bytes = uint32_t(2 * samples.size());
    f.write("RIFF", 4);
    put32(36 + bytes);
    f.write("WAVEfmt ", 8);
    put32(16);
    put16(1);
    put16(1);
    put32(rate);
    put32(2 * rate);
    put16(2);
    put16(16);
    f.write("data", 4);
    put32(bytes);
    for (auto sample : samples) put16(uint16_t(sample));
    f.close();
    return bool(f);
}

} // namespace

bool validatePack(const std::string& path, const std::string& disks) {
    Inventory entries;
    std::string error;
    if (!readPack(path, nullptr, {}, entries, error)) return false;

    // Android only plays catalogued disks. Check installed ones before
    // replacing an existing pack. For a disk imported later, check at play.
    for (const auto& disk : allMissionDisks()) {
        auto section = entries.find(disk.sha1Hex);
        if (section == entries.end()) continue;
        auto file = nativePath(disks) / disk.filename;
        if (fs::exists(file)) {
            MovieData movie;
            if (!loadDirector4Projector(pathText(file), movie, error) || movie.sha1Hex != disk.sha1Hex) return false;
            for (const auto& [slot, shape] : section->second) {
                const auto* cm = movie.findCast(int(slot));
                if (!cm || !shape.matches(*cm)) return false;
            }
        }
        entries.erase(section);
    }
    return entries.empty();
}

bool prepareMedia(MovieData& movie, const Enhancements& options, std::string& error) {
    error.clear();
    movie.hdTextures = options.textures;
    if (!options.audio && !options.textures) return true;

    // Budget the decoded working set before allocating, including any
    // replacement art for a normally monochrome cast. These caps are well
    // above the largest of the eleven disks and also apply to custom movies.
    uint64_t budget = options.textures ? uint64_t(movie.stageWidth) * movie.stageHeight * 16 : 0;
    for (const auto& [slot, cm] : movie.cast) {
        if (options.textures && !cm.bitmap.pixels.empty()) {
            const uint64_t pixels = uint64_t(cm.bitmap.width) * cm.bitmap.height;
            if (pixels != cm.bitmap.pixels.size() || pixels * 4 > maxPixels) {
                error = "Unsupported HD texture dimensions.";
                return false;
            }
            budget += pixels * 16;
        }
        if (options.audio && !cm.sound.samples.empty()) {
            const auto frames = hdFrames(cm.sound);
            if (!frames || frames > maxFrames) {
                error = "Unsupported HD sound length.";
                return false;
            }
            budget += frames * 2;
        }
        if (budget > 96 * MiB) {
            error = "This movie exceeds the HD memory budget.";
            return false;
        }
    }
    if (!options.pack.empty()) {
        Inventory entries;
        if (!readPack(options.pack, &movie, options, entries, error)) return false;
    }
    for (auto& [slot, cm] : movie.cast) {
        if (options.textures && cm.type == CastType::Bitmap && cm.bitmap.hdPixels.empty())
            cm.bitmap.hdPixels = upscaleTexture(cm.bitmap, movie.defaultPalette);
        if (options.audio && cm.type == CastType::Sound && cm.sound.hdSamples.empty())
            cm.sound.hdSamples = upscaleAudio(cm.sound);
    }
    return true;
}

bool exportOriginals(const MovieData& movie, const fs::path& fresh, std::string& error) {
    error = "Choose a fresh directory for the original assets.";
    if (!fs::create_directory(fresh)) return false;
    const auto& palette = getDirector4Palette(movie.defaultPalette);
    for (const auto& [slot, cm] : movie.cast) {
        const auto& b = cm.bitmap;
        const auto name = std::to_string(slot);
        error = "Could not save original asset " + name + ". Check free space.";
        if (cm.type == CastType::Bitmap && !b.pixels.empty()) {
            std::vector<uint32_t> pixels;
            pixels.reserve(b.pixels.size());
            for (const auto index : b.pixels) {
                pixels.push_back(b.bitDepth == 1 ? (index ? 0 : 0xffffffu) : palette[index]);
            }
            if (!saveRgbPng(pathText(fresh / (name + ".png")), pixels, b.width, b.height)) return false;
        }
        if (cm.type == CastType::Sound && !cm.sound.samples.empty() &&
            !writeWav(fresh / (name + ".wav"), cm.sound.samples, cm.sound.sampleRate)) return false;
    }
    error.clear();
    return true;
}

bool exportMedia(const MovieData& movie, const std::string& directory, std::string& error) {
    error = "Use a fresh export directory for this projector.";
    if (!validKey(movie.sha1Hex)) return false;
    const auto root = nativePath(directory) / movie.sha1Hex;
    std::error_code ec;
    if (!fs::create_directories(root, ec)) return false;
    for (const auto& [slot, cm] : movie.cast) {
        const auto name = root / std::to_string(slot);
        error = "Cannot export HD slot " + std::to_string(slot);
        const auto& bm = cm.bitmap;
        if (!bm.hdPixels.empty() &&
            !saveRgbPng(pathText(name) + ".png", bm.hdPixels, 2 * bm.width, 2 * bm.height)) return false;
        if (!cm.sound.hdSamples.empty() &&
            !writeWav(nativePath(pathText(name) + ".wav"), cm.sound.hdSamples, kHdRate)) return false;
    }
    error.clear();
    return true;
}

} // namespace id4
