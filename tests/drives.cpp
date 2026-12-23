#include "drives.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace gushchizm;
namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void checkPaths() {
#ifdef _WIN32
    const fs::path root = "C:/";
    require(isDriveRoot("c:\\"), "Lowercase drive root");
    require(isDriveRoot(R"(\\server\share\)"), "UNC share root");
    require(!isDriveRoot(R"(\\server\share\Music)"), "UNC subdirectory");
    require(isDriveRoot(R"(\\?\UNC\server\share)"), "Extended UNC share root");
    require(!isDriveRoot(R"(\\?\UNC\server\share\Music)"), "Extended UNC subdirectory");
#else
    const fs::path root = "/";
#endif
    require(isDriveRoot(root), "OS root");
    require(!isDriveRoot(root / "gushchizm-test" / "tracks"), "Ordinary subdirectory");

    const auto music = root / "Music";
    const std::vector<Drive> drives{
        {music, "Music"}, {root, "System"}, {music / "Albums", "Albums"}, {root / "Music 2", "Second"}
    };
    require(containingDrive({}, root) == -1, "Empty drive list");
    require(containingDrive(drives, root) == 1, "Short path matched a longer root");
    require(containingDrive(drives, music / "") == 0, "Trailing separator");
    require(containingDrive(drives, music / "Albums" / "Live") == 2, "Longest nested root");
    require(containingDrive(drives, music / "Albums" / ".." / "Live") == 0, "Parent component");
    require(containingDrive(drives, root / "Music 2" / "Live") == 3, "Sibling with a shared prefix");
    require(containingDrive(drives, root / "MusicBox") == 1, "Partial component matched");
#ifdef _WIN32
    require(containingDrive(drives, "c:/Music/Live") == 0, "Case-insensitive drive letter");
    require(containingDrive(drives, "D:/Music/Live") == -1, "Unlisted drive letter");
#endif
}

#ifdef __linux__
void checkMounts() {
    std::istringstream input(R"(
1 0 0:1 / / rw - overlay overlay rw
2 1 8:1 / /data rw - ext4 /dev/sda1 rw
3 1 8:2 / /run/media/user/Музыка\0402 rw shared:3 master:4 - exfat /dev/sdb1 rw
4 1 0:5 / /srv/NAS\134040 rw - nfs4 host:/audio rw
5 1 8:1 / /data rw - ext4 /dev/sda1 rw
6 1 0:3 / /mnt/cache rw - tmpfs tmpfs rw
7 1 7:0 / /snap/app/1 ro - squashfs /dev/loop0 ro
8 1 0:7 / /proc rw - proc proc rw
9 1 8:3 / /mnt/incomplete rw
)");
    const auto drives = parseLinuxMounts(input);
    require(drives.size() == 4 && drives[0].root == "/", "Noise, duplicate mounts or missing root");
    require(drives[1].root == "/data", "Custom data mount");
    require(drives[2].root == "/run/media/user/Музыка 2" && drives[2].label == "Музыка 2", "USB name");
    require(drives[3].root == R"(/srv/NAS\040)", "Network path decoded twice");
    std::istringstream empty;
    const auto fallback = parseLinuxMounts(empty);
    require(fallback.size() == 1 && fallback.front().root == "/", "Missing mount table fallback");
}
#endif
} // namespace

int main() try {
    const auto drives = listDrives();
    require(!drives.empty(), "No system drives found");
    for (const auto& drive : drives)
        require(drive.root.is_absolute() && !drive.label.empty(), "Invalid system drive");
    checkPaths();
#ifdef __linux__
    checkMounts();
#endif
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Drive test failed: " << e.what() << '\n';
    return 1;
}
