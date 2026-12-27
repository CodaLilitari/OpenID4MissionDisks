#include "disk_catalog.hpp"
#include "paths.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <utility>

namespace fs = std::filesystem;

namespace id4 {
namespace {

std::string asciiLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string hexBytes(const uint8_t* bytes, size_t n) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(kHex[bytes[i] >> 4]);
        out.push_back(kHex[bytes[i] & 0x0F]);
    }
    return out;
}

inline uint32_t rotl32(uint32_t v, unsigned n) {
    return (v << n) | (v >> (32 - n));
}

} // namespace

std::string computeSha1Hex(const uint8_t* data, size_t size) {
    uint32_t h0 = 0x67452301u;
    uint32_t h1 = 0xEFCDAB89u;
    uint32_t h2 = 0x98BADCFEu;
    uint32_t h3 = 0x10325476u;
    uint32_t h4 = 0xC3D2E1F0u;

    uint64_t bitLen = uint64_t(size) * 8ULL;
    size_t padded = ((size + 9 + 63) / 64) * 64;
    std::vector<uint8_t> buf(padded, 0);
    if (size > 0) std::memcpy(buf.data(), data, size);
    buf[size] = 0x80;
    for (int i = 0; i < 8; ++i) {
        buf[padded - 1 - i] = static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFu);
    }

    uint32_t w[80];
    for (size_t off = 0; off < padded; off += 64) {
        for (int i = 0; i < 16; ++i) {
            size_t o = off + size_t(i) * 4;
            w[i] = (uint32_t(buf[o]) << 24) | (uint32_t(buf[o + 1]) << 16) |
                   (uint32_t(buf[o + 2]) << 8) | uint32_t(buf[o + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f = 0, k = 0;
            if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
            uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rotl32(b, 30); b = a; a = temp;
        }
        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }

    uint8_t digest[20];
    uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        digest[i * 4 + 0] = static_cast<uint8_t>((hs[i] >> 24) & 0xFFu);
        digest[i * 4 + 1] = static_cast<uint8_t>((hs[i] >> 16) & 0xFFu);
        digest[i * 4 + 2] = static_cast<uint8_t>((hs[i] >> 8) & 0xFFu);
        digest[i * 4 + 3] = static_cast<uint8_t>(hs[i] & 0xFFu);
    }
    return hexBytes(digest, 20);
}

std::string computeMd5Hex(const uint8_t* data, size_t size) {
    static const uint32_t kS[64] = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    static const uint32_t kK[64] = {
        0xd76aa478u,0xe8c7b756u,0x242070dbu,0xc1bdceeeu,0xf57c0fafu,0x4787c62au,0xa8304613u,0xfd469501u,
        0x698098d8u,0x8b44f7afu,0xffff5bb1u,0x895cd7beu,0x6b901122u,0xfd987193u,0xa679438eu,0x49b40821u,
        0xf61e2562u,0xc040b340u,0x265e5a51u,0xe9b6c7aau,0xd62f105du,0x02441453u,0xd8a1e681u,0xe7d3fbc8u,
        0x21e1cde6u,0xc33707d6u,0xf4d50d87u,0x455a14edu,0xa9e3e905u,0xfcefa3f8u,0x676f02d9u,0x8d2a4c8au,
        0xfffa3942u,0x8771f681u,0x6d9d6122u,0xfde5380cu,0xa4beea44u,0x4bdecfa9u,0xf6bb4b60u,0xbebfbc70u,
        0x289b7ec6u,0xeaa127fau,0xd4ef3085u,0x04881d05u,0xd9d4d039u,0xe6db99e5u,0x1fa27cf8u,0xc4ac5665u,
        0xf4292244u,0x432aff97u,0xab9423a7u,0xfc93a039u,0x655b59c3u,0x8f0ccc92u,0xffeff47du,0x85845dd1u,
        0x6fa87e4fu,0xfe2ce6e0u,0xa3014314u,0x4e0811a1u,0xf7537e82u,0xbd3af235u,0x2ad7d2bbu,0xeb86d391u
    };

    uint32_t a0 = 0x67452301u, b0 = 0xefcdab89u, c0 = 0x98badcfeu, d0 = 0x10325476u;
    uint64_t bitLen = uint64_t(size) * 8ULL;
    size_t padded = ((size + 9 + 63) / 64) * 64;
    std::vector<uint8_t> buf(padded, 0);
    if (size > 0) std::memcpy(buf.data(), data, size);
    buf[size] = 0x80;
    for (int i = 0; i < 8; ++i) {
        buf[padded - 8 + i] = static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFu);
    }

    uint32_t m[16];
    for (size_t off = 0; off < padded; off += 64) {
        for (int i = 0; i < 16; ++i) {
            size_t o = off + size_t(i) * 4;
            m[i] = uint32_t(buf[o]) | (uint32_t(buf[o + 1]) << 8) |
                   (uint32_t(buf[o + 2]) << 16) | (uint32_t(buf[o + 3]) << 24);
        }
        uint32_t A = a0, B = b0, C = c0, D = d0;
        for (uint32_t i = 0; i < 64; ++i) {
            uint32_t F = 0, g = 0;
            if (i < 16) { F = (B & C) | ((~B) & D); g = i; }
            else if (i < 32) { F = (D & B) | ((~D) & C); g = (5 * i + 1) & 15; }
            else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) & 15; }
            else { F = C ^ (B | (~D)); g = (7 * i) & 15; }
            F = F + A + kK[i] + m[g];
            A = D; D = C; C = B;
            B = B + rotl32(F, kS[i]);
        }
        a0 += A; b0 += B; c0 += C; d0 += D;
    }

    uint8_t digest[16];
    uint32_t hs[4] = {a0, b0, c0, d0};
    for (int i = 0; i < 4; ++i) {
        digest[i * 4 + 0] = static_cast<uint8_t>(hs[i] & 0xFFu);
        digest[i * 4 + 1] = static_cast<uint8_t>((hs[i] >> 8) & 0xFFu);
        digest[i * 4 + 2] = static_cast<uint8_t>((hs[i] >> 16) & 0xFFu);
        digest[i * 4 + 3] = static_cast<uint8_t>((hs[i] >> 24) & 0xFFu);
    }
    return hexBytes(digest, 16);
}

