#pragma once
#include <algorithm>
#include <cstdint>

namespace id4 {

// Input is always in Director coordinates, even on a 1280x960 surface.
struct Viewport {
    int left, top, width, height;

    static Viewport fit(int w, int h) {
        const int width = int(std::min<int64_t>(w, int64_t(h) * 4 / 3));
        const int height = int(std::min<int64_t>(h, int64_t(w) * 3 / 4));
        return {(w - width) / 2, (h - height) / 2, width, height};
    }

    bool map(int x, int y, int& sx, int& sy) const {
        auto axis = [](int p, int begin, int size, int units) {
            const auto scaled = (int64_t(p) - begin) * units / std::max(1, size);
            return int(std::clamp<int64_t>(scaled, 0, units - 1));
        };
        sx = axis(x, left, width, 640);
        sy = axis(y, top, height, 480);
        return x >= left && x < left + width && y >= top && y < top + height;
    }
};

} // namespace id4
