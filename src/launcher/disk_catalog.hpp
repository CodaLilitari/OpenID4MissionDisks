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
    bool hashMatched = false;
};

const std::vector<DiskInfo>& allMissionDisks();
const DiskInfo* findDiskBySlugOrFilename(const std::string& nameOrPath);
const DiskInfo* findDiskByNumber(int diskNum);
const DiskInfo* identifyDiskByData(const uint8_t* data, size_t size, const std::string& filenameHint = "");

// Discovers any retail Mission Disk executables inside a directory (or accepts a single EXE path).
std::vector<DiscoveredDisk> discoverMissionDisks(const std::string& pathOrDir);

std::string computeSha1Hex(const uint8_t* data, size_t size);
std::string computeMd5Hex(const uint8_t* data, size_t size);

} // namespace id4
