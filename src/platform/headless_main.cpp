#include "player_options.hpp"
#include "windows_arguments.hpp"
#include "launcher/library.hpp"
#include "launcher/paths.hpp"
#include "extract/projector_loader.hpp"
#include "launcher/disk_catalog.hpp"
#include "runtime/director_engine.hpp"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace fs = std::filesystem;

namespace {

struct Options {
    std::string input, outDir, exportDir;
    id4::Enhancements hd;
    int frames = 90;
    uint32_t seed = 0x1D401996u;
    bool all = false, stdio = false, json = false, click = false;
    int x = 0, y = 0;
};

template<typename T>
bool number(std::string_view text, T& value) {
    const char* end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

bool parse(int argc, char** argv, Options& o) {
    bool hasFrames = false;
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        if (id4::readEnhancement(i, argc, argv, o.hd)) continue;
        if (a == "--export-hd" && i + 1 < argc && o.exportDir.empty()) {
            o.exportDir = argv[++i];
            if (o.exportDir.empty()) return false;
        } else if (a == "--all") o.all = true;
        else if (a == "--stdio") o.stdio = true;
        else if (a == "--json") o.json = true;
        else if (a == "--seed" && i + 1 < argc) {
            if (!number(argv[++i], o.seed) || !o.seed) return false;
        } else if (a == "--frames" && i + 1 < argc) {
            if (!number(argv[++i], o.frames) || o.frames < 1) return false;
            hasFrames = true;
        } else if (a == "--out-dir" && i + 1 < argc) {
            o.outDir = argv[++i];
            if (o.outDir.empty()) return false;
        } else if (a == "--click" && i + 1 < argc) {
            std::string_view xy = argv[++i];
            auto comma = xy.find(',');
            if (comma == xy.npos || !number(xy.substr(0, comma), o.x) ||
                !number(xy.substr(comma + 1), o.y)) return false;
            o.click = true;
        } else if (o.input.empty() && !a.starts_with("-")) {
            o.input = a;
        } else return false;
    }
    id4::selectPackDefaults(o.hd);
    if (!o.exportDir.empty() && (o.stdio || !(o.hd.textures || o.hd.audio))) return false;
    return !o.input.empty() && !(o.stdio && (hasFrames || o.all || o.json || o.click));
}

size_t differentPixels(const id4::Stage& stage) {
    const auto& fb = stage.framebuffer();
    return std::count_if(fb.begin(), fb.end(), [&](uint32_t p) { return p != fb.front(); });
}

// All strings in this record are fixed tokens or hexadecimal digests. The image
// is the last rendered stage. The score can already have advanced to a new frame.
void state(id4::DirectorEngine& e) {
    const auto& m = *e.movie();
    const auto& s = e.stage();
    std::cout << std::boolalpha
              << "{\"disk\":" << m.diskNumber << ",\"sha1\":\"" << m.sha1Hex
              << "\",\"mode\":\"" << (e.isUsingStaticRecomp() ? "static" : "dynamic")
              << "\",\"static_fns\":" << e.staticHandlerCount() << ",\"static_calls\":" << e.totalStaticCalls()
              << ",\"score_frames\":" << m.scoreFrames.size() << ",\"scripts\":" << m.scripts.size()
              << ",\"tick\":" << e.totalFramesExecuted() << ",\"frame\":" << e.currentFrame()
              << ",\"tempo\":" << e.effectiveTempo() << ",\"paused\":" << e.isPaused()
              << ",\"waiting_for_input\":" << e.waitingForInput()
              << ",\"quit\":" << e.quitRequested() << ",\"rng\":" << e.rng().getSeed()
              << ",\"handlers\":" << e.totalHandlersExecuted() << ",\"distinct_handlers\":" << e.distinctHandlers()
              << ",\"loop_limits\":" << e.loopLimitHits()
              << ",\"unknown_opcodes\":" << e.unknownOpcodes() << ",\"unresolved_calls\":" << e.unresolvedCalls()
              << ",\"mouse_x\":" << e.mouseX() << ",\"mouse_y\":" << e.mouseY()
              << ",\"mouse_down\":" << e.mouseDown() << ",\"click_on\":" << e.clickOn()
              << ",\"sound1\":" << e.audio().activeCastId(1) << ",\"sound2\":" << e.audio().activeCastId(2)
              << ",\"width\":" << s.width() << ",\"height\":" << s.height()
              << ",\"different_pixels\":" << differentPixels(s)
              << ",\"frame_crc32\":" << s.framebufferCrc32();
    if (m.hdTextures || e.audio().outputRate() == id4::kHdRate) {
        std::cout << ",\"display_width\":" << s.displayWidth() << ",\"display_height\":" << s.displayHeight()
                  << ",\"output_rate\":" << e.audio().outputRate();
    }
    std::cout << "}\n" << std::flush;
}

void click(id4::DirectorEngine& e, int x, int y, bool twice) {
    e.onMouseDown(x, y, twice);
    e.onMouseUp(x, y);
}

bool inside(const id4::Stage& s, int x, int y) {
    return x >= 0 && x < s.width() && y >= 0 && y < s.height();
}

// Small private pipe protocol for tools/id4_control.py. The parent handles
// JSON, MCP, file selection and isolated comparisons. No command evaluates code.
struct ControlPipe {
    id4::DirectorEngine& e;
    const std::string& outDir;
    int steps = 0;

