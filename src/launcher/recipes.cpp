#include "recipes.hpp"
#include "launcher/paths.hpp"
#include "runtime/stage.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>

namespace id4::setup {
namespace {

struct Check {
    uint32_t entries, bytes, crc;
    bool operator==(const Check&) const = default;
};

// Checks of the concatenated ID4HD01 records after the 12-byte header.
// Columns are picture, sound and both (interleaved in cast filename order).
constexpr Check checks[11][3] = {
    {{36, 11941272, 0xd06132f5u}, {18, 1704560, 0x425fa938u}, {54, 13645832, 0x805cf26fu}}, // 1
    {{49, 11646732, 0x9783fbb9u}, {15, 1142668, 0xf424b718u}, {64, 12789400, 0xb1124609u}}, // 2
    {{30, 11406504, 0x71cda62bu}, {20, 1052940, 0x2c150f2eu}, {50, 12459444, 0xfd3eb144u}}, // 3
    {{21, 12922848, 0x70af54acu}, {14, 1269968, 0xfbc9b7cfu}, {35, 14192816, 0x4eba1fe5u}}, // 4
    {{34, 13477884, 0xe6de3292u}, {28, 1141346, 0x062bd77cu}, {62, 14619230, 0x6eb05d18u}}, // 5
    {{29, 7466928, 0x9edbb934u}, {20, 2888174, 0xbf9f46fcu}, {49, 10355102, 0xeaf3425eu}}, // 6
    {{32, 7279512, 0x429a08c6u}, {34, 1728010, 0xbf3de055u}, {66, 9007522, 0xfda37411u}}, // 7
    {{24, 9144036, 0x09a4f160u}, {10, 907060, 0x9e90abd7u}, {34, 10051096, 0xddcbee79u}}, // 8
    {{25, 9666888, 0x59ebb3b6u}, {10, 907060, 0x8b602a15u}, {35, 10573948, 0xd2a69841u}}, // 9
    {{66, 14667672, 0xd964f601u}, {7, 850470, 0xbf02bcdfu}, {73, 15518142, 0x2baf967eu}}, // 10
    {{75, 15368832, 0x8ed7effau}, {15, 2205640, 0x4fb0620fu}, {90, 17574472, 0x7e281e3bu}}, // 11
};

const Check& expected(const DiskInfo& disk, Profile choice) {
    return checks[disk.diskNumber - 1][int(choice) - 1];
}

void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}

std::array<uint8_t, 12> header(uint32_t count) {
    std::array<uint8_t, 12> data{};
    std::copy_n("ID4HD01\n", 8, data.begin());
    put32(data.data() + 8, count);
    return data;
}

bool append(std::ostream& out, MovieData& movie, Profile choice, std::string& error) {
    const auto* disk = findDiskByNumber(movie.diskNumber);
    if (!disk || movie.sha1Hex != disk->sha1Hex || choice == Profile::original) {
        error = "A verified original Mission Disk is required.";
        return false;
    }
    if (!prepareMedia(movie, settings(choice), error)) return false;

    // Match tools/id4_pack.py even for slots 1, 10 and 100. Avoid the
    // intermediate PNGs and WAVs, using the very same RGB and PCM buffers.
    std::map<std::string, int> slots;
    for (const auto& [slot, cm] : movie.cast) {
        if (!cm.bitmap.hdPixels.empty() || !cm.sound.hdSamples.empty())
            slots.emplace(std::to_string(slot), slot);
    }
    Check actual{};
    auto write = [&](const auto& data) {
        out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
        actual.bytes += uint32_t(data.size());
        actual.crc = crc32Bytes(data.data(), data.size(), actual.crc);
    };
    for (const auto& pair : slots) {
        const int slot = pair.second;
        const auto& cm = movie.cast.at(slot);
        const auto& bmp = cm.bitmap;
        const auto& pcm = cm.sound.hdSamples;
        const bool image = !bmp.hdPixels.empty();
        std::array<uint8_t, 60> h{};
        std::copy_n(disk->sha1Hex, 40, h.begin());
        put32(h.data() + 40, uint32_t(slot));
        put32(h.data() + 44, image ? 1 : 2);
        put32(h.data() + 48, image ? uint32_t(bmp.width * 2) : uint32_t(pcm.size()));
        put32(h.data() + 52, image ? uint32_t(bmp.height * 2) : kHdRate);
        std::vector<uint8_t> data;
        if (image) {
            data.reserve(3 * bmp.hdPixels.size());
            for (uint32_t rgb : bmp.hdPixels) {
                data.push_back(uint8_t(rgb >> 16));
                data.push_back(uint8_t(rgb >> 8));
                data.push_back(uint8_t(rgb));
            }
        } else {
            data.reserve(2 * pcm.size());
            for (uint16_t sample : pcm) {
                data.push_back(uint8_t(sample));
                data.push_back(uint8_t(sample >> 8));
            }
        }
        put32(h.data() + 56, crc32Bytes(data.data(), data.size(), crc32Bytes(h.data(), 56)));
        write(h);
        write(data);
        ++actual.entries;
    }
    if (!out) {
        error = "Could not write the HD pack. Check free space.";
        return false;
    }
    if (actual != expected(*disk, choice)) {
        error = "The generated media differs from the recipe for disk " + std::to_string(disk->diskNumber) + ".";
        return false;
    }
    return true;
}

bool checkFile(const fs::path& file, const Inputs& sources, Profile choice) {
    uint32_t count = 0;
    for (const auto& input : sources) count += expected(*input.disk, choice).entries;
    const auto signature = header(count);
    std::ifstream f(file, std::ios::binary);
    std::array<uint8_t, 12> actual{};
    if (!f.read(reinterpret_cast<char*>(actual.data()), actual.size()) || signature != actual) return false;
    std::array<uint8_t, 32768> buf{};
    for (const auto& source : sources) {
        const auto& spec = expected(*source.disk, choice);
        uint32_t sum = 0;
        for (uint32_t left = spec.bytes; left;) {
            const auto n = std::min<uint32_t>(left, buf.size());
            if (!f.read(reinterpret_cast<char*>(buf.data()), n)) return false;
            sum = crc32Bytes(buf.data(), n, sum);
            left -= n;
        }
        if (sum != spec.crc) return false;
    }
    return f.peek() == std::char_traits<char>::eof() && !f.bad();
}

} // namespace

