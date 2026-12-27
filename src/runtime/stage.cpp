#include "stage.hpp"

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
    static uint32_t tbl[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            tbl[i] = c;
        }
        init = true;
    }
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

struct BitmapAxis {
    int source, destination, bias;

    BitmapAxis(int src, int dst, int available, bool horizontal)
        : source(src), destination(dst), bias(0) {
        // The clipped end of a stretched bitmap maps to a whole source
        // pixel before resampling. This changes the repeated rows on Disk 11.
        if (available > 0 && available < dst) {
            source = std::max(1, int((int64_t(src) * available + dst / 2) / dst));
            destination = available;
        }
        // The measured horizontal reduction rounds up. Vertical reduction
        // and enlargement use the lower source sample.
        if (horizontal && source > destination) bias = destination - 1;
    }

    int sample(int i) const {
        return source == destination ? i : int((int64_t(i) * source + bias) / destination);
    }
};

uint32_t nearestMacColor(int r, int g, int b) {
    // Mac system palette components and their saturated sums are multiples
    // of 17. Resolve that 16x16x16 cube once, including the extra ramps.
    static const auto table = [] {
        std::array<uint32_t, 4096> lut{};
        const auto& palette = getDirector4Palette(-1);
        for (int i = 0; i < 4096; ++i) {
            int best = 3 * 255 * 255 + 1;
            for (uint32_t c : palette) {
                int dr = ((i >> 8) & 15) * 17 - int((c >> 16) & 255);
                int dg = ((i >> 4) & 15) * 17 - int((c >> 8) & 255);
                int db = (i & 15) * 17 - int(c & 255);
                int d = dr * dr + dg * dg + db * db;
                if (d < best) {
                    best = d;
                    lut[i] = c;
                }
            }
        }
        return lut;
    }();
    return table[(r / 17 << 8) | (g / 17 << 4) | (b / 17)];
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
    fb_.assign(size_t(width_) * size_t(height_), 0xFF000000u);
    cache_ = {};
    trailsFb_.clear();
    hasTrails_ = false;
}

