#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <mmsystem.h>

#include "extract/projector_loader.hpp"
#include "launcher/disk_catalog.hpp"
#include "runtime/director_engine.hpp"
#include "runtime/stage.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kStageW = 640;
constexpr int kStageH = 480;
enum class Action { None, Hub, Restart, Launch, Browse };

struct WinApp {
    HWND hwnd = nullptr;
    id4::MovieData movie;
    id4::DirectorEngine engine;
    std::vector<id4::DiscoveredDisk> discovered;
    std::vector<uint32_t> hubFb;
    bool inHub = true;
    bool running = true;
    int hoverIdx = -1;
    Action pending = Action::None;
    std::string nextPath;

    HWAVEOUT hWave = nullptr;
    static constexpr int kBufCount = 4;
    static constexpr int kBufFrames = 1024;
    WAVEHDR hdrs[kBufCount]{};
    int16_t audioBufs[kBufCount][kBufFrames * 2]{};
    std::atomic<bool> audioRunning{false};
    std::thread audioThread;
};

static WinApp* gApp = nullptr;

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

void renderHub(WinApp& app) {
    app.hubFb.assign(size_t(kStageW) * kStageH, 0xFF060B14u);
    fillRect(app.hubFb, 0, 0, kStageW, 64, 0x0E1B2E);
    fillRect(app.hubFb, 0, 64, kStageW, 2, 0x2AE87B);
    id4::drawBitmapText(app.hubFb, kStageW, kStageH, 20, 12, "OPEN ID4 MISSION DISKS", 0x39FF8A, 2);
    id4::drawBitmapText(app.hubFb, kStageW, kStageH, 20, 38,
                        "Click a Mission Disk, press F1-F11, or press O to open a .EXE", 0x9FC7DF, 1);

    const auto& all = id4::allMissionDisks();
    for (size_t i = 0; i < all.size(); ++i) {
        const auto& info = all[i];
        int col = int(i) % 2;
        int row = int(i) / 2;
        int x = 20 + col * 305, y = 78 + row * 62, w = 295, h = 54;
        bool avail = false, verified = false;
        for (const auto& d : app.discovered) {
            if (d.info && d.info->diskNumber == info.diskNumber) {
                avail = true;
                verified = d.hashMatched;
                break;
            }
        }
        bool hov = (int(i) == app.hoverIdx);
        fillRect(app.hubFb, x, y, w, h, avail ? (hov ? 0x16382C : 0x0F202D) : 0x11141B);
        strokeRect(app.hubFb, x, y, w, h, avail ? (hov ? 0x4BFF9A : 0x266B54) : 0x262C38);
        std::string lbl = std::to_string(info.diskNumber) + ". " + info.title;
        if (lbl.size() > 44) lbl.resize(44);
        id4::drawBitmapText(app.hubFb, kStageW, kStageH, x + 8, y + 8, lbl, avail ? 0xE8FFF2 : 0x626A78, 1);
        id4::drawBitmapText(app.hubFb, kStageW, kStageH, x + 8, y + 24,
                            std::string(info.subtitle) + " (" + info.filename + ")",
                            avail ? 0x7ED7A8 : 0x49505C, 1);
        id4::drawBitmapText(app.hubFb, kStageW, kStageH, x + 8, y + 39,
                            !avail ? "DROP IN FOLDER OR PRESS O" : verified ? "READY" : "UNVERIFIED",
                            !avail ? 0x8F4B4B : verified ? 0x39FF8A : 0xFFBF56, 1);
    }
    id4::drawBitmapText(app.hubFb, kStageW, kStageH, 20, 456,
                        "In-game: ESC = Hub | R = Restart | O = Open .EXE", 0x7C9BB3, 1);
}

