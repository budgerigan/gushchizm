#include "drives.hpp"
#include <CoreFoundation/CoreFoundation.h>
#include <sys/mount.h>
#include <algorithm>
#include <cstdlib>
#include <memory>

namespace gushchizm {
namespace {
std::string startupName() {
    // The startup disk is mounted at /, which has no filename to display.
    std::string name = "Startup disk";
    auto url = CFURLCreateWithFileSystemPath(nullptr, CFSTR("/"), kCFURLPOSIXPathStyle, true);
    if (!url) return name;
    CFStringRef volume = nullptr;
    if (CFURLCopyResourcePropertyForKey(url, kCFURLVolumeNameKey, &volume, nullptr) && volume) {
        char text[1024];
        if (CFStringGetCString(volume, text, sizeof(text), kCFStringEncodingUTF8) && *text)
            name = text;
        CFRelease(volume);
    }
    CFRelease(url);
    return name;
}
} // namespace

std::vector<Drive> listDrives() {
    static const std::string startup = startupName();
    std::vector<Drive> result{{"/", startup}};
    // Use the mount table, not a directory scan that could wake a sleeping disk.
    struct statfs* mounts = nullptr;
    const int count = getmntinfo_r_np(&mounts, MNT_NOWAIT);
    std::unique_ptr<struct statfs, decltype(&std::free)> owner(mounts, std::free);
    for (int i = 0; i < count; ++i) {
        const auto& mount = mounts[i];
        if (mount.f_flags & (MNT_DONTBROWSE | MNT_ROOTFS)) continue;
        fs::path root(mount.f_mntonname);
        if (!root.is_absolute() || root == "/" || root == "/dev" ||
            root.native().starts_with("/System/") || root.native().starts_with("/private/var/vm"))
            continue;
        result.push_back({root, utf(root.filename())});
    }
    std::sort(result.begin() + 1, result.end(), [](const Drive& a, const Drive& b) {
        return a.root < b.root;
    });
    return result;
}
} // namespace gushchizm
