#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace id4 {

struct DiskInfo {
    int diskNumber;         // 1..11
    const char* id;         // "id4p1".."id4p11"
    const char* slug;       // "supreme", "science", ...
    const char* title;      // "Mission Disk 1: Alien Supreme Commander"
    const char* subtitle;   // "Command the Alien Invasion"
    const char* filename;   // "supreme.exe"
    uint32_t expectedSize;
    const char* sha1Hex;
    const char* md5Tail5k;
};

struct DiscoveredDisk {
    const DiskInfo* info = nullptr;
    std::string path;
    bool hashMatched = false;  // Catalog size and full-file SHA-1 both agree.
};

const std::vector<DiskInfo>& allMissionDisks();
const DiskInfo* findDiskBySlugOrFilename(const std::string& nameOrPath);
const DiskInfo* findDiskByNumber(int diskNum);
// Reuse fingerprints from an already loaded movie. Tail and name are hints only.
DiscoveredDisk matchDisk(size_t size, const std::string& sha1Hex,
                         const std::string& md5Tail5k, const std::string& path);
const DiskInfo* identifyDiskByData(const uint8_t* data, size_t size, const std::string& filenameHint = "");

// One candidate per disk, preferring exact matches, then lexicographically first path.
std::vector<DiscoveredDisk> discoverMissionDisks(const std::string& pathOrDir);

std::string computeSha1Hex(const uint8_t* data, size_t size);
std::string computeMd5Hex(const uint8_t* data, size_t size);

} // namespace id4
