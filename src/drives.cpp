#include "drives.hpp"
#include <algorithm>

namespace gushchizm {
namespace {
fs::path normalPath(const fs::path& path) {
    auto result = path.lexically_normal();
    if (result.filename().empty() && result.has_relative_path()) result = result.parent_path();
#ifdef _WIN32
    auto text = result.native();
    if (text.size() >= 2 && text[1] == L':' && text[0] >= L'a' && text[0] <= L'z')
        text[0] -= L'a' - L'A';
    return text;
#else
    return result;
#endif
}
} // namespace

int containingDrive(const std::vector<Drive>& drives, const fs::path& path) {
    const auto location = normalPath(path);
    int match = -1;
    std::size_t longest = 0;
    for (int i = 0; i < static_cast<int>(drives.size()); ++i) {
        const auto root = normalPath(drives[i].root);
        if (root.native().size() <= longest) continue;
        if (std::mismatch(root.begin(), root.end(), location.begin(), location.end()).first == root.end()) {
            match = i;
            longest = root.native().size();
        }
    }
    return match;
}

bool isDriveRoot(const fs::path& folder) {
    const auto path = normalPath(folder);
    if (!path.has_relative_path()) return true;
#ifdef _WIN32
    // A UNC share has a parent in path syntax, but the server is not a directory.
    if (!path.root_name().native().starts_with(L"\\\\")) return false;
    if (path.parent_path() == path.root_path()) return true;
    const auto relative = path.relative_path();
    if (path.root_name() == L"\\\\?" && relative.begin()->native() == L"UNC")
        return std::distance(relative.begin(), relative.end()) <= 3;
    return false;
#else
    for (const auto& drive : listDrives())
        if (drive.root == path) return true;
    return false;
#endif
}
} // namespace gushchizm
