#pragma once

#include "../extract/projector_loader.hpp"
#include <filesystem>

namespace id4 {

// These choices are presentation-only. The script clock, palette indices,
// sample counts, geometry and original decoded buffers remain authoritative.
struct Enhancements {
    bool textures = false;
    bool audio = false;
    std::string pack;
};

inline constexpr int kHdRate = 48000;
size_t hdFrames(const SoundData& sound);
std::vector<int16_t> upscaleAudio(const SoundData& sound);
std::vector<uint32_t> upscaleTexture(const BitmapData& bitmap, int palette);

// Prepare a newly loaded candidate before it replaces the live movie.
// No filesystem work or resampling is performed in an audio callback.
bool prepareMedia(MovieData& movie, const Enhancements& options, std::string& error);
bool validatePack(const std::string& path, const std::string& disks);
// Export only decoded images and sound. The original projector remains
// authoritative for live palette colors, masks and sound timing.
bool exportOriginals(const MovieData& movie, const std::filesystem::path& fresh,
                     std::string& error);
bool exportMedia(const MovieData& movie, const std::string& directory, std::string& error);

} // namespace id4
