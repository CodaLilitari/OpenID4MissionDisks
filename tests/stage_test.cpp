// Synthetic checks by default. Pass a cataloged Disk 1, 5, 8, 9 or 10 for
// an optional in-memory comparison against original Windows observations.
#include "launcher/disk_catalog.hpp"
#include "runtime/director_engine.hpp"
#include "runtime/stage.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
using namespace id4;

void check(bool ok, const char* message) {
    if (!ok) {
        std::cerr << "Stage regression: " << message << '\n';
        std::exit(1);
    }
}

ScoreSprite rectangle(int x, int y, int w, int h, int color) {
    ScoreSprite sp;
    sp.spriteType = 7;
    sp.castId = 1;
    sp.foreColor = color;
    sp.backColor = 255;
    sp.locH = x;
    sp.locV = y;
    sp.width = w;
    sp.height = h;
    return sp;
}

void checkLights(MovieData& movie) {
    auto& loop = movie.cast[2];
    loop.type = CastType::FilmLoop;
    loop.filmLoop.left = 19;
    loop.filmLoop.top = 7;
    loop.filmLoop.right = 27;
    loop.filmLoop.bottom = 13;
    loop.filmLoop.frames.resize(2);
    loop.filmLoop.frames[0].channels[0] = rectangle(19, 7, 8, 6, 0);
    loop.filmLoop.frames[1].channels[0] = rectangle(19, 7, 8, 6, 35);

    Stage stage;
    stage.reset(&movie);
    ScoreFrame frame;
    auto& outer = frame.channels[0];
    outer.spriteType = 16;
    outer.castId = 2;
    outer.stretch = true;
    outer.width = 4;
    outer.height = 3;
    outer.locH = 8;
    outer.locV = 7;
    stage.applyScoreFrame(frame, true);
    stage.render({});
    auto pixel = [&](int x, int y) { return stage.framebuffer()[y * stage.width() + x]; };
    check(pixel(6, 6) == 0xffffffff && pixel(9, 8) == 0xffffffff &&
          pixel(5, 6) == 0xff000000 && pixel(10, 8) == 0xff000000 &&
          pixel(6, 5) == 0xff000000 && pixel(6, 9) == 0xff000000, "resized child bounds");

    stage.setPuppet(1, true);
    stage.sprite(1).locH = 12;
    stage.applyScoreFrame({}, false);
    check(stage.sprite(1).filmLoopFrame == 0, "no extra advance without a score step");
    stage.applyScoreFrame({}, true);
    stage.render({});
    check(pixel(10, 6) == 0xffff0000 && pixel(6, 6) == 0xff000000, "puppet animation and position");
    stage.applyScoreFrame({}, true);
    check(stage.sprite(1).filmLoopFrame == 0, "loop wraps");
    loop.filmLoop.looping = false;
    stage.applyScoreFrame({}, true);
    stage.advanceFilmLoops();
    check(stage.sprite(1).filmLoopFrame == 1, "one-shot loop holds last image");
    stage.setSpriteRect(1, 3, 2, 8, 6);
    auto rect = stage.spriteRect(1);
    check(rect.left == 3 && rect.top == 2 && rect.right == 8 && rect.bottom == 6,
          "film loop uses a centered registration point");

    // A script can replace a small bitmap with an animated control while
    // the channel still carries the previous member's width and height.
    // The outside rows of the new control must receive clicks too.
    auto& control = stage.sprite(1);
    control.stretch = false;
    control.width = 2;
    control.height = 2;
    control.locH = 8;
    control.locV = 7;
    stage.render({});
    check(pixel(4, 4) == 0xffff0000 && pixel(11, 9) == 0xffff0000,
          "unstretched child uses the loop's natural dimensions");
    check(stage.pointInSprite(1, 4, 4) && stage.pointInSprite(1, 11, 9) &&
          !stage.pointInSprite(1, 3, 4) && !stage.pointInSprite(1, 11, 10),
          "unstretched film loop hit area agrees with the rendered control");
    stage.setSpriteRect(1, 6, 6, 10, 9);
    check(!stage.pointInSprite(1, 4, 4) && stage.pointInSprite(1, 9, 8),
          "an explicit resize also resizes the film loop hit area");
}

void checkScaling(MovieData& movie) {
    auto& image = movie.cast[4];
    image.type = CastType::Bitmap;
    auto& bm = image.bitmap;
    bm.width = bm.height = 5;
    bm.regX = bm.regY = 3;
    bm.bitDepth = 8;
    bm.pixels.assign(25, 0);
    bm.pixels[1 * 5 + 2] = bm.pixels[3 * 5 + 4] = 35;
    Stage stage;
    stage.reset(&movie);
    auto& sp = stage.sprite(1);
    sp.castId = 4;
    sp.stretch = true;
    sp.ink = 36;
    sp.backColor = 0;
    sp.locH = sp.locV = 4;
    sp.width = sp.height = 3;
    stage.render({});
    auto red = [&](int x, int y) { return stage.framebuffer()[y * stage.width() + x] == 0xffff0000; };
    check(stage.spriteRect(1).left == 3 && stage.spriteRect(1).top == 3, "scaled registration");
    for (int y = 2; y <= 6; ++y) {
        for (int x = 2; x <= 6; ++x) {
            bool visible = (x == 4 && y == 4) || (x == 5 && y == 5);
            check(red(x, y) == visible && stage.pointInSprite(1, x, y) == visible,
                  "scaled bitmap pixels and mouse targets agree");
        }
    }
    // Eight of eleven destination rows are visible, mapping to four source rows.
    stage.setSpriteRect(1, 4, 4, 9, 15);
    stage.render({});
    check(!red(6, 5) && red(6, 6) && red(6, 7) && !red(6, 8) &&
          stage.pointInSprite(1, 6, 6), "clipped bitmap sampling");
}

void checkEnlargement() {
    // The two isolated strokes distinguish the Windows enlargement
    // from an exact rational floor at columns 205 and 410.
    MovieData movie;
    movie.stageWidth = 558;
    movie.stageHeight = 1;
    auto& item = movie.cast[1];
    item.type = CastType::Bitmap;
    auto& bm = item.bitmap;
    bm.width = 509;
    bm.height = 1;
    bm.bitDepth = 1;
    bm.pixels.assign(509, 0);
    bm.pixels[187] = bm.pixels[374] = 1;
    Stage stage;
    stage.reset(&movie);
    auto& sp = stage.sprite(1);
    sp.castId = 1;
    sp.width = 558;
    sp.height = 1;
    sp.stretch = true;
    sp.ink = 36;
    sp.foreColor = 35;
    sp.backColor = 0;
    stage.render({});
    for (int x = 0; x < stage.width(); ++x) {
        bool stroke = x == 205 || x == 206 || x == 410 || x == 411;
        check((stage.framebuffer()[x] == 0xffff0000) == stroke &&
              stage.pointInSprite(1, x, 0) == stroke, "horizontal enlargement and mouse coverage");
    }
}

