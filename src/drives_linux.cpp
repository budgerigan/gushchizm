#include "drives.hpp"
#include <fstream>
#include <set>
#include <sstream>
#include <string_view>

namespace gushchizm {
namespace {

// Linux escapes whitespace and literal backslashes in /proc/self/mountinfo.
// Decode once, so a real filename containing "\040" stays intact.
std::string mountPath(std::string_view field) {
    std::string path;
    path.reserve(field.size());
    while (!field.empty()) {
        if (field.starts_with("\\040")) path += ' ';
        else if (field.starts_with("\\011")) path += '\t';
        else if (field.starts_with("\\012")) path += '\n';
        else if (field.starts_with("\\134")) path += '\\';
        else {
            path += field.front();
            field.remove_prefix(1);
            continue;
        }
        field.remove_prefix(4);
    }
    return path;
}

bool userVolume(std::string_view path, std::string_view type, std::string_view source) {
    if (!path.starts_with('/') || path == "/") return false;
    auto under = [path](std::string_view base) {
        return path == base || (path.starts_with(base) && path[base.size()] == '/');
    };
    for (auto base : {"/dev", "/sys", "/proc", "/boot", "/efi", "/etc", "/usr",
                      "/var", "/snap", "/tmp", "/.snapshots", "/mnt/wsl", "/mnt/wslg"})
        if (under(base)) return false;
    if (under("/run") && !under("/run/media") && type != "fuse.gvfsd-fuse" &&
        type != "fuse.kio-fuse") return false;

    for (auto pseudo : {"tmpfs", "devtmpfs", "ramfs", "proc", "sysfs", "overlay", "autofs",
                        "squashfs", "fuse.snapfuse", "fuse.portal", "cgroup", "cgroup2", "nsfs"})
        if (type == pseudo) return false;

    // Include custom disk locations, network shares and desktop mounts even
    // when the source is a server name, a dataset or a virtual device.
    return source.starts_with("/dev/") || type.starts_with("fuse.") || type == "fuseblk" ||
           type == "zfs" || type == "nfs" || type == "nfs4" || type == "cifs" ||
           type == "smb3" || type == "9p" || type == "virtiofs" || type == "vboxsf" ||
           under("/media") || under("/run/media") || under("/mnt") || under("/Volumes");
}

} // namespace

std::vector<Drive> parseLinuxMounts(std::istream& input) {
    std::set<fs::path> mounts;
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        unsigned id, parent;
        std::string field, mount, type, source;
        // id, parent, major:minor, root, mount point, options, optional tags,
        // "-", filesystem type, source, superblock options.
        if (!(row >> id >> parent >> field >> field >> mount >> field)) continue;
        while (row >> field && field != "-") {}
        if (!(row >> type >> source) || !userVolume(mount, type, source)) continue;
        mounts.emplace(mountPath(mount));
    }

    std::vector<Drive> drives{{"/", "Filesystem"}};
    for (const auto& path : mounts) drives.push_back({path, utf(path.filename())});
    return drives;
}

std::vector<Drive> listDrives() {
    // Stay in this process's mount namespace. Even stat() can block on a
    // disconnected network share, so leave all filesystem access to Open.
    std::ifstream input("/proc/self/mountinfo");
    return parseLinuxMounts(input);
}

} // namespace gushchizm
