#pragma once

#include "runtime/enhancements.hpp"
#include "runtime/stage.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace id4::hub {

inline constexpr int kStageW = 640, kStageH = 480;
// The two switches occupy the empty twelfth card. Share the same hit
// boxes and switch identities between the native and SDL front ends.
inline constexpr int picture = 11, sound = 12, setup = 13;
inline constexpr int left = 325, top = 388, width = 143, height = 54, spacing = 152;

inline int settingAt(int x, int y) {
    if (x >= 526 && x < 620 && y >= 9 && y < 34) return setup;
    if (y < top || y >= top + height) return -1;
    if (x >= left && x < left + width) return picture;
    if (x >= left + spacing && x < left + spacing + width) return sound;
    return -1;
}

inline bool toggle(Enhancements& hd, int which) {
    if (which == picture) hd.textures = !hd.textures;
    else if (which == sound) hd.audio = !hd.audio;
    else return false;
    return true;
}

inline void fillRect(std::vector<uint32_t>& fb, int x, int y, int w, int h, uint32_t rgb) {
    uint32_t col = 0xFF000000u | (rgb & 0xFFFFFFu);
    int x0 = std::max(0, x), y0 = std::max(0, y);
    int x1 = std::min(kStageW, x + w), y1 = std::min(kStageH, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) fb[size_t(py) * kStageW + size_t(px)] = col;
    }
}

inline void strokeRect(std::vector<uint32_t>& fb, int x, int y, int w, int h, uint32_t rgb) {
    fillRect(fb, x, y, w, 1, rgb);
    fillRect(fb, x, y + h - 1, w, 1, rgb);
    fillRect(fb, x, y, 1, h, rgb);
    fillRect(fb, x + w - 1, y, 1, h, rgb);
}
inline void drawSettings(std::vector<uint32_t>& fb, const Enhancements& hd, int hover) {
    auto draw = [&](int which, const char* key, const char* label, bool on, const char* value) {
        const int x = left + (which - picture) * spacing;
        const bool hot = hover == which;
        const uint32_t accent = on ? 0x39FF8A : 0x9ABFD9;
        fillRect(fb, x, top, width, height, hot ? 0x173850 : 0x0E1B2E);
        strokeRect(fb, x, top, width, height, hot ? 0xCCF5FF : on ? 0x32B875 : 0x285173);
        fillRect(fb, x + 9, top + 7, 15, 15, accent);
        drawBitmapText(fb, kStageW, kStageH, x + 14, top + 11, key, 0x060B14);
        drawBitmapText(fb, kStageW, kStageH, x + 30, top + 11, label, 0xE8FFF2);
        drawBitmapText(fb, kStageW, kStageH, x + 10, top + 33, on ? value : "ORIGINAL", accent);
        strokeRect(fb, x + 107, top + 30, 26, 13, accent);
        fillRect(fb, x + (on ? 122 : 109), top + 32, 9, 9, accent);
    };
    fillRect(fb, 526, 9, 94, 25, hover == setup ? 0x174c48 : 0x102e3e);
    strokeRect(fb, 526, 9, 94, 25, hover == setup ? 0xccf5ff : 0x32b875);
    drawBitmapText(fb, kStageW, kStageH, 541, 18, "U  SETUP", 0x69f6ca);
    draw(picture, "T", "PICTURE", hd.textures, "HD  2x");
    draw(sound, "S", "SOUND", hd.audio, "HD  48 kHz");
}

} // namespace id4::hub
