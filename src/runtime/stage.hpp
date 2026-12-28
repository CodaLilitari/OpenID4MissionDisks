#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "../extract/projector_loader.hpp"

namespace id4 {

struct SpriteRect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    int width() const { return right - left; }
    int height() const { return bottom - top; }
    bool empty() const { return right <= left || bottom <= top; }
    bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
};

struct RuntimeSprite {
    bool operator==(const RuntimeSprite&) const = default;
    bool puppet = false;
    bool visible = true;
    uint8_t spriteType = 0;
    uint16_t castId = 0;
    uint16_t scriptId = 0;
    int locH = 0;
    int locV = 0;
    int width = 0;
    int height = 0;
    bool stretch = false;
    uint8_t ink = 0;
    uint8_t foreColor = 255;
    uint8_t backColor = 0;
    uint8_t lineSize = 1;
    uint8_t blend = 0;        // 0=opaque, 255=transparent
    bool moveable = false;
    bool trails = false;
    int constraint = 0;       // 0=unconstrained, 1..48=channel rect
    int filmLoopFrame = 0;    // current frame index inside SCVW film loop
};

class Stage {
public:
    void reset(const MovieData* movie);
    void applyScoreFrame(const ScoreFrame& frame, bool frameChanged);
    void advanceFilmLoops();

    void setStageColor(uint8_t idx) { stageColor_ = idx; }
    uint8_t stageColor() const { return stageColor_; }
    void setPalette(int palId) { paletteId_ = palId; }
    int palette() const { return paletteId_; }

    // Runtime sprite access (1-based channel 1..48)
    RuntimeSprite& sprite(int ch);
    const RuntimeSprite& sprite(int ch) const;
    void setPuppet(int ch, bool enable);
    void setSpriteLocation(int ch, int x, int y);
    SpriteRect spriteRect(int ch) const;
    void setSpriteRect(int ch, int left, int top, int right, int bottom);

    // Hit-testing & geometry
    int hitTest(int x, int y) const;
    bool pointInSprite(int ch, int x, int y) const;
    bool rollOver(int ch, int x, int y) const;
    bool intersects(int chA, int chB) const;
    bool within(int chA, int chB) const;

    // Render all visible sprites into the 0xAARRGGBB framebuffer
    void render(const std::unordered_map<int, std::string>& fieldTexts, bool repeatedUpdate = false);

    int width() const { return width_; }
    int height() const { return height_; }
    const std::vector<uint32_t>& framebuffer() const { return fb_; }
    uint32_t framebufferCrc32() const;

    // A second surface keeps high-resolution colour out of Director's
    // palette operations, hit tests, trace CRCs and script state.
    const std::vector<uint32_t>& display() const { return hd_.empty() ? fb_ : hd_; }
    int displayWidth() const { return hd_.empty() ? width_ : width_ * 2; }
    int displayHeight() const { return hd_.empty() ? height_ : height_ * 2; }

    // Write current framebuffer to a PNG file (zero external dependencies)
    bool savePng(const std::string& path) const;

private:
    void advanceFilmLoop(RuntimeSprite& sp) const;
    void drawSprite(const RuntimeSprite& sp, int offsetX, int offsetY,
                    const std::unordered_map<int, std::string>& fieldTexts, int depth, SpriteRect clip);
    void drawBitmap(const BitmapData& bm, const RuntimeSprite& sp, int dstX, int dstY,
                    int dstW, int dstH, bool nested, SpriteRect clip);
    void drawShape(const ShapeData& sh, const RuntimeSprite& sp, int dstX, int dstY, int dstW, int dstH);
    void drawText(const std::string& txt, const RuntimeSprite& sp, int dstX, int dstY);
    void blendPixel(int x, int y, uint32_t srcRgb, uint8_t ink, uint8_t blendAmount, uint8_t alpha255 = 255);

    uint32_t composite(uint32_t dst, uint32_t srcRgb, uint8_t ink, uint8_t blend,
                       uint8_t alpha, bool indexed) const;
    void drawPixel(int x, int y, uint32_t rgb, uint8_t ink, uint8_t blend, uint8_t alpha,
                   const uint32_t* texture, int stride);

    const MovieData* movie_ = nullptr;
    int width_ = 640;
    int height_ = 480;
    uint8_t stageColor_ = 255;
    int paletteId_ = -1;
    std::array<RuntimeSprite, 48> sprites_;
    std::array<uint16_t, 48> scoreCast_{};
    struct LayerCache {
        int layers = -1; // negative without a prior update, zero without saved pixels
        int palette = -1;
        uint8_t color = 0;
        std::array<RuntimeSprite, 48> sprites;
        std::unordered_map<int, std::string> fields;
        std::vector<uint32_t> pixels, hd;
    } cache_;
    std::vector<uint32_t> fb_;
    std::vector<uint32_t> hd_;
    std::vector<uint32_t> trailsFb_, trailsHd_;
    bool hasTrails_ = false;
};

bool saveRgbPng(const std::string& path, const std::vector<uint32_t>& pixels, int width, int height);
uint32_t crc32Bytes(const uint8_t* data, size_t count, uint32_t seed = 0);

// Built-in 8x8 bitmap font text drawing helper (also used by launcher hub UI!)
void drawBitmapText(std::vector<uint32_t>& fb, int fbW, int fbH, int x, int y,
                    const std::string& text, uint32_t rgb, int scale = 1, int maxW = 0);

} // namespace id4
