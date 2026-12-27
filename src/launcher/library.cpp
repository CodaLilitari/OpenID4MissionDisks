#include "library.hpp"
#include "launcher/paths.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <fcntl.h>
#include <stdio.h>
#endif

namespace id4 {
bool publishNewFile(const std::filesystem::path& staged, const std::filesystem::path& path) {
#ifdef _WIN32
    return MoveFileW(staged.c_str(), path.c_str());
#else
#if defined(RENAME_NOREPLACE) && defined(__linux__) && !defined(__ANDROID__)
    if (renameat2(AT_FDCWD, staged.c_str(), AT_FDCWD, path.c_str(), RENAME_NOREPLACE) == 0) return true;
#endif
    // Some mounts (including DrvFS) reject renameat2 flags. Linking also
    // fails if the name exists. The caller then removes only its staging name.
    std::error_code ec;
    std::filesystem::create_hard_link(staged, path, ec);
    return !ec;
#endif
}
} // namespace id4

namespace id4::setup {
namespace {

// The scratch directory belongs to this one attempt. No existing directory
// is reused, even after an unclean shutdown.
struct Work {
    fs::path path;
    explicit Work(const fs::path& root) {
        auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int i = 0; i != 32; ++i) {
            auto tmp = root / (".id4-preparing-" + std::to_string(tick + i));
            if (fs::create_directory(tmp)) {
                path = std::move(tmp);
                return;
            }
        }
        throw std::runtime_error("Cannot allocate a fresh installation folder.");
    }
    Work(const Work&) = delete;
    ~Work() {
        std::error_code ec;
        if (!path.empty()) fs::remove_all(path, ec);
    }
};

fs::path diskPath(const fs::path& root, const DiskInfo& disk) {
    return root / "disks" / disk.filename;
}
fs::path packPath(const fs::path& root, const DiskInfo& disk, Profile p) {
    return root / "packs" / (std::string(disk.sha1Hex) + "-" + std::string(profileName(p)) + "-v1.id4hd");
}

bool safeDirectory(const fs::path& directory) {
    fs::create_directories(directory);
    return fs::is_directory(fs::symlink_status(directory));
}

bool regular(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(fs::symlink_status(path, ec));
}

// Only for disposable, application-generated settings and derived packs.
// Projectors and the original extraction never use this path.
bool replaceGenerated(const fs::path& fresh, const fs::path& dest) {
    if (fs::exists(fs::symlink_status(dest)) && !regular(dest)) return false;
#ifdef _WIN32
    return MoveFileExW(fresh.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
    std::error_code ec;
    fs::rename(fresh, dest, ec);
    return !ec;
#endif
}

bool originalsPresent(const MovieData& movie, const fs::path& folder) {
    if (!fs::is_directory(fs::symlink_status(folder))) return false;
    for (const auto& [slot, cm] : movie.cast) {
        const auto name = std::to_string(slot);
        if (cm.type == CastType::Bitmap && !cm.bitmap.pixels.empty() &&
            !regular(folder / (name + ".png"))) return false;
        if (cm.type == CastType::Sound && !cm.sound.samples.empty() &&
            !regular(folder / (name + ".wav"))) return false;
    }
    return true;
}

bool oneDisk(const Input& input, const fs::path& root, Profile choice,
             std::string& error, const Notify& notify, size_t done, size_t total) {
    const auto& disk = *input.disk;
    auto step = [&](const char* text) {
        if (!notify || notify({done, total, disk.diskNumber, text})) return true;
        error = "Setup stopped. Previously installed disks are still available.";
        return false;
    };
    if (!step("Verifying original disk")) return false;
    std::vector<uint8_t> bytes;
    if (!verifiedBytes(input, bytes)) {
        error = "Disk " + std::to_string(disk.diskNumber) + " changed. Choose the original again.";
        return false;
    }
    const auto copy = diskPath(root, disk);
    const bool existing = fs::exists(fs::symlink_status(copy));
    if (existing) {
        std::vector<uint8_t> installedBytes;
        if (!regular(copy) || !verifiedBytes({&disk, copy}, installedBytes)) {
            error = "Move the conflicting " + std::string(disk.filename) + " out of the private library and retry.";
            return false;
        }
    }

    MovieData movie;
    if (!loadDirector4ProjectorBytes(bytes, disk.filename, movie, error) ||
        movie.sha1Hex != disk.sha1Hex || movie.diskNumber != disk.diskNumber) return false;
    if (!step("Extracting artwork and sound")) return false;
    const auto originals = root / "originals" / disk.sha1Hex;
    const auto destination = packPath(root, disk, choice);
    const bool extract = !originalsPresent(movie, originals);
    const bool generate = choice != Profile::original &&
        (!regular(destination) || !exactPack(destination, disk, choice));
    if (existing && !extract && !generate) return true;

    Work work(root);
    const auto member = work.path / "disk";
    const auto assets = work.path / "originals";
    const auto archive = work.path / "hd";
    if (!existing) {
        std::ofstream f(member, std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        f.close();
        if (!f || !verifiedBytes({&disk, member}, bytes)) {
            error = "Could not verify the private copy. Check free space.";
            return false;
        }
    }
    if (extract && !exportOriginals(movie, assets, error)) return false;
    if (generate) {
        if (!step("Building and checking HD media") ||
            !writeDiskPack(movie, choice, archive, error)) return false;
    }
    if (!step("Saving verified files")) return false;
    if (extract) {
        if (!fs::exists(fs::symlink_status(originals))) {
            fs::rename(assets, originals);
        } else {
            // Fill gaps only. Existing files may be the user's own edits.
            if (!fs::is_directory(fs::symlink_status(originals))) {
                error = "Cannot use the originals folder.";
                return false;
            }
            for (const auto& item : fs::directory_iterator(assets)) {
                const auto path = originals / item.path().filename();
                if (!fs::exists(fs::symlink_status(path)) && !publishNewFile(item.path(), path)) {
                    error = "Cannot add the missing asset. Check the originals folder.";
                    return false;
                }
            }
            if (!originalsPresent(movie, originals)) {
                error = "Could not repair the original asset folder.";
                return false;
            }
        }
    }
    if (generate && !replaceGenerated(archive, destination)) {
        error = "Could not save the generated pack. Check the library folder.";
        return false;
    }
    if (!existing) {
        // Never replace an existing projector, including a file that
        // appeared while generating the pack.
        if (!publishNewFile(member, copy)) {
            error = "Could not add a new disk. Check the library for a conflicting copy or a read-only volume.";
            return false;
        }
    }
    return true;
}

bool disjointSource(const Input& input, const fs::path& root) {
    const auto folder = fs::canonical(input.file).parent_path();
    auto dest = fs::weakly_canonical(root);
    // Test existing parents by identity, including aliases and Windows case.
    for (;;) {
        if (fs::exists(dest) && fs::equivalent(folder, dest)) return false;
        // A selected file can live directly in the user's home directory,
        // which is also an ancestor of the default library.
        if (!input.fromFolder || !dest.has_parent_path() || dest == dest.parent_path()) break;
        dest = dest.parent_path();
    }
    return true;
}

constexpr auto settingsTag = "ID4SETTINGS-1";

bool ownSettings(const fs::path& path) {
    if (!regular(path) || fs::file_size(path) > 64) return false;
    std::string tag;
    return (std::ifstream(path) >> tag) && tag == settingsTag;
}

bool makeLibrary(const fs::path& root) {
    return root.is_absolute() && safeDirectory(root) &&
           safeDirectory(root / "disks") && safeDirectory(root / "originals") &&
           safeDirectory(root / "packs");
}

const char* ioError = "Cannot write the private library. Check its location and free space.";

} // namespace

fs::path defaultLibrary() {
#ifdef _WIN32
    if (const auto* override = _wgetenv(L"ID4_LIBRARY"); override && *override)
        return fs::path(override).is_absolute() ? fs::path(override) : fs::path();
    if (const auto* app = _wgetenv(L"LOCALAPPDATA"); app && *app) return fs::path(app) / L"OpenID4MissionDisks";
#else
    if (const auto* override = std::getenv("ID4_LIBRARY"); override && *override)
        return fs::path(override).is_absolute() ? fs::path(override) : fs::path();
    if (const auto* xdg = std::getenv("XDG_DATA_HOME"); xdg && fs::path(xdg).is_absolute())
        return fs::path(xdg) / "OpenID4MissionDisks";
    if (const auto* home = std::getenv("HOME"); home && fs::path(home).is_absolute())
        return fs::path(home) / ".local/share/OpenID4MissionDisks";
#endif
    return {};
}

std::vector<DiscoveredDisk> installed(const fs::path& root) {
    std::vector<DiscoveredDisk> result;
    if (!root.is_absolute()) return result;
    for (const auto& disk : allMissionDisks()) {
        const auto file = diskPath(root, disk);
        std::vector<uint8_t> data;
        if (regular(file) && verifiedBytes({&disk, file}, data)) result.push_back({&disk, pathText(file), true});
    }
    return result;
}

Profile lastProfile(const fs::path& root) {
    const auto file = root / "player.id4settings";
    std::error_code ec;
    if (root.is_absolute() && regular(file) && fs::file_size(file, ec) <= 64) {
        std::ifstream f(file);
        std::string tag, name;
        if (f >> tag >> name && tag == settingsTag) {
            for (auto p : {Profile::picture, Profile::sound, Profile::complete})
                if (profileName(p) == name) return p;
        }
    }
    return Profile::original;
}

bool install(const Inputs& sources, const fs::path& root, Profile choice,
             std::string& error, const Notify& notify) try {
    error.clear();
    if (sources.empty()) {
        error = "Choose at least one original Mission Disk.";
        return false;
    }
    for (const auto& source : sources) {
        if (!disjointSource(source, root)) {
            error = "Choose a private library outside the folder containing the original disks.";
            return false;
        }
    }
    auto prefs = root / "player.id4settings";
    if (fs::exists(fs::symlink_status(prefs)) && !ownSettings(prefs)) {
        error = "Move the unrecognized player.id4settings file out of the library and retry.";
        return false;
    }
    if (!makeLibrary(root)) {
        error = ioError;
        return false;
    }
    size_t done = 0;
    for (const auto& source : sources) {
        if (!oneDisk(source, root, choice, error, notify, done, sources.size())) return false;
        ++done;
    }
    Work work(root);
    const auto temp = work.path / "settings";
    std::ofstream f(temp);
    f << settingsTag << ' ' << profileName(choice) << '\n';
    f.close();
    if (!f || !replaceGenerated(temp, prefs)) {
        error = "Disks installed but the display and sound choices could not be saved.";
        return false;
    }
    return true;
} catch (const std::exception&) {
    error = ioError;
    return false;
}

bool extractInstalled(const fs::path& root, const DiskInfo& disk, Profile choice, std::string& error) try {
    if (!makeLibrary(root)) {
        error = ioError;
        return false;
    }
    return oneDisk({&disk, diskPath(root, disk)}, root, choice, error, {}, 0, 1);
} catch (const std::exception&) {
    error = ioError;
    return false;
}

bool preparePlayback(MovieData& movie, const Enhancements& options, const fs::path& root,
                     std::string& error) {
    auto active = options;
    if (!root.empty()) {
        const auto* disk = findDiskByNumber(movie.diskNumber);
        if (!disk || movie.sha1Hex != disk->sha1Hex) {
            error = "The installed original has changed. Run setup again.";
            return false;
        }
        const Profile choice = profile(active.textures, active.audio);
        if (active.pack.empty() && choice != Profile::original) {
            for (auto requested : {choice, Profile::complete}) {
                auto path = packPath(root, *disk, requested);
                if (regular(path) && exactPack(path, *disk, requested)) {
                    active.pack = pathText(path);
                    break;
                }
                if (choice == Profile::complete) break;
            }
        }
    }
    return prepareMedia(movie, active, error);
}

} // namespace id4::setup
