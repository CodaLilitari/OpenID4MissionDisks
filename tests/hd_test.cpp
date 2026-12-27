#include "runtime/enhancements.hpp"
#include "runtime/audio_mixer.hpp"
#include "runtime/stage.hpp"
#include "platform/viewport.hpp"
#include "platform/hub_controls.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace id4;

namespace {

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void testAudio() {
    SoundData source;
    check(upscaleAudio(source).empty(), "empty sound");
    source.samples = {17000};
    check(hdFrames(source) == 4 && upscaleAudio(source).size() == 4, "short clip");
    for (int rate : {11025, 11127, 22050, 22254, 22255}) {
        // One second with an integer number of cycles and a +0.25 DC bias.
        source.sampleRate = rate;
        source.looping = true;
        source.samples.resize(rate);
        const double turn = 2.0 * std::numbers::pi;
        for (int i = 0; i < rate; ++i)
            source.samples[i] = int16_t(std::lround(8192 + 15000 * std::sin(turn * 3800 * i / rate)));
        const auto original = source.samples;
        const auto hd = upscaleAudio(source);
        check(hd.size() == kHdRate && source.samples == original, "clip length or source mutation");
        check(hd == upscaleAudio(source), "non-reproducible processing");
        double error = 0;
        for (int i = 0; i < kHdRate; ++i) {
            double delta = hd[i] - 15000 * std::sin(turn * 3800 * i / kHdRate);
            error += delta * delta;
        }
        check(std::sqrt(error / kHdRate) < 12, "DC, pitch, loop seam or image rejection");
    }
    source.looping = false;
    source.samples.assign(2001, 0);
    for (int16_t x : upscaleAudio(source)) check(x == 0, "silence");
    source.samples.assign(2001, 28000);
    for (int16_t x : upscaleAudio(source)) check(x == 0, "constant DC should be silent");
    source.samples[1000] = -32768;
    const auto hit = upscaleAudio(source);
    check(hit.front() == 0 && hit.back() == 0, "one-shot endpoints");
    for (int16_t x : hit) check(std::abs(int(x)) <= 31500, "peak protection");
    auto peak = std::min_element(hit.begin(), hit.end()) - hit.begin();
    check(std::abs(peak - 1000.0 * kHdRate / source.sampleRate) <= 1, "transient shifted");
}

void testMixer() {
    SoundData clip;
    clip.sampleRate = 11025;
    clip.samples.assign(11025, -500);
    clip.hdSamples.assign(kHdRate, 20000);
    AudioMixer orig, hd(true);
    check(orig.outputRate() == 44100 && hd.outputRate() == 48000, "output rates");
    orig.play(1, 7, clip);
    hd.play(1, 7, clip);
    int16_t pair[2];
    orig.mixStereo(pair, 1);
    check(pair[0] == -500 && pair[1] == -500, "original PCM changed");
    hd.mixStereo(pair, 1);
    check(pair[0] == 20000 && pair[1] == 20000, "48 kHz clip not selected");
    hd.play(2, 8, clip, true);
    hd.mixStereo(pair, 1);
    check(pair[0] > 30000 && pair[0] < 32767, "two-channel overload protection");
    hd.setChannelVolume(1, 0);
    hd.mixStereo(pair, 1);
    check(pair[0] == 20000, "channel gain");
    hd.setSoundLevel(0);
    hd.playBeep();
    hd.mixStereo(pair, 1);
    check(!pair[0] && !pair[1], "master mute");
    hd.reset();
    check(hd.outputRate() == kHdRate && !hd.isBusy(2), "reset and rate");
    hd.play(2, 8, clip, true);
    hd.play(1, 7, clip);
    hd.advanceHeadless(999);
    check(hd.isBusy(1), "ended early");
    hd.advanceHeadless(2);
    check(!hd.isBusy(1) && hd.activeCastId(2) == 8, "duration and looping");
    hd.fadeOut(2, 6);
    std::vector<int16_t> out(2 * 4810);
    hd.mixStereo(out.data(), out.size() / 2);
    check(!hd.isBusy(2) && out.front() > 19000 && out[4800] > 9900 &&
          out[4800] < 10100 && out.back() == 0, "fade time changed");
}

void testStage() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 8;
    auto& cm = movie.cast[1];
    cm.type = CastType::Bitmap;
    auto& b = cm.bitmap;
    b.width = b.height = 2;
    b.pixels = {0, 255, 255, 255};
    b.matteMask = {0, 1, 1, 1};
    movie.stageColor = 0;
    std::string error;
    check(prepareMedia(movie, {true, false, {}}, error), "prepare HD stage");
    check(b.hdPixels.size() == 16, "dimension");
    for (int i = 0; i < 16; ++i) b.hdPixels[i] = 0xAA3300 + i;
    Stage st;
    st.reset(&movie);
    auto& sprite = st.sprite(1);
    sprite.castId = 1;
    sprite.ink = 8;
    st.render({}, true);
    const auto reference = st.framebufferCrc32();
    check(st.displayWidth() == 16 && st.displayHeight() == 16 && st.display().size() == 256, "HD stage");
    check(st.display()[0] == 0xFFFFFFFF && st.framebuffer()[0] == 0xFFFFFFFF &&
          st.display()[2] == 0xFFAA3302 && st.display()[19] == 0xFFAA3307 &&
          st.framebuffer()[1] == 0xFF000000, "replacement, matte, subpixels");
    check(!st.pointInSprite(1, 0, 0) && st.pointInSprite(1, 1, 0), "matte targeting");
    auto& top = st.sprite(2);
    top = sprite;
    top.locH = 4;
    st.render({}, true);
    top.locH = 5;
    st.render({}, true);
    check(st.display()[2] == 0xFFAA3302 && st.display()[10] == 0xFFFFFFFF &&
          st.display()[12] == 0xFFAA3302, "HD cache moved stale pixels");
    top.trails = true;
    st.render({});
    top.locH = 1;
    st.render({});
    check(st.display()[12] == 0xFFAA3302 && st.display()[4] == 0xFFAA3302, "HD trails");
    top = {};
    st.setPalette(-7);
    st.render({});
    check(st.display()[2] == st.framebuffer()[1], "baked replacement on changed palette");
    st.setPalette(-1);
    st.render({});
    check(st.framebufferCrc32() == reference, "HD changed logical stage");
    // Stretching a two-colour pair must not repeat a fine stripe across
    // the enlarged cell. Mask and hit testing still use logical samples.
    sprite.stretch = true;
    sprite.width = sprite.height = 4;
    st.render({});
    check(st.display()[4] == 0xFFAA3302 && st.display()[5] == 0xFFAA3302 &&
          st.display()[6] == 0xFFAA3303 && st.display()[7] == 0xFFAA3303 &&
          st.display()[20] == 0xFFAA3302 && st.display()[36] == 0xFFAA3306 &&
          !st.pointInSprite(1, 1, 1) && st.pointInSprite(1, 2, 1), "stretched subpixels");
    movie.hdTextures = false;
    st.reset(&movie);
    st.sprite(1).castId = 1;
    st.sprite(1).ink = 8;
    st.render({});
    check(st.displayWidth() == 8 && &st.display() == &st.framebuffer() &&
          st.framebufferCrc32() == reference, "classic reset");
}

