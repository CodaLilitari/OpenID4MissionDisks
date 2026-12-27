#pragma once

#include "runtime/enhancements.hpp"

#include <string_view>

namespace id4 {

inline bool readEnhancement(int& i, int argc, char** argv, Enhancements& options) {
    const std::string_view flag = argv[i];
    if (flag == "--hd") options.textures = options.audio = true;
    else if (flag == "--hd-textures") options.textures = true;
    else if (flag == "--hd-audio") options.audio = true;
    else if (flag == "--hd-pack" && i + 1 < argc && *argv[i + 1] && options.pack.empty())
        options.pack = argv[++i];
    else return false;
    return true;
}

inline void selectPackDefaults(Enhancements& options) {
    if (!options.pack.empty() && !options.audio && !options.textures)
        options.textures = options.audio = true;
}

// Keep explicit recipe arguments and files dropped on setup unambiguous.
inline bool recipeName(std::string_view name) {
    constexpr std::string_view suffix = ".id4recipe";
    if (name.size() < suffix.size()) return false;
    name.remove_prefix(name.size() - suffix.size());
    for (size_t i = 0; i < suffix.size(); ++i) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != suffix[i]) return false;
    }
    return true;
}

struct PlayerOptions {
    std::string path;
    Enhancements hd;
    bool setup = false;
    std::string recipe;
    bool parse(int argc, char** argv) {
        for (int i = 1; i < argc; ++i) {
            if (readEnhancement(i, argc, argv, hd)) continue;
            const std::string_view arg = argv[i];
            if (arg == "--setup" && !setup) {
                setup = true;
                continue;
            }
            if (arg == "--recipe") {
                if (!recipe.empty() || i + 1 >= argc || !recipeName(argv[i + 1]) ||
                    std::string_view(argv[i + 1]).starts_with("--")) return false;
                recipe = argv[++i];
                continue;
            }
            if (recipeName(arg)) {
                if (!recipe.empty() || arg.starts_with("--")) return false;
                recipe = argv[i];
                continue;
            }
            if (!path.empty() || !*argv[i] || std::string_view(argv[i]).starts_with("--")) return false;
            path = argv[i];
        }
        if (!recipe.empty()) {
            if (hd.textures || hd.audio || !hd.pack.empty()) return false;
            setup = true;
        }
        selectPackDefaults(hd);
        return true;
    }
};

inline constexpr char playerUsage[] =
    "OpenID4MissionDisks [--hd | --hd-textures | --hd-audio] [--hd-pack file.id4hd] [EXE or POWERDS]\n"
    "OpenID4MissionDisks --setup [--recipe file.id4recipe] [EXE or POWERDS]";

} // namespace id4
