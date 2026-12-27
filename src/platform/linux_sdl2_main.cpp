#include "extract/projector_loader.hpp"
#include "launcher/disk_catalog.hpp"
#include "runtime/director_engine.hpp"
#include "runtime/stage.hpp"
#include "player_options.hpp"
#include "desktop_setup.hpp"
#include "hub_controls.hpp"
#include "viewport.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kStageW = 640;
constexpr int kStageH = 480;
enum class Action { None, Hub, Restart, Launch, Setup };

using id4::hub::fillRect;
using id4::hub::strokeRect;

struct HubCard {
    int diskNum;
    int x, y, w, h;
    std::string path;
    std::string label;
    std::string sub;
    bool available;
    bool verified = false;
};

std::vector<HubCard> buildHubCards(const std::vector<id4::DiscoveredDisk>& found) {
    std::vector<HubCard> cards;
    const auto& all = id4::allMissionDisks();
    for (size_t i = 0; i < all.size(); ++i) {
        const auto& info = all[i];
        int col = int(i) % 2;
        int row = int(i) / 2;
        HubCard c;
        c.diskNum = info.diskNumber;
        c.x = 20 + col * 305;
        c.y = 78 + row * 62;
        c.w = 295;
        c.h = 54;
        c.label = std::to_string(info.diskNumber) + ". " + info.title;
        if (c.label.size() > 44) c.label = c.label.substr(0, 44);
        c.sub = std::string(info.subtitle) + " (" + info.filename + ")";
        c.available = false;
        for (const auto& d : found) {
            if (d.info && d.info->diskNumber == info.diskNumber) {
                c.available = true;
                c.verified = d.hashMatched;
                c.path = d.path;
                break;
            }
        }
        cards.push_back(std::move(c));
    }
    return cards;
}

void renderHub(std::vector<uint32_t>& fb, const std::vector<HubCard>& cards, int hoverIdx, bool staticBuild) {
    fb.assign(size_t(kStageW) * kStageH, 0xFF060B14u);
    fillRect(fb, 0, 0, kStageW, 64, 0x0E1B2E);
    fillRect(fb, 0, 64, kStageW, 2, 0x2AE87B);
    id4::drawBitmapText(fb, kStageW, kStageH, 20, 12, "OPEN ID4 MISSION DISKS", 0x39FF8A, 2);
    id4::drawBitmapText(fb, kStageW, kStageH, 20, 38,
                        staticBuild ? "Trendmasters 1996 (Director 4.04 STATIC RECOMP) — Click a disk or press F1-F11"
                                    : "Trendmasters 1996 (Director 4.04 BYOA Runtime) — Click a disk or press F1-F11",
                        0x9FC7DF, 1);

    for (size_t i = 0; i < cards.size(); ++i) {
        const auto& c = cards[i];
        bool hov = (int(i) == hoverIdx);
        uint32_t bg = c.available ? (hov ? 0x16382C : 0x0F202D) : 0x11141B;
        uint32_t border = c.available ? (hov ? 0x4BFF9A : 0x266B54) : 0x262C38;
        fillRect(fb, c.x, c.y, c.w, c.h, bg);
        strokeRect(fb, c.x, c.y, c.w, c.h, border);
        id4::drawBitmapText(fb, kStageW, kStageH, c.x + 8, c.y + 8, c.label,
                            c.available ? 0xE8FFF2 : 0x626A78, 1);
        id4::drawBitmapText(fb, kStageW, kStageH, c.x + 8, c.y + 24, c.sub,
                            c.available ? 0x7ED7A8 : 0x49505C, 1);
        id4::drawBitmapText(fb, kStageW, kStageH, c.x + 8, c.y + 39,
                            !c.available ? "USE SETUP TO ADD" : c.verified ? "READY" : "UNVERIFIED",
                            !c.available ? 0x8F4B4B : c.verified ? 0x39FF8A : 0xFFBF56, 1);
    }

    id4::drawBitmapText(fb, kStageW, kStageH, 20, 456,
                        "In-game: ESC = Return to Hub | R = Restart Disk | Mouse = Play",
                        0x7C9BB3, 1);
}

