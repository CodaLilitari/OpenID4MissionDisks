#pragma once
#include <string>
#include <vector>

#include "../extract/projector_loader.hpp"

namespace id4 {

struct RecompStats {
    int disksEmitted = 0;
    int scriptsEmitted = 0;
    int handlersEmitted = 0;
    int instructionsLifted = 0;
    int unsupportedOpcodes = 0;
};

// Translates all Director 4.04 Lscr handlers across one or more Mission Disks into
// standalone C++20 source code defining id4::registerStaticRecompiledScripts(DirectorEngine&, const std::string&).
bool emitRecompiledCpp(const std::vector<MovieData>& movies, const std::string& outPath,
                       RecompStats& stats, std::string& error);

} // namespace id4