std::string_view profileName(Profile p) {
    switch (p) {
        case Profile::picture: return "textures";
        case Profile::sound: return "sound";
        case Profile::complete: return "complete";
        default: return "original";
    }
}

std::string recipeText(Profile choice) {
    if (choice == Profile::original) return {};
    const auto options = settings(choice);
    std::ostringstream text;
    text << "ID4RECIPE 1\n"
         << "picture " << (options.textures ? "palette-edge-2x-v1" : "off") << '\n'
         << "sound " << (options.audio ? "sinc-48000-v1" : "off") << '\n'
         << "output ID4HD01\n"
         << "disk source_bytes source_sha1 records record_bytes records_crc32\n";
    for (const auto& disk : allMissionDisks()) {
        const auto& spec = expected(disk, choice);
        text << disk.diskNumber << ' ' << disk.expectedSize << ' ' << disk.sha1Hex
             << ' ' << spec.entries << ' ' << spec.bytes << ' '
             << std::hex << std::setfill('0') << std::setw(8) << spec.crc << std::dec << '\n';
    }
    return text.str();
}

bool loadRecipe(const fs::path& file, Profile& choice, std::string& error) {
    error = "Choose a supported .id4recipe file from this player version.";
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return false;
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() <= 0 || in.tellg() > std::streamoff(4096)) return false;
    in.seekg(0);
    std::string body, line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        body += line + '\n';
    }
    if (!in.eof()) return false;
    for (auto p : {Profile::picture, Profile::sound, Profile::complete}) {
        if (body == recipeText(p)) {
            choice = p;
            error.clear();
            return true;
        }
    }
    return false;
}

bool verifiedBytes(const Input& source, std::vector<uint8_t>& bytes) {
    std::ifstream f(source.file, std::ios::binary | std::ios::ate);
    if (!source.disk || !f || f.tellg() != std::streamoff(source.disk->expectedSize)) return false;
    bytes.resize(source.disk->expectedSize);
    f.seekg(0);
    return f.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) &&
           computeSha1Hex(bytes.data(), bytes.size()) == source.disk->sha1Hex;
}

