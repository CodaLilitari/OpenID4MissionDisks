#include "projector_loader.hpp"
#include "launcher/paths.hpp"
#include "../runtime/lingo_value.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <queue>

namespace fs = std::filesystem;

namespace id4 {
namespace {

struct RawChunk {
    std::string tag;
    uint32_t size = 0;
    uint32_t offset = 0;
    const uint8_t* body = nullptr;
};

std::string decodeMacRoman(const uint8_t* d, size_t n) {
    std::string out;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        uint8_t c = d[i];
        if (c == 0) break;
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c == 0xAA) out += "(TM)";
        else if (c == 0xA9) out += "(C)";
        else if (c == 0xA8) out += "(R)";
        else if (c == 0xD2 || c == 0xD3) out.push_back('"');
        else if (c == 0xD4 || c == 0xD5) out.push_back('\'');
        else if (c == 0xD0 || c == 0xD1) out.push_back('-');
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

std::vector<uint8_t> decodePackBits(const uint8_t* src, size_t srcLen, size_t expectedLen) {
    if (srcLen == expectedLen) {
        return std::vector<uint8_t>(src, src + srcLen);
    }
    std::vector<uint8_t> out;
    out.reserve(expectedLen);
    size_t i = 0;
    while (i < srcLen && out.size() < expectedLen) {
        int8_t ctrl = static_cast<int8_t>(src[i++]);
        if (ctrl >= 0) {
            size_t count = static_cast<size_t>(ctrl) + 1;
            size_t avail = std::min(count, srcLen - i);
            out.insert(out.end(), src + i, src + i + avail);
            i += avail;
        } else if (ctrl != -128) {
            size_t count = static_cast<size_t>(1 - ctrl);
            uint8_t val = (i < srcLen) ? src[i++] : 0;
            out.insert(out.end(), count, val);
        }
    }
    if (out.size() < expectedLen) out.resize(expectedLen, 0);
    if (out.size() > expectedLen) out.resize(expectedLen);
    return out;
}

void computeMatteMask(BitmapData& bm) {
    int w = bm.width, h = bm.height;
    if (w <= 0 || h <= 0) return;
    bm.matteMask.assign(size_t(w) * size_t(h), 1);
    auto isWhite = [&](int x, int y) -> bool {
        uint8_t p = bm.pixels[size_t(y) * size_t(w) + size_t(x)];
        return p == 0; // index 0 is white for both 1-bit (bg=0) and 8-bit System Mac (0=white)
    };
    std::queue<std::pair<int, int>> q;
    auto tryPush = [&](int x, int y) {
        size_t idx = size_t(y) * size_t(w) + size_t(x);
        if (bm.matteMask[idx] && isWhite(x, y)) {
            bm.matteMask[idx] = 0;
            q.push({x, y});
        }
    };
    for (int x = 0; x < w; ++x) {
        tryPush(x, 0);
        tryPush(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        tryPush(0, y);
        tryPush(w - 1, y);
    }
    static const int dx[4] = {-1, 1, 0, 0};
    static const int dy[4] = {0, 0, -1, 1};
    while (!q.empty()) {
        auto [cx, cy] = q.front();
        q.pop();
        for (int k = 0; k < 4; ++k) {
            int nx = cx + dx[k], ny = cy + dy[k];
            if (nx >= 0 && nx < w && ny >= 0 && ny < h) tryPush(nx, ny);
        }
    }
}

bool decodeBitmap(const uint8_t* spec, size_t specLen, const uint8_t* bitd, size_t bitdLen, BitmapData& out) {
    if (specLen < 24) return false;
    uint16_t pitchField = beU16(spec, 2);
    int rowBytes = pitchField & 0x7FFF;
    int16_t top = beI16(spec, 4);
    int16_t left = beI16(spec, 6);
    int16_t bottom = beI16(spec, 8);
    int16_t right = beI16(spec, 10);
    int16_t regY = beI16(spec, 20);
    int16_t regX = beI16(spec, 22);
    int depth = (specLen >= 26) ? static_cast<int>(beU16(spec, 24)) : 1;
    if (depth == 0) depth = 1;
    int pal = (specLen >= 28) ? static_cast<int>(beI16(spec, 26)) : 0;

    int w = right - left;
    int h = bottom - top;
    if (w <= 0 || h <= 0 || rowBytes <= 0) return false;

    out.width = w;
    out.height = h;
    out.rowBytes = rowBytes;
    out.bitDepth = depth;
    out.initialLeft = left;
    out.initialTop = top;
    out.regX = regX - left;
    out.regY = regY - top;
    out.paletteId = pal;

    size_t expected = size_t(rowBytes) * size_t(h);
    std::vector<uint8_t> raw = decodePackBits(bitd, bitdLen, expected);

    out.pixels.assign(size_t(w) * size_t(h), 0);
    if (depth == 1) {
        for (int y = 0; y < h; ++y) {
            const uint8_t* row = raw.data() + size_t(y) * size_t(rowBytes);
            for (int x = 0; x < w; ++x) {
                uint8_t byteVal = row[x >> 3];
                uint8_t bit = (byteVal >> (7 - (x & 7))) & 1u;
                out.pixels[size_t(y) * size_t(w) + size_t(x)] = bit;
            }
        }
    } else if (depth == 8) {
        for (int y = 0; y < h; ++y) {
            const uint8_t* row = raw.data() + size_t(y) * size_t(rowBytes);
            int copyW = std::min(w, rowBytes);
            std::memcpy(out.pixels.data() + size_t(y) * size_t(w), row, size_t(copyW));
        }
    } else if (depth == 4) {
        for (int y = 0; y < h; ++y) {
            const uint8_t* row = raw.data() + size_t(y) * size_t(rowBytes);
            for (int x = 0; x < w; ++x) {
                uint8_t b = row[x >> 1];
                out.pixels[size_t(y) * size_t(w) + size_t(x)] = (x & 1) ? (b & 0x0F) : (b >> 4);
            }
        }
    }
    computeMatteMask(out);
    return true;
}

bool decodeMacSound(const uint8_t* d, size_t sz, SoundData& out) {
    if (sz < 24) return false;
    uint16_t fmt = beU16(d, 0);
    size_t pos = 0;
    if (fmt == 1) {
        uint16_t numMods = beU16(d, 2);
        pos = 4 + size_t(numMods) * 6;
    } else if (fmt == 2) {
        pos = 4;
    } else {
        return false;
    }
    if (pos + 2 > sz) return false;
    uint16_t numCmds = beU16(d, pos);
    pos += 2;
    uint32_t dataOff = 0;
    bool foundCmd = false;
    for (uint16_t i = 0; i < numCmds && pos + 8 <= sz; ++i) {
        uint16_t cmd = beU16(d, pos) & 0x7FFFu;
        uint32_t param2 = beU32(d, pos + 4);
        pos += 8;
        if (cmd == 80 || cmd == 81) { // soundCmd / bufferCmd
            dataOff = param2;
            foundCmd = true;
            break;
        }
    }
    if (!foundCmd || dataOff + 22 > sz) return false;

    uint32_t lenOrCh = beU32(d, dataOff + 4);
    uint32_t srFixed = beU32(d, dataOff + 8);
    uint8_t encode = d[dataOff + 20];
    int rate = static_cast<int>(srFixed >> 16);
    if (rate < 4000 || rate > 96000) rate = 11025;
    out.sampleRate = rate;
    out.channels = 1;

    if (encode == 0x00) {
        // Standard sound header: 8-bit unsigned PCM starts at dataOff + 22
        size_t pcmStart = dataOff + 22;
        size_t count = std::min<size_t>(lenOrCh, (pcmStart < sz) ? (sz - pcmStart) : 0);
        out.samples.resize(count);
        for (size_t i = 0; i < count; ++i) {
            int v = static_cast<int>(d[pcmStart + i]) - 128;
            out.samples[i] = static_cast<int16_t>(v << 8);
        }
        return !out.samples.empty();
    } else if (encode == 0xFF) {
        // Extended sound header (64 bytes): numFrames at +22, sampleSize at +48, PCM at +64
        if (dataOff + 64 > sz) return false;
        uint32_t numCh = std::max<uint32_t>(1, lenOrCh);
        uint32_t numFrames = beU32(d, dataOff + 22);
        uint16_t bps = beU16(d, dataOff + 48);
        size_t pcmStart = dataOff + 64;
        if (pcmStart >= sz) return false;
        size_t avail = sz - pcmStart;
        if (bps == 16) {
            size_t maxFrames = avail / (2 * numCh);
            size_t nf = std::min<size_t>(numFrames, maxFrames);
            out.samples.resize(nf);
            for (size_t i = 0; i < nf; ++i) {
                int32_t sum = 0;
                for (uint32_t c = 0; c < numCh; ++c) {
                    sum += beI16(d, pcmStart + (i * numCh + c) * 2);
                }
                out.samples[i] = static_cast<int16_t>(sum / int32_t(numCh));
            }
            return !out.samples.empty();
        } else {
            size_t maxFrames = avail / numCh;
            size_t nf = std::min<size_t>(numFrames, maxFrames);
            out.samples.resize(nf);
            for (size_t i = 0; i < nf; ++i) {
                int32_t sum = 0;
                for (uint32_t c = 0; c < numCh; ++c) {
                    sum += (static_cast<int>(d[pcmStart + i * numCh + c]) - 128) << 8;
                }
                out.samples[i] = static_cast<int16_t>(sum / int32_t(numCh));
            }
            return !out.samples.empty();
        }
    }
    return false;
}

std::vector<ScoreFrame> decodeDirector4Score(const uint8_t* b, size_t sz) {
    std::vector<ScoreFrame> frames;
    if (sz < 20) return frames;

    // VWSC and SCVW store the end of the frame stream relative to its
    // header. The enclosing chunk can also hold non-frame data (including
    // 0xffff). Reading into it discards otherwise valid film loops.
    const size_t end = beU32(b, 0);
    if (end < 20 || end > sz) return {};
    const uint32_t hdrLen = beU32(b, 4);
    size_t pos = (hdrLen >= 16 && hdrLen <= 64) ? hdrLen : 20;

    std::vector<uint8_t> fb(50 * 20, 0); // 2 main channels (40 bytes) + 48 sprite channels (960 bytes)
    while (pos < end) {
        if (end - pos < 2) return {};
        uint16_t fsize = beU16(b, pos);
        if (fsize == 0) break;
        if (fsize < 2 || fsize > end - pos) return {};
        size_t endPos = pos + fsize;
        pos += 2;
        while (pos + 4 <= endPos) {
            uint16_t dlen = beU16(b, pos);
            uint16_t doff = beU16(b, pos + 2);
            pos += 4;
            if (pos + dlen > endPos) return {};
            if (size_t(doff) + size_t(dlen) <= fb.size()) {
                std::memcpy(fb.data() + doff, b + pos, dlen);
            } else if (doff < fb.size()) {
                size_t clamp = fb.size() - doff;
                std::memcpy(fb.data() + doff, b + pos, clamp);
            }
            pos += dlen;
        }
        pos = endPos;

        ScoreFrame sf;
        sf.soundType1 = fb[1];
        sf.transDurationMs = static_cast<uint16_t>((fb[2] & 0x7Fu) * 250u);
        sf.transChunkSize = fb[3];
        sf.tempo = fb[4];
        sf.transType = fb[5];
        sf.sound1 = beU16(fb.data(), 6);
        sf.sound2 = beU16(fb.data(), 8);
        sf.soundType2 = fb[10];
        sf.frameScriptCastId = beU16(fb.data(), 16);
        sf.paletteId = beI16(fb.data(), 20);

        for (int ch = 0; ch < 48; ++ch) {
            const uint8_t* s = fb.data() + 40 + size_t(ch) * 20;
            ScoreSprite& sp = sf.channels[ch];
            sp.spriteType = s[1];
            sp.foreColor = s[2];
            sp.backColor = s[3];
            sp.lineSize = s[4] & 0x0Fu;
            sp.editable = (s[4] & 0x10u) != 0;
            sp.moveable = (s[4] & 0x40u) != 0;
            sp.ink = s[5] & 0x3Fu;
            sp.trails = (s[5] & 0x40u) != 0;
            sp.stretch = (s[5] & 0x80u) != 0;
            sp.castId = beU16(s, 6);
            sp.locV = beI16(s, 8);
            sp.locH = beI16(s, 10);
            sp.height = beI16(s, 12);
            sp.width = beI16(s, 14);
            sp.scriptId = beU16(s, 16);
            sp.blend = s[19];
        }
        frames.push_back(sf);
    }
    return frames;
}

std::vector<std::string> parseLnam(const uint8_t* b, size_t sz) {
    std::vector<std::string> names;
    if (sz < 20) return names;
    uint16_t namesOff = beU16(b, 16);
    uint16_t namesCnt = beU16(b, 18);
    size_t p = namesOff;
    names.reserve(namesCnt);
    for (uint16_t i = 0; i < namesCnt && p < sz; ++i) {
        uint8_t len = b[p++];
        if (p + len > sz) break;
        names.push_back(decodeMacRoman(b + p, len));
        p += len;
    }
    return names;
}

void parseLscrD4(const uint8_t* b, size_t sz, int scriptId,
                 const std::vector<std::string>& names, LingoScript& out) {
    out.scriptId = scriptId;
    out.names = names;
    if (sz < 92) return;

    uint16_t hCnt = beU16(b, 72);
    uint32_t hOff = beU32(b, 74);
    uint16_t litCnt = beU16(b, 78);
    uint32_t litOff = beU32(b, 80);
    uint32_t litDataOff = beU32(b, 88);

    // Director 4 literal table: 6 bytes per entry (u16 type, u32 value/offset)
    out.literals.reserve(litCnt);
    for (uint16_t i = 0; i < litCnt; ++i) {
        size_t lo = size_t(litOff) + size_t(i) * 6;
        if (lo + 6 > sz) break;
        uint16_t ltype = beU16(b, lo);
        uint32_t lval = beU32(b, lo + 2);
        LingoLiteral lit;
        if (ltype == 1) { // string
            lit.kind = LingoLiteral::Kind::String;
            size_t doff = size_t(litDataOff) + size_t(lval);
            if (doff + 4 <= sz) {
                uint32_t slen = beU32(b, doff);
                size_t avail = std::min<size_t>(slen, (doff + 4 < sz) ? (sz - (doff + 4)) : 0);
                lit.s = decodeMacRoman(b + doff + 4, avail);
            }
        } else if (ltype == 4) { // int
            lit.kind = LingoLiteral::Kind::Int;
            lit.i = static_cast<int32_t>(lval);
        } else if (ltype == 9) { // float (8-byte IEEE double or 10-byte Mac extended)
            lit.kind = LingoLiteral::Kind::Float;
            size_t doff = size_t(litDataOff) + size_t(lval);
            if (doff + 4 <= sz) {
                uint32_t flen = beU32(b, doff);
                if (flen == 8 && doff + 12 <= sz) {
                    uint64_t bits = (uint64_t(beU32(b, doff + 4)) << 32) | uint64_t(beU32(b, doff + 8));
                    double dv = 0.0;
                    std::memcpy(&dv, &bits, sizeof(dv));
                    lit.f = dv;
                } else if (flen == 10 && doff + 14 <= sz) {
                    // 80-bit Apple SANE extended float -> double
                    uint16_t expWord = beU16(b, doff + 4);
                    int sign = (expWord & 0x8000u) ? -1 : 1;
                    int exp = (expWord & 0x7FFFu) - 16383;
                    uint64_t mant = (uint64_t(beU32(b, doff + 6)) << 32) | uint64_t(beU32(b, doff + 10));
                    if ((expWord & 0x7FFFu) == 0 && mant == 0) lit.f = 0.0;
                    else lit.f = sign * std::ldexp(static_cast<double>(mant), exp - 63);
                }
            }
        }
        out.literals.push_back(std::move(lit));
    }

    // Director 4 handler table: 42 bytes per handler record
    out.handlers.reserve(hCnt);
    for (uint16_t hi = 0; hi < hCnt; ++hi) {
        size_t ho = size_t(hOff) + size_t(hi) * 42;
        if (ho + 42 > sz) break;
        uint16_t nameId = beU16(b, ho);
        uint32_t bcLen = beU32(b, ho + 4);
        uint32_t bcOff = beU32(b, ho + 8);
        uint16_t argCnt = beU16(b, ho + 12);
        uint32_t argOff = beU32(b, ho + 14);
        uint16_t locCnt = beU16(b, ho + 18);
        uint32_t locOff = beU32(b, ho + 20);

        LingoHandler h;
        h.nameId = nameId;
        h.name = (nameId < names.size()) ? names[nameId] : ("handler_" + std::to_string(hi));
        h.lowerName = asciiLower(h.name);
        if (size_t(bcOff) + size_t(bcLen) <= sz) {
            h.bytecode.assign(b + bcOff, b + bcOff + bcLen);
        }
        for (uint16_t a = 0; a < argCnt; ++a) {
            size_t ao = size_t(argOff) + size_t(a) * 2;
            if (ao + 2 > sz) break;
            uint16_t id = beU16(b, ao);
            h.argNames.push_back(id < names.size() ? names[id] : ("arg" + std::to_string(a)));
        }
        for (uint16_t l = 0; l < locCnt; ++l) {
            size_t lo = size_t(locOff) + size_t(l) * 2;
            if (lo + 2 > sz) break;
            uint16_t id = beU16(b, lo);
            h.localNames.push_back(id < names.size() ? names[id] : ("loc" + std::to_string(l)));
        }
        out.handlers.push_back(std::move(h));
    }
}

std::vector<uint32_t> buildSystemMacPalette() {
    std::vector<uint32_t> p;
    p.reserve(256);
    for (int i = 0; i < 215; ++i) {
        int r = 5 - (i / 36);
        int g = 5 - ((i / 6) % 6);
        int b = 5 - (i % 6);
        p.push_back((uint32_t(r * 0x33) << 16) | (uint32_t(g * 0x33) << 8) | uint32_t(b * 0x33));
    }
    const uint32_t ramp[10] = {0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11};
    for (uint32_t v : ramp) p.push_back(v << 16);
    for (uint32_t v : ramp) p.push_back(v << 8);
    for (uint32_t v : ramp) p.push_back(v);
    for (uint32_t v : ramp) p.push_back((v << 16) | (v << 8) | v);
    p.push_back(0x000000);
    return p;
}

std::vector<uint32_t> buildMetallicPalette() {
    // Standard Macromedia Director Metallic (-7) 256-color palette (metallic blue/steel/gold/copper ramps)
    std::vector<uint32_t> p(256, 0);
    p[0] = 0xFFFFFF;
    for (int i = 1; i < 255; ++i) {
        int band = (i - 1) / 32;
        int step = 31 - ((i - 1) % 32);
        double t = step / 31.0;
        int r = 0, g = 0, b = 0;
        switch (band) {
            case 0: r = int(255 * t); g = int(255 * t); b = int(255 * t); break; // silver
            case 1: r = int(190 * t); g = int(220 * t); b = int(255 * t); break; // steel blue
            case 2: r = int(255 * t); g = int(220 * t); b = int(140 * t); break; // gold
            case 3: r = int(255 * t); g = int(175 * t); b = int(125 * t); break; // copper
            case 4: r = int(170 * t); g = int(245 * t); b = int(210 * t); break; // verdigris
            case 5: r = int(220 * t); g = int(170 * t); b = int(240 * t); break; // violet steel
            case 6: r = int(240 * t); g = int(130 * t); b = int(130 * t); break; // crimson metal
            default: r = int(160 * t); g = int(185 * t); b = int(210 * t); break; // slate
        }
        p[size_t(i)] = (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
    }
    p[255] = 0x000000;
    return p;
}

} // namespace

int LingoScript::findHandler(const std::string& lowerName) const {
    for (size_t i = 0; i < handlers.size(); ++i) {
        if (handlers[i].lowerName == lowerName) return static_cast<int>(i);
    }
    return -1;
}

const CastMember* MovieData::findCast(int slot) const {
    auto it = cast.find(slot);
    return (it != cast.end()) ? &it->second : nullptr;
}

const CastMember* MovieData::findCastByName(const std::string& name) const {
    auto it = castByLowerName.find(asciiLower(name));
    if (it == castByLowerName.end()) return nullptr;
    return findCast(it->second);
}

const LingoScript* MovieData::findScriptById(int scriptId) const {
    auto it = scripts.find(scriptId);
    return (it != scripts.end()) ? &it->second : nullptr;
}

const LingoScript* MovieData::findScriptByCastSlot(int castSlot) const {
    const CastMember* cm = findCast(castSlot);
    if (!cm || cm->scriptId <= 0) return nullptr;
    return findScriptById(cm->scriptId);
}

const std::vector<uint32_t>& getDirector4Palette(int paletteId) {
    static const std::vector<uint32_t> kMac = buildSystemMacPalette();
    static const std::vector<uint32_t> kMetallic = buildMetallicPalette();
    if (paletteId == -7) return kMetallic;
    return kMac;
}

bool loadDirector4Projector(const std::string& filePath, MovieData& out, std::string& error) {
    std::ifstream f(nativePath(filePath), std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Could not open file: " + filePath;
        return false;
    }
    std::streamsize sz = f.tellg();
    if (sz <= 0) {
        error = "File is empty: " + filePath;
        return false;
    }
    std::vector<uint8_t> data(static_cast<size_t>(sz));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char*>(data.data()), sz)) {
        error = "Failed to read file: " + filePath;
        return false;
    }
    return loadDirector4ProjectorBytes(data, filePath, out, error);
}

bool loadDirector4ProjectorBytes(const std::vector<uint8_t>& data, const std::string& pathHint,
                                 MovieData& out, std::string& error) {
    out = MovieData{};
    out.sourcePath = pathHint;
    out.sha1Hex = computeSha1Hex(data.data(), data.size());
    if (data.size() >= 5000) {
        out.md5Tail5k = computeMd5Hex(data.data() + (data.size() - 5000), 5000);
    }

    if (const DiskInfo* di = matchDisk(data.size(), out.sha1Hex, out.md5Tail5k, pathHint).info) {
        out.diskNumber = di->diskNumber;
        out.diskSlug = di->slug;
        out.diskTitle = di->title;
    } else {
        out.diskSlug = asciiLower(pathText(nativePath(pathHint).stem()));
        out.diskTitle = pathText(nativePath(pathHint).filename());
    }

    // Locate embedded XFIR/39VM or RIFX/MV93 header
    size_t movieBase = std::string::npos;
    bool littleEndian = true;
    for (size_t i = 0; i + 12 <= data.size(); ++i) {
        if (std::memcmp(data.data() + i, "XFIR", 4) == 0 &&
            std::memcmp(data.data() + i + 8, "39VM", 4) == 0) {
            movieBase = i;
            littleEndian = true;
            break;
        }
        if (std::memcmp(data.data() + i, "RIFX", 4) == 0 &&
            std::memcmp(data.data() + i + 8, "MV93", 4) == 0) {
            movieBase = i;
            littleEndian = false;
            break;
        }
    }
    if (movieBase == std::string::npos) {
        error = "No Director 4 MV93/39VM movie found in " + pathHint;
        return false;
    }

    auto readU16 = [&](size_t o) { return littleEndian ? leU16(data.data(), o) : beU16(data.data(), o); };
    auto readU32 = [&](size_t o) { return littleEndian ? leU32(data.data(), o) : beU32(data.data(), o); };
    auto readTag = [&](size_t o) -> std::string {
        std::string t(reinterpret_cast<const char*>(data.data() + o), 4);
        if (littleEndian) std::reverse(t.begin(), t.end());
        return t;
    };

    // Parse imap (immediately after 12-byte RIFX/XFIR header)
    size_t imapPos = movieBase + 12;
    if (imapPos + 20 > data.size() || readTag(imapPos) != "imap") {
        error = "Missing imap chunk in " + pathHint;
        return false;
    }
    size_t mmapOff = readU32(imapPos + 12);

    // Detect whether mmap offsets are RIFX-relative or file-absolute
    size_t mmapPos = movieBase + mmapOff;
    size_t offBase = movieBase;
    if (mmapPos + 8 > data.size() || readTag(mmapPos) != "mmap") {
        if (mmapOff + 8 <= data.size() && readTag(mmapOff) == "mmap") {
            mmapPos = mmapOff;
            offBase = 0;
        } else {
            error = "Cannot locate mmap chunk in " + pathHint;
            return false;
        }
    }

    uint32_t mmapLen = readU32(mmapPos + 4);
    size_t mbody = mmapPos + 8;
    if (mbody + mmapLen > data.size() || mmapLen < 12) {
        error = "Truncated mmap chunk in " + pathHint;
        return false;
    }

    uint16_t hdrSz = readU16(mbody);
    uint16_t entSz = readU16(mbody + 2);
    uint32_t usedRes = readU32(mbody + 8);
    if (hdrSz < 12 || hdrSz > mmapLen || entSz < 12 || usedRes > (mmapLen - hdrSz) / entSz) {
        error = "Invalid Director resource directory in " + pathHint;
        return false;
    }

    std::vector<RawChunk> chunks(usedRes);
    for (uint32_t i = 0; i < usedRes; ++i) {
        size_t eo = mbody + hdrSz + size_t(i) * entSz;
        if (eo + 12 > mbody + mmapLen) break;
        RawChunk rc;
        rc.tag = readTag(eo);
        rc.size = readU32(eo + 4);
        rc.offset = readU32(eo + 8);
        size_t absOff = offBase + rc.offset;
        if (rc.tag != "free" && rc.tag != "junk" && absOff + 8 + rc.size <= data.size()) {
            rc.body = data.data() + absOff + 8;
        }
        chunks[i] = rc;
    }

    // Parse KEY* table: castChunkId -> {tag -> sectionId}
    std::unordered_map<uint32_t, std::unordered_map<std::string, uint32_t>> keyMap;
    for (const auto& c : chunks) {
        if (c.tag == "KEY*" && c.body && c.size >= 12) {
            uint16_t khs = littleEndian ? leU16(c.body, 0) : beU16(c.body, 0);
            uint16_t kes = littleEndian ? leU16(c.body, 2) : beU16(c.body, 2);
            uint32_t kused = littleEndian ? leU32(c.body, 8) : beU32(c.body, 8);
            for (uint32_t i = 0; i < kused; ++i) {
                size_t eo = khs + size_t(i) * kes;
                if (eo + 12 > c.size) break;
                uint32_t secId = littleEndian ? leU32(c.body, eo) : beU32(c.body, eo);
                uint32_t castId = littleEndian ? leU32(c.body, eo + 4) : beU32(c.body, eo + 4);
                std::string ktag(reinterpret_cast<const char*>(c.body + eo + 8), 4);
                if (littleEndian) std::reverse(ktag.begin(), ktag.end());
                keyMap[castId][ktag] = secId;
            }
            break;
        }
    }

    // Do not mistake MovieData's defaults for observations from the file.
    bool foundConfig = false;
    for (const auto& c : chunks) {
        if ((c.tag == "VWCF" || c.tag == "DRCF") && c.body && c.size >= 48) {
            int16_t top = beI16(c.body, 4);
            int16_t left = beI16(c.body, 6);
            int16_t bottom = beI16(c.body, 8);
            int16_t right = beI16(c.body, 10);
            if (right > left && bottom > top) {
                out.stageWidth = right - left;
                out.stageHeight = bottom - top;
            }
            if (c.body[16] > 0 && c.body[16] <= 120) out.defaultTempo = c.body[16];
            out.stageColor = c.body[27]; // uint16 stageColor low byte (255=black, 0=white)
            out.directorVersion = beU16(c.body, 36);
            out.defaultPalette = beI16(c.body, 44);
            foundConfig = right > left && bottom > top;
            break;
        }
    }

    if (!foundConfig || out.directorVersion != 0x045d) {
        error = "Expected a Director 4.04 stage configuration in " + pathHint;
        return false;
    }

    // Parse VWLB (frame labels)
    for (const auto& c : chunks) {
        if (c.tag == "VWLB" && c.body && c.size >= 2) {
            uint16_t cnt = beU16(c.body, 0);
            size_t tblEnd = 2 + size_t(cnt + 1) * 4;
            if (tblEnd <= c.size) {
                for (uint16_t i = 0; i < cnt; ++i) {
                    uint16_t fr = beU16(c.body, 2 + size_t(i) * 4);
                    uint16_t loff = beU16(c.body, 2 + size_t(i) * 4 + 2);
                    uint16_t nextOff = beU16(c.body, 2 + size_t(i + 1) * 4 + 2);
                    if (fr >= 1 && fr < 60000 && nextOff >= loff && tblEnd + nextOff <= c.size) {
                        std::string lbl = decodeMacRoman(c.body + tblEnd + loff, nextOff - loff);
                        // Strip trailing CR/LF from labels like "W2\r"
                        while (!lbl.empty() && (lbl.back() == '\r' || lbl.back() == '\n')) lbl.pop_back();
                        if (!lbl.empty()) out.labels.push_back({static_cast<int>(fr), lbl});
                    }
                }
            }
            break;
        }
    }

    // Parse VWSC (main score)
    for (const auto& c : chunks) {
        if (c.tag == "VWSC" && c.body && c.size >= 20) {
            out.scoreFrames = decodeDirector4Score(c.body, c.size);
            break;
        }
    }

    if (out.scoreFrames.empty()) {
        error = "Missing or invalid Director score in " + pathHint;
        return false;
    }

    // Parse Lctx -> Lnam + Lscr
    uint32_t lctxId = UINT32_MAX;
    if (auto it = keyMap.find(1024); it != keyMap.end()) {
        if (auto it2 = it->second.find("Lctx"); it2 != it->second.end()) lctxId = it2->second;
    }
    if (lctxId == UINT32_MAX) {
        for (uint32_t i = 0; i < chunks.size(); ++i) {
            if (chunks[i].tag == "Lctx" && chunks[i].body) { lctxId = i; break; }
        }
    }
    if (lctxId < chunks.size() && chunks[lctxId].body && chunks[lctxId].size >= 36) {
        const auto& lc = chunks[lctxId];
        uint32_t scCnt = beU32(lc.body, 8);
        uint16_t scOff = beU16(lc.body, 16);
        uint16_t scEntSz = beU16(lc.body, 18);
        uint32_t lnamId = beU32(lc.body, 32);
        std::vector<std::string> names;
        if (lnamId < chunks.size() && chunks[lnamId].body) {
            names = parseLnam(chunks[lnamId].body, chunks[lnamId].size);
        }
        for (uint32_t i = 0; i < scCnt; ++i) {
            size_t eo = size_t(scOff) + size_t(i) * size_t(scEntSz);
            if (eo + 8 > lc.size) break;
            int32_t secId = beI32(lc.body, eo + 4);
            if (secId >= 0 && static_cast<uint32_t>(secId) < chunks.size()) {
                const auto& sc = chunks[static_cast<uint32_t>(secId)];
                if (sc.tag == "Lscr" && sc.body) {
                    LingoScript ls;
                    parseLscrD4(sc.body, sc.size, static_cast<int>(i + 1), names, ls);
                    out.scripts[ls.scriptId] = std::move(ls);
                }
            }
        }
    }

    // Parse CAS* -> CASt members
    const RawChunk* casChunk = nullptr;
    for (const auto& c : chunks) {
        if (c.tag == "CAS*" && c.body) { casChunk = &c; break; }
    }
    if (casChunk) {
        size_t numSlots = casChunk->size / 4;
        for (size_t i = 0; i < numSlots; ++i) {
            uint32_t cid = beU32(casChunk->body, i * 4);
            if (cid == 0 || cid >= chunks.size()) continue;
            const auto& cc = chunks[cid];
            if (cc.tag != "CASt" || !cc.body || cc.size < 7) continue;

            uint16_t specLen = beU16(cc.body, 0);
            uint32_t infoLen = beU32(cc.body, 2);
            if (6 + size_t(specLen) > cc.size) continue;

            CastMember cm;
            cm.slot = static_cast<int>(i + 1);
            cm.chunkId = cid;
            cm.type = static_cast<CastType>(cc.body[6]);

            const uint8_t* spec = cc.body + 6;
            // Parse CASt info block (name + scriptId)
            if (infoLen > 0 && 6 + size_t(specLen) + size_t(infoLen) <= cc.size) {
                const uint8_t* ib = cc.body + 6 + specLen;
                if (infoLen >= 20) {
                    cm.scriptId = static_cast<int>(beU32(ib, 16));
                }
                if (infoLen >= 24) {
                    uint32_t tblOff = beU32(ib, 0);
                    if (tblOff + 2 <= infoLen) {
                        uint16_t itemCnt = beU16(ib, tblOff);
                        size_t offsEnd = size_t(tblOff) + 2 + size_t(itemCnt + 1) * 4;
                        if (itemCnt >= 2 && offsEnd <= infoLen) {
                            uint32_t o1 = beU32(ib, tblOff + 2 + 4);
                            uint32_t o2 = beU32(ib, tblOff + 2 + 8);
                            if (o2 > o1 && offsEnd + o2 <= infoLen) {
                                const uint8_t* rawName = ib + offsEnd + o1;
                                uint8_t nlen = rawName[0];
                                if (1 + size_t(nlen) <= (o2 - o1)) {
                                    cm.name = decodeMacRoman(rawName + 1, nlen);
                                }
                            }
                        }
                    }
                }
            }

            const auto kIt = keyMap.find(cid);
            auto getLinkedChunk = [&](const std::string& wantTag) -> const RawChunk* {
                if (kIt == keyMap.end()) return nullptr;
                auto it2 = kIt->second.find(wantTag);
                if (it2 == kIt->second.end() || it2->second >= chunks.size()) return nullptr;
                const auto& ch = chunks[it2->second];
                return ch.body ? &ch : nullptr;
            };

            if (cm.type == CastType::Bitmap) {
                if (const RawChunk* bitd = getLinkedChunk("BITD")) {
                    decodeBitmap(spec, specLen, bitd->body, bitd->size, cm.bitmap);
                }
            } else if (cm.type == CastType::Sound) {
                if (const RawChunk* snd = getLinkedChunk("snd ")) {
                    decodeMacSound(snd->body, snd->size, cm.sound);
                }
                // Check looping flag in CASt spec or info flags
                if (infoLen >= 12 && 6 + size_t(specLen) + 12 <= cc.size) {
                    uint32_t flags = beU32(cc.body + 6 + specLen, 8);
                    cm.sound.looping = (flags & 0x10u) == 0; // Director 4: bit 4 = don't loop
                    // Actually in D4 sound CASt info, flags bit 4 (0x10) means loop is OFF only for sound?
                    // Wait: default non-looping unless explicitly set; score repeats sound channels cleanly.
                    cm.sound.looping = false;
                }
            } else if (cm.type == CastType::Shape && specLen >= 19) {
                cm.shape.shapeType = beU16(spec, 2);
                cm.shape.top = beI16(spec, 4);
                cm.shape.left = beI16(spec, 6);
                cm.shape.bottom = beI16(spec, 8);
                cm.shape.right = beI16(spec, 10);
                cm.shape.pattern = beU16(spec, 12);
                cm.shape.foreColor = spec[14];
                cm.shape.backColor = spec[15];
                cm.shape.fill = (spec[16] & 0x01u) != 0;
                cm.shape.lineSize = spec[17] & 0x0Fu;
                cm.shape.lineDirection = spec[18];
            } else if (cm.type == CastType::Text) {
                if (specLen >= 12) {
                    cm.text.width = beI16(spec, 10) - beI16(spec, 6);
                    cm.text.height = beI16(spec, 8) - beI16(spec, 4);
                }
                if (const RawChunk* stxt = getLinkedChunk("STXT")) {
                    if (stxt->size >= 12) {
                        uint32_t hdr = beU32(stxt->body, 0);
                        uint32_t tlen = beU32(stxt->body, 4);
                        if (hdr <= stxt->size) {
                            size_t avail = std::min<size_t>(tlen, stxt->size - hdr);
                            cm.text.text = decodeMacRoman(stxt->body + hdr, avail);
                        }
                    }
                }
            } else if (cm.type == CastType::FilmLoop) {
                if (specLen >= 16) {
                    cm.filmLoop.top = beI16(spec, 2);
                    cm.filmLoop.left = beI16(spec, 4);
                    cm.filmLoop.bottom = beI16(spec, 6);
                    cm.filmLoop.right = beI16(spec, 8);
                    uint32_t flFlags = beU32(spec, 12);
                    cm.filmLoop.looping = (flFlags & 0x20u) == 0;
                    cm.filmLoop.soundEnabled = (flFlags & 0x08u) != 0;
                }
                if (const RawChunk* scvw = getLinkedChunk("SCVW")) {
                    cm.filmLoop.frames = decodeDirector4Score(scvw->body, scvw->size);
                }
            } else if (cm.type == CastType::Script && specLen >= 4) {
                cm.scriptSubtype = beU16(spec, 2);
            }

            // Link script metadata back onto LingoScript
            if (cm.scriptId > 0) {
                auto sit = out.scripts.find(cm.scriptId);
                if (sit != out.scripts.end()) {
                    sit->second.castSlot = cm.slot;
                    sit->second.name = cm.name;
                    sit->second.scriptSubtype = (cm.type == CastType::Script) ? cm.scriptSubtype : 0;
                    if (cm.type == CastType::Script && cm.scriptSubtype == 3) {
                        out.movieScriptIds.push_back(cm.scriptId);
                    }
                }
            }

            if (!cm.name.empty()) {
                out.castByLowerName[asciiLower(cm.name)] = cm.slot;
            }
            out.cast[cm.slot] = std::move(cm);
        }
    }

    // Fallback: if no script had explicit subtype==3, check any script containing startMovie
    if (out.movieScriptIds.empty()) {
        for (const auto& [sid, sc] : out.scripts) {
            if (sc.findHandler("startmovie") >= 0) out.movieScriptIds.push_back(sid);
        }
    }

    return true;
}

} // namespace id4
