#pragma once

#ifdef _WIN32
#include "launcher/paths.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <vector>

namespace id4 {

// The narrow CRT argv silently replaces characters outside the active
// code page. Convert the original command line once for both players.
struct WindowsArguments {
    int count = 0;
    std::vector<std::string> strings;
    std::vector<char*> argv;
    WindowsArguments() {
        auto args = CommandLineToArgvW(GetCommandLineW(), &count);
        if (!args) throw std::runtime_error("Cannot read command line.");
        for (int i = 0; i < count; ++i) strings.push_back(pathText(args[i]));
        LocalFree(args);
        for (auto& str : strings) argv.push_back(str.data());
        argv.push_back(nullptr);
    }
};
} // namespace id4
#endif
