#include "drives.hpp"
#include <windows.h>

namespace gushchizm {
std::vector<Drive> listDrives() {
    // Let this browser thread handle missing media as an ordinary I/O error.
    const DWORD mode = GetThreadErrorMode();
    if (!(mode & SEM_FAILCRITICALERRORS))
        SetThreadErrorMode(mode | SEM_FAILCRITICALERRORS, nullptr);

    // Include removable and mapped drives without probing volumes or network shares.
    const DWORD mask = GetLogicalDrives();
    std::vector<Drive> drives;
    for (unsigned i = 0; i < 26; ++i) {
        if (!(mask & (DWORD{1} << i))) continue;
        wchar_t name[] = L"A:\\";
        name[0] = static_cast<wchar_t>(L'A' + i);
        const fs::path root(name);
        drives.push_back({root, "Drive " + utf(root.root_name())});
    }
    return drives;
}
} // namespace gushchizm