const std::vector<DiskInfo>& allMissionDisks() {
    static const std::vector<DiskInfo> kDisks = {
        {1,  "id4p1",  "supreme", "Mission Disk 1: Alien Supreme Commander", "Command the Alien Invasion",        "supreme.exe", 1664965, "e0a73663accc0181381b670611955201c7ea671f", "c162bb07e8b76d4d4cd5f99d4b5fb6e7"},
        {2,  "id4p2",  "science", "Mission Disk 2: Alien Science Officer",   "Mutate DNA",                        "science.exe", 1766499, "06c7557a7e74626326d316fa621dc0a9ec29e56c", "40ccf3e0343e346192bb770ac168cee9"},
        {3,  "id4p3",  "warrior", "Mission Disk 3: Warrior Alien",           "Construct Weapons",                 "warrior.exe", 1751593, "16201fb2ca2e2ca6c05343febc365cef4d750f54", "34572ba5f4c4bc36d87cb8a7eab17faa"},
        {4,  "id4p4",  "nav",     "Mission Disk 4: Alien Navigator",         "Commandeer Earth Satellites",       "nav.exe",     1834037, "b361c88f7f0ef9c83e7993ff41a6a869ed4eebea", "32f35ec5f7c43a61ac6c8b1d0b1e49d9"},
        {5,  "id4p5",  "steve",   "Mission Disk 5: Captain Steve Hiller",    "Jumpstart an Attacker",             "steve.exe",   1797301, "98818b041dd108c7e46a9a97bce537fc6e0ebd3a", "c22b1fa84403628f538417f7485642e3"},
        {6,  "id4p6",  "dave",    "Mission Disk 6: Dave's Computer",         "Infect the Mothership",             "dave.exe",    1774167, "f1f23a0dcf81516edd2b62440e03a81d853b83c0", "6c2cbc6c565d2d00acd2cb33bd0f25c6"},
        {7,  "id4p7",  "prez",    "Mission Disk 7: President Whitmore",      "Bomb the City Destroyers",          "prez.exe",    1666293, "acf606dec77a04a4bfde92b1f4c21d0a15274f9e", "64e1740a10d009cb20cb9afef84e8ff1"},
        {8,  "id4p8",  "alien_f", "Mission Disk 8: Alien Attack Fighter",    "Classified Attacker Information",   "alien_f.exe", 1754975, "21a3d851b49eae71afaab529a6d354708a8c78fb", "45b01a105047fad7a7cdceee932615c5"},
        {9,  "id4p9",  "f18",     "Mission Disk 9: F/A-18 Fighter Jet",      "Top Secret",                        "f18.exe",     1691893, "7ea0939752e25f12e1749918f7b24e141e4e87f7", "001a71636c9d791b0e12538914713cea"},
        {10, "id4p10", "bomber",  "Mission Disk 10: Alien Bomber",           "Blast a Major City",                "bomber.exe",  1844189, "9a7a85d90f4f63c06fe0ed8885932ae0a1c30690", "dc5ec22e179b88de9ad08b327eeac9b8"},
        {11, "id4p11", "area51",  "Mission Disk 11: Area 51",                "Launch an Attacker",                "area51.exe",  1776077, "527f8b9bd6f016c5811fb1f7465fd778820f6b08", "0be4cde7353b488bf7a8daaafdfd1321"},
    };
    return kDisks;
}

