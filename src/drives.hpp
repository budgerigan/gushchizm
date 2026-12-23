#pragma once
#include "formats.hpp"
#include <iosfwd>
#include <vector>

namespace gushchizm {
struct Drive {
    fs::path root;
    std::string label;
};

std::vector<Drive> listDrives();
#ifdef __linux__
std::vector<Drive> parseLinuxMounts(std::istream& input);
#endif

// Match full path components so "Music" and "Music 2" can be separate volumes.
int containingDrive(const std::vector<Drive>& drives, const fs::path& path);
bool isDriveRoot(const fs::path& folder);
} // namespace gushchizm
