// The game's view of files: Xbox device paths mapped to folders on the host.
//
// The Xbox kernel names files by device path, for example
//   \Device\CdRom0\data\config\game.cfg     a file on the game disc
//   \Device\Harddisk0\Partition1\TDATA\...  the game's saves on the hard disk
// Drive letters such as D: are symbolic links to devices: "\??\D:" points to
// "\Device\CdRom0". The game creates more links itself (T: and U: for its save
// areas, Z: for its cache) through IoCreateSymbolicLink.
//
// FileSystem resolves such a path to a host path. Each device is a folder:
//   \Device\CdRom0                  the extracted disc (game-data), read-only
//   \Device\Harddisk0\Partition<N>  <user data>/harddisk/partition<N>
//   \Device\Harddisk0\Partition0  <user data>/harddisk/partition0.bin
// On the Xbox, partition 1 holds saves and partitions 3 to 5 are cache space.
// Partition 0 is not a folder but a small raw area at the start of the disk
// where the console keeps settings and a table of which game uses which
// cache partition, so it is a plain file the game reads and writes directly.
//
// Xbox paths ignore letter case, but Linux (and sometimes macOS) folders do
// not, so each part of a path is matched against the host folder's entries
// without regard to case.
//
// FileSystem only deals with names. The kernel functions that open, read and
// write files are in files.cpp.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace retricky::kernel {

// Where a guest path leads on the host.
struct ResolvedPath {
    std::filesystem::path hostPath;
    bool readOnly = false;
    // True for a raw device such as Partition0: hostPath is a file that
    // stands for the whole device.
    bool isRawDevice = false;
    // True for the device itself (for example "\Device\CdRom0" or "\??\D:"),
    // which the game opens to ask how much free space it has.
    bool isDeviceRoot = false;
    std::string devicePath; // The device, for example "\device\cdrom0" (lower case)
};

class FileSystem {
  public:
    // Makes "\Device\CdRom0" the disc folder and "\Device\Harddisk0\Partition<N>"
    // folders under userData, and links D: to the disc as the kernel does at boot.
    // Creates the hard-disk folders if they do not exist.
    void mount(const std::filesystem::path& gameData, const std::filesystem::path& userData);

    // Adds a device backed by a host folder. devicePath like "\Device\CdRom0".
    void addDevice(std::string_view devicePath, const std::filesystem::path& folder, bool readOnly);

    // Adds a raw device backed by a host file (see Partition0 above).
    void addRawDevice(std::string_view devicePath, const std::filesystem::path& file);

    // Symbolic links, for example "\??\T:" -> "\Device\Harddisk0\Partition1\TDATA\45410004".
    void createSymbolicLink(std::string_view linkName, std::string_view target);
    bool deleteSymbolicLink(std::string_view linkName);
    std::optional<std::string> symbolicLinkTarget(std::string_view linkName) const;

    // From now on the game reads this host file where it asks for guestPath, such as
    // "\\Device\\CdRom0\\data\\models\\gari.big". Nothing on the disc changes. An
    // earlier replacement for the same path is forgotten.
    void replaceFile(std::string_view guestPath, const std::filesystem::path& file);
    void removeReplacement(std::string_view guestPath);

    // Turns a full guest path (after any root directory has been joined to it)
    // into a host path. Follows symbolic links. Parts of the path that already
    // exist are matched without regard to case; parts that do not exist keep
    // the name the game gave (so the game can create them).
    // Returns nothing if the path is on no known device.
    std::optional<ResolvedPath> resolve(std::string_view guestPath) const;

  private:
    struct Device {
        std::filesystem::path folder; // Or the file, for a raw device
        bool readOnly = false;
        bool isRaw = false;
    };

    // Where a guest path leads once its symbolic links are followed: the device, or
    // nullptr if it is on none, and the names after it.
    struct Place {
        const std::pair<const std::string, Device>* device = nullptr;
        std::string rest;
    };
    Place findPlace(std::string_view guestPath) const;

    // Keys are lower case, so lookups ignore case.
    std::map<std::string, Device> devices_;
    std::map<std::string, std::string> symbolicLinks_;
    std::map<std::string, std::filesystem::path> replacements_; // By device and names.
};

// Lower-cases ASCII letters. Xbox paths are ASCII.
std::string toLowerAscii(std::string_view text);

// Whether name matches an Xbox wildcard pattern: '*' matches any run of
// characters, '?' any one character, and letter case is ignored. An empty
// pattern matches everything.
bool matchesWildcard(std::string_view name, std::string_view pattern);

// Finds the entry of folder whose name equals name without regard to case.
// Prefers an exact match. Returns nothing if there is none.
std::optional<std::filesystem::path> findIgnoringCase(const std::filesystem::path& folder,
                                                      std::string_view name);

} // namespace retricky::kernel