    bool next(bool inMouseHandler);
};

// A Lingo handler polling the button can service this same pipe until the
// client releases it. Keep the original handler on the stack in both modes.
bool ControlPipe::next(bool inMouseHandler) {
    const auto poll = [this] {
        if (!next(true)) e.onMouseUp(e.mouseX(), e.mouseY());
    };
    if (!std::cin) return false;
    if (e.quitRequested()) steps = 0;
    if (steps == 0) state(e);
    std::string line;
    while (steps == 0) {
        if (!std::getline(std::cin, line)) return false;
        std::istringstream in(line);
        std::string action, extra;
        int x, y, count;
        in >> action;
        if (action == "read" && !(in >> extra)) {
            state(e);
            continue;
        }
        if (action == "capture" && !(in >> extra)) {
            if (outDir.empty() || !e.stage().savePng(id4::pathText(id4::nativePath(outDir) / "stage.png"))) {
                std::cout << "{\"error\":\"Capture failed\"}" << std::endl;
                continue;
            }
        } else if (e.quitRequested()) {
            std::cout << "{\"error\":\"Movie has ended\"}" << std::endl;
            continue;
        } else if (action == "step" && in >> count && !(in >> extra) && count >= 1 && count <= 10000) {
            steps = count;
            break;
        } else if ((action == "move" || action == "down" || action == "up" ||
                    action == "click" || action == "double") &&
                   in >> x >> y && !(in >> extra) && inside(e.stage(), x, y)) {
            if (action == "move") e.onMouseMove(x, y);
            else if (action == "up") e.onMouseUp(x, y);
            else if (inMouseHandler || e.mouseDown()) {
                std::cout << "{\"error\":\"Release the held button first\"}" << std::endl;
                continue;
            } else if (action == "down") {
                e.setMouseWaitCallback(poll);
                e.onMouseDown(x, y);
                e.setMouseWaitCallback({});
            } else {
                click(e, x, y, action == "double");
            }
            return true;
        } else {
            std::cout << "{\"error\":\"Invalid command or stage coordinates\"}" << std::endl;
            continue;
        }
        state(e);
    }
    --steps;
    if (inMouseHandler) {
        e.stepMouseWait();
    } else {
        // A separate down can also start a polling loop in a subsequent
        // frame script. A click or double already supplied its release.
        if (e.mouseDown()) e.setMouseWaitCallback(poll);
        e.stepFrame(e.framePeriodMs());
        e.setMouseWaitCallback({});
    }
    return true;
}

bool run(const std::string& path, const Options& o) {
    id4::MovieData movie;
    std::string err;
    if (!id4::loadDirector4Projector(path, movie, err)) {
        std::cerr << "[FAIL] " << err << "\n";
        return false;
    }
    if (!id4::prepareMedia(movie, o.hd, err) ||
        (!o.exportDir.empty() && !id4::exportMedia(movie, o.exportDir, err))) {
        std::cerr << "[FAIL] " << err << "\n";
        return false;
    }
    id4::DirectorEngine engine(&movie, o.hd.audio);
    engine.setHeadless(true);
    engine.rng().setSeed(o.seed);
    engine.startMovie();
    if (o.stdio) {
        ControlPipe pipe{engine, o.outDir};
        while (pipe.next(false)) {}
        return true;
    }
    if (o.click && !inside(engine.stage(), o.x, o.y)) {
        std::cerr << "[FAIL] Click outside stage\n";
        return false;
    }
    for (int i = 0; i < o.frames && !engine.quitRequested(); ++i) {
        if (o.click && i == o.frames / 2) click(engine, o.x, o.y, false);
        engine.stepFrame(engine.framePeriodMs());
    }
    if (!engine.totalFramesExecuted()) {
        std::cerr << "[FAIL] No score steps executed for " << path << "\n";
        return false;
    }
    std::string pngNote;
    if (!o.outDir.empty()) {
        fs::create_directories(id4::nativePath(o.outDir));
        auto dest = id4::pathText(id4::nativePath(o.outDir) / (movie.diskSlug + ".png"));
        if (!engine.stage().savePng(dest)) {
            std::cerr << "[FAIL] Cannot write " << dest << "\n";
            return false;
        }
        pngNote = " png=" + dest;
    }
    if (o.json) {
        state(engine);
        return true;
    }
    const auto diff = differentPixels(engine.stage());
    std::cout << "[OK] Disk " << movie.diskNumber << " (" << movie.diskSlug << ") "
              << "mode=" << (engine.isUsingStaticRecomp() ? "STATIC_RECOMP" : "DYNAMIC")
              << " staticFns=" << engine.staticHandlerCount()
              << " ranFrames=" << engine.totalFramesExecuted()
              << " curFrame=" << engine.currentFrame() << "/" << movie.scoreFrames.size()
              << " handlers=" << engine.totalHandlersExecuted()
              << " staticCalls=" << engine.totalStaticCalls()
              << " nonUniformPx=" << diff << "/" << engine.stage().framebuffer().size()
              << " loopLimits=" << engine.loopLimitHits()
              << " unknownOpcodes=" << engine.unknownOpcodes()
              << " unresolvedCalls=" << engine.unresolvedCalls() << pngNote << "\n";
    return true;
}

} // namespace