void testReducedTexture() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 4;
    movie.stageColor = 255;
    movie.hdTextures = true;
    auto& cast = movie.cast[1];
    cast.type = CastType::Bitmap;
    auto& b = cast.bitmap;
    b.bitDepth = 8;
    b.width = 4;
    b.height = 1;
    b.pixels = {255, 35, 35, 255};
    b.hdPixels = {0x000000, 0x000008, 0x002000, 0x004000, 0xe00000, 0x200000, 0x030303, 0x040404,
                  0x0e0e0e, 0x101010, 0x000020, 0x000060, 0x003000, 0x005000, 0xa00000, 0x000000};
    Stage st;
    st.reset(&movie);
    auto& sprite = st.sprite(1);
    sprite.castId = 1;
    sprite.ink = 33;
    st.setSpriteRect(1, 0, 0, 2, 1);
    st.render({});
    const auto& pixels = st.display();
    check(pixels[0] == 0xff000004 && pixels[1] == 0xff003000 &&
          pixels[2] == 0xff800000 && pixels[3] == 0xff030303 &&
          pixels[8] == 0xff0f0f0f && pixels[9] == 0xff000040 &&
          pixels[10] == 0xff004000 && pixels[11] == 0xff500000, "reduced HD texel footprints");
    check(st.framebuffer()[0] == 0xff880000 && st.framebuffer()[1] == 0xff880000,
          "replacement changed reduced logical pixels");
}