void checkReducedSprites() {
    MovieData movie;
    movie.stageWidth = 8;
    movie.stageHeight = 4;
    auto& cast = movie.cast[1];
    cast.type = CastType::Bitmap;
    auto& bm = cast.bitmap;
    bm.bitDepth = 1;
    bm.width = 6;
    bm.height = 1;
    bm.pixels = {1, 0, 0, 1, 1, 1};
    bm.matteMask = bm.pixels;
    Stage stage;
    stage.reset(&movie);
    auto& sp = stage.sprite(1);
    sp.castId = 1;
    sp.stretch = true;
    sp.width = 3;
    sp.height = 1;
    sp.foreColor = 35;
    sp.backColor = 0;
    for (int ink : {8, 36}) {
        sp.ink = uint8_t(ink);
        stage.render({});
        for (int x = 0; x < 3; ++x) {
            check(stage.pointInSprite(1, x, 0) == (x == 2) &&
                  stage.framebuffer()[x] == (x == 2 ? 0xffff0000 : 0xff000000),
                  "reduced monochrome ink and target");
        }
    }
    bm.bitDepth = 8;
    bm.pixels = {0, 35, 35, 0, 11, 35};
    bm.matteMask.assign(6, 1);
    stage.render({});
    for (int x = 0; x < 3; ++x) {
        check(stage.framebuffer()[x] == 0xffff0000 && stage.pointInSprite(1, x, 0),
              "reduced color index and target");
    }
    bm.pixels = {255, 35, 35, 255, 35, 35};
    sp.ink = 33;
    stage.render({});
    check(stage.framebuffer()[0] == 0xff880000 && stage.framebuffer()[1] == 0xff880000 &&
          stage.framebuffer()[2] == 0xffff0000, "reduced additive intensity");

    // The Windows stripe chart tests white connected to the edge as
    // well as enclosed white. Saturated addition uses the color of both.
    stage.setStageColor(253);
    bm.pixels = {0, 35, 35, 0, 0, 0};
    bm.matteMask = {0, 1, 1, 0, 0, 0};
    stage.render({});
    check(stage.framebuffer()[0] == 0xffff9999 && stage.framebuffer()[1] == 0xffff9999 &&
          stage.framebuffer()[2] == 0xffffffff, "white in reduced additive pairs");
    sp.width = 6;
    stage.render({});
    check(stage.framebuffer()[0] == 0xffffffff && stage.framebuffer()[1] == 0xffff3333,
          "stretch flag preserves additive edge white at native size");
    sp.stretch = false;
    stage.render({});
    check(stage.framebuffer()[0] == 0xff222222 && stage.framebuffer()[1] == 0xffff3333,
          "exterior matte on unstretched addition");
}

void checkLoopClip() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 6;
    movie.stageColor = 255;
    movie.defaultPalette = -1;
    movie.hdTextures = true;
    auto& item = movie.cast[1];
    item.type = CastType::Bitmap;
    item.bitmap.width = item.bitmap.height = 4;
    item.bitmap.bitDepth = 8;
    for (int i = 0; i < 16; ++i) item.bitmap.pixels.push_back(uint8_t(i + 1));
    auto& loop = movie.cast[2];
    loop.type = CastType::FilmLoop;
    loop.filmLoop.left = 6;
    loop.filmLoop.top = 8;
    loop.filmLoop.right = 8;
    loop.filmLoop.bottom = 10;
    loop.filmLoop.frames.resize(1);
    auto& child = loop.filmLoop.frames[0].channels[0];
    child.castId = 1;
    child.locH = 5;
    child.locV = 7;
    child.width = child.height = 4;
    Stage stage;
    stage.reset(&movie);
    auto& parent = stage.sprite(1);
    parent.castId = 2;
    parent.locH = parent.locV = 3;
    // The child extends a source pixel past all four sides. Clipping
    // never repositions the source, even after scaling the parent.
    for (int scale : {1, 2}) {
        parent.stretch = scale == 2;
        parent.width = parent.height = 2 * scale;
        stage.render({});
        for (int y = 0; y < 6; ++y) {
            for (int x = 0; x < 6; ++x) {
                const int u = x - (3 - scale), v = y - (3 - scale);
                const bool inside = u >= 0 && v >= 0 && u < 2 * scale && v < 2 * scale;
                const int index = inside ? 6 + u / scale + 4 * (v / scale) : 255;
                const auto expected = 0xff000000u | getDirector4Palette(-1)[index];
                check(stage.framebuffer()[6 * y + x] == expected, "loop clip and sampling");
                for (int dy = 0; dy < 2; ++dy) {
                    int k = (2 * y + dy) * stage.displayWidth() + 2 * x;
                    check(stage.display()[k] == expected && stage.display()[k + 1] == expected,
                          "HD loop clip");
                }
            }
        }
    }
}

void checkLoopInk() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 4;
    movie.hdTextures = true;
    auto& item = movie.cast[1];
    item.type = CastType::Bitmap;
    item.bitmap.width = 2;
    item.bitmap.height = 1;
    item.bitmap.bitDepth = 8;
    item.bitmap.pixels = {10, 0};
    auto& loop = movie.cast[2];
    loop.type = CastType::FilmLoop;
    loop.filmLoop.frames.resize(1);
    auto& child = loop.filmLoop.frames.front().channels[0];
    child.castId = 1;
    child.ink = 36;
    child.backColor = 0;
    Stage stage;
    stage.reset(&movie);
    auto& parent = stage.sprite(1);
    parent.castId = 2;
    parent.blend = 255;
    parent.ink = 38;
    for (auto [amount, color] : std::array<std::pair<uint8_t, uint32_t>, 9>{{
            {255, 0xff000000}, {223, 0xff111111}, {191, 0xff333300},
            {159, 0xff666600}, {128, 0xff996633}, {96, 0xff999933},
            {64, 0xffcc9933}, {32, 0xffff9933}, {0, 0xffffcc33}}}) {
        child.blend = amount;
        stage.render({});
        check(stage.framebuffer()[0] == color && stage.framebuffer()[1] == 0xff000000,
              "child ink, indexed fade and transparent key");
        if (amount == 128) check(stage.display()[0] == 0xff80661a, "HD fade retains intermediate colors");
    }
}

