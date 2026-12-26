#include "extract/projector_loader.hpp"
#include "launcher/disk_catalog.hpp"
#include "recomp/lingo_recomp.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

static void printUsage(const char* argv0) {
    std::cerr << "OpenID4MissionDisks — Director 4.04 Lingo-to-C++20 Static Recompiler\n"
              << "Usage:\n"
              << "  " << argv0 << " <mission_disk.exe> <out_recomp.cpp>\n"
              << "  " << argv0 << " --all <POWERDS_dir_or_mission_disk.exe> <out_recomp.cpp>\n";
}

int main(int argc, char** argv) {
    bool allMode = false;
    std::string inputPath;
    std::string outPath;

    if (argc == 3) {
        inputPath = argv[1];
        outPath = argv[2];
    } else if (argc == 4 && std::string(argv[1]) == "--all") {
        allMode = true;
        inputPath = argv[2];
        outPath = argv[3];
    } else {
        printUsage(argv[0]);
        return 1;
    }

    std::vector<id4::MovieData> movies;
    std::string err;

    // A single explicit file need not satisfy directory discovery filters.
    std::error_code ec;
    if (allMode && !std::filesystem::is_regular_file(inputPath, ec)) {
        auto disks = id4::discoverMissionDisks(inputPath);
        if (disks.empty()) {
            std::cerr << "Error: no ID4 Mission Disk executables found under: " << inputPath << "\n";
            return 1;
        }
        for (const auto& d : disks) {
            id4::MovieData m;
            if (!id4::loadDirector4Projector(d.path, m, err)) {
                std::cerr << "Error loading " << d.path << ": " << err << "\n";
                return 1;
            }
            std::cout << "  Loaded [" << m.diskNumber << "] " << m.diskSlug
                      << " (" << m.scripts.size() << " scripts, " << m.scoreFrames.size() << " frames)\n";
            movies.push_back(std::move(m));
        }
    } else {
        id4::MovieData m;
        if (!id4::loadDirector4Projector(inputPath, m, err)) {
            std::cerr << "Error loading " << inputPath << ": " << err << "\n";
            return 1;
        }
        movies.push_back(std::move(m));
    }

    for (const auto& movie : movies) {
        if (std::filesystem::equivalent(movie.sourcePath, outPath, ec)) {
            std::cerr << "Choose a separate output file. Projectors are read-only.\n";
            return 1;
        }
    }
    id4::RecompStats stats;
    if (!id4::emitRecompiledCpp(movies, outPath, stats, err)) {
        std::cerr << "Recompile error: " << err << "\n";
        return stats.unsupportedOpcodes > 0 ? 2 : 1;
    }

    std::cout << "Statically recompiled " << stats.disksEmitted << " disk(s): "
              << stats.scriptsEmitted << " scripts, "
              << stats.handlersEmitted << " handlers, "
              << stats.instructionsLifted << " Lingo instructions -> " << outPath << "\n";
    return 0;
}