void testShade() {
    MovieData movie;
    movie.stageWidth = movie.stageHeight = 8;
    movie.stageColor = 0;
    movie.hdTextures = true;
    auto& cm = movie.cast[1];
    cm.type = CastType::Shape;
    cm.shape.shapeType = 1;
    cm.shape.fill = true;
    cm.shape.pattern = 3;
    Stage st;
    st.reset(&movie);
    auto& sp = st.sprite(1);
    sp.castId = 1;
    sp.ink = 36;
    sp.foreColor = 255;
    sp.backColor = 0;
    sp.width = sp.height = 8;
    st.render({});
    check(std::count(st.framebuffer().begin(), st.framebuffer().end(), 0xFF000000u) == 48,
          "Director stipple changed");
    check(std::count(st.display().begin(), st.display().end(), 0xFF898989u) == 256, "linear light");
    cm.shape.pattern = 20;
    st.render({});
    check(st.display().front() == 0xFFFFFFFF && st.display()[32] == 0xFF000000, "stripe preservation");
}

void testTexture() {
    BitmapData bm;
    bm.width = bm.height = 6;
    for (int i = 0; i < 36; ++i) bm.pixels.push_back(1 + (i % 2 + i / 6) % 2);
    auto pixels = upscaleTexture(bm, -1);
    check(pixels.size() == 144 && pixels[52] == pixels[54] && pixels[52] == pixels[64],
          "adjacent palette dither");
    bm.bitDepth = 1;
    check(upscaleTexture(bm, -1).empty(), "monochrome recolouring");
}

void testView() {
    Enhancements hd;
    check(hub::toggle(hd, hub::settingAt(325, 388)) && hd.textures && !hd.audio, "hub picture");
    check(hub::toggle(hd, hub::settingAt(619, 441)) && hd.textures && hd.audio, "hub sound");
    check(!hub::toggle(hd, hub::settingAt(472, 421)) && !hub::toggle(hd, hub::settingAt(340, 442)),
          "hub gap or margin");
    AudioMixer mixer;
    mixer.selectOutput(hd.audio);
    check(mixer.outputRate() == 48000, "HD output selection");
    hub::toggle(hd, hub::sound);
    mixer.selectOutput(hd.audio);
    check(mixer.outputRate() == 44100, "restoring original output");
    auto wide = Viewport::fit(1920, 1080);
    auto tall = Viewport::fit(600, 961);
    int x, y;
    check(wide.left == 240 && wide.top == 0 && wide.width == 1440 && wide.height == 1080, "wide view");
    check(!wide.map(239, 540, x, y) && x == 0 && y == 240, "left margin");
    check(wide.map(1679, 1079, x, y) && x == 639 && y == 479, "last pixel");
    check(!wide.map(1680, 1080, x, y), "outer edge");
    check(tall.top == 255 && tall.left == 0 && tall.map(300, 480, x, y) && x == 320 && y == 240,
          "portrait view");
    check(!Viewport::fit(0, 0).map(0, 0, x, y), "minimized");
}

} // namespace

int main() try {
    testAudio();
    testMixer();
    testTexture();
    testStage();
    testReducedTexture();
    testShade();
    testView();
    std::cout << "HD presentation checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "HD check failed: " << e.what() << '\n';
    return 1;
}