void checkMatte(MovieData& movie) {
    auto& member = movie.cast[5];
    member.type = CastType::Bitmap;
    auto& bm = member.bitmap;
    bm.bitDepth = 1;
    bm.width = bm.height = 5;
    bm.pixels.assign(25, 0);
    bm.matteMask.assign(25, 0);
    for (int y = 1; y <= 3; ++y) {
        for (int x = 1; x <= 3; ++x) {
            bm.matteMask[5 * y + x] = 1;
            bm.pixels[5 * y + x] = (x != 2 || y != 2);
        }
    }
    Stage stage;
    stage.reset(&movie);
    auto& sp = stage.sprite(1);
    sp.castId = 5;
    sp.ink = 8;
    sp.foreColor = 11;
    sp.backColor = 1;
    stage.render({});
    auto pixel = [&](int x, int y) { return stage.framebuffer()[y * stage.width() + x]; };
    check(pixel(0, 0) == 0xff000000 && !stage.pointInSprite(1, 0, 0), "matte exterior");
    check(pixel(1, 2) == 0xffffcc00 && stage.pointInSprite(1, 1, 2), "matte foreground");
    check(pixel(2, 2) == 0xffffffcc && stage.pointInSprite(1, 2, 2), "enclosed matte background");
    auto& other = stage.sprite(2);
    other = sp;
    other.locH = 3;
    check(!stage.intersects(1, 2) && !stage.intersects(2, 1), "empty matte overlap");
    other.locH = 2;
    check(stage.intersects(1, 2) && stage.intersects(2, 1), "one opaque column intersects");
    other.visible = false;
    check(stage.intersects(1, 2) && stage.intersects(2, 1) &&
          !stage.pointInSprite(2, 3, 2) && stage.hitTest(3, 2) == 1,
          "a hidden drop zone participates in geometry but cannot take a click");
    other.locH = 3;
    check(!stage.intersects(1, 2), "hidden drop zones still respect matte boundaries");
    other.visible = true;
    other.ink = 0;
    check(stage.intersects(1, 2), "rectangular collision for a non-matte pair");
    other.ink = 8;
    stage.setSpriteRect(1, -16000, -10000, -6000, 0);
    stage.setSpriteRect(2, -10000, -10000, 0, 0);
    check(!stage.intersects(1, 2), "transparent overlap on enlarged offstage sprites");
    --other.locH;
    check(stage.intersects(1, 2) && stage.intersects(2, 1), "one destination column intersects");
    stage.setSpriteRect(1, 0, 0, 5, 5);
    other = {};
    sp.ink = 36;
    stage.render({});
    check(pixel(2, 2) == 0xff000000, "background-transparent ink omits zero bits");
}

// The Disk 5 switch and panel use saturated addition on indexed colors.
// Check every ordered pair, including the narrow red and grey ramps. An
// off-by-one in any channel can leave a color outside the system palette.
void checkIndexedAddition() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 256;
    movie.defaultPalette = -1;
    // Each row selects one background index, each column one foreground.
    Stage stage;
    stage.reset(&movie);
    for (int layer = 1; layer <= 2; ++layer) {
        auto& member = movie.cast[layer];
        member.type = CastType::Bitmap;
        auto& bitmap = member.bitmap;
        bitmap.width = bitmap.height = 256;
        bitmap.bitDepth = 8;
        bitmap.pixels.reserve(256 * 256);
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                bitmap.pixels.push_back(uint8_t(layer == 1 ? y : x));
            }
        }
        auto& sprite = stage.sprite(layer);
        sprite.castId = layer;
        sprite.ink = layer == 1 ? 0 : 33;
    }
    stage.render({});
    const auto& colors = getDirector4Palette(-1);
    check(colors.size() == 256, "system palette size");
    const auto& pixels = stage.framebuffer();
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            auto pixel = pixels[y * 256 + x];
            check(pixel == pixels[x * 256 + y], "indexed addition depends on operand order");
            check(std::find(colors.begin(), colors.end(), pixel & 0xffffffu) != colors.end(),
                  "indexed addition left the palette");
        }
    }
    // Bright red and amber over dark red, as in the open panel.
    check(pixels[35 * 256 + 218] == 0xffff0000 && pixels[16 * 256 + 218] == 0xffff9933,
          "saturated panel colors");

    // Each digest covers the RGB output for all 65,536 ordered pairs
    // from the isolated Win16 color chart, independent of our renderer.
    auto chart = [&](uint8_t ink, uint8_t blend, const char* reference) {
        stage.sprite(2).ink = ink;
        stage.sprite(2).blend = blend;
        stage.render({});
        std::vector<uint8_t> rgb;
        rgb.reserve(256 * 256 * 3);
        for (uint32_t pixel : stage.framebuffer()) {
            rgb.push_back(uint8_t(pixel >> 16));
            rgb.push_back(uint8_t(pixel >> 8));
            rgb.push_back(uint8_t(pixel));
        }
        check(computeSha1Hex(rgb.data(), rgb.size()) == reference, "Windows palette chart");
    };
    chart(2, 0, "de728ce087196c85e0e9d666e29902d009114b6a");
    chart(33, 0, "133f715e48c6dabd04e158bb02e3dffb7771c694");
    chart(35, 0, "a9d84228fe485de5a2f83160f563f45ff16c1b01");
    chart(37, 0, "842dfcea8288d85c2e8fc28613dd67f66000a8bb");
    chart(38, 0, "78412e72e0ef859c8e9cc8af6dcf882d09a15ee7");
    chart(39, 0, "46a2ce946d38b5e604e5ff0a965b155046004857");
    chart(32, 0, "9b5fda7bd544f17368f7cb71c062d151f2e3a25d");
    chart(32, 23, "9fd3caafc5f85e54f087ab363b14d39c07bd3d24");
    chart(32, 32, "87576df4851f52abfab893765ee3543a0a4b1384");
    chart(32, 34, "0e3541d9e767c86b29c884366d8b0b64dbf8dff2");
    chart(32, 128, "bfca2ffbd485fc4f5156fc466e9277ff4d6808fa");
    chart(32, 223, "ad6accee71e1a6504a0d8ff5d54bb94b91b45563");
    chart(32, 255, "db534d799af95088544bc8b1b71572b58e025e9d");
    chart(36, 128, "47dc5d968f157bdf0bb76a2705811e0bceccf49f");
    // Pairs in one row of a horizontally reduced image.
    auto& upper = movie.cast[2].bitmap;
    upper.width = 512;
    upper.pixels.clear();
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            upper.pixels.push_back(uint8_t(x));
            upper.pixels.push_back(uint8_t(y));
        }
    }
    stage.setSpriteRect(2, 0, 0, 256, 256);
    movie.cast[1].bitmap.pixels.assign(256 * 256, 255);
    chart(0, 0, "678996d0e403e78973b5c791669ac3673a82e4d5");
    chart(36, 0, "51fb6e6909b938caaa1abb392fbfa364be6249c8");
    movie.cast[1].bitmap.pixels.assign(256 * 256, 253);
    chart(33, 0, "d50a9db25223a0486febdeedda7f055a79e2aa58");
}

