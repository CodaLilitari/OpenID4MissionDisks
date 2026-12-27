#include "enhancements.hpp"

#include <algorithm>
#include <cstdlib>

namespace id4 {

std::vector<uint32_t> upscaleTexture(const BitmapData& bm, int palette) {
    // One-bit masks, type and line work use per-sprite colours. Keep them
    // live. Do not bake a particular foreColor or backColor into a texture.
    if (bm.bitDepth != 8 || bm.width <= 0 || bm.height <= 0 ||
        bm.pixels.size() != size_t(bm.width) * bm.height) return {};
    const auto& colors = getDirector4Palette(palette);
    std::vector<uint32_t> result(bm.pixels.size() * 4);

    // A single step on the Mac colour cube is 51. Reconstruct neighbouring
    // shades within that step, preserving higher contrast type and outlines.
    // [1,4,3] and its mirror put the centres at +/- 1/4 pixel and cancel
    // a regular two-colour checkerboard. Don't mix in the white matte.
    const bool masked = bm.matteMask.size() == bm.pixels.size();
    for (int y = 0; y < bm.height; ++y) {
        for (int x = 0; x < bm.width; ++x) {
            const size_t src = size_t(y) * bm.width + x;
            const uint32_t center = colors[bm.pixels[src]];
            int r[4]{}, g[4]{}, b[4]{}, sum[4]{};
            for (int dy = -1; dy <= 1; ++dy) {
                const int ny = std::clamp(y + dy, 0, bm.height - 1);
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = std::clamp(x + dx, 0, bm.width - 1);
                    const size_t neighbour = size_t(ny) * bm.width + nx;
                    if (masked && bm.matteMask[src] != bm.matteMask[neighbour]) continue;
                    const uint32_t color = colors[bm.pixels[neighbour]];
                    const int red = (color >> 16) & 255, green = (color >> 8) & 255, blue = color & 255;
                    const int diff = std::max({std::abs(red - int((center >> 16) & 255)),
                                               std::abs(green - int((center >> 8) & 255)),
                                               std::abs(blue - int(center & 255))});
                    if (diff > 51) continue;
                    for (int j = 0; j < 4; ++j) {
                        const int wx = dx == 0 ? 4 : 2 + (j & 1 ? dx : -dx);
                        const int wy = dy == 0 ? 4 : 2 + (j & 2 ? dy : -dy);
                        const int weight = wx * wy;
                        r[j] += weight * red;
                        g[j] += weight * green;
                        b[j] += weight * blue;
                        sum[j] += weight;
                    }
                }
            }
            for (int j = 0; j < 4; ++j) {
                const size_t dst = size_t(2 * y + j / 2) * (2 * bm.width) + 2 * x + j % 2;
                auto byte = [&](int v) { return uint32_t((v + sum[j] / 2) / sum[j]); };
                result[dst] = (byte(r[j]) << 16) | (byte(g[j]) << 8) | byte(b[j]);
            }
        }
    }
    return result;
}

} // namespace id4