Inputs selectInputs(const std::vector<fs::path>& paths, std::string& error) {
    std::map<int, Input> matches;
    std::error_code ec;
    auto examine = [&](const fs::path& file, bool folder) {
        if (!fs::is_regular_file(fs::symlink_status(file, ec))) return;
        const auto size = fs::file_size(file, ec);
        for (const auto& info : allMissionDisks()) {
            if (size != info.expectedSize || matches.count(info.diskNumber)) continue;
            std::vector<uint8_t> data;
            const Input candidate{&info, file, folder};
            if (verifiedBytes(candidate, data)) matches.emplace(info.diskNumber, candidate);
        }
    };
    for (const auto& path : paths) {
        if (fs::is_directory(path, ec)) {
            fs::directory_iterator it(path, ec);
            while (!ec && matches.size() < allMissionDisks().size() && it != fs::directory_iterator()) {
                auto ext = it->path().extension().native();
                for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                if (ext == fs::path(".exe").native()) examine(it->path(), true);
                ec.clear();
                it.increment(ec);
            }
        } else examine(path, false);
    }
    Inputs result;
    for (const auto& pair : matches) result.push_back(pair.second);
    error = result.empty() ? "No verified disk found. Choose a POWERDS folder or an original EXE." : "";
    return result;
}

bool exactPack(const fs::path& file, const DiskInfo& disk, Profile choice) {
    if (choice == Profile::original) return false;
    Inputs one;
    one.push_back(Input{&disk, {}});
    return checkFile(file, one, choice);
}

bool writeDiskPack(MovieData& movie, Profile choice, const fs::path& output, std::string& error) {
    const auto* disk = findDiskByNumber(movie.diskNumber);
    if (!disk || movie.sha1Hex != disk->sha1Hex || choice == Profile::original) {
        error = "Cannot build without the matching original disk.";
        return false;
    }
    std::ofstream out(output, std::ios::binary);
    const auto h = header(expected(*disk, choice).entries);
    out.write(reinterpret_cast<const char*>(h.data()), h.size());
    if (!append(out, movie, choice, error)) return false;
    out.close();
    if (!out || !exactPack(output, *disk, choice)) {
        error = "Could not verify the saved HD pack.";
        return false;
    }
    return true;
}

bool buildPack(const Inputs& inputs, Profile choice, const fs::path& output, std::string& error) {
    if (inputs.empty() || choice == Profile::original) {
        error = "Choose an HD recipe and at least one verified original disk.";
        return false;
    }
    Inputs sorted(inputs);
    std::sort(sorted.begin(), sorted.end(), [](const Input& a, const Input& b) {
        return std::string_view(a.disk->sha1Hex) < b.disk->sha1Hex;
    });
    uint32_t count = 0;
    for (const auto& input : sorted) count += expected(*input.disk, choice).entries;
    std::error_code ec;
    fs::path stage = output;
    stage += ".assembling";
    if (output.extension() != ".id4hd" || fs::exists(output, ec) ||
        !fs::create_directory(stage, ec)) {
        error = "Choose a new .id4hd file in a writable folder.";
        return false;
    }
    const auto file = stage / "pack";
    struct Temp {
        fs::path file;
        ~Temp() {
            std::error_code ignored;
            fs::remove(file, ignored);
            fs::remove(file.parent_path(), ignored);
        }
    } cleanup{file};
    std::ofstream out(file, std::ios::binary);
    const auto h = header(count);
    out.write(reinterpret_cast<const char*>(h.data()), h.size());
    for (const auto& input : sorted) {
        std::vector<uint8_t> data;
        if (!verifiedBytes(input, data)) {
            error = "The selected original has changed.";
            return false;
        }
        MovieData movie;
        if (!loadDirector4ProjectorBytes(data, input.disk->filename, movie, error) ||
            !append(out, movie, choice, error)) return false;
    }
    out.close();
    if (!out || !checkFile(file, sorted, choice) || fs::exists(output, ec)) {
        error = "Could not verify and save the selected pack.";
        return false;
    }
    if (!publishNewFile(file, output)) {
        error = "Cannot save the HD pack in that folder.";
        return false;
    }
    error.clear();
    return true;
}
} // namespace id4::setup