// The original 1-bit reverse test used two 13-row bands over a complete
// palette ramp. Mask bits, not the sprite's two tints, control reversal.
void checkMonoReverse() {
    MovieData movie;
    movie.stageWidth = 256;
    movie.stageHeight = 26;
    movie.hdTextures = true;
    movie.defaultPalette = -1;
    Stage stage;
    stage.reset(&movie);
    for (int layer = 1; layer <= 2; ++layer) {
        auto& member = movie.cast[layer];
        member.type = CastType::Bitmap;
        auto& bitmap = member.bitmap;
        bitmap.width = 256;
        bitmap.height = 26;
        bitmap.bitDepth = layer == 1 ? 8 : 1;
        for (int y = 0; y < 26; ++y) {
            for (int x = 0; x < 256; ++x) {
                bitmap.pixels.push_back(uint8_t(layer == 1 ? x : y >= 13));
            }
        }
        stage.sprite(layer).castId = layer;
    }
    const std::pair<uint8_t, uint8_t> tints[] = {
        {255, 0}, {0, 255}, {108, 0}, {215, 0}, {17, 71}, {0, 0}, {255, 255}, {9, 46}
    };
    auto& mask = stage.sprite(2);
    mask.ink = 2;
    std::vector<uint8_t> rgb;
    for (const auto& tint : tints) {
        mask.foreColor = tint.first;
        mask.backColor = tint.second;
        stage.render({});
        for (int y = 0; y < 26; ++y) {
            for (int x = 0; x < 256; ++x) {
                const auto pixel = stage.framebuffer()[y * 256 + x];
                rgb.push_back(uint8_t(pixel >> 16));
                rgb.push_back(uint8_t(pixel >> 8));
                rgb.push_back(uint8_t(pixel));
                const int start = 2 * y * stage.displayWidth() + 2 * x;
                for (int row = 0; row < 2; ++row) {
                    const int i = start + row * stage.displayWidth();
                    check(stage.display()[i] == pixel && stage.display()[i + 1] == pixel,
                          "reverse mask on 2x palette samples");
                }
            }
        }
    }
    check(computeSha1Hex(rgb.data(), rgb.size()) == "de8338f89c41756c4d4718200a21a86eb3591473",
          "Windows monochrome reverse chart");
}

void checkInks(MovieData& movie) {
    Stage stage;
    stage.reset(&movie);
    ScoreFrame frame;
    frame.channels[0] = rectangle(0, 0, 2, 1, 254); // dark grey
    frame.channels[1] = rectangle(1, 0, 1, 1, 35);  // red
    frame.channels[1].ink = 33;
    stage.applyScoreFrame(frame, true);
    stage.render({});
    check(stage.framebuffer()[0] == 0xff111111 && stage.framebuffer()[1] == 0xffff0000,
          "addPin returns to the indexed palette");
    // The sample starts at (1,1), so a sprite-relative origin would fail.
    auto checkPattern = [&](int pattern, const std::array<unsigned, 4>& rows) {
        movie.cast[1].shape.pattern = pattern;
        frame = {};
        frame.channels[0] = rectangle(1, 1, 8, 8, 0);
        stage.applyScoreFrame(frame, true);
        stage.render({});
        for (int y = 1; y <= 8; ++y) {
            unsigned row = 0;
            for (int x = 1; x <= 8; ++x) {
                row = (row << 1) | (stage.framebuffer()[y * stage.width() + x] == 0xffffffff);
            }
            check(row == rows[(y - 1) % 4], "stage-relative fill pattern");
        }
    };
    checkPattern(2, {0xff, 0xee, 0xff, 0xbb});
    checkPattern(6, {0xaa, 0x55, 0xaa, 0x55});
    checkPattern(7, {0xaa, 0xaa, 0xaa, 0xaa});
    checkPattern(20, {0xff, 0x00, 0x00, 0x00});
    checkPattern(24, {0x00, 0xff, 0x00, 0xff});
    checkPattern(45, {0xff, 0x00, 0x00, 0xff});
    checkPattern(3, {0xee, 0xbb, 0xee, 0xbb});
    frame = {};
    frame.channels[0] = rectangle(0, 0, 8, 4, 0);
    for (int lineSize : {1, 2}) {
        frame.channels[0].lineSize = lineSize;
        stage.applyScoreFrame(frame, true);
        stage.render({});
        check(stage.framebuffer()[2] == (lineSize == 1 ? 0xff000000 : 0xffffffff) &&
              stage.framebuffer()[stage.width() + 4] == 0xff000000, "stipple and outline");
    }
}

// Plain shapes from three Windows charts. The second chart
// changes stripe phase and places the large oval on a different scanline.
void checkOvalInks() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 192;
    movie.stageColor = 164;
    movie.defaultPalette = -1;
    auto& member = movie.cast[1];
    member.type = CastType::Shape;
    member.shape.shapeType = 3;
    member.shape.fill = true;
    Stage stage;
    stage.reset(&movie);
    std::vector<uint8_t> samples;
    auto sample = [&](int x, int y, int w, int h, int pattern, int line, int ink, int fore, int back) {
        member.shape.pattern = pattern;
        ScoreFrame score;
        auto& s = score.channels[0];
        s = rectangle(x, y, w, h, fore);
        s.backColor = back;
        s.lineSize = line;
        s.ink = ink;
        stage.applyScoreFrame(score, true);
        stage.render({});
        for (int row = y; row < y + h; ++row) {
            for (int col = x; col < x + w; ++col) {
                uint32_t c = stage.framebuffer()[row * stage.width() + col];
                samples.push_back(uint8_t(c >> 16));
                samples.push_back(uint8_t(c >> 8));
                samples.push_back(uint8_t(c));
            }
        }
    };
    for (int line : {2, 1}) {
        for (int ink : {0, 5, 36, 38, 2, 1}) sample(2, 2, 28, 27, 7, line, ink, 53, 0);
    }
    sample(2, 2, 181, 176, 20, 1, 36, 239, 255);
    check(computeSha1Hex(samples.data(), samples.size()) == "7bf1bb91b4100d33abcc568ee352d002f63ac7cc",
          "Windows oval fills and outlined stripes");
    samples.clear();
    for (int ink : {0, 5, 36, 38, 2}) sample(3, 2, 28, 27, 7, 2, ink, 53, 0);
    sample(2, 2, 181, 176, 1, 1, 36, 53, 0);
    sample(2, 3, 181, 176, 20, 1, 36, 239, 255);
    check(computeSha1Hex(samples.data(), samples.size()) == "5de240cb3d23aed270a23d8e15bc397fec9f1fb2",
          "Windows oval placement and solid boundary");
    member.shape.shapeType = 1;
    samples.clear();
    for (int ink : {0, 5, 36, 38, 2, 1}) sample(2, 2, 28, 27, 7, 1, ink, 53, 0);
    check(computeSha1Hex(samples.data(), samples.size()) == "74d3a57a8458a3658f027a92f2dbc1945cb56fba",
          "Windows rectangular stripe inks");
    // Unoutlined small circles exercise the general pixel-center rule
    // with an even and an odd stage origin.
    member.shape.shapeType = 3;
    samples.clear();
    sample(4, 4, 9, 9, 1, 1, 36, 53, 0);
    for (int ink : {0, 36, 2, 5}) {
        sample(4, 4, 9, 9, 3, 1, ink, 11, 0);
        sample(5, 5, 9, 9, 3, 1, ink, 11, 0);
    }
    check(computeSha1Hex(samples.data(), samples.size()) == "a00644e0f68a08a7edc131c1a2eedad5a040eeca",
          "Windows small oval placement");
}

