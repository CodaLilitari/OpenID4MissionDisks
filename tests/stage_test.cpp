// Synthetic checks by default. Pass a cataloged Disk 5 or 10 for an optional
// in-memory comparison against the original panel or beam sequence.
#include "launcher/disk_catalog.hpp"
#include "runtime/director_engine.hpp"
#include "runtime/stage.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <string>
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
    other.locH = 3;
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
    checkPattern(20, {0xff, 0x00, 0x00, 0x00});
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
    if (movie.diskNumber == 5) checkPanel(engine);
    else if (movie.diskNumber == 10) checkBeam(engine);
    else check(false, "expected Disk 5 or 10");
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
    checkReducedSprites();
    checkLoopInk();
    checkMatte(movie);
    checkIndexedAddition();
    checkInks(movie);
    checkShapeEdges();
    checkRedraws(movie);
    checkCancelledDrag();
    if (argc == 2) checkReference(argv[1]);
    else check(argc == 1, "usage: stage_test [Disk 5 or 10 projector]");
}
