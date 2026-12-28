#include "stage.hpp"
#include "launcher/paths.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>

namespace id4 {
namespace {

// Compact clean-room 5x7 ASCII bitmap font (32..126), encoded as 7 row bytes (bits 4..0)
static const uint8_t kFont5x7[95][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, // '!'
    {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, // '"'
    {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}, // '#'
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, // '$'
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, // '%'
    {0x08,0x14,0x14,0x08,0x15,0x12,0x0D}, // '&'
    {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, // '\''
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, // '('
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, // ')'
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, // '*'
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, // '+'
    {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, // ','
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, // '-'
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, // '.'
    {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, // '/'
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // '0'
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // '1'
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, // '2'
    {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, // '3'
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // '4'
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // '5'
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // '6'
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // '7'
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // '8'
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // '9'
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, // ':'
    {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, // ';'
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, // '<'
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, // '='
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, // '>'
    {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, // '?'
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}, // '@'
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // 'A'
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // 'B'
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // 'C'
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, // 'D'
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // 'E'
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // 'F'
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, // 'G'
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // 'H'
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, // 'I'
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, // 'J'
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // 'K'
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // 'L'
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // 'M'
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // 'N'
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // 'O'
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // 'P'
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // 'Q'
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // 'R'
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // 'S'
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // 'T'
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // 'U'
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // 'V'
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // 'W'
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // 'X'
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // 'Y'
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // 'Z'
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, // '['
    {0x10,0x10,0x08,0x04,0x02,0x01,0x01}, // '\\'
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, // ']'
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, // '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, // '_'
    {0x08,0x04,0x02,0x00,0x00,0x00,0x00}, // '`'
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, // 'a'
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E}, // 'b'
    {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, // 'c'
    {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F}, // 'd'
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, // 'e'
    {0x06,0x09,0x08,0x1C,0x08,0x08,0x08}, // 'f'
    {0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E}, // 'g'
    {0x10,0x10,0x16,0x19,0x11,0x11,0x11}, // 'h'
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, // 'i'
    {0x02,0x00,0x06,0x02,0x02,0x12,0x0C}, // 'j'
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, // 'k'
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}, // 'l'
    {0x00,0x00,0x1A,0x15,0x15,0x11,0x11}, // 'm'
    {0x00,0x00,0x16,0x19,0x11,0x11,0x11}, // 'n'
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, // 'o'
    {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10}, // 'p'
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x01}, // 'q'
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, // 'r'
    {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}, // 's'
    {0x08,0x08,0x1C,0x08,0x08,0x09,0x06}, // 't'
    {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}, // 'u'
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04}, // 'v'
    {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, // 'w'
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, // 'x'
    {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, // 'y'
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, // 'z'
    {0x02,0x04,0x04,0x08,0x04,0x04,0x02}, // '{'
    {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, // '|'
    {0x08,0x04,0x04,0x02,0x04,0x04,0x08}, // '}'
    {0x00,0x00,0x08,0x15,0x02,0x00,0x00}, // '~'
};

uint32_t crc32Update(uint32_t crc, const uint8_t* d, size_t n) {
    static const auto tbl = [] {
        std::array<uint32_t, 256> table{};
        for (uint32_t i = 0; i < table.size(); ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        return table;
    }();
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = tbl[(crc ^ d[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

uint32_t adler32Calc(const uint8_t* d, size_t n) {
    uint32_t s1 = 1, s2 = 0;
    for (size_t i = 0; i < n; ++i) {
        s1 = (s1 + d[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    return (s2 << 16) | s1;
}

void pushBe32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(static_cast<uint8_t>((x >> 24) & 0xFFu));
    v.push_back(static_cast<uint8_t>((x >> 16) & 0xFFu));
    v.push_back(static_cast<uint8_t>((x >> 8) & 0xFFu));
    v.push_back(static_cast<uint8_t>(x & 0xFFu));
}

void writePngChunk(std::vector<uint8_t>& out, const char tag[4], const uint8_t* payload, size_t len) {
    pushBe32(out, static_cast<uint32_t>(len));
    size_t tagPos = out.size();
    out.insert(out.end(), tag, tag + 4);
    if (len > 0) out.insert(out.end(), payload, payload + len);
    uint32_t crc = crc32Update(0, out.data() + tagPos, 4 + len);
    pushBe32(out, crc);
}

// Registration offsets truncate toward zero. Use the same transform for
// drawing, the Lingo rectangle and mouse targeting.
int scaledOffset(int offset, int source, int destination) {
    return int(int64_t(offset) * destination / source);
}

SpriteRect bitmapRect(const BitmapData& bm, const RuntimeSprite& sp) {
    if (bm.width <= 0 || bm.height <= 0) return {};
    int w = (sp.stretch && sp.width > 0) ? sp.width : bm.width;
    int h = (sp.stretch && sp.height > 0) ? sp.height : bm.height;
    int x = sp.locH - scaledOffset(bm.regX, bm.width, w);
    int y = sp.locV - scaledOffset(bm.regY, bm.height, h);
    return {x, y, x + w, y + h};
}

bool resizeLoop(const FilmLoopData& loop, const RuntimeSprite& sp) {
    const int w = loop.right - loop.left, h = loop.bottom - loop.top;
    return sp.stretch && w > 0 && h > 0 && sp.width > 0 && sp.height > 0 &&
           (sp.width != w || sp.height != h);
}

// Use the same destination for Lingo bounds and the bitmap clip. A
// scripted cast change can leave an unrelated size in the score channel.
SpriteRect loopBounds(const FilmLoopData& loop, const RuntimeSprite& sp) {
    if (!resizeLoop(loop, sp) && loop.right > loop.left && loop.bottom > loop.top) {
        const int dx = sp.locH - (loop.left + loop.right) / 2;
        const int dy = sp.locV - (loop.top + loop.bottom) / 2;
        return {loop.left + dx, loop.top + dy, loop.right + dx, loop.bottom + dy};
    }
    const int w = std::max(1, sp.width), h = std::max(1, sp.height);
    const int x = sp.locH - w / 2, y = sp.locV - h / 2;
    return {x, y, x + w, y + h};
}

// The Windows chart drew plain ovals in solid ink, then tested pattern,
// outline and phase independently. These are scanline insets of the
// geometric primitive only. Other sizes use the analytical ellipse below.
struct OvalSpan {
    int first = 0;
    int end = 0;
    bool contains(int x) const { return x >= first && x < end; }
};

bool measuredOval(int w, int h) {
    return (w == 181 && h == 176) ||
           (h == w - 1 && (w == 28 || w == 26 || w == 24));
}

OvalSpan ovalSpan(int w, int h, int row) {
    if (row < 0 || row >= h - 1 || !measuredOval(w, h)) return {};
    if (w == 181) {
        // Vertical symmetry about (h - 1)/2. Some horizontal spans
        // include an extra pixel at the right. Keep both edges.
        static constexpr uint8_t left[] = {
            84, 77, 71, 65, 62, 59, 57, 55, 53, 51, 48, 46, 44, 42, 41, 40, 39, 37, 36, 34,
            32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 23, 22, 21, 20, 19, 19, 18, 17, 16, 15,
            15, 14, 14, 13, 12, 12, 11, 11, 10, 9, 9, 9, 8, 8, 8, 7, 7, 6, 6, 5,
            4, 4, 4, 4, 4, 4, 3, 3, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1
        };
        static constexpr uint8_t right[] = {
            84, 77, 71, 65, 62, 59, 57, 55, 53, 50, 48, 46, 44, 42, 40, 39, 38, 37, 35, 33,
            32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 19, 18, 17, 16, 15, 15,
            14, 13, 13, 12, 12, 11, 10, 10, 9, 9, 8, 8, 8, 7, 7, 7, 6, 5, 5, 4,
            4, 3, 3, 3, 3, 3, 3, 2, 2, 2, 1, 1, 1
        };
        const size_t y = std::min(row, h - 1 - row);
        return {y < std::size(left) ? left[y] : 0, w - 1 - (y < std::size(right) ? right[y] : 0)};
    }
    // Here the two sides agree, but the upper and lower arcs differ.
    static constexpr uint8_t width28[] = {
        11, 8, 6, 5, 3, 3, 2, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 4, 5, 7, 10
    };
    static constexpr uint8_t width26[] = {
        9, 7, 5, 4, 3, 2, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 3, 4, 6, 8
    };
    static constexpr uint8_t width24[] = {
        8, 6, 5, 4, 2, 2, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3, 4, 5, 8
    };
    const int inset = w == 28 ? width28[row] : w == 26 ? width26[row] : width24[row];
    return {inset, w - 1 - inset};
}

struct BitmapAxis {
    int source, destination, bias;
    int64_t advance = 0;

    BitmapAxis(int src, int dst, int origin, int extent, bool horizontal)
        : source(src), destination(dst), bias(0) {
        const int available = extent - origin;
        // The clipped end of a stretched bitmap maps to a whole source
        // pixel before resampling. This changes the repeated rows on Disk 11.
        if (available > 0 && available < dst) {
            source = std::max(1, int((int64_t(src) * available + dst / 2) / dst));
            destination = available;
        }
        // The measured horizontal reduction rounds up. Vertical reduction
        // and enlargement use the lower source sample.
        if (horizontal && source > destination) bias = destination - 1;
        // A 16.16 increment rounded up reproduces both advances in
        // the 509-to-558 column title on Disk 2. Preserve the integer
        // mapping for clipped images and offstage collision geometry.
        if (horizontal && source < destination && origin >= 0 && available >= dst)
            advance = (int64_t(source) * 65536 + destination - 1) / destination;
    }

    int sample(int i) const {
        if (advance) return std::min(source - 1, int(i * advance / 65536));
        return source == destination ? i : int((int64_t(i) * source + bias) / destination);
    }

    // For an enlarged bitmap skip directly to the next source cell.
    // Masks cannot change inside a run of repeated destination samples.
    int next(int i, int limit) const {
        if (source >= destination) return i + 1;
        const int64_t end = firstPixel(sample(i) + 1);
        return int(std::min<int64_t>(end, limit));
    }

    // A horizontal reduction can consume several source columns. Measured
    // on the monochrome labels of Disk 1 and the color sprite on Disk 11.
    // Keep the winning source coordinate for both the matte and HD texels.
    int column(int x, const BitmapData& bm, size_t row, const RuntimeSprite& sp) const {
        int first = sample(x);
        const bool mono = bm.bitDepth == 1 && (sp.ink == 8 || sp.ink == 36);
        const bool color = bm.bitDepth == 8 && (sp.ink == 0 || sp.ink == 8 || sp.ink == 36);
        if (source <= destination || (!mono && !color)) return first;
        const int limit = std::min(bm.width, sample(x + 1));
        if (row + limit > bm.pixels.size()) return first;
        for (int i = first + 1; i < limit; ++i) {
            const uint8_t a = bm.pixels[row + first], b = bm.pixels[row + i];
            if (mono ? b < a : b > a) first = i;
        }
        return first;
    }

    int64_t firstPixel(int cell) const {
        if (advance) {
            if (cell >= source) return destination;
            return (cell * 65536LL + advance - 1) / advance;
        }
        return (int64_t(cell) * destination + source - 1) / source;
    }

    // Divide each run of repeated logical samples between the two HD
    // texels once. Tiling both texels per copy introduces thin stripes.
    std::array<int, 2> halves(int i, int cell) const {
        if (source >= destination) return {0, 1};
        const int64_t half = firstPixel(cell) + firstPixel(cell + 1);
        return {2LL * i >= half, 2LL * i + 1 >= half};
    }
};

// Resolve a sprite once for mouse targeting or for a whole intersection.
// The original logical indices decide coverage in both picture modes.
struct SpriteCoverage {
    const RuntimeSprite& sprite;
    const BitmapData* bitmap;
    SpriteRect rect;
    BitmapAxis cols, rows;

    static const BitmapData* bitmapOf(const CastMember* cm) {
        if (!cm || cm->type != CastType::Bitmap || cm->bitmap.width <= 0 || cm->bitmap.height <= 0)
            return nullptr;
        return &cm->bitmap;
    }

    SpriteCoverage(const RuntimeSprite& sp, const CastMember* cm, SpriteRect r, int w, int h)
        : sprite(sp), bitmap(bitmapOf(cm)), rect(r),
          cols(bitmap ? bitmap->width : 1, r.width(), r.left, w, true),
          rows(bitmap ? bitmap->height : 1, r.height(), r.top, h, false) {}

    bool opaque(int x, int y) const {
        if (!bitmap) return true;
        const auto& bm = *bitmap;
        const size_t row = size_t(std::clamp(rows.sample(y - rect.top), 0, bm.height - 1)) * bm.width;
        const int bx = cols.column(x - rect.left, bm, row, sprite);
        const size_t idx = row + std::clamp(bx, 0, bm.width - 1);
        if (sprite.ink == 8 && idx < bm.matteMask.size()) return bm.matteMask[idx] != 0;
        if (sprite.ink == 36 && idx < bm.pixels.size())
            return bm.pixels[idx] != (bm.bitDepth == 1 ? 0 : sprite.backColor);
        return true;
    }

    int nextX(int x) const { return rect.left + cols.next(x - rect.left, rect.width()); }
    int nextY(int y) const { return rect.top + rows.next(y - rect.top, rect.height()); }
};

// Director uses a black, background-transparent stipple to darken
// artwork. Resolve its area coverage in linear light on the HD surface.
// A screen-wide pattern is not texture noise. Preserve intentional stripes.
uint32_t shadeStipple(uint32_t color, int pattern) {
    static const auto curves = [] {
        std::array<std::array<uint8_t, 256>, 7> table{};
        constexpr std::array<double, 7> transmission{1, 0, .125, .25, .5, .75, .5};
        for (int p = 2; p <= 6; ++p) {
            for (int i = 0; i < 256; ++i) {
                const double c = i / 255.0;
                const double v = transmission[p] * (c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4));
                const double srgb = v <= .0031308 ? 12.92 * v : 1.055 * std::pow(v, 1.0 / 2.4) - .055;
                table[p][i] = uint8_t(std::lround(srgb * 255));
            }
        }
        return table;
    }();
    const auto& lut = curves[pattern];
    return 0xFF000000u | uint32_t(lut[(color >> 16) & 255]) << 16 |
           uint32_t(lut[(color >> 8) & 255]) << 8 | lut[color & 255];
}

// The color charts in docs/windows-reference.md distinguish a 5-bit
// lookup from nearest RGB and distinguish round-to-nearest from truncation.
int quantize(int c) {
    return std::min(31, (c + 4) >> 3);
}

uint8_t nearestMacIndex(int r, int g, int b) {
    // Every 5-bit triplet lies within three steps of a cube entry. Fill
    // only those neighborhoods, minimizing the largest channel error.
    // Earlier palette entries win ties, apart from the blue ramp below.
    static const auto table = [] {
        std::array<uint8_t, 32768> lut{}, distance{};
        distance.fill(4);
        const auto& palette = getDirector4Palette(-1);
        for (size_t i = 0; i < palette.size(); ++i) {
            const uint32_t c = palette[i];
            const int x = quantize((c >> 16) & 255);
            const int y = quantize((c >> 8) & 255);
            const int z = quantize(c & 255);
            for (int u = std::max(0, x - 3); u <= std::min(31, x + 3); ++u) {
                for (int v = std::max(0, y - 3); v <= std::min(31, y + 3); ++v) {
                    for (int w = std::max(0, z - 3); w <= std::min(31, z + 3); ++w) {
                        const int j = (u << 10) | (v << 5) | w;
                        const int d = std::max({std::abs(u - x), std::abs(v - y), std::abs(w - z)});
                        if (d < distance[j]) {
                            distance[j] = uint8_t(d);
                            lut[j] = uint8_t(i);
                        }
                    }
                }
            }
        }
        // Five edge ties at blue 29 favored 0x0000ee over 0x0000ff.
        // A second chart at blend 23 independently selected this ramp.
        for (int i = 0; i <= 2; ++i) {
            lut[(i << 10) | (2 << 5) | 29] = 235;
            lut[(2 << 10) | (i << 5) | 29] = 235;
        }
        return lut;
    }();
    const int index = (quantize(r) << 10) | (quantize(g) << 5) | quantize(b);
    return table[index];
}

bool arithmeticInk(uint8_t ink) {
    return ink == 32 || ink == 33 || ink == 35 || ink == 37 || ink == 38 || ink == 39;
}

// The indexed arithmetic inks average the original RGB values before
// compositing, with a single truncation and no intermediate palette lookup.
template<class Sample>
uint32_t averageRgb(int count, Sample sample) {
    int r = 0, g = 0, b = 0;
    for (int i = 0; i < count; ++i) {
        const uint32_t c = sample(i);
        r += (c >> 16) & 255;
        g += (c >> 8) & 255;
        b += c & 255;
    }
    return uint32_t(((r / count) << 16) | ((g / count) << 8) | (b / count));
}

} // namespace

void drawBitmapText(std::vector<uint32_t>& fb, int fbW, int fbH, int x, int y,
                    const std::string& text, uint32_t rgb, int scale, int maxW) {
    int cx = x, cy = y;
    int advX = 6 * scale;
    int advY = 9 * scale;
    uint32_t col = 0xFF000000u | (rgb & 0xFFFFFFu);
    for (unsigned char ch : text) {
        if (ch == '\r' || ch == '\n') {
            cx = x;
            cy += advY;
            continue;
        }
        if (maxW > 0 && cx + 5 * scale > x + maxW) {
            cx = x;
            cy += advY;
        }
        if (ch >= 32 && ch <= 126) {
            const uint8_t* glyph = kFont5x7[ch - 32];
            for (int r = 0; r < 7; ++r) {
                uint8_t row = glyph[r];
                for (int c = 0; c < 5; ++c) {
                    if (row & (1u << (4 - c))) {
                        for (int sy = 0; sy < scale; ++sy) {
                            int py = cy + r * scale + sy;
                            if (py < 0 || py >= fbH) continue;
                            for (int sx = 0; sx < scale; ++sx) {
                                int px = cx + c * scale + sx;
                                if (px >= 0 && px < fbW) fb[size_t(py) * size_t(fbW) + size_t(px)] = col;
                            }
                        }
                    }
                }
            }
        }
        cx += advX;
    }
}

void Stage::reset(const MovieData* movie) {
    movie_ = movie;
    width_ = movie ? movie->stageWidth : 640;
    height_ = movie ? movie->stageHeight : 480;
    stageColor_ = movie ? movie->stageColor : 255;
    paletteId_ = movie ? movie->defaultPalette : -1;
    for (auto& sp : sprites_) sp = RuntimeSprite{};
    scoreCast_.fill(0);
    fb_.assign(size_t(width_) * size_t(height_), 0xFF000000u);
    hd_.assign(movie && movie->hdTextures ? fb_.size() * 4 : 0, 0xFF000000u);
    trailsHd_.clear();
    cache_ = {};
    trailsFb_.clear();
    hasTrails_ = false;
}

void Stage::applyScoreFrame(const ScoreFrame& frame, bool frameChanged) {
    if (frame.paletteId != 0) paletteId_ = frame.paletteId;
    for (int ch = 0; ch < 48; ++ch) {
        RuntimeSprite& dst = sprites_[ch];
        const ScoreSprite& src = frame.channels[ch];
        // The score supplies the channel's event script even when Lingo
        // keeps the artwork and position under puppet control. A new scene
        // can make a collected object draggable or retire its handler.
        dst.scriptId = src.scriptId;
        if (dst.puppet) {
            // Script ownership preserves the transform and visibility. The
            // visible film loop still advances once per score transition.
            if (frameChanged && dst.visible) advanceFilmLoop(dst);
            continue;
        }
        // A script can select a different member without taking control of
        // the entire sprite. Keep that selection while the score animates
        // the same member, including changes of ink, size or position.
        const bool continuing = src.castId && scoreCast_[ch] == src.castId &&
                                dst.spriteType == src.spriteType;
        const uint16_t member = continuing ? dst.castId : src.castId;
        const bool sameCast = dst.castId == member && dst.spriteType == src.spriteType;
        scoreCast_[ch] = src.castId;
        dst.spriteType = src.spriteType;
        dst.castId = member;
        dst.locH = src.locH;
        dst.locV = src.locV;
        dst.width = src.width;
        dst.height = src.height;
        dst.stretch = src.stretch;
        dst.ink = src.ink;
        dst.foreColor = src.foreColor;
        dst.backColor = src.backColor;
        dst.lineSize = src.lineSize;
        dst.blend = src.blend;
        dst.moveable = src.moveable;
        dst.trails = src.trails;
        if (!sameCast) dst.filmLoopFrame = 0;
        else if (frameChanged) advanceFilmLoop(dst);
    }
}

void Stage::advanceFilmLoop(RuntimeSprite& sp) const {
    if (!movie_ || !sp.castId) return;
    const CastMember* cm = movie_->findCast(sp.castId);
    if (!cm || cm->type != CastType::FilmLoop || cm->filmLoop.frames.empty()) return;
    const int size = int(cm->filmLoop.frames.size());
    if (++sp.filmLoopFrame >= size) sp.filmLoopFrame = cm->filmLoop.looping ? 0 : size - 1;
}

void Stage::advanceFilmLoops() {
    for (auto& sp : sprites_) {
        if (sp.spriteType && sp.visible) advanceFilmLoop(sp);
    }
}

RuntimeSprite& Stage::sprite(int ch) {
    int idx = std::clamp(ch - 1, 0, 47);
    return sprites_[idx];
}

const RuntimeSprite& Stage::sprite(int ch) const {
    int idx = std::clamp(ch - 1, 0, 47);
    return sprites_[idx];
}

void Stage::setPuppet(int ch, bool enable) {
    if (ch < 1 || ch > 48) return;
    if (sprites_[ch - 1].puppet != enable) scoreCast_[ch - 1] = 0;
    sprites_[ch - 1].puppet = enable;
    if (!enable) {
        sprites_[ch - 1].constraint = 0;
    }
}

SpriteRect Stage::spriteRect(int ch) const {
    SpriteRect r;
    if (ch < 1 || ch > 48 || !movie_) return r;
    const RuntimeSprite& sp = sprites_[ch - 1];
    if (sp.spriteType == 0 && sp.castId == 0) return r;

    const CastMember* cm = movie_->findCast(sp.castId);
    if (cm && cm->type == CastType::Bitmap && cm->bitmap.width > 0 && cm->bitmap.height > 0) {
        return bitmapRect(cm->bitmap, sp);
    }
    if (cm && cm->type == CastType::FilmLoop) {
        return loopBounds(cm->filmLoop, sp);
    }
    if (sp.width > 0 && sp.height > 0) {
        // Shapes and text sprites in Director 4 store top-left at (locH, locV)
        r.left = sp.locH;
        r.top = sp.locV;
        r.right = sp.locH + sp.width;
        r.bottom = sp.locV + sp.height;
        return r;
    }
    if (cm && cm->type == CastType::Shape) {
        int w = std::max<int>(1, cm->shape.right - cm->shape.left);
        int h = std::max<int>(1, cm->shape.bottom - cm->shape.top);
        r.left = sp.locH;
        r.top = sp.locV;
        r.right = r.left + w;
        r.bottom = r.top + h;
        return r;
    }
    return r;
}

void Stage::setSpriteLocation(int ch, int x, int y) {
    if (ch < 1 || ch > 48) return;
    RuntimeSprite& sp = sprites_[ch - 1];
    // Both dragging and scripted locH/locV changes constrain the registration
    // point. The far edges are reachable even though hit testing excludes them.
    const SpriteRect bounds = spriteRect(sp.constraint);
    if (!bounds.empty()) {
        x = std::clamp(x, bounds.left, bounds.right);
        y = std::clamp(y, bounds.top, bounds.bottom);
    }
    sp.locH = x;
    sp.locV = y;
}

void Stage::setSpriteRect(int ch, int left, int top, int right, int bottom) {
    if (ch < 1 || ch > 48) return;
    RuntimeSprite& sp = sprites_[ch - 1];
    int w = std::max(0, right - left);
    int h = std::max(0, bottom - top);
    sp.width = w;
    sp.height = h;
    sp.stretch = true;
    const CastMember* cm = movie_ ? movie_->findCast(sp.castId) : nullptr;
    if (cm && cm->type == CastType::Bitmap && cm->bitmap.width > 0 && cm->bitmap.height > 0) {
        sp.locH = left + scaledOffset(cm->bitmap.regX, cm->bitmap.width, w);
        sp.locV = top + scaledOffset(cm->bitmap.regY, cm->bitmap.height, h);
    } else if (cm && cm->type == CastType::FilmLoop) {
        sp.locH = left + w / 2;
        sp.locV = top + h / 2;
    } else {
        sp.locH = left;
        sp.locV = top;
    }
}

bool Stage::pointInSprite(int ch, int x, int y) const {
    return ch >= 1 && ch <= 48 && sprites_[ch - 1].visible && rollOver(ch, x, y);
}

bool Stage::rollOver(int ch, int x, int y) const {
    // An explicit channel can be an invisible hotspot. The score uses
    // this test to reveal a separate, clickable sprite on Disk 1.
    if (ch < 1 || ch > 48 || !movie_) return false;
    const RuntimeSprite& sp = sprites_[ch - 1];
    SpriteRect r = spriteRect(ch);
    if (!r.contains(x, y)) return false;

    if (sp.ink != 8 && sp.ink != 36) return true;
    return SpriteCoverage(sp, movie_->findCast(sp.castId), r, width_, height_).opaque(x, y);
}

int Stage::hitTest(int x, int y) const {
    for (int ch = 48; ch >= 1; --ch) {
        if (pointInSprite(ch, x, y)) return ch;
    }
    return 0;
}

bool Stage::intersects(int chA, int chB) const {
    if (chA < 1 || chA > 48 || chB < 1 || chB > 48) return false;
    // Disk 2 tests the geometry of an empty slot before making it visible.
    // Visibility still gates mouse targeting in pointInSprite.
    SpriteRect a = spriteRect(chA);
    SpriteRect b = spriteRect(chB);
    if (a.empty() || b.empty()) return false;
    if (a.right <= b.left || a.left >= b.right || a.bottom <= b.top || a.top >= b.bottom) return false;
    // In Disk 10 two aircraft can cross transparent corners before the
    // first shot. For two matte sprites test the same masks as the mouse.
    const RuntimeSprite& sa = sprite(chA);
    const RuntimeSprite& sb = sprite(chB);
    if (sa.ink != 8 || sb.ink != 8) return true;
    const SpriteCoverage ma(sa, movie_->findCast(sa.castId), a, width_, height_);
    const SpriteCoverage mb(sb, movie_->findCast(sb.castId), b, width_, height_);
    for (int y = std::max(a.top, b.top); y < std::min(a.bottom, b.bottom);
         y = std::min(ma.nextY(y), mb.nextY(y))) {
        for (int x = std::max(a.left, b.left); x < std::min(a.right, b.right);
             x = std::min(ma.nextX(x), mb.nextX(x))) {
            if (ma.opaque(x, y) && mb.opaque(x, y)) return true;
        }
    }
    return false;
}

bool Stage::within(int chA, int chB) const {
    if (chA < 1 || chA > 48 || chB < 1 || chB > 48) return false;
    if (!sprites_[chA - 1].visible || !sprites_[chB - 1].visible) return false;
    SpriteRect a = spriteRect(chA);
    SpriteRect b = spriteRect(chB);
    if (a.empty() || b.empty()) return false;
    return a.left >= b.left && a.right <= b.right && a.top >= b.top && a.bottom <= b.bottom;
}

void Stage::blendPixel(int x, int y, uint32_t srcRgb, uint8_t ink, uint8_t blendAmount, uint8_t alpha255) {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) return;
    drawPixel(x, y, srcRgb, ink, blendAmount, alpha255, nullptr, 0);
}

void Stage::drawPixel(int x, int y, uint32_t rgb, uint8_t ink, uint8_t blend, uint8_t alpha,
                      const uint32_t* texture, int stride) {
    const size_t idx = size_t(y) * width_ + x;
    if (alpha == 255 && (ink == 0 || ink == 1 || ink == 8 || ink == 36)) {
        fb_[idx] = 0xFF000000u | rgb;
        if (!hd_.empty()) {
            auto* dst = hd_.data() + size_t(2 * y) * (2 * width_) + 2 * x;
            dst[0] = 0xFF000000u | (texture ? texture[0] : rgb);
            dst[1] = 0xFF000000u | (texture ? texture[1] : rgb);
            dst[2 * width_] = 0xFF000000u | (texture ? texture[stride] : rgb);
            dst[2 * width_ + 1] = 0xFF000000u | (texture ? texture[stride + 1] : rgb);
        }
        return;
    }
    fb_[idx] = composite(fb_[idx], rgb, ink, blend, alpha, paletteId_ != -7);
    if (hd_.empty()) return;
    auto* dst = hd_.data() + size_t(2 * y) * (2 * width_) + 2 * x;
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 2; ++col) {
            auto& pixel = dst[row * (2 * width_) + col];
            const auto sample = texture ? texture[row * stride + col] : rgb;
            pixel = composite(pixel, sample, ink, blend, alpha, false);
        }
    }
}

uint32_t Stage::composite(uint32_t dst, uint32_t srcRgb, uint8_t ink,
                          uint8_t blendAmount, uint8_t alpha255, bool indexed) const {
    int sr = int((srcRgb >> 16) & 0xFFu);
    int sg = int((srcRgb >> 8) & 0xFFu);
    int sb = int(srcRgb & 0xFFu);
    int dr = int((dst >> 16) & 0xFFu);
    int dg = int((dst >> 8) & 0xFFu);
    int db = int(dst & 0xFFu);

    int rr = sr, rg = sg, rb = sb;
    switch (ink) {
        case 2: { // reverse
            // Windows XORs the two system palette indices, not the RGB
            // channels. Exact palette samples on the 2x surface follow suit.
            if (paletteId_ != -7 && alpha255 == 255) {
                const auto& palette = getDirector4Palette(-1);
                const auto fore = nearestMacIndex(sr, sg, sb);
                const auto back = nearestMacIndex(dr, dg, db);
                if (indexed || (palette[fore] == (srcRgb & 0xffffffu) &&
                                palette[back] == (dst & 0xffffffu))) {
                    return 0xFF000000u | palette[fore ^ back];
                }
                // Off-palette HD colors have no original index. Keep their
                // detail with a white source as identity and black as invert.
                return 0xFF000000u | ((dst ^ srcRgb ^ 0xffffffu) & 0xffffffu);
            }
            rr = sr ^ dr; rg = sg ^ dg; rb = sb ^ db;
            break;
        }
        case 3: // ghost (paint white where src is dark)
            rr = std::max(dr, 255 - sr); rg = std::max(dg, 255 - sg); rb = std::max(db, 255 - sb);
            break;
        case 32: { // blend (Director 4: blendAmount 0=100% opaque, 255=transparent)
            if (blendAmount == 255) return dst;
            if (blendAmount == 0) break;
            // The indexed player blends in 128 steps. Keep continuous
            // eight-bit weights and RGB on the HD display.
            const int amount = indexed ? 2 * (blendAmount / 2 + 1) : int(blendAmount);
            auto fade = [&](int src, int back) {
                return (src * (256 - amount) + back * amount + (indexed ? 0 : 128)) / 256;
            };
            rr = fade(sr, dr);
            rg = fade(sg, dg);
            rb = fade(sb, db);
            break;
        }
        case 33: // addPin
            if (!srcRgb) return dst;
            rr = std::min(255, sr + dr); rg = std::min(255, sg + dg); rb = std::min(255, sb + db);
            break;
        case 35: // subPin
            rr = std::max(0, dr - sr); rg = std::max(0, dg - sg); rb = std::max(0, db - sb);
            break;
        case 37: // lightest
            rr = std::max(sr, dr); rg = std::max(sg, dg); rb = std::max(sb, db);
            break;
        case 38: // subtract
            rr = (dr - sr) & 0xFF; rg = (dg - sg) & 0xFF; rb = (db - sb) & 0xFF;
            break;
        case 39: // darkest
            rr = std::min(sr, dr); rg = std::min(sg, dg); rb = std::min(sb, db);
            break;
        default:
            break;
    }

    if (indexed && alpha255 == 255 && arithmeticInk(ink)) {
        return 0xFF000000u | getDirector4Palette(-1)[nearestMacIndex(rr, rg, rb)];
    }
    if (alpha255 < 255) {
        rr = (rr * alpha255 + dr * (255 - alpha255)) / 255;
        rg = (rg * alpha255 + dg * (255 - alpha255)) / 255;
        rb = (rb * alpha255 + db * (255 - alpha255)) / 255;
    }
    return 0xFF000000u | (uint32_t(rr) << 16) | (uint32_t(rg) << 8) | uint32_t(rb);
}

void Stage::drawBitmap(const BitmapData& bm, const RuntimeSprite& sp, int dstX, int dstY,
                       int dstW, int dstH, bool nested, SpriteRect clip) {
    if (bm.width <= 0 || bm.height <= 0 || dstW <= 0 || dstH <= 0 ||
        bm.pixels.size() < size_t(bm.width) * bm.height) return;
    // The original uses the exterior matte for addPin until the stretch
    // flag is set, even when the requested width equals the bitmap width.
    const bool useMatte = sp.ink == 8 || (sp.ink == 33 && (bm.bitDepth == 1 || !sp.stretch));
    // Disk 2 fades a keyed film-loop child. A standalone keyed bitmap
    // ignores the stored blend byte. In both cases check the key first.
    const uint8_t paint = nested && sp.ink == 36 && sp.blend ? 32 : sp.ink;
    const auto& pal = getDirector4Palette(paletteId_);
    uint32_t fgRgb = pal[sp.foreColor];
    uint32_t bgRgb = pal[sp.backColor];

    const int y0 = std::max(clip.top, dstY);
    const int y1 = std::min(clip.bottom, dstY + dstH);
    const int x0 = std::max(clip.left, dstX);
    const int x1 = std::min(clip.right, dstX + dstW);

    // The 2x colour map belongs to the default palette only. Revert to
    // live indices on palette changes. Original bits decide every mask.
    const bool reverseMask = paint == 2 && bm.bitDepth == 1 && paletteId_ != -7;
    const bool useTexture = !reverseMask && !hd_.empty() && paletteId_ == movie_->defaultPalette &&
                            bm.hdPixels.size() == size_t(bm.width) * bm.height * 4;
    const BitmapAxis columns(bm.width, dstW, dstX, width_, true);
    const BitmapAxis rows(bm.height, dstH, dstY, height_, false);
    const bool enlarge = useTexture && (columns.source < columns.destination || rows.source < rows.destination);
    for (int py = y0; py < y1; ++py) {
        int sy = rows.sample(py - dstY);
        if (sy < 0 || sy >= bm.height) continue;
        size_t rowOff = size_t(sy) * size_t(bm.width);
        for (int px = x0; px < x1; ++px) {
            int sx = columns.column(px - dstX, bm, rowOff, sp);
            if (sx < 0 || sx >= bm.width) continue;
            size_t pidx = rowOff + size_t(sx);
            uint8_t pval = bm.pixels[pidx];

            if (useMatte && pidx < bm.matteMask.size() && !bm.matteMask[pidx]) continue;

            uint32_t rgb = 0;
            if (reverseMask) {
                // In this ink a one-bit source is an untinted XOR mask.
                if (!pval) continue;
                rgb = pal[255];
            } else if (bm.bitDepth == 1) {
                if (pval == 0) {
                    // Matte ink already removed the exterior above. Enclosed
                    // zero bits carry the sprite's background color.
                    if (sp.ink == 1 || sp.ink == 36 || sp.ink == 32 ||
                        (sp.ink == 8 && pidx >= bm.matteMask.size())) continue;
                    rgb = bgRgb;
                } else {
                    if (sp.ink == 5) continue;
                    rgb = fgRgb;
                }
            } else {
                if (sp.ink == 36 && pval == sp.backColor) continue;
                if (sp.ink == 1 && pval == 0) continue;
                if (sp.ink == 5 && pval != 0) continue;
                rgb = pal[pval];
            }
            const uint32_t* texture = useTexture
                ? bm.hdPixels.data() + size_t(2 * sy) * (2 * bm.width) + 2 * sx : nullptr;
            if (arithmeticInk(sp.ink) && bm.bitDepth == 8 && columns.source > columns.destination) {
                const int n = columns.sample(px - dstX + 1) - sx;
                if (n > 1) {
                    rgb = averageRgb(n, [&](int i) { return pal[bm.pixels[pidx + i]]; });
                    if (texture) {
                        // Each output subpixel covers n adjacent HD
                        // texels. Keep both halves and both rows distinct.
                        const auto ys = rows.halves(py - dstY, sy);
                        uint32_t samples[4];
                        for (int t = 0; t < 4; ++t) {
                            const auto* first = texture + ys[t / 2] * (2 * bm.width) + (t & 1) * n;
                            samples[t] = averageRgb(n, [&](int i) { return first[i]; });
                        }
                        drawPixel(px, py, rgb, paint, sp.blend, 255, samples, 2);
                        continue;
                    }
                }
            }
            if (enlarge) {
                const auto xs = columns.halves(px - dstX, sx);
                const auto ys = rows.halves(py - dstY, sy);
                const int stride = 2 * bm.width;
                const uint32_t samples[]{texture[ys[0] * stride + xs[0]], texture[ys[0] * stride + xs[1]],
                                         texture[ys[1] * stride + xs[0]], texture[ys[1] * stride + xs[1]]};
                drawPixel(px, py, rgb, paint, sp.blend, 255, samples, 2);
            } else {
                drawPixel(px, py, rgb, paint, sp.blend, 255, texture, 2 * bm.width);
            }
        }
    }
}

void Stage::drawShape(const ShapeData& sh, const RuntimeSprite& sp, int dstX, int dstY, int dstW, int dstH) {
    if (dstW <= 0 || dstH <= 0) return;
    const auto& pal = getDirector4Palette(paletteId_);
    uint32_t fgRgb = pal[sp.foreColor];
    uint32_t bgRgb = pal[sp.backColor];
    // In the score, size 1 is a fill without a stroke and 2 adds one
    // pixel. A line still needs at least one pixel to be visible.
    const int border = std::max(0, int(sp.lineSize) - 1);

    // Shape ink 36 / 8 with pattern==0 or no-fill invisible hotspot shapes (used heavily as click targets!)
    const bool reverse = sp.ink == 2 && paletteId_ != -7;
    if (reverse) fgRgb = pal[255];
    const bool transparentBg = sp.ink == 36 || sp.ink == 1 || sp.ink == 8 || reverse ||
                         (sp.ink == 38 && !sp.backColor);
    if (sh.shapeType == 4) {
        if (sp.ink == 36 && sp.foreColor == sp.backColor) return;
        // A one-pixel-wide cursor fills its score rectangle. Interpolating
        // through both outer corners loses a pixel and overshoots the box.
        if (border <= 1 && (dstW == 1 || dstH == 1)) {
            for (int y = std::max(0, dstY); y < std::min(height_, dstY + dstH); ++y) {
                for (int x = std::max(0, dstX); x < std::min(width_, dstX + dstW); ++x) {
                    blendPixel(x, y, fgRgb, sp.ink, sp.blend);
                }
            }
            return;
        }
        // Line
        int steps = std::max(dstW, dstH);
        for (int i = 0; i <= steps; ++i) {
            int px = dstX + (dstW * i) / std::max(1, steps);
            int py = (sh.lineDirection == 0)
                         ? (dstY + (dstH * i) / std::max(1, steps))
                         : (dstY + dstH - (dstH * i) / std::max(1, steps));
            for (int dy = 0; dy < std::max(1, border); ++dy) {
                for (int dx = 0; dx < std::max(1, border); ++dx) {
                    blendPixel(px + dx, py + dy, fgRgb, sp.ink, sp.blend);
                }
            }
        }
        return;
    }

    int y0 = std::max(0, dstY);
    int y1 = std::min(height_, dstY + dstH);
    int x0 = std::max(0, dstX);
    int x1 = std::min(width_, dstX + dstW);
    // For filled ovals Windows leaves the final row and column untouched.
    // Pixel centers approximate the curve between the measured profiles.
    const bool insetOval = sh.shapeType == 3 && sh.fill && border == 0 && dstW > 2 && dstH > 2;
    const double rx = (dstW - int(insetOval)) * 0.5, ry = (dstH - int(insetOval)) * 0.5;
    double cx = dstX + rx, cy = dstY + ry;

    // Stage-relative fill. Patterns 2, 3, 6, 7, 20, 24 and 45 were measured on Windows.
    // The other striped/stippled patterns are still approximations.
    auto patternBit = [](uint16_t patId, int x, int y) -> bool {
        int px = x & 7, py = y & 7;
        switch (patId) {
            case 0: return false;                                            // hollow
            case 1: return true;                                             // solid foreground
            case 2: return (py & 1) || ((px + py) & 3) != 2;                 // 87.5%
            case 3: return (px & 3) != ((py & 1) ? 0 : 2);                  // 75%, Windows stage phase
            case 4: return ((px + py) & 1) == 0;                             // 50% checkerboard
            case 5: return ((px & 1) == 0) && ((py & 1) == 0);               // 25% foreground stipple
            case 6: return ((px + py) & 1) == 0;                             // 50%
            case 7: return (px & 1) != 0;                                    // odd stage columns
            case 20: return (py & 3) == 1;                                   // one row in four
            case 24: return (py & 1) == 0;                                   // even stage rows
            case 45: return (py & 2) == 0;                                   // two rows in four
            default: return ((px + py) & 1) == 0;                            // generic patterned fill
        }
    };

    // Measured scanline insets for unoutlined, background-transparent
    // round rectangles. The last column and row stay outside the fill.
    // The two ends are asymmetric. See docs/windows-reference.md.
    static constexpr std::array upper{6, 4, 2, 2, 1, 1};
    static constexpr std::array lower{3, 2, 1, 1, 1};
    const bool smoothShade = !hd_.empty() && sp.ink == 36 && fgRgb == 0 &&
                             sp.foreColor != sp.backColor && sh.pattern >= 2 && sh.pattern <= 6;
    const bool roundedFill = sh.shapeType == 2 && sh.fill && border == 0 && sp.ink == 36 &&
                             dstW > 2 * upper[0] && dstH > int(upper.size() + lower.size());
    const bool calibrated = sh.shapeType == 3 && sh.fill && sh.pattern != 0 &&
                            measuredOval(dstW, dstH) &&
                            (border == 0 || (border == 1 && measuredOval(dstW - 4, dstH - 4)));
    const bool insetStroke = calibrated && border == 1 &&
                             (sp.ink == 1 || sp.ink == 2 || sp.ink == 36 || sp.ink == 38);
    for (int py = y0; py < y1; ++py) {
        int left = x0, right = x1;
        OvalSpan inner, core;
        if (calibrated) {
            const int y = py - dstY;
            const auto outer = ovalSpan(dstW, dstH, y);
            left = std::max(left, dstX + outer.first);
            right = std::min(right, dstX + outer.end);
            if (border) {
                inner = ovalSpan(dstW - 2, dstH - 2, y - 1);
                core = ovalSpan(dstW - 4, dstH - 4, y - 2);
            }
        } else if (roundedFill) {
            const int y = py - dstY;
            const int fromBottom = dstH - 2 - y;
            if (fromBottom < 0) continue;
            int inset = 0;
            if (y < int(upper.size())) inset = upper[y];
            else if (fromBottom < int(lower.size())) inset = lower[fromBottom];
            left = std::max(x0, dstX + inset);
            right = std::min(x1, dstX + dstW - std::max(1, inset));
        }
        for (int px = left; px < right; ++px) {
            bool inside = true;
            bool onEdge = false;
            if (calibrated) {
                const int x = px - dstX;
                onEdge = border && !inner.contains(x - 1);
                // The patterned fill and the inset outline are separate
                // passes. Overlap reverses twice or subtracts twice.
                if (insetStroke && !onEdge && !core.contains(x - 2)) {
                    blendPixel(px, py, fgRgb, sp.ink, sp.blend);
                }
            } else if (sh.shapeType == 3) { // Oval
                double dx = (px + 0.5 - cx) / std::max(1.0, rx);
                double dy = (py + 0.5 - cy) / std::max(1.0, ry);
                double d = dx * dx + dy * dy;
                inside = (d <= 1.0);
                if (inside && border > 0) {
                    double irx = std::max(0.5, rx - border), iry = std::max(0.5, ry - border);
                    double idx = (px + 0.5 - cx) / irx, idy = (py + 0.5 - cy) / iry;
                    onEdge = (idx * idx + idy * idy >= 1.0);
                }
            } else {
                onEdge = (border > 0) &&
                         (px - dstX < border || dstX + dstW - 1 - px < border ||
                          py - dstY < border || dstY + dstH - 1 - py < border);
            }
            if (!inside) continue;
            if (sp.ink == 5) {
                // Inverse transparency paints just the gaps between stripes.
                if (!onEdge && sh.fill && sh.pattern && !patternBit(sh.pattern, px, py))
                    blendPixel(px, py, fgRgb, 0, 0);
            } else if (onEdge) {
                blendPixel(px, py, fgRgb, sp.ink, sp.blend);
            } else if (sh.fill && sh.pattern != 0) {
                bool fgBit = patternBit(sh.pattern, px, py);
                if (smoothShade) {
                    if (fgBit) fb_[size_t(py) * width_ + px] = 0xFF000000u;
                    for (int y = 2 * py; y <= 2 * py + 1; ++y) {
                        auto* pair = hd_.data() + size_t(y) * 2 * width_ + 2 * px;
                        pair[0] = shadeStipple(pair[0], sh.pattern);
                        pair[1] = shadeStipple(pair[1], sh.pattern);
                    }
                } else if (!fgBit) {
                    if (transparentBg) continue;
                    blendPixel(px, py, bgRgb, sp.ink, sp.blend);
                } else {
                    if (transparentBg && !reverse && sp.foreColor == sp.backColor) continue;
                    blendPixel(px, py, fgRgb, sp.ink, sp.blend);
                }
            }
        }
    }
}

void Stage::drawText(const std::string& txt, const RuntimeSprite& sp, int dstX, int dstY) {
    // A populated field can collapse to 1 x 0 between visible score spans.
    // Preserve its contents without drawing a box or glyphs outside it.
    const int w = sp.width, h = sp.height;
    if (txt.empty() || w <= 0 || h <= 0) return;
    const auto& pal = getDirector4Palette(paletteId_);
    uint32_t fgRgb = pal[sp.foreColor];
    uint32_t bgRgb = pal[sp.backColor];

    // Draw background box only if ink is Copy (0)
    if (sp.ink == 0) {
        int y0 = std::max(0, dstY), y1 = std::min(height_, dstY + h);
        int x0 = std::max(0, dstX), x1 = std::min(width_, dstX + w);
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) {
                blendPixel(px, py, bgRgb, 0, 0);
            }
        }
    }
    int scale = (h >= 24 && txt.size() <= 16) ? 2 : 1;
    drawBitmapText(fb_, width_, height_, dstX + 2, dstY + 2, txt, fgRgb, scale, std::max(0, w - 4));
    if (!hd_.empty())
        drawBitmapText(hd_, width_ * 2, height_ * 2, (dstX + 2) * 2, (dstY + 2) * 2,
                       txt, fgRgb, scale * 2, 2 * std::max(0, w - 4));
}

void Stage::drawSprite(const RuntimeSprite& sp, int offsetX, int offsetY,
                       const std::unordered_map<int, std::string>& fieldTexts, int depth, SpriteRect clip) {
    if (!movie_ || depth > 3 || !sp.visible) return;
    if (sp.spriteType == 0 && sp.castId == 0) return;

    const CastMember* cm = movie_->findCast(sp.castId);
    if (!cm) return;

    if (cm->type == CastType::Bitmap) {
        auto rect = bitmapRect(cm->bitmap, sp);
        drawBitmap(cm->bitmap, sp, rect.left + offsetX, rect.top + offsetY, rect.width(), rect.height(), depth > 0, clip);
    } else if (cm->type == CastType::Shape) {
        int w = (sp.width > 0) ? sp.width : (cm->shape.right - cm->shape.left);
        int h = (sp.height > 0) ? sp.height : (cm->shape.bottom - cm->shape.top);
        drawShape(cm->shape, sp, sp.locH + offsetX, sp.locV + offsetY, w, h);
    } else if (cm->type == CastType::Text) {
        auto it = fieldTexts.find(cm->slot);
        const std::string& txt = (it != fieldTexts.end()) ? it->second : cm->text.text;
        drawText(txt, sp, sp.locH + offsetX, sp.locV + offsetY);
    } else if (cm->type == CastType::FilmLoop && !cm->filmLoop.frames.empty()) {
        int fidx = std::clamp(sp.filmLoopFrame, 0, int(cm->filmLoop.frames.size()) - 1);
        const ScoreFrame& flFrame = cm->filmLoop.frames[size_t(fidx)];
        int flCenterX = (cm->filmLoop.left + cm->filmLoop.right) / 2;
        int flCenterY = (cm->filmLoop.top + cm->filmLoop.bottom) / 2;
        // Project child coordinates into a stretched loop before rasterizing.
        // The fill pattern stays in stage coordinates, including at the edges.
        const int flWidth = cm->filmLoop.right - cm->filmLoop.left;
        const int flHeight = cm->filmLoop.bottom - cm->filmLoop.top;
        const bool resize = resizeLoop(cm->filmLoop, sp);
        int dx = sp.locH + offsetX - flCenterX;
        int dy = sp.locV + offsetY - flCenterY;
        // Scaled registration can place a bitmap sample one pixel past
        // the film loop. Clip the destination, retaining the original
        // source transform. A loop without a declared area inherits it.
        if (flWidth > 0 && flHeight > 0) {
            const auto bounds = loopBounds(cm->filmLoop, sp);
            clip.left = std::max(clip.left, bounds.left + offsetX);
            clip.top = std::max(clip.top, bounds.top + offsetY);
            clip.right = std::min(clip.right, bounds.right + offsetX);
            clip.bottom = std::min(clip.bottom, bounds.bottom + offsetY);
        }
        for (int ch = 0; ch < 48; ++ch) {
            const ScoreSprite& sub = flFrame.channels[ch];
            if (sub.spriteType == 0 && sub.castId == 0) continue;
            RuntimeSprite subSp;
            subSp.visible = true;
            subSp.spriteType = sub.spriteType;
            subSp.castId = sub.castId;
            subSp.locH = sub.locH;
            subSp.locV = sub.locV;
            subSp.width = sub.width;
            subSp.height = sub.height;
            subSp.stretch = sub.stretch;
            if (resize) {
                const double sx = double(sp.width) / flWidth;
                const double sy = double(sp.height) / flHeight;
                subSp.locH = flCenterX - sp.width / 2 + int(std::lround((sub.locH - cm->filmLoop.left) * sx));
                subSp.locV = flCenterY - sp.height / 2 + int(std::lround((sub.locV - cm->filmLoop.top) * sy));
                subSp.width = int(std::lround(sub.width * sx));
                subSp.height = int(std::lround(sub.height * sy));
                subSp.stretch = true;
            }
            // A placed film loop supplies geometry. Its child score owns
            // the ink and fade, including the moving marker and readouts.
            subSp.ink = sub.ink;
            subSp.foreColor = sub.foreColor;
            subSp.backColor = sub.backColor;
            subSp.lineSize = sub.lineSize;
            subSp.blend = sub.blend;
            drawSprite(subSp, dx, dy, fieldTexts, depth + 1, clip);
        }
    }
}

void Stage::render(const std::unordered_map<int, std::string>& fieldTexts, bool repeatedUpdate) {
    if (!movie_) return;
    const auto& pal = getDirector4Palette(paletteId_);
    uint32_t bgCol = 0xFF000000u | pal[stageColor_];

    bool anyTrails = false;
    for (int ch = 0; ch < 48; ++ch) {
        if (sprites_[ch].visible && sprites_[ch].trails) { anyTrails = true; break; }
    }

    // A synchronous updateStage loop often moves only a few foreground
    // sprites. Save the pixels below the first changed channel. Never reuse
    // those pixels after a score render, a text/palette change or trails.
    int first = 0;
    int saveBefore = 0;
    if (repeatedUpdate && !anyTrails) {
        if (cache_.layers >= 0 && cache_.color == stageColor_ &&
            cache_.palette == paletteId_ && cache_.fields == fieldTexts) {
            int common = 0;
            while (common < 48 && sprites_[common] == cache_.sprites[common]) ++common;
            if (common == 48) return;
            if (cache_.layers > 0 && cache_.layers <= common) {
                first = cache_.layers;
            } else {
                saveBefore = common;
            }
        }
        cache_.sprites = sprites_;
        cache_.fields = fieldTexts;
        cache_.color = stageColor_;
        cache_.palette = paletteId_;
        cache_.layers = first;
    } else {
        cache_.layers = -1;
    }

    if (first > 0) {
        fb_ = cache_.pixels;
        hd_ = cache_.hd;
    } else if (anyTrails && hasTrails_ && trailsFb_.size() == fb_.size()) {
        fb_ = trailsFb_;
        hd_ = trailsHd_;
    } else {
        std::fill(fb_.begin(), fb_.end(), bgCol);
        std::fill(hd_.begin(), hd_.end(), bgCol);
    }

    for (int ch = first; ch < 48; ++ch) {
        if (saveBefore > 0 && ch == saveBefore) {
            cache_.pixels = fb_;
            cache_.hd = hd_;
            cache_.layers = ch;
        }
        drawSprite(sprites_[ch], 0, 0, fieldTexts, 0, {0, 0, width_, height_});
    }

    if (anyTrails) {
        trailsFb_ = fb_;
        trailsHd_ = hd_;
        hasTrails_ = true;
    } else {
        hasTrails_ = false;
    }
}

uint32_t Stage::framebufferCrc32() const {
    // The two supported targets use little-endian 0xAARRGGBB pixels.
    return crc32Update(0, reinterpret_cast<const uint8_t*>(fb_.data()), fb_.size() * sizeof(uint32_t));
}

uint32_t crc32Bytes(const uint8_t* data, size_t count, uint32_t seed) {
    return crc32Update(seed, data, count);
}

bool Stage::savePng(const std::string& path) const {
    return saveRgbPng(path, display(), displayWidth(), displayHeight());
}

bool saveRgbPng(const std::string& path, const std::vector<uint32_t>& pixels, int width, int height) {
    if (width <= 0 || height <= 0 || pixels.size() != size_t(width) * size_t(height)) return false;

    // Raw PNG scanlines: filter byte (0) + RGB per pixel
    size_t rowBytes = 1 + size_t(width) * 3;
    std::vector<uint8_t> raw(rowBytes * size_t(height));
    for (int y = 0; y < height; ++y) {
        uint8_t* dst = raw.data() + size_t(y) * rowBytes;
        dst[0] = 0;
        for (int x = 0; x < width; ++x) {
            uint32_t p = pixels[size_t(y) * size_t(width) + size_t(x)];
            dst[1 + x * 3 + 0] = static_cast<uint8_t>((p >> 16) & 0xFFu);
            dst[1 + x * 3 + 1] = static_cast<uint8_t>((p >> 8) & 0xFFu);
            dst[1 + x * 3 + 2] = static_cast<uint8_t>(p & 0xFFu);
        }
    }

    // Wrap raw scanlines in valid RFC 1950 zlib stream using uncompressed DEFLATE stored blocks
    std::vector<uint8_t> zstream;
    zstream.reserve(raw.size() + 64);
    zstream.push_back(0x78); // CMF
    zstream.push_back(0x01); // FLG (no dict, fastest)
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t chunk = std::min<size_t>(65535, raw.size() - pos);
        bool finalBlk = (pos + chunk >= raw.size());
        zstream.push_back(finalBlk ? 0x01 : 0x00);
        uint16_t len = static_cast<uint16_t>(chunk);
        uint16_t nlen = static_cast<uint16_t>(~len);
        zstream.push_back(static_cast<uint8_t>(len & 0xFFu));
        zstream.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
        zstream.push_back(static_cast<uint8_t>(nlen & 0xFFu));
        zstream.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFFu));
        zstream.insert(zstream.end(), raw.begin() + ptrdiff_t(pos), raw.begin() + ptrdiff_t(pos + chunk));
        pos += chunk;
    }
    pushBe32(zstream, adler32Calc(raw.data(), raw.size()));

    std::vector<uint8_t> png;
    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), kSig, kSig + 8);

    std::vector<uint8_t> ihdr;
    pushBe32(ihdr, static_cast<uint32_t>(width));
    pushBe32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(2); // RGB
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    writePngChunk(png, "IHDR", ihdr.data(), ihdr.size());
    writePngChunk(png, "IDAT", zstream.data(), zstream.size());
    writePngChunk(png, "IEND", nullptr, 0);

    std::ofstream f(nativePath(path), std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    f.close();
    return static_cast<bool>(f);
}

} // namespace id4