void checkShapeEdges() {
    MovieData movie;
    movie.stageWidth = 32;
    movie.stageHeight = 24;
    auto& shape = movie.cast[1];
    shape.type = CastType::Shape;
    shape.shape.shapeType = 2;
    Stage stage;
    stage.reset(&movie);
    ScoreFrame frame;
    auto& fill = frame.channels[0];
    fill = rectangle(3, 2, 25, 18, 35);
    fill.ink = 36;
    fill.lineSize = 1;
    auto paint = [&] {
        stage.applyScoreFrame(frame, true);
        stage.render({});
    };
    auto red = [&](int x, int y) {
        return stage.framebuffer()[y * stage.width() + x] == 0xffff0000;
    };
    paint();
    check(!red(8, 2) && red(9, 2) && red(21, 2) && !red(22, 2), "rounded top");
    check(!red(5, 18) && red(6, 18) && red(24, 18) && !red(25, 18), "rounded base");
    check(red(3, 10) && red(26, 10) && !red(27, 10) && !red(10, 19), "round rectangle edges");
    fill.locH = -2;
    fill.locV = -3;
    paint();
    check(red(0, 0) && !red(0, 13) && red(1, 13), "clipped corners keep their phase");

    shape.shape.shapeType = 4;
    shape.shape.lineDirection = 6;
    fill = rectangle(8, 5, 1, 11, 35);
    fill.ink = 36;
    fill.lineSize = 2;
    paint();
    check(red(8, 5) && red(8, 15) && !red(8, 16) && !red(9, 5), "vertical cursor endpoints");
    fill.width = 11;
    fill.height = 1;
    paint();
    check(red(8, 5) && red(18, 5) && !red(19, 5) && !red(8, 6), "horizontal cursor endpoints");
    fill.height = 9;
    fill.backColor = fill.foreColor;
    paint();
    check(std::all_of(stage.framebuffer().begin(), stage.framebuffer().end(),
                      [](uint32_t p) { return p == 0xff000000; }), "background-transparent line");
}

void checkCollapsedField() {
    MovieData movie;
    movie.stageWidth = 24;
    movie.stageHeight = 14;
    movie.hdTextures = true;
    auto& field = movie.cast[1];
    field.type = CastType::Text;
    field.slot = 1;
    field.text.width = 20;
    field.text.height = 12;
    field.text.text = "X";

    Stage stage;
    stage.reset(&movie);
    stage.render({});
    const auto blank = stage.framebuffer();
    const auto blankHD = stage.display();
    ScoreFrame frame;
    auto& text = frame.channels[0];
    text = rectangle(1, 1, 20, 12, 0);
    text.spriteType = 1;
    text.ink = 36;
    text.foreColor = movie.stageColor == 0 ? 255 : 0;
    stage.applyScoreFrame(frame, true);
    stage.render({});
    check(stage.framebuffer() != blank && stage.display() != blankHD, "visible text field was lost");
    // The score can collapse a populated field to one pixel wide and no height.
    for (auto size : {std::pair{1, 0}, std::pair{0, 12}}) {
        text.width = size.first;
        text.height = size.second;
        stage.applyScoreFrame(frame, true);
        stage.render({{1, "Y"}});
        check(stage.spriteRect(1).empty() && stage.framebuffer() == blank && stage.display() == blankHD,
              "collapsed field drew outside its empty bounds");
    }
}

void checkRedraws(MovieData& movie) {
    auto& field = movie.cast[3];
    field.type = CastType::Text;
    field.slot = 3;
    Stage cached, full;
    cached.reset(&movie);
    full.reset(&movie);
    std::unordered_map<int, std::string> fields{{3, "A"}};
    ScoreFrame frame;
    frame.channels[0] = rectangle(-2, 1, 16, 10, 0);
    frame.channels[1] = rectangle(0, 0, 16, 12, 35);
    frame.channels[1].castId = 3;
    frame.channels[2] = rectangle(0, 5, 4, 4, 16);
    for (auto* st : {&cached, &full}) st->applyScoreFrame(frame, true);
    for (int n = 0; n < 36; ++n) {
        if (n == 5) fields[3] = "B";
        for (auto* st : {&cached, &full}) {
            if (n != 3) st->sprite(3).locH = n % 17 - 2;
            if (n == 9) st->sprite(1).visible = false;
            if (n == 13) st->setStageColor(28);
            if (n == 17) st->setPalette(-7);
            st->sprite(3).trails = n >= 20 && n < 25;
            if (n == 30) st->reset(&movie);
        }
        cached.render(fields, n != 28);
        full.render(fields);
        check(cached.framebuffer() == full.framebuffer(), "reused layers diverged from a full redraw");
    }
}

void checkPageMarkers() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 16;
    movie.scoreFrames.resize(16);
    movie.labels = {{2, "first"}, {7, "second"}, {12, "third"}};
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    auto jump = [&](const char* direction) {
        engine.callExt("go", {LVal::makeSymbol(direction)}, false);
    };
    jump("next");
    check(engine.currentFrame() == 2, "next before the first marker");
    jump("next");
    engine.stepFrame(engine.framePeriodMs());
    engine.stepFrame(engine.framePeriodMs());
    check(engine.currentFrame() == 9, "enter the middle of a page");
    jump("previous");
    check(engine.currentFrame() == 2, "previous leaves the current page even between labels");
    jump("previous");
    check(engine.currentFrame() == 2, "previous stops at the first page");
    jump("next");
    jump("next");
    jump("previous");
    check(engine.currentFrame() == 7, "previous from a labeled frame");
    engine.stepFrame(engine.framePeriodMs());
    jump("loop");
    check(engine.currentFrame() == 7, "loop restarts the current page");
}

void checkScriptedMovement() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 24;
    movie.cast[1].type = CastType::Shape;
    movie.scoreFrames.resize(1);
    auto& channels = movie.scoreFrames[0].channels;
    channels[0] = rectangle(3, 4, 10, 8, 0);
    channels[1] = rectangle(5, 5, 3, 3, 0);
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    auto& stage = engine.stage();
    stage.sprite(1).visible = false;
    const auto& marker = stage.sprite(2);
    auto set = [&](int field, int value) {
        engine.setTheEntity(6, field, LVal::makeInt(2), LVal::makeInt(value));
    };
    set(5, 1);
    set(13, 20);
    set(14, -3);
    check(marker.locH == 13 && marker.locV == 4, "scripted motion obeys the constraint edges");
    set(13, -100);
    set(14, 35);
    check(marker.locH == 3 && marker.locV == 12, "constraints bound the anchor, including the far edge");
    set(5, 3);
    set(13, -4);
    set(14, 28);
    check(marker.locH == -4 && marker.locV == 28, "a missing constraint permits offstage motion");
}

