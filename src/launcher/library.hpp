#pragma once
#include "recipes.hpp"

#include <functional>

namespace id4::setup {

// The installer and game never execute a projector. The desktop installer
// commits a verified local copy last. A folder of extracted media alone is
// never considered an installed disk.
fs::path defaultLibrary();
std::vector<DiscoveredDisk> installed(const fs::path& root);
Profile lastProfile(const fs::path& root);

struct Progress {
    size_t completed, total;
    int disk;
    const char* phase;
};
using Notify = std::function<bool(Progress)>;

bool install(const Inputs& sources, const fs::path& root, Profile choice, std::string& error,
             const Notify& notify = {});

// Android already stores private, SHA-256 checked copies in root/disks.
bool extractInstalled(const fs::path& root, const DiskInfo& disk, Profile choice, std::string& error);

// Only an exact movie can use a generated pack. An explicit custom pack
// takes precedence. If the cache is missing or damaged, rebuild in memory.
bool preparePlayback(MovieData& movie, const Enhancements& options, const fs::path& root,
                     std::string& error);
} // namespace id4::setup
