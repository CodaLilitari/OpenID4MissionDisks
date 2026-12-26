#include "extract/projector_loader.hpp"
#include "launcher/disk_catalog.hpp"
#include "runtime/director_engine.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static bool runDiskHeadless(const std::string& exePath, int numFrames,
                            const std::string& outDir, bool doClick, int clickX, int clickY) {
    id4::MovieData movie;
    std::string err;
    if (!id4::loadDirector4Projector(exePath, movie, err)) {
        std::cerr << "[FAIL] " << exePath << ": " << err << "\n";
        return false;
    }

    id4::DirectorEngine engine(&movie);
    engine.setHeadless(true);
    engine.startMovie();

    for (int f = 0; f < numFrames && !engine.quitRequested(); ++f) {
        if (doClick && f == numFrames / 2) {
            engine.onMouseDown(clickX, clickY);
            engine.onMouseUp(clickX, clickY);
        }
        engine.stepFrame(engine.framePeriodMs());
    }

    // Count non-uniform pixels to verify visual rendering produced real content
    const auto& fb = engine.stage().framebuffer();
    uint32_t firstPx = fb.empty() ? 0 : fb[0];
    size_t diffPx = 0;
    for (uint32_t px : fb) {
        if (px != firstPx) ++diffPx;
    }
    double pct = fb.empty() ? 0.0 : (100.0 * double(diffPx) / double(fb.size()));

    std::string pngNote;
    if (!outDir.empty()) {
        std::error_code ec;
        fs::create_directories(outDir, ec);
        std::string pngPath = (fs::path(outDir) / (movie.diskSlug + ".png")).string();
        if (engine.stage().savePng(pngPath)) {
            pngNote = " png=" + pngPath;
        }
    }

    std::cout << "[OK] Disk " << movie.diskNumber << " (" << movie.diskSlug << ") "
              << "mode=" << (engine.isUsingStaticRecomp() ? "STATIC_RECOMP" : "DYNAMIC")
              << " staticFns=" << engine.staticHandlerCount()
              << " ranFrames=" << engine.totalFramesExecuted()
              << " curFrame=" << engine.currentFrame() << "/" << movie.scoreFrames.size()
              << " handlers=" << engine.totalHandlersExecuted()
              << " staticCalls=" << engine.totalStaticCalls()
              << " nonUniformPx=" << int(pct) << "%"
              << pngNote << "\n";
    return true;
}

int main(int argc, char** argv) {
    bool allMode = false;
    std::string inputPath;
    std::string outDir;
    int numFrames = 90;
    bool doClick = false;
    int clickX = 320, clickY = 240;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--all") {
            allMode = true;
        } else if (a == "--frames" && i + 1 < argc) {
            numFrames = std::max(1, std::atoi(argv[++i]));
        } else if (a == "--out-dir" && i + 1 < argc) {
            outDir = argv[++i];
        } else if (a == "--click" && i + 1 < argc) {
            std::string xy = argv[++i];
            size_t comma = xy.find(',');
            if (comma != std::string::npos) {
                clickX = std::atoi(xy.substr(0, comma).c_str());
                clickY = std::atoi(xy.substr(comma + 1).c_str());
                doClick = true;
            }
        } else if (inputPath.empty()) {
            inputPath = a;
        }
    }

    if (inputPath.empty()) {
        std::cerr << "Usage: " << argv[0]
                  << " [--all] <exe_or_POWERDS_dir> [--frames N] [--out-dir dir] [--click X,Y]\n";
        return 1;
    }

    int passed = 0, failed = 0;
    if (allMode || fs::is_directory(inputPath)) {
        auto disks = id4::discoverMissionDisks(inputPath);
        if (disks.empty()) {
            std::cerr << "No Mission Disk executables found under: " << inputPath << "\n";
            return 1;
        }
        for (const auto& d : disks) {
            if (runDiskHeadless(d.path, numFrames, outDir, doClick, clickX, clickY)) ++passed;
            else ++failed;
        }
    } else {
        if (runDiskHeadless(inputPath, numFrames, outDir, doClick, clickX, clickY)) ++passed;
        else ++failed;
    }

    std::cout << "Headless summary: " << passed << " passed, " << failed << " failed.\n";
    return (failed == 0 && passed > 0) ? 0 : 1;
}