void checkTimeoutClock() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 16;
    movie.scoreFrames.resize(8);
    movie.labels = {{6, "expired"}};
    movie.scoreFrames[5].tempo = 128;
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    auto elapsed = [&] { return engine.getTheEntity(7, 32, {}).toInt(); };
    engine.setTheEntity(7, 31, {}, LVal::makeInt(60));
    engine.setTheEntity(0, 5, {}, LVal::makeString("go to \"expired\""));
    engine.stepFrame(750);
    engine.onMouseDown(4, 4);
    engine.onMouseUp(4, 4);
    check(elapsed() == 45 && engine.getTheEntity(7, 19, {}).toInt() == 0,
          "a click updates the last input without resetting the script countdown");
    engine.stepFrame(250);
    check(engine.currentFrame() == 6 && elapsed() == 0, "timeout jumps to its label and rearms");
    engine.setTheEntity(7, 32, {}, LVal::makeInt(30));
    check(elapsed() == 30 && engine.getTheEntity(7, 19, {}).toInt() == 15,
          "script can set timeOutLapsed independently of the last click");
}

void checkCastSelection() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 16;
    for (int i : {1, 2, 3}) movie.cast[i].type = CastType::Shape;
    movie.scoreFrames.resize(5);
    for (auto& frame : movie.scoreFrames) frame.channels[0] = rectangle(2, 2, 5, 4, 0);
    movie.scoreFrames[1].channels[0].ink = 36;
    movie.scoreFrames[1].channels[0].locH = 8;
    movie.scoreFrames[2].channels[0].castId = 3;
    movie.scoreFrames[3].channels[0].castId = 3;
    movie.scoreFrames[4].channels[0] = {};
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    auto& stage = engine.stage();
    auto& sprite = stage.sprite(1);
    auto select = [&] { engine.setTheEntity(6, 4, LVal::makeInt(1), LVal::makeInt(2)); };
    auto step = [&] { engine.stepFrame(engine.framePeriodMs()); };
    select();
    step();
    check(sprite.castId == 2 && sprite.ink == 36 && sprite.locH == 8 && !sprite.puppet,
          "scripted selection survives score motion and ink changes within a cast span");
    step();
    check(sprite.castId == 3, "a new score member ends the previous selection");
    stage.setPuppet(1, true);
    select();
    stage.setPuppet(1, false);
    step();
    check(sprite.castId == 3, "releasing a puppet restores the score on the next frame");
    select();
    step();
    check(!sprite.castId && !sprite.spriteType, "a blank channel retires the selection");
}

void checkPuppetScript() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 16;
    movie.cast[1].type = CastType::Shape;
    movie.cast[2].type = CastType::Script;
    movie.cast[2].scriptId = 1;
    auto& script = movie.scripts[1];
    script.scriptId = 1;
    script.castSlot = 2;
    script.handlers.emplace_back().lowerName = "mousedown";
    movie.scoreFrames.resize(3);
    // A script keeps a collected object in place. The next section of
    // the score supplies a new mouse handler, then drops it again.
    for (auto& frame : movie.scoreFrames) {
        frame.channels[0] = rectangle(1, 1, 3, 3, 0);
        frame.channels[1] = rectangle(6, 6, 6, 6, 0);
    }
    movie.scoreFrames[1].channels[0].scriptId = 2;
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    auto& stage = engine.stage();
    stage.setPuppet(1, true);
    stage.setSpriteRect(1, 7, 7, 10, 10);
    engine.stepFrame(engine.framePeriodMs());
    engine.onMouseDown(8, 8);
    check(engine.clickOn() == 1 && engine.totalHandlersExecuted() == 1,
          "puppet uses the current score script through a decorative overlay");
    engine.onMouseUp(8, 8);
    engine.stepFrame(engine.framePeriodMs());
    engine.onMouseDown(8, 8);
    check(stage.pointInSprite(1, 8, 8) && stage.sprite(1).puppet &&
          engine.clickOn() == 2 && engine.totalHandlersExecuted() == 1,
          "retiring the score script preserves the puppet's geometry");
}

void checkOverlappingButtons() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 16;
    movie.cast[1].type = CastType::Shape;
    movie.cast[2].type = CastType::Bitmap;
    auto& bm = movie.cast[2].bitmap;
    bm.width = bm.height = 5;
    bm.regX = bm.regY = 0;
    bm.bitDepth = 8;
    bm.pixels.assign(25, 0);
    bm.pixels[12] = 35;
    bm.matteMask.assign(25, 0);
    bm.matteMask[12] = 1;
    movie.cast[3].type = CastType::Script;
    movie.cast[3].scriptId = 1;
    auto& script = movie.scripts[1];
    script.scriptId = 1;
    script.castSlot = 3;
    script.handlers.emplace_back().lowerName = "mousedown";
    movie.scoreFrames.resize(1);
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    auto& stage = engine.stage();
    for (int i : {1, 2}) {
        auto& sp = stage.sprite(i);
        sp.visible = true;
        sp.castId = i;
        sp.scriptId = 3;
        sp.backColor = 0;
        stage.setSpriteRect(i, i, i, i + 5, i + 5);
    }
    auto& front = stage.sprite(2);
    auto press = [&](int x, int y) {
        engine.onMouseDown(x, y);
        const int target = engine.clickOn();
        engine.onMouseUp(x, y);
        return target;
    };
    front.ink = 36;
    check(!stage.pointInSprite(2, 3, 3) && stage.hitTest(3, 3) == 1,
          "transparent pixels still reveal the sprite below");
    check(press(3, 3) == 2 && press(1, 1) == 1,
          "background-transparent button accepts its entire rectangle");
    front.ink = 8;
    check(press(3, 3) == 1 && press(4, 4) == 2,
          "matte button only accepts its opaque area");
    front.ink = 36;
    front.visible = false;
    check(press(3, 3) == 1, "hidden button cannot intercept a click");
    front.visible = true;
    front.scriptId = 0;
    check(press(4, 4) == 1, "decoration cannot intercept a lower button");
}

void checkHiddenHotspot() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 16;
    movie.cast[1].type = CastType::Shape;
    movie.scoreFrames.resize(1);
    movie.scoreFrames[0].channels[0] = rectangle(2, 2, 10, 10, 0);
    movie.scoreFrames[0].channels[1] = rectangle(4, 5, 4, 3, 0);
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    engine.stage().sprite(2).visible = false;
    auto over = [&](int channel) {
        return engine.callExt("rollOver", {LVal::makeInt(channel)}, true).toBool();
    };
    engine.onMouseMove(4, 5);
    check(over(2) && !over(3) && !over(-1) && !over(49),
          "rollOver(channel) finds hidden geometry and rejects missing channels");
    check(engine.callExt("rollOver", {}, true).toInt() == 1,
          "rollOver() still returns the visible sprite under the pointer");
    engine.onMouseMove(8, 6);
    check(!over(2), "rollOver respects the hotspot's right edge");
}

