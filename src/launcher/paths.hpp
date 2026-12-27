#pragma once

#include <filesystem>
#include <string>

namespace id4 {

// Use UTF-8 for paths passed between the front ends and the engine.
// Keep filesystem I/O in the platform's native character type.
inline std::filesystem::path nativePath(const std::string& path) {
#ifdef _WIN32
    return std::filesystem::path(std::u8string(path.begin(), path.end()));
#else
    return path;
#endif
}
inline std::string pathText(const std::filesystem::path& path) {
#ifdef _WIN32
    const auto s = path.u8string();
    return std::string(s.begin(), s.end());
#else
    return path.string();
#endif
}

// Staging is on the same filesystem. Only publish to a new name.
bool publishNewFile(const std::filesystem::path& staged, const std::filesystem::path& path);

} // namespace id4