int main(int argc, char** argv) try {
#ifdef _WIN32
    id4::WindowsArguments args;
    argc = args.count;
    argv = args.argv.data();
#endif
    if (argc > 1 && std::string_view(argv[1]) == "--print-recipe") {
        using namespace id4::setup;
        for (auto p : {Profile::picture, Profile::sound, Profile::complete}) {
            if (argc == 3 && profileName(p) == argv[2]) {
                std::cout << recipeText(p);
                return 0;
            }
        }
        std::cerr << "Expected --print-recipe textures|sound|complete\n";
        return 1;
    }
    if (argc > 1 && (std::string_view(argv[1]) == "--build-pack" ||
                     std::string_view(argv[1]) == "--install")) {
        using namespace id4::setup;
        Profile selected{};
        std::string error;
        const bool setup = std::string_view(argv[1]) == "--install";
        if (argc != 5 && !(setup && argc == 4)) {
            std::cerr << "Expected --build-pack RECIPE SOURCE NEW.id4hd\n"
                         "      or --install SOURCE PRIVATE_DIRECTORY [RECIPE]\n";
            return 1;
        }
        if (argc == 5 && !loadRecipe(id4::nativePath(argv[setup ? 4 : 2]), selected, error)) {
            std::cerr << error << '\n';
            return 1;
        }
        const auto inputs = selectInputs({id4::nativePath(argv[setup ? 2 : 3])}, error);
        const auto destination = fs::absolute(id4::nativePath(argv[setup ? 3 : 4]));
        if (inputs.empty() || !(setup ? install(inputs, destination, selected, error)
                                      : buildPack(inputs, selected, destination, error))) {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "Verified " << inputs.size() << " disk(s). "
                  << (setup ? "Prepared private library" : "Built private pack")
                  << " (" << profileName(selected) << ").\n";
        return 0;
    }
    Options o;
    if (!parse(argc, argv, o) || (o.stdio && fs::is_directory(id4::nativePath(o.input)))) {
        std::cerr << "Usage: " << argv[0]
                  << " [--all] <exe_or_POWERDS_dir> [--frames N] [--seed N] [--out-dir dir]"
                     " [--hd | --hd-audio | --hd-textures] [--hd-pack file.id4hd] [--export-hd dir]"
                     " [--click X,Y] [--json]\n";
        return 1;
    }
    if (!o.all && !fs::is_directory(id4::nativePath(o.input))) return run(o.input, o) ? 0 : 1;
    auto disks = id4::discoverMissionDisks(o.input);
    if (disks.empty()) {
        std::cerr << "No Mission Disk executables found under: " << o.input << "\n";
        return 1;
    }
    int passed = 0;
    for (const auto& d : disks) if (run(d.path, o)) ++passed;
    if (!o.json) std::cout << "Headless summary: " << passed << " passed, "
                           << disks.size() - passed << " failed.\n";
    return size_t(passed) == disks.size() ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
}