void checkCancelledDrag() {
    MovieData movie;
    movie.stageWidth = 16;
    movie.stageHeight = 12;
    movie.cast[1].type = CastType::Shape;
    movie.scoreFrames.resize(1);
    auto& button = movie.scoreFrames[0].channels[0];
    button = rectangle(3, 3, 6, 6, 0);
    button.moveable = true;
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();
    engine.onMouseDown(4, 4, true);
    engine.onMouseMove(5, 6);
    check(engine.mouseDown() && engine.clickOn() == 1 && engine.stage().sprite(1).locH == 4,
          "press acquires a moveable sprite");
    engine.cancelMouse();
    engine.onMouseMove(9, 7);
    check(!engine.mouseDown() && !engine.clickOn() && engine.stage().sprite(1).locH == 4,
          "cancel releases the pointer and stops dragging");
}

// Input is always a verified local copy. Compare the *inside* of the
// moving panel during the release handler, before any new score step.
// The original moves the target differently on successive runs. Compare
// its silhouette in target coordinates, then exercise the constraint long
// enough to catch cumulative drift when no one clicks.
void checkTarget(DirectorEngine& engine) {
    const auto& stage = engine.stage();
    bool left = false, right = false, bottom = false;
    for (int tick = 1; tick <= 720; ++tick) {
        engine.stepFrame(engine.framePeriodMs());
        if (tick < 14) continue;
        const auto& target = stage.sprite(3);
        const auto box = stage.spriteRect(2);
        check(target.castId == 149 && target.locH >= box.left && target.locH <= box.right &&
              target.locV >= box.top && target.locV <= box.bottom, "target escaped the radar");
        left |= target.locH == box.left;
        right |= target.locH == box.right;
        bottom |= target.locV == box.bottom;
        if (tick != 122) continue;
        const auto rect = stage.spriteRect(3);
        check(rect.width() == 42 && rect.height() == 31 && rect.left >= 0 && rect.top >= 0 &&
              rect.right <= stage.width() && rect.bottom <= stage.height(), "target bounds");
        std::vector<uint8_t> mask;
        for (int y = rect.top; y < rect.bottom; ++y) {
            for (int x = rect.left; x < rect.right; ++x) {
                mask.push_back(stage.framebuffer()[y * stage.width() + x] == 0xffee0000);
            }
        }
        // Win16 at 6,648 ms, [89,131) by [165,196).
        check(std::count(mask.begin(), mask.end(), 1) == 722 &&
              computeSha1Hex(mask.data(), mask.size()) == "d8663aa7e38f199a9ef8cc60dc531370967116af",
              "target mask differs from Windows");
    }
    check(left && right && bottom, "target did not exercise the radar limits");
}

// See docs/windows-reference.md for how the original samples were aligned.
void checkPanel(DirectorEngine& engine) {
    // Skip the unrelated lamp and note. The note spends one tick inside
    // its press handler, so the green press occurs one tick earlier here.
    for (int tick = 1; tick <= 163; ++tick) {
        if (tick == 16 || tick == 28 || tick == 40) {
            check(engine.waitingForInput(), "missing opening card");
            engine.onMouseDown(320, 240);
            engine.onMouseUp(320, 240);
        }
        if (tick == 162) engine.onMouseMove(237, 357);
        if (tick == 163) engine.onMouseDown(237, 357);
        engine.stepFrame(engine.framePeriodMs());
    }
    check(engine.clickOn() == 8, "green control not selected");

    // The original player was sampled asynchronously. Each of the 51
    // consecutive samples mapped uniquely to one native redraw in order.
    constexpr int observed[] = {
        1, 3, 6, 8, 10, 12, 15, 16, 19, 22, 25, 27, 30, 32, 34, 36, 39,
        40, 42, 45, 47, 48, 49, 51, 52, 54, 56, 57, 58, 59, 60, 61, 62, 63,
        64, 65, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 80, 81, 82
    };
    const Stage& stage = engine.stage();
    std::vector<uint8_t> rgb;
    rgb.reserve(std::size(observed) * 242 * 108 * 3);
    int updates = 0;
    size_t next = 0;
    engine.setPumpCallback([&](bool present) {
        if (!present) return;
        ++updates;
        if (next == std::size(observed) || updates != observed[next]) return;
        ++next;
        for (int y = 371; y < 479; ++y) {
            for (int x = 397; x < 639; ++x) {
                uint32_t pixel = stage.framebuffer()[y * 640 + x];
                rgb.push_back(uint8_t(pixel >> 16));
                rgb.push_back(uint8_t(pixel >> 8));
                rgb.push_back(uint8_t(pixel));
            }
        }
    });
    // Use the graphical player's synchronous presentation path with an
    // in-memory observer. No window, audio device or capture files are needed.
    engine.setHeadless(false);
    engine.onMouseUp(237, 357);
    engine.setPumpCallback({});
    check(updates == 82 && next == std::size(observed), "panel redraw count");
    check(computeSha1Hex(rgb.data(), rgb.size()) == "50e08cd35a167fdcecaa15dc97fa2f365e03b1b8",
          "panel motion differs from Windows reference samples");
}