void Stage::applyScoreFrame(const ScoreFrame& frame, bool frameChanged) {
    if (frame.paletteId != 0) paletteId_ = frame.paletteId;
    for (int ch = 0; ch < 48; ++ch) {
        RuntimeSprite& dst = sprites_[ch];
        if (dst.puppet) {
            // Script ownership preserves the transform and visibility. The
            // visible film loop still advances once per score transition.
            if (frameChanged && dst.visible) advanceFilmLoop(dst);
            continue;
        }
        const ScoreSprite& src = frame.channels[ch];
        bool sameCast = (dst.castId == src.castId && dst.spriteType == src.spriteType);
        dst.spriteType = src.spriteType;
        dst.castId = src.castId;
        dst.scriptId = src.scriptId;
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
        int flW = std::max<int>(1, cm->filmLoop.right - cm->filmLoop.left);
        int flH = std::max<int>(1, cm->filmLoop.bottom - cm->filmLoop.top);
        int w = (sp.width > 0) ? sp.width : flW;
        int h = (sp.height > 0) ? sp.height : flH;
        r.left = sp.locH - w / 2;
        r.top = sp.locV - h / 2;
        r.right = r.left + w;
        r.bottom = r.top + h;
        return r;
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
    if (ch < 1 || ch > 48 || !movie_) return false;
    const RuntimeSprite& sp = sprites_[ch - 1];
    if (!sp.visible || (sp.spriteType == 0 && sp.castId == 0)) return false;
    SpriteRect r = spriteRect(ch);
    if (r.empty() || x < r.left || x >= r.right || y < r.top || y >= r.bottom) return false;

    const CastMember* cm = movie_->findCast(sp.castId);
    if (cm && cm->type == CastType::Bitmap && cm->bitmap.width > 0 && cm->bitmap.height > 0) {
        int bx = BitmapAxis(cm->bitmap.width, r.width(), width_ - r.left, true).sample(x - r.left);
        int by = BitmapAxis(cm->bitmap.height, r.height(), height_ - r.top, false).sample(y - r.top);
        bx = std::clamp(bx, 0, cm->bitmap.width - 1);
        by = std::clamp(by, 0, cm->bitmap.height - 1);
        size_t idx = size_t(by) * size_t(cm->bitmap.width) + size_t(bx);
        if (sp.ink == 8 && idx < cm->bitmap.matteMask.size()) {
            return cm->bitmap.matteMask[idx] != 0;
        }
        if (sp.ink == 36 && idx < cm->bitmap.pixels.size()) {
            return cm->bitmap.pixels[idx] != sp.backColor;
        }
    }
    return true;
}

int Stage::hitTest(int x, int y) const {
    for (int ch = 48; ch >= 1; --ch) {
        if (pointInSprite(ch, x, y)) return ch;
    }
    return 0;
}

bool Stage::intersects(int chA, int chB) const {
    if (chA < 1 || chA > 48 || chB < 1 || chB > 48) return false;
    if (!sprites_[chA - 1].visible || !sprites_[chB - 1].visible) return false;
    SpriteRect a = spriteRect(chA);
    SpriteRect b = spriteRect(chB);
    if (a.empty() || b.empty()) return false;
    return !(a.right <= b.left || a.left >= b.right || a.bottom <= b.top || a.top >= b.bottom);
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
    size_t idx = size_t(y) * size_t(width_) + size_t(x);
    // The caller already skipped the transparent pixels for these inks.
    if (alpha255 == 255 && (ink == 0 || ink == 1 || ink == 8 || ink == 36)) {
        fb_[idx] = 0xFF000000u | srcRgb;
        return;
    }
    uint32_t dst = fb_[idx];
    int sr = int((srcRgb >> 16) & 0xFFu);
    int sg = int((srcRgb >> 8) & 0xFFu);
    int sb = int(srcRgb & 0xFFu);
    int dr = int((dst >> 16) & 0xFFu);
    int dg = int((dst >> 8) & 0xFFu);
    int db = int(dst & 0xFFu);

    int rr = sr, rg = sg, rb = sb;
    switch (ink) {
        case 2: // reverse (XOR)
            rr = sr ^ dr; rg = sg ^ dg; rb = sb ^ db;
            break;
        case 3: // ghost (paint white where src is dark)
            rr = std::max(dr, 255 - sr); rg = std::max(dg, 255 - sg); rb = std::max(db, 255 - sb);
            break;
        case 32: { // blend (Director 4: blendAmount 0=100% opaque, 255=transparent)
            int a = 255 - int(blendAmount);
            if (a == 0) return;
            rr = (sr * a + dr * (255 - a)) / 255;
            rg = (sg * a + dg * (255 - a)) / 255;
            rb = (sb * a + db * (255 - a)) / 255;
            break;
        }
        case 33: // addPin
            if (!srcRgb) return;
            rr = std::min(255, sr + dr); rg = std::min(255, sg + dg); rb = std::min(255, sb + db);
            if (paletteId_ != -7 && alpha255 == 255 && rr % 17 == 0 && rg % 17 == 0 && rb % 17 == 0) {
                fb_[idx] = 0xFF000000u | nearestMacColor(rr, rg, rb);
                return;
            }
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

    if (alpha255 < 255) {
        rr = (rr * alpha255 + dr * (255 - alpha255)) / 255;
        rg = (rg * alpha255 + dg * (255 - alpha255)) / 255;
        rb = (rb * alpha255 + db * (255 - alpha255)) / 255;
    }
    fb_[idx] = 0xFF000000u | (uint32_t(rr) << 16) | (uint32_t(rg) << 8) | uint32_t(rb);
}

void Stage::drawBitmap(const BitmapData& bm, const RuntimeSprite& sp, int dstX, int dstY, int dstW, int dstH) {
    if (bm.width <= 0 || bm.height <= 0 || dstW <= 0 || dstH <= 0) return;
    const auto& pal = getDirector4Palette(paletteId_);
    uint32_t fgRgb = pal[sp.foreColor];
    uint32_t bgRgb = pal[sp.backColor];

    int y0 = std::max(0, dstY);
    int y1 = std::min(height_, dstY + dstH);
    int x0 = std::max(0, dstX);
    int x1 = std::min(width_, dstX + dstW);

    const BitmapAxis columns(bm.width, dstW, width_ - dstX, true);
    const BitmapAxis rows(bm.height, dstH, height_ - dstY, false);
    for (int py = y0; py < y1; ++py) {
        int sy = rows.sample(py - dstY);
        if (sy < 0 || sy >= bm.height) continue;
        size_t rowOff = size_t(sy) * size_t(bm.width);
        for (int px = x0; px < x1; ++px) {
            int sx = columns.sample(px - dstX);
            if (sx < 0 || sx >= bm.width) continue;
            size_t pidx = rowOff + size_t(sx);
            uint8_t pval = bm.pixels[pidx];

            if ((sp.ink == 8 || sp.ink == 33) && pidx < bm.matteMask.size() && bm.matteMask[pidx] == 0) continue;

            uint32_t rgb = 0;
            if (bm.bitDepth == 1) {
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
                if ((sp.ink == 36 || sp.ink == 32) && pval == sp.backColor) continue;
                if (sp.ink == 1 && pval == 0) continue;
                if (sp.ink == 5 && pval != 0) continue;
                rgb = pal[pval];
            }
            blendPixel(px, py, rgb, sp.ink, sp.blend);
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
    bool transparentBg = (sp.ink == 36 || sp.ink == 1 || sp.ink == 8);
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
    double rx = dstW * 0.5, ry = dstH * 0.5;
    double cx = dstX + rx, cy = dstY + ry;

    // Stage-relative fill. Patterns 2, 3, 6 and 20 were measured on Windows.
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
            case 7: return (py & 1) == 0;                                    // horizontal stripes
            case 20: return (py & 3) == 1;                                   // one row in four
            default: return ((px + py) & 1) == 0;                            // generic patterned fill
        }
    };

    // Measured scanline insets for unoutlined, background-transparent
    // round rectangles. The last column and row stay outside the fill.
    // The two ends are asymmetric. See docs/windows-reference.md.
    static constexpr std::array upper{6, 4, 2, 2, 1, 1};
    static constexpr std::array lower{3, 2, 1, 1, 1};
    const bool roundedFill = sh.shapeType == 2 && sh.fill && border == 0 && sp.ink == 36 &&
                             dstW > 2 * upper[0] && dstH > int(upper.size() + lower.size());
    for (int py = y0; py < y1; ++py) {
        int left = x0, right = x1;
        if (roundedFill) {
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
            if (sh.shapeType == 3) { // Oval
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
            if (onEdge) {
                blendPixel(px, py, fgRgb, sp.ink, sp.blend);
            } else if (sh.fill && sh.pattern != 0) {
                bool fgBit = patternBit(sh.pattern, px, py);
                if (!fgBit) {
                    if (transparentBg) continue;
                    blendPixel(px, py, bgRgb, sp.ink, sp.blend);
                } else {
                    if (transparentBg && sp.foreColor == sp.backColor) continue;
                    blendPixel(px, py, fgRgb, sp.ink, sp.blend);
                }
            }
        }
    }
}

void Stage::drawText(const CastMember& cm, const std::string& txt, const RuntimeSprite& sp,
                     int dstX, int dstY, int dstW, int dstH) {
    if (txt.empty()) return;
    const auto& pal = getDirector4Palette(paletteId_);
    uint32_t fgRgb = pal[sp.foreColor];
    uint32_t bgRgb = pal[sp.backColor];
    int w = (dstW > 0) ? dstW : std::max<int>(64, cm.text.width);
    int h = (dstH > 0) ? dstH : std::max<int>(16, cm.text.height);

    // Draw background box only if ink is Copy (0)
    if (sp.ink == 0) {
        int y0 = std::max(0, dstY), y1 = std::min(height_, dstY + h);
        int x0 = std::max(0, dstX), x1 = std::min(width_, dstX + w);
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) {
                fb_[size_t(py) * size_t(width_) + size_t(px)] = 0xFF000000u | bgRgb;
            }
        }
    }
    int scale = (h >= 24 && txt.size() <= 16) ? 2 : 1;
    drawBitmapText(fb_, width_, height_, dstX + 2, dstY + 2, txt, fgRgb, scale, std::max(0, w - 4));
}

void Stage::drawSprite(const RuntimeSprite& sp, int offsetX, int offsetY,
                       const std::unordered_map<int, std::string>& fieldTexts, int depth) {
    if (!movie_ || depth > 3 || !sp.visible) return;
    if (sp.spriteType == 0 && sp.castId == 0) return;

    const CastMember* cm = movie_->findCast(sp.castId);
    if (!cm) return;

    if (cm->type == CastType::Bitmap) {
        auto rect = bitmapRect(cm->bitmap, sp);
        drawBitmap(cm->bitmap, sp, rect.left + offsetX, rect.top + offsetY, rect.width(), rect.height());
    } else if (cm->type == CastType::Shape) {
        int w = (sp.width > 0) ? sp.width : (cm->shape.right - cm->shape.left);
        int h = (sp.height > 0) ? sp.height : (cm->shape.bottom - cm->shape.top);
        drawShape(cm->shape, sp, sp.locH + offsetX, sp.locV + offsetY, w, h);
    } else if (cm->type == CastType::Text) {
        auto it = fieldTexts.find(cm->slot);
        const std::string& txt = (it != fieldTexts.end()) ? it->second : cm->text.text;
        drawText(*cm, txt, sp, sp.locH + offsetX, sp.locV + offsetY, sp.width, sp.height);
    } else if (cm->type == CastType::FilmLoop && !cm->filmLoop.frames.empty()) {
        int fidx = std::clamp(sp.filmLoopFrame, 0, int(cm->filmLoop.frames.size()) - 1);
        const ScoreFrame& flFrame = cm->filmLoop.frames[size_t(fidx)];
        int flCenterX = (cm->filmLoop.left + cm->filmLoop.right) / 2;
        int flCenterY = (cm->filmLoop.top + cm->filmLoop.bottom) / 2;
        // Project child coordinates into a stretched loop before rasterizing.
        // The fill pattern stays in stage coordinates, including at the edges.
        const int flWidth = cm->filmLoop.right - cm->filmLoop.left;
        const int flHeight = cm->filmLoop.bottom - cm->filmLoop.top;
        const bool resize = sp.stretch && flWidth > 0 && flHeight > 0 &&
                            sp.width > 0 && sp.height > 0 &&
                            (sp.width != flWidth || sp.height != flHeight);
        int dx = sp.locH + offsetX - flCenterX;
        int dy = sp.locV + offsetY - flCenterY;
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
            subSp.ink = (sp.ink != 0) ? sp.ink : sub.ink;
            subSp.foreColor = sub.foreColor;
            subSp.backColor = sub.backColor;
            subSp.lineSize = sub.lineSize;
            subSp.blend = std::max(sp.blend, sub.blend);
            drawSprite(subSp, dx, dy, fieldTexts, depth + 1);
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
    } else if (anyTrails && hasTrails_ && trailsFb_.size() == fb_.size()) {
        fb_ = trailsFb_;
    } else {
        std::fill(fb_.begin(), fb_.end(), bgCol);
    }

    for (int ch = first; ch < 48; ++ch) {
        if (saveBefore > 0 && ch == saveBefore) {
            cache_.pixels = fb_;
            cache_.layers = ch;
        }
        drawSprite(sprites_[ch], 0, 0, fieldTexts, 0);
    }

    if (anyTrails) {
        trailsFb_ = fb_;
        hasTrails_ = true;
    } else {
        hasTrails_ = false;
    }
}

uint32_t Stage::framebufferCrc32() const {
    // The two supported targets use little-endian 0xAARRGGBB pixels.
    return crc32Update(0, reinterpret_cast<const uint8_t*>(fb_.data()), fb_.size() * sizeof(uint32_t));
}

bool Stage::savePng(const std::string& path) const {
    if (width_ <= 0 || height_ <= 0 || fb_.size() != size_t(width_) * size_t(height_)) return false;

    // Raw PNG scanlines: filter byte (0) + RGB per pixel
    size_t rowBytes = 1 + size_t(width_) * 3;
    std::vector<uint8_t> raw(rowBytes * size_t(height_));
    for (int y = 0; y < height_; ++y) {
        uint8_t* dst = raw.data() + size_t(y) * rowBytes;
        dst[0] = 0;
        for (int x = 0; x < width_; ++x) {
            uint32_t p = fb_[size_t(y) * size_t(width_) + size_t(x)];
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
    pushBe32(ihdr, static_cast<uint32_t>(width_));
    pushBe32(ihdr, static_cast<uint32_t>(height_));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(2); // RGB
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    writePngChunk(png, "IHDR", ihdr.data(), ihdr.size());
    writePngChunk(png, "IDAT", zstream.data(), zstream.size());
    writePngChunk(png, "IEND", nullptr, 0);

    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    f.close();
    return static_cast<bool>(f);
}

} // namespace id4