struct AudioContext {
    id4::DirectorEngine* engine = nullptr;
};

void sdlAudioCallback(void* userdata, Uint8* stream, int len) {
    auto* ctx = static_cast<AudioContext*>(userdata);
    auto* out = reinterpret_cast<int16_t*>(stream);
    size_t frames = static_cast<size_t>(len) / (2 * sizeof(int16_t));
    if (ctx && ctx->engine) {
        ctx->engine->audio().mixStereo(out, frames);
    } else {
        std::memset(stream, 0, static_cast<size_t>(len));
    }
}

} // namespace

int main(int argc, char** argv) {
    id4::PlayerOptions options;
    if (!options.parse(argc, argv)) {
        std::cerr << id4::playerUsage << "\n";
        return 1;
    }
    std::vector<id4::DiscoveredDisk> discovered;
    fs::path library;
    if (options.path.empty() || options.setup) {
        if (!id4::setup::openLibrary(options, discovered, library)) return 0;
    } else {
        discovered = id4::discoverMissionDisks(options.path);
    }
    const auto targetPath = options.path;
    const bool singleFileMode = !targetPath.empty() && fs::is_regular_file(targetPath);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* win = SDL_CreateWindow("OpenID4MissionDisks", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, kStageW, kStageH,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);
    // The score sets the frame rate. A script can call updateStage dozens
    // of times within one event, without waiting for a refresh each time.
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED) : nullptr;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_Texture* tex = nullptr;
    // SDL scales mouse events into this logical coordinate space before polling.
    if (ren && SDL_RenderSetLogicalSize(ren, kStageW, kStageH) == 0) {
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kStageW, kStageH);
    }
    SDL_Texture* large = nullptr;
    auto ensureHdTexture = [&]() {
        if (large) return true;
        large = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                  kStageW * 2, kStageH * 2);
        if (large) SDL_SetTextureScaleMode(large, SDL_ScaleModeLinear);
        return large != nullptr;
    };
    if (!tex || (options.hd.textures && !ensureHdTexture())) {
        std::cerr << "SDL video setup failed: " << SDL_GetError() << "\n";
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    auto fitHdWindow = [&]() {
        int w, h;
        SDL_GetWindowSize(win, &w, &h);
        SDL_Rect area{};
        if (w != kStageW || h != kStageH || (SDL_GetWindowFlags(win) & SDL_WINDOW_MAXIMIZED) ||
            SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &area) != 0) return;
        auto fit = id4::Viewport::fit(std::min(2 * kStageW, area.w - 32),
                                     std::min(2 * kStageH, area.h - 72));
        if (fit.width > kStageW) {
            SDL_SetWindowSize(win, fit.width, fit.height);
            SDL_SetWindowPosition(win, area.x + (area.w - fit.width) / 2, area.y + (area.h - fit.height) / 2);
        }
    };
    if (options.hd.textures) fitHdWindow();

    id4::MovieData movie;
    id4::DirectorEngine engine(nullptr, options.hd.audio);
    AudioContext audioCtx{&engine};

    SDL_AudioDeviceID audioDev = 0;
    uint64_t silentTick = 0;
    auto startAudio = [&]() {
        SDL_AudioSpec want{};
        want.freq = engine.audio().outputRate();
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        want.callback = sdlAudioCallback;
        want.userdata = &audioCtx;
        audioDev = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
        if (audioDev) SDL_PauseAudioDevice(audioDev, 0);
        else silentTick = SDL_GetTicks64();
    };

    bool inHub = !singleFileMode;
    bool running = true;
    auto cards = buildHubCards(discovered);
    std::vector<uint32_t> hubFb(size_t(kStageW) * kStageH, 0xFF000000u);
    int hoverIdx = -1;
    Action pending = Action::None;
    std::string nextPath;

    auto presentFb = [&](const std::vector<uint32_t>& fb) {
        const int scale = !inHub && options.hd.textures ? 2 : 1;
        auto* image = scale == 2 ? large : tex;
        if (fb.size() != size_t(kStageW) * kStageH * scale * scale) return;
        SDL_UpdateTexture(image, nullptr, fb.data(), scale * kStageW * int(sizeof(uint32_t)));
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, image, nullptr, nullptr);
        SDL_RenderPresent(ren);
    };

    auto launchDisk = [&](const std::string& path) -> bool {
        id4::MovieData candidate;
        std::string err;
        if (!id4::loadDirector4Projector(path, candidate, err)) {
            std::cerr << "Failed to load " << path << ": " << err << "\n";
            return false;
        }
        if (candidate.stageWidth != kStageW || candidate.stageHeight != kStageH) {
            std::cerr << "Failed to load " << path << ": player requires a 640x480 stage\n";
            return false;
        }
        if (options.hd.textures && !ensureHdTexture()) {
            std::cerr << "Cannot create HD texture: " << SDL_GetError() << "\n";
            return false;
        }
        if (!id4::setup::preparePlayback(candidate, options.hd, library, err)) {
            std::cerr << "Failed to prepare media: " << err << "\n";
            return false;
        }
        // The mixer borrows sample buffers. Detach under its lock before freeing them.
        engine.audio().stop(0);
        movie = std::move(candidate);
        if (!audioDev) engine.audio().selectOutput(options.hd.audio);
        engine.reset(&movie);
        if (options.hd.textures) fitHdWindow();
        if (!audioDev) startAudio();
        inHub = false;
        engine.startMovie();
        std::string title = movie.diskTitle + (engine.isUsingStaticRecomp() ? " [STATIC RECOMP]" : " [BYOA]");
        if (options.hd.textures) title += " [2x]";
        if (options.hd.audio) title += " [48 kHz]";
        SDL_SetWindowTitle(win, title.c_str());
        return true;
    };

    auto returnToHub = [&]() {
        if (audioDev) SDL_CloseAudioDevice(std::exchange(audioDev, 0));
        engine.audio().stop(0);
        inHub = true;
        SDL_SetWindowTitle(win, "OpenID4MissionDisks — Hub");
    };

    // Script waits also pump events. Only the outer loop may replace live script data.
    bool needsPresent = true;
    auto pumpEvents = [&](bool presentStage) {
        if (!inHub && !audioDev) {
            const auto now = SDL_GetTicks64();
            engine.audio().advanceHeadless(double(now - silentTick));
            silentTick = now;
        }
        SDL_Event ev;
        while (running && pending == Action::None && SDL_PollEvent(&ev)) {
            needsPresent = true;
            if (ev.type == SDL_QUIT) {
                running = false;
                engine.callExt("quit", {}, false);
            } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                if (engine.mouseDown()) engine.cancelMouse();
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                if (ev.key.keysym.sym == SDLK_ESCAPE) {
                    if (!inHub && !discovered.empty()) {
                        pending = Action::Hub;
                    } else {
                        running = false;
                    }
                } else if (ev.key.keysym.sym == SDLK_SPACE && !inHub) {
                    engine.advanceInputWait();
                } else if (ev.key.keysym.sym == SDLK_r && !inHub) {
                    pending = Action::Restart;
                } else if (inHub && ev.key.keysym.sym == SDLK_u) {
                    pending = Action::Setup;
                } else if (inHub && (ev.key.keysym.sym == SDLK_t || ev.key.keysym.sym == SDLK_s)) {
                    id4::hub::toggle(options.hd, ev.key.keysym.sym == SDLK_t ? id4::hub::picture : id4::hub::sound);
                } else if (ev.key.keysym.sym >= SDLK_F1 && ev.key.keysym.sym <= SDLK_F11) {
                    int dn = int(ev.key.keysym.sym - SDLK_F1) + 1;
                    for (const auto& c : cards) {
                        if (c.diskNum == dn && c.available) {
                            nextPath = c.path;
                            pending = Action::Launch;
                            break;
                        }
                    }
                }
            } else if (ev.type == SDL_MOUSEMOTION) {
                int sx = ev.motion.x, sy = ev.motion.y;
                if (inHub) {
                    hoverIdx = id4::hub::settingAt(sx, sy);
                    for (size_t i = 0; i < cards.size(); ++i) {
                        const auto& c = cards[i];
                        if (sx >= c.x && sx < c.x + c.w && sy >= c.y && sy < c.y + c.h) {
                            hoverIdx = int(i);
                            break;
                        }
                    }
                } else {
                    if (engine.mouseDown() || (sx >= 0 && sy >= 0 && sx < kStageW && sy < kStageH))
                        engine.onMouseMove(std::clamp(sx, 0, kStageW - 1), std::clamp(sy, 0, kStageH - 1));
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                int sx = ev.button.x, sy = ev.button.y;
                if (sx < 0 || sy < 0 || sx >= kStageW || sy >= kStageH) continue;
                if (inHub) {
                    if (id4::hub::settingAt(sx, sy) == id4::hub::setup) {
                        pending = Action::Setup;
                        continue;
                    }
                    if (id4::hub::toggle(options.hd, id4::hub::settingAt(sx, sy))) continue;
                    for (const auto& c : cards) {
                        if (c.available && sx >= c.x && sx < c.x + c.w && sy >= c.y && sy < c.y + c.h) {
                            nextPath = c.path;
                            pending = Action::Launch;
                            break;
                        }
                    }
                } else {
                    engine.setOptionDown((SDL_GetModState() & KMOD_ALT) != 0);
                    engine.onMouseDown(sx, sy, ev.button.clicks >= 2);
                }
            } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
                if (!inHub && engine.mouseDown())
                    engine.onMouseUp(std::clamp(ev.button.x, 0, kStageW - 1),
                                     std::clamp(ev.button.y, 0, kStageH - 1));
            }
        }
        if (!running || pending != Action::None) {
            if (engine.mouseDown()) engine.cancelMouse();
            return;
        }
        if (presentStage && !inHub) {
            presentFb(engine.stage().display());
        } else if (!inHub) {
            SDL_Delay(1);
        }
    };

    engine.setPumpCallback(pumpEvents);

    const bool started = !singleFileMode || launchDisk(targetPath);

