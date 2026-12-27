#pragma once
#include "launcher/disk_catalog.hpp"
#include "runtime/enhancements.hpp"

#include <filesystem>
#include <iosfwd>
#include <string_view>

namespace id4::setup {

namespace fs = std::filesystem;

// No recipe is executable. A recipe selects a published transform pair
// and pins the exact input and output for each supported disk.
enum class Profile { original, picture, sound, complete };

inline Profile profile(bool picture, bool sound) {
    return picture ? (sound ? Profile::complete : Profile::picture)
                   : (sound ? Profile::sound : Profile::original);
}
inline Enhancements settings(Profile choice) {
    return {choice == Profile::picture || choice == Profile::complete,
            choice == Profile::sound || choice == Profile::complete, {}};
}

std::string_view profileName(Profile choice);
std::string recipeText(Profile choice);
bool loadRecipe(const fs::path& file, Profile& choice, std::string& error);

struct Input {
    const DiskInfo* disk;
    fs::path file;
    bool fromFolder = false;
};
using Inputs = std::vector<Input>;

// Only directly selected files and the immediate children of a folder
// are inspected. Arbitrary paths never come from the recipe.
Inputs selectInputs(const std::vector<fs::path>& paths, std::string& error);
bool verifiedBytes(const Input& source, std::vector<uint8_t>& bytes);
bool buildPack(const Inputs& inputs, Profile choice, const fs::path& output, std::string& error);
bool writeDiskPack(MovieData& movie, Profile choice, const fs::path& output, std::string& error);
bool exactPack(const fs::path& file, const DiskInfo& disk, Profile choice);

} // namespace id4::setup
