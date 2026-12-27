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

struct PlayerOptions {
    std::string path;
    Enhancements hd;
    bool parse(int argc, char** argv) {
        for (int i = 1; i < argc; ++i) {
            if (readEnhancement(i, argc, argv, hd)) continue;
            if (!path.empty() || !*argv[i] || std::string_view(argv[i]).starts_with("--")) return false;
            path = argv[i];
        }
        selectPackDefaults(hd);
        return true;
    }
};

inline constexpr char playerUsage[] =
    "OpenID4MissionDisks [--hd | --hd-textures | --hd-audio] [--hd-pack file.id4hd] [EXE or POWERDS]";

} // namespace id4