void presentWindow(WinApp& app) {
    HDC hdc = GetDC(app.hwnd);
    if (!hdc) return;
    RECT rc{};
    GetClientRect(app.hwnd, &rc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kStageW;
    bmi.bmiHeader.biHeight = -kStageH; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    const auto& fb = app.inHub ? app.hubFb : app.engine.stage().framebuffer();
    if (fb.size() == size_t(kStageW) * kStageH) {
        StretchDIBits(hdc, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                      0, 0, kStageW, kStageH, fb.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
    }
    ReleaseDC(app.hwnd, hdc);
}

bool launchDisk(WinApp& app, const std::string& path) {
    id4::MovieData candidate;
    std::string err;
    if (!id4::loadDirector4Projector(path, candidate, err)) {
        MessageBoxA(app.hwnd, err.c_str(), "OpenID4MissionDisks", MB_ICONERROR);
        return false;
    }
    if (candidate.stageWidth != kStageW || candidate.stageHeight != kStageH) {
        MessageBoxA(app.hwnd, "Player requires a 640x480 stage.", "OpenID4MissionDisks", MB_ICONERROR);
        return false;
    }
    // The mixer borrows sample buffers. Detach under its lock before freeing them.
    app.engine.audio().stop(0);
    app.movie = std::move(candidate);
    app.engine.reset(&app.movie);
    app.inHub = false;
    app.engine.startMovie();
    std::string title = app.movie.diskTitle +
                        (app.engine.isUsingStaticRecomp() ? " [STATIC RECOMP]" : " [BYOA]");
    SetWindowTextA(app.hwnd, title.c_str());
    return true;
}

void browseOpenExe(WinApp& app) {
    char fileBuf[MAX_PATH] = {};
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = app.hwnd;
    ofn.lpstrFilter = "ID4 Mission Disk Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) {
        std::string p(fileBuf);
        if (launchDisk(app, p)) {
            app.discovered = id4::discoverMissionDisks(fs::path(p).parent_path().string());
        }
    }
}

void returnToHub(WinApp& app) {
    app.engine.audio().stop(0);
    app.inHub = true;
    SetWindowTextA(app.hwnd, "OpenID4MissionDisks — Hub");
}

void queueDisk(WinApp& app, int diskNumber) {
    for (const auto& d : app.discovered) {
        if (d.info && d.info->diskNumber == diskNumber) {
            app.nextPath = d.path;
            app.pending = Action::Launch;
            break;
        }
    }
}

void mapClientToStage(HWND hwnd, int cx, int cy, int& sx, int& sy) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int cw = std::max<int>(1, rc.right - rc.left);
    int ch = std::max<int>(1, rc.bottom - rc.top);
    sx = std::clamp((cx * kStageW) / cw, 0, kStageW - 1);
    sy = std::clamp((cy * kStageH) / ch, 0, kStageH - 1);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!gApp) return DefWindowProcA(hwnd, msg, wp, lp);
    auto& app = *gApp;
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            app.running = false;
            app.engine.callExt("quit", {}, false);
            PostQuitMessage(0);
            return 0;
        case WM_KEYDOWN:
            if ((lp & (1L << 30)) || app.pending != Action::None) return 0;
            if (wp == VK_ESCAPE) {
                if (!app.inHub) {
                    app.pending = Action::Hub;
                } else {
                    app.running = false;
                }
            } else if (wp == VK_SPACE && !app.inHub) {
                app.engine.advanceInputWait();
            } else if (wp == 'R' && !app.inHub) {
                app.pending = Action::Restart;
            } else if (wp == 'O') {
                app.pending = Action::Browse;
            } else if (wp >= VK_F1 && wp <= VK_F11) {
                queueDisk(app, int(wp - VK_F1) + 1);
            }
            return 0;
        case WM_MOUSEMOVE: {
            int sx, sy;
            mapClientToStage(hwnd, static_cast<int16_t>(LOWORD(lp)), static_cast<int16_t>(HIWORD(lp)), sx, sy);
            if (app.inHub) {
                app.hoverIdx = -1;
                for (int i = 0; i < 11; ++i) {
                    int x = 20 + (i % 2) * 305, y = 78 + (i / 2) * 62;
                    if (sx >= x && sx < x + 295 && sy >= y && sy < y + 54) { app.hoverIdx = i; break; }
                }
            } else {
                app.engine.onMouseMove(sx, sy);
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            int sx, sy;
            mapClientToStage(hwnd, static_cast<int16_t>(LOWORD(lp)), static_cast<int16_t>(HIWORD(lp)), sx, sy);
            if (app.inHub) {
                for (int i = 0; i < 11; ++i) {
                    int x = 20 + (i % 2) * 305, y = 78 + (i / 2) * 62;
                    if (sx >= x && sx < x + 295 && sy >= y && sy < y + 54) {
                        queueDisk(app, i + 1);
                        break;
                    }
                }
            } else {
                app.engine.setOptionDown((GetKeyState(VK_MENU) & 0x8000) != 0);
                app.engine.onMouseDown(sx, sy, msg == WM_LBUTTONDBLCLK);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            int sx, sy;
            mapClientToStage(hwnd, static_cast<int16_t>(LOWORD(lp)), static_cast<int16_t>(HIWORD(lp)), sx, sy);
            if (!app.inHub) app.engine.onMouseUp(sx, sy);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            presentWindow(app);
            return 0;
        }
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

// Script waits also pump messages. Only the outer loop may replace live script data.
void pumpMessages(WinApp& app) {
    MSG msg{};
    while (app.running && app.pending == Action::None && PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            app.running = false;
            app.engine.callExt("quit", {}, false);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

void startWaveOut(WinApp& app) {
    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = id4::AudioMixer::kOutputRate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;
    if (waveOutOpen(&app.hWave, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        app.hWave = nullptr;
        return;
    }
    for (int i = 0; i < WinApp::kBufCount; ++i) {
        app.hdrs[i].lpData = reinterpret_cast<LPSTR>(app.audioBufs[i]);
        app.hdrs[i].dwBufferLength = sizeof(app.audioBufs[i]);
        waveOutPrepareHeader(app.hWave, &app.hdrs[i], sizeof(WAVEHDR));
        app.hdrs[i].dwFlags |= WHDR_DONE;
    }
    app.audioRunning = true;
    app.audioThread = std::thread([&app]() {
        while (app.audioRunning) {
            bool pushed = false;
            for (int i = 0; i < WinApp::kBufCount; ++i) {
                if (app.hdrs[i].dwFlags & WHDR_DONE) {
                    app.engine.audio().mixStereo(app.audioBufs[i], WinApp::kBufFrames);
                    app.hdrs[i].dwFlags &= ~WHDR_DONE;
                    waveOutWrite(app.hWave, &app.hdrs[i], sizeof(WAVEHDR));
                    pushed = true;
                }
            }
            if (!pushed) Sleep(4);
        }
    });
}

void stopWaveOut(WinApp& app) {
    app.audioRunning = false;
    if (app.audioThread.joinable()) app.audioThread.join();
    if (app.hWave) {
        waveOutReset(app.hWave);
        for (int i = 0; i < WinApp::kBufCount; ++i) {
            waveOutUnprepareHeader(app.hWave, &app.hdrs[i], sizeof(WAVEHDR));
        }
        waveOutClose(app.hWave);
        app.hWave = nullptr;
    }
}

} // namespace

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR cmdLine, int showCmd) {
    WinApp app;
    gApp = &app;

    WNDCLASSA wc{};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "OpenID4MissionDisksWnd";
    RegisterClassA(&wc);

    RECT wr{0, 0, kStageW, kStageH};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    app.hwnd = CreateWindowA(wc.lpszClassName, "OpenID4MissionDisks", WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, wr.right - wr.left, wr.bottom - wr.top,
                             nullptr, nullptr, hInst, nullptr);
    ShowWindow(app.hwnd, showCmd);
    startWaveOut(app);

    app.engine.setPumpCallback([&app](bool presentStage) {
        pumpMessages(app);
        if (!app.running || app.pending != Action::None) return;
        if (presentStage && !app.inHub) {
            // updateStage is synchronous. A sleep here adds up on every redraw.
            presentWindow(app);
        } else {
            Sleep(1);
        }
    });

    std::string arg = cmdLine ? cmdLine : "";
    while (!arg.empty() && (arg.front() == ' ' || arg.front() == '"')) arg.erase(arg.begin());
    while (!arg.empty() && (arg.back() == ' ' || arg.back() == '"')) arg.pop_back();

    if (!arg.empty() && fs::is_regular_file(arg)) {
        app.discovered = id4::discoverMissionDisks(fs::path(arg).parent_path().string());
        launchDisk(app, arg);
    } else {
        app.discovered = id4::discoverMissionDisks(arg.empty() ? "." : arg);
        if (app.discovered.empty() && arg.empty()) {
            app.discovered = id4::discoverMissionDisks("POWERDS");
        }
        app.inHub = true;
    }

    DWORD lastTick = GetTickCount();
    double accumMs = 0.0;
    while (app.running) {
        pumpMessages(app);
        if (!app.running) break;
        if (app.pending != Action::None) {
            Action action = std::exchange(app.pending, Action::None);
            if (action == Action::Launch) {
                launchDisk(app, app.nextPath);
            } else if (action == Action::Browse) {
                browseOpenExe(app);
            } else if (action == Action::Restart) {
                app.engine.reset(&app.movie);
                app.engine.startMovie();
            } else {
                returnToHub(app);
            }
            lastTick = GetTickCount();
            accumMs = 0.0;
            continue;
        }

        DWORD now = GetTickCount();
        double dt = double(now - lastTick);
        lastTick = now;
        if (dt > 250.0) dt = 250.0;

        if (app.inHub) {
            renderHub(app);
            presentWindow(app);
            Sleep(16);
        } else {
            accumMs += dt;
            double period = app.engine.framePeriodMs();
            if (accumMs >= period) {
                accumMs -= period;
                if (accumMs > period * 2.0) accumMs = 0.0;
                app.engine.stepFrame(period);
                if (!app.running || app.pending != Action::None) continue;
                if (app.engine.quitRequested()) {
                    returnToHub(app);
                }
            }
            if (!app.inHub) presentWindow(app);
            Sleep(4);
        }
    }

    stopWaveOut(app);
    return 0;
}
#endif