const DiskInfo* findDiskBySlugOrFilename(const std::string& nameOrPath) {
    std::string base = asciiLower(pathText(nativePath(nameOrPath).filename()));
    std::string stem = asciiLower(pathText(nativePath(nameOrPath).stem()));
    for (const auto& d : allMissionDisks()) {
        if (base == d.filename || stem == d.slug || stem == d.id || base == d.slug) {
            return &d;
        }
    }
    return nullptr;
}

const DiskInfo* findDiskByNumber(int diskNum) {
    for (const auto& d : allMissionDisks()) {
        if (d.diskNumber == diskNum) return &d;
    }
    return nullptr;
}

static bool isCatalogSize(size_t size) {
    const auto& disks = allMissionDisks();
    return std::any_of(disks.begin(), disks.end(), [size](const DiskInfo& d) {
        return size == d.expectedSize;
    });
}

DiscoveredDisk matchDisk(size_t size, const std::string& sha1Hex,
                         const std::string& md5Tail5k, const std::string& path) {
    for (const auto& d : allMissionDisks()) {
        if (size == d.expectedSize && sha1Hex == d.sha1Hex) return {&d, path, true};
    }
    for (const auto& d : allMissionDisks()) {
        if (md5Tail5k == d.md5Tail5k) return {&d, path, false};
    }
    return {findDiskBySlugOrFilename(path), path, false};
}

const DiskInfo* identifyDiskByData(const uint8_t* data, size_t size, const std::string& filenameHint) {
    const auto sha1 = isCatalogSize(size) ? computeSha1Hex(data, size) : "";
    const auto tail = size >= 5000 ? computeMd5Hex(data + size - 5000, 5000) : "";
    return matchDisk(size, sha1, tail, filenameHint).info;
}

std::vector<DiscoveredDisk> discoverMissionDisks(const std::string& pathOrDir) {
    std::vector<DiscoveredDisk> found;
    std::error_code ec;
    const auto p = nativePath(pathOrDir);
    if (!fs::exists(p, ec)) return found;

    auto tryFile = [&](const fs::path& fp) {
        std::string ext = asciiLower(pathText(fp.extension()));
        if (ext != ".exe" && ext != ".dir" && ext != ".dxr") return;
        std::ifstream f(fp, std::ios::binary | std::ios::ate);
        if (!f) return;
        std::streamsize sz = f.tellg();
        if (sz < 100000 || sz > 32 * 1024 * 1024) return;
        // Only known sizes can match exactly. Otherwise read just the tail for a hint.
        const bool full = isCatalogSize(sz);
        const std::streamsize bytes = full ? sz : 5000;
        std::vector<uint8_t> buf(static_cast<size_t>(bytes));
        f.seekg(sz - bytes);
        if (!f.read(reinterpret_cast<char*>(buf.data()), bytes)) return;

        auto candidate = matchDisk(sz, full ? computeSha1Hex(buf.data(), buf.size()) : "",
                                   computeMd5Hex(buf.data() + buf.size() - 5000, 5000), pathText(fp));
        if (!candidate.info) return;
        for (auto& existing : found) {
            if (existing.info != candidate.info) continue;
            if ((candidate.hashMatched && !existing.hashMatched) ||
                (candidate.hashMatched == existing.hashMatched && candidate.path < existing.path)) {
                existing = std::move(candidate);
            }
            return;
        }
        found.push_back(std::move(candidate));
    };

    if (fs::is_regular_file(p, ec)) {
        tryFile(p);
    } else if (fs::is_directory(p, ec)) {
        for (const auto& ent : fs::recursive_directory_iterator(p, ec)) {
            if (ent.is_regular_file(ec)) tryFile(ent.path());
        }
    }

    std::sort(found.begin(), found.end(), [](const DiscoveredDisk& a, const DiscoveredDisk& b) {
        return a.info->diskNumber < b.info->diskNumber;
    });
    return found;
}

} // namespace id4