// A viewer polls the button inside a frame script. The GUI must keep
// showing new orientations and servicing a release before that script exits.
void checkRotation(DirectorEngine& engine) {
    // Enter directly from the opening menu, without the unrelated gallery.
    for (int tick = 1; tick < 70; ++tick) {
        if (tick == 2) engine.onMouseMove(606, 179);
        if (tick == 55) {
            engine.onMouseDown(580, 263);
            engine.onMouseUp(580, 263);
        }
        if (tick == 66) engine.onMouseMove(160, 390);
        engine.stepFrame(engine.framePeriodMs());
    }
    check(engine.currentFrame() == 78, "aircraft viewer did not open");

    // Disk 8 at 24,970 and 25,224 ms, Disk 9 at 24,461 and 24,608 ms.
    const bool alien = engine.movie()->diskNumber == 8;
    const Stage& stage = engine.stage();
    std::vector<uint8_t> rgb;
    rgb.reserve(2 * 638 * 478 * 3);
    int views = 0, idlePolls = 0;
    engine.setPumpCallback([&](bool present) {
        if (!present) {
            check(++idlePolls < 2000, "viewer waiting without a redraw");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return;
        }
        const int frame = engine.currentFrame();
        ++views;
        check(engine.mouseDown() && frame == 78 + 16 * views, "held turn skipped a view");
        if (frame == (alien ? 174 : 190) || frame == 206) {
            for (int y = 1; y < 479; ++y) {
                for (int x = 1; x < 639; ++x) {
                    const uint32_t pixel = stage.framebuffer()[y * 640 + x];
                    rgb.push_back(uint8_t(pixel >> 16));
                    rgb.push_back(uint8_t(pixel >> 8));
                    rgb.push_back(uint8_t(pixel));
                }
            }
        }
        if (views == 8) engine.onMouseUp(160, 390);
    });
    engine.setHeadless(false);
    engine.onMouseDown(160, 390);
    engine.stepFrame(engine.framePeriodMs());
    engine.setPumpCallback({});
    check(views == 8 && !engine.mouseDown() && engine.clickOn() == 24,
          "viewer did not respond to a held press and release");
    check(computeSha1Hex(rgb.data(), rgb.size()) ==
          (alien ? "76f768caba3acadb7f7eeab8431738ef855503eb" : "1e6737a122b8274d73f90c09925bf3f9bf8c59ca"),
          "held aircraft rotation differs from Windows");

    // A focus change cancels the hold without delivering a release action.
    int cancelledAt = 0;
    engine.setPumpCallback([&](bool present) {
        if (!present) {
            check(++idlePolls < 2000, "viewer waiting without a redraw");
            return;
        }
        cancelledAt = engine.currentFrame();
        engine.cancelMouse();
    });
    engine.onMouseDown(280, 277);
    engine.stepFrame(engine.framePeriodMs());
    engine.setPumpCallback({});
    engine.stepFrame(engine.framePeriodMs());
    check(!engine.mouseDown() && !engine.clickOn() && cancelledAt == 207 && engine.currentFrame() == 207,
          "cancelled viewer turn continued after focus loss");
}

// The beam on Disk 10 is shown and removed before the next score step.
// The two beam colors can be checked independently of the aircraft behind it.
void checkBeam(DirectorEngine& engine) {
    for (int tick = 1; tick <= 259; ++tick) {
        if (tick <= 40 && tick % 10 == 0) {
            check(engine.waitingForInput(), "missing flight card");
            engine.onMouseDown(320, 240);
            engine.onMouseUp(320, 240);
        }
        engine.stepFrame(engine.framePeriodMs());
    }
    check(engine.currentFrame() == 206, "flight alignment");
    check(engine.stage().sprite(46).castId == 90, "unexpected damage before flight input");
    engine.onMouseMove(399, 85);
    int updates = 0;
    engine.setPumpCallback([&](bool present) {
        if (!present) return;
        ++updates;
        std::vector<uint8_t> mask;
        for (int y = 73; y < 314; ++y) {
            for (int x = 308; x < 328; ++x) {
                const auto pixel = engine.stage().framebuffer()[y * 640 + x];
                mask.push_back(pixel == 0xffffcc00 ? 1 : pixel == 0xffffffcc ? 2 : 0);
            }
        }
        if (updates == 1) {
            // There is a short pre-impact image before the sampled hit.
            check(std::count(mask.begin(), mask.end(), 2) == 465, "missing enclosed beam background");
            return;
        }
        if (updates <= 4) {
            check(computeSha1Hex(mask.data(), mask.size()) == "b2f890b80d2d47c8b0a8f1866a090dbf2ea6d205",
                  "beam color masks differ from Windows samples");
        } else {
            check(std::all_of(mask.begin(), mask.end(), [](uint8_t value) { return value == 0; }),
                  "beam still visible after redraw");
        }
        // The Windows player showed three hit states, then a clear stage.
        // Hash the entire interior including the meter and the other craft.
        constexpr const char* frames[] = {
            "3e9f0c7157558441d8acc30c284c7b9dc5915a0c",
            "19047a1d6f5e5a10994bec993152401199ac82ea",
            "126c75156e826d10675475d33b03be992fc7fa51",
            "57342e2c124ff93b1a669172818bf98cf5ae6718"
        };
        std::vector<uint8_t> rgb;
        rgb.reserve(638 * 478 * 3);
        for (int y = 1; y < 479; ++y) {
            for (int x = 1; x < 639; ++x) {
                uint32_t pixel = engine.stage().framebuffer()[y * 640 + x];
                rgb.push_back(uint8_t(pixel >> 16));
                rgb.push_back(uint8_t(pixel >> 8));
                rgb.push_back(uint8_t(pixel));
            }
        }
        check(computeSha1Hex(rgb.data(), rgb.size()) == frames[std::min(updates - 2, 3)],
              "interior differs during hit sequence");
    });
    engine.setHeadless(false);
    engine.onMouseDown(399, 85);
    engine.setPumpCallback({});
    check(engine.clickOn() == 4 && updates == 6, "unexpected beam redraw count or control");
    engine.onMouseUp(399, 85);
}

void checkReference(const std::string& path) {
    MovieData movie;
    std::string error;
    check(loadDirector4Projector(path, movie, error), "could not load projector");
    const auto* info = findDiskByNumber(movie.diskNumber);
    check(info && movie.sha1Hex == info->sha1Hex, "expected a cataloged projector");
    check(movie.stageWidth == 640 && movie.stageHeight == 480, "unexpected stage dimensions");
    DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.rng().setSeed(0x1D401996u);
    engine.startMovie();
    if (movie.diskNumber == 1) checkTarget(engine);
    else if (movie.diskNumber == 5) checkPanel(engine);
    else if (movie.diskNumber == 8 || movie.diskNumber == 9) checkRotation(engine);
    else if (movie.diskNumber == 10) checkBeam(engine);
    else check(false, "expected Disk 1, 5, 8, 9 or 10");
    check(engine.totalHandlersExecuted() > 0, "no interactive handlers ran");
#ifdef ID4_STATIC_RECOMP
    check(engine.isUsingStaticRecomp() && engine.totalStaticCalls() == engine.totalHandlersExecuted(),
          "expected every handler to use the matching compiled scripts");
#else
    check(!engine.isUsingStaticRecomp() && engine.totalStaticCalls() == 0,
          "expected the interpreter");
#endif
}
} // namespace

int main(int argc, char** argv) {
    id4::MovieData movie;
    movie.stageWidth = 16;
    movie.stageHeight = 12;
    movie.cast[1].type = id4::CastType::Shape;
    checkLights(movie);
    checkScaling(movie);
    checkEnlargement();
    checkReducedSprites();
    checkLoopInk();
    checkLoopClip();
    checkMatte(movie);
    checkIndexedAddition();
    checkMonoReverse();
    checkInks(movie);
    checkShapeEdges();
    checkOvalInks();
    checkCollapsedField();
    checkRedraws(movie);
    checkPageMarkers();
    checkScriptedMovement();
    checkTimeoutClock();
    checkCastSelection();
    checkPuppetScript();
    checkOverlappingButtons();
    checkHiddenHotspot();
    checkCancelledDrag();
    if (argc == 2) checkReference(argv[1]);
    else check(argc == 1, "usage: stage_test [Disk 1, 5, 8, 9 or 10 projector]");
}
