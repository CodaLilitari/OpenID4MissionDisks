#include "extract/projector_loader.hpp"
#include "launcher/disk_catalog.hpp"
#include "runtime/director_engine.hpp"
#include "runtime/stage.hpp"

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
enum class Action { None, Hub, Restart, Launch };

void fillRect(std::vector<uint32_t>& fb, int x, int y, int w, int h, uint32_t rgb) {
    uint32_t col = 0xFF000000u | (rgb & 0xFFFFFFu);
    int x0 = std::max(0, x), y0 = std::max(0, y);
    int x1 = std::min(kStageW, x + w), y1 = std::min(kStageH, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) fb[size_t(py) * kStageW + size_t(px)] = col;
    }
}

void strokeRect(std::vector<uint32_t>& fb, int x, int y, int w, int h, uint32_t rgb) {
    fillRect(fb, x, y, w, 1, rgb);
    fillRect(fb, x, y + h - 1, w, 1, rgb);
    fillRect(fb, x, y, 1, h, rgb);
    fillRect(fb, x + w - 1, y, 1, h, rgb);
}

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
                            !c.available ? "NOT FOUND IN FOLDER" : c.verified ? "READY" : "UNVERIFIED",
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
    std::string targetPath = (argc >= 2) ? argv[1] : ".";
    std::vector<id4::DiscoveredDisk> discovered = id4::discoverMissionDisks(targetPath);
    if (discovered.empty() && argc < 2) {
        // Also check ./POWERDS
        discovered = id4::discoverMissionDisks("POWERDS");
    }

    bool singleFileMode = (argc >= 2 && fs::is_regular_file(targetPath));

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
    if (!tex) {
        std::cerr << "SDL video setup failed: " << SDL_GetError() << "\n";
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    id4::MovieData movie;
    id4::DirectorEngine engine;
    AudioContext audioCtx{&engine};

    SDL_AudioSpec want{}, have{};
    want.freq = id4::AudioMixer::kOutputRate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = sdlAudioCallback;
    want.userdata = &audioCtx;
    SDL_AudioDeviceID audioDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (audioDev != 0) SDL_PauseAudioDevice(audioDev, 0);

    bool inHub = !singleFileMode;
    bool running = true;
    auto cards = buildHubCards(discovered);
    std::vector<uint32_t> hubFb(size_t(kStageW) * kStageH, 0xFF000000u);
    int hoverIdx = -1;
    Action pending = Action::None;
    std::string nextPath;

    auto presentFb = [&](const std::vector<uint32_t>& fb) {
        if (fb.size() != size_t(kStageW) * kStageH) return;
        SDL_UpdateTexture(tex, nullptr, fb.data(), kStageW * int(sizeof(uint32_t)));
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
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
        // The mixer borrows sample buffers. Detach under its lock before freeing them.
        engine.audio().stop(0);
        movie = std::move(candidate);
        engine.reset(&movie);
        inHub = false;
        engine.startMovie();
        std::string title = movie.diskTitle + (engine.isUsingStaticRecomp() ? " [STATIC RECOMP]" : " [BYOA]");
        SDL_SetWindowTitle(win, title.c_str());
        return true;
    };

    auto returnToHub = [&]() {
        engine.audio().stop(0);
        inHub = true;
        SDL_SetWindowTitle(win, "OpenID4MissionDisks — Hub");
    };

    // Script waits also pump events. Only the outer loop may replace live script data.
    bool needsPresent = true;
    auto pumpEvents = [&](bool presentStage) {
        SDL_Event ev;
        while (running && pending == Action::None && SDL_PollEvent(&ev)) {
            needsPresent = true;
            if (ev.type == SDL_QUIT) {
                running = false;
                engine.callExt("quit", {}, false);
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
                    hoverIdx = -1;
                    for (size_t i = 0; i < cards.size(); ++i) {
                        const auto& c = cards[i];
                        if (sx >= c.x && sx < c.x + c.w && sy >= c.y && sy < c.y + c.h) {
                            hoverIdx = int(i);
                            break;
                        }
                    }
                } else {
                    engine.onMouseMove(sx, sy);
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                int sx = ev.button.x, sy = ev.button.y;
                if (inHub) {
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
                if (!inHub) engine.onMouseUp(ev.button.x, ev.button.y);
            }
        }
        if (!running || pending != Action::None) return;
        if (presentStage && !inHub) {
            presentFb(engine.stage().framebuffer());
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
                presentFb(engine.stage().framebuffer());
                needsPresent = false;
            }
            SDL_Delay(4);
        }
    }

    if (audioDev != 0) SDL_CloseAudioDevice(audioDev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return started ? 0 : 1;
}