#ifdef ID4_STATIC_RECOMP
    constexpr bool kStaticBuild = true;
#else
    constexpr bool kStaticBuild = false;
#endif

    uint64_t lastTicks = SDL_GetTicks64();
    double accumMs = 0.0;

    while (started && running) {
        uint64_t now = SDL_GetTicks64();
        double dt = double(now - lastTicks);
        lastTicks = now;
        if (dt > 250.0) dt = 250.0;

        pumpEvents(false);
        if (!running) break;
        if (pending != Action::None) {
            Action action = std::exchange(pending, Action::None);
            if (action == Action::Launch) {
                launchDisk(nextPath);
            } else if (action == Action::Setup) {
                SDL_HideWindow(win);
                if (id4::setup::openLibrary(options, discovered, library, true))
                    cards = buildHubCards(discovered);
                hoverIdx = -1;
                SDL_ShowWindow(win);
            } else if (action == Action::Restart) {
                engine.reset(&movie);
                engine.startMovie();
            } else {
                returnToHub();
            }
            lastTicks = SDL_GetTicks64();
            accumMs = 0.0;
            needsPresent = true;
            continue;
        }

        if (inHub) {
            renderHub(hubFb, cards, hoverIdx, kStaticBuild);
            id4::hub::drawSettings(hubFb, options.hd, hoverIdx);
            presentFb(hubFb);
            SDL_Delay(16);
        } else {
            accumMs += dt;
            double period = engine.framePeriodMs();
            if (accumMs >= period) {
                accumMs -= period;
                if (accumMs > period * 2.0) accumMs = 0.0;
                engine.stepFrame(period);
                needsPresent = true;
                if (!running || pending != Action::None) continue;
                if (engine.quitRequested()) {
                    if (!discovered.empty() && !singleFileMode) {
                        returnToHub();
                    } else {
                        running = false;
                    }
                }
            }
            if (!inHub && needsPresent) {
                presentFb(engine.stage().display());
                needsPresent = false;
            }
            SDL_Delay(4);
        }
    }

    if (audioDev != 0) SDL_CloseAudioDevice(audioDev);
    if (large) SDL_DestroyTexture(large);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return started ? 0 : 1;
}
