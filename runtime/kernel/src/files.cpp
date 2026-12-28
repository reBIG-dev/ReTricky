// Kernel functions for files, folders, volumes and symbolic links.
//
// Paths are turned into host paths by FileSystem (file_system.h). Each open
// file gets a small kernel object in guest memory, so the game can hold a
// handle to it and wait on it, and an OpenFile on the host side with the real
// file. Reads and writes finish before the function returns, so the object is
// always signalled ("no I/O in progress").

#include "files.h"

#include "kernel_context.h"
#include "kernel_functions.h"
#include "objects.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <span>
#include <system_error>
#include <vector>

namespace retricky::kernel {

namespace {

// The handle value that means "relative to \??\" (ObDosDevicesDirectory()).
constexpr std::uint32_t kDosDevicesDirectoryHandle = 0xFFFFFFFD;

// CreateDisposition: what to do if the file does or does not exist.
constexpr std::uint32_t kFileSupersede = 0;
constexpr std::uint32_t kFileOpen = 1;
constexpr std::uint32_t kFileCreate = 2;
constexpr std::uint32_t kFileOverwrite = 4;
constexpr std::uint32_t kFileOverwriteIf = 5; // 3, "open if", needs no special case

// What happened, reported in the I/O status block's Information field.
constexpr std::uint32_t kFileSuperseded = 0;
constexpr std::uint32_t kFileOpened = 1;
constexpr std::uint32_t kFileCreated = 2;
constexpr std::uint32_t kFileOverwritten = 3;

// CreateOptions
constexpr std::uint32_t kDirectoryFile = 0x00000001;
constexpr std::uint32_t kNonDirectoryFile = 0x00000040;
constexpr std::uint32_t kDeleteOnClose = 0x00001000;

// Access rights that change a file.
constexpr std::uint32_t kWriteAccess = 0x00000002 /* write data */ | 0x00000004 /* append */ |
                                       0x00000100 /* write attributes */ | 0x00010000 /* delete */ |
                                       0x10000000 /* all */ | 0x40000000 /* generic write */;

// File attributes
constexpr std::uint32_t kAttributeReadOnly = 0x01;
constexpr std::uint32_t kAttributeDirectory = 0x10;
constexpr std::uint32_t kAttributeNormal = 0x80;

// Information classes (FILE_INFORMATION_CLASS and FS_INFORMATION_CLASS).
constexpr std::uint32_t kFileDirectoryInformation = 1;
constexpr std::uint32_t kFileBasicInformation = 4;
constexpr std::uint32_t kFileStandardInformation = 5;
constexpr std::uint32_t kFileRenameInformation = 10;
constexpr std::uint32_t kFileDispositionInformation = 13;
constexpr std::uint32_t kFilePositionInformation = 14;
constexpr std::uint32_t kFileAllocationInformation = 19;
constexpr std::uint32_t kFileEndOfFileInformation = 20;
constexpr std::uint32_t kFileNetworkOpenInformation = 34;

constexpr std::uint32_t kFsVolumeInformation = 1;
constexpr std::uint32_t kFsSizeInformation = 3;
constexpr std::uint32_t kFsDeviceInformation = 4;
constexpr std::uint32_t kFsAttributeInformation = 5;
constexpr std::uint32_t kFsFullSizeInformation = 7;

// A read or write offset that means "at the current position" or "at the end".
constexpr std::uint64_t kUseFilePointerPosition = 0xFFFFFFFFFFFFFFFEull;
constexpr std::uint64_t kWriteToEndOfFile = 0xFFFFFFFFFFFFFFFFull;

// Sizes reported for the hard disk: 16 KiB clusters (the Xbox's "blocks") of
// 512-byte sectors. Free space is what the host has, capped at the total.
constexpr std::uint64_t kHardDiskClusterSize = 16 * 1024;
constexpr std::uint64_t kHardDiskSectorSize = 512;

// Where each partition of the console's 8 GB hard disk starts and how big it
// is. Partition 0 holds settings, 1 saves (E:), 2 system files (C:), 3 to 5
// cache space (X:, Y:, Z:).
struct Partition {
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
};
constexpr std::array<Partition, 6> kPartitions = {{
    {0x00000000, 0x00080000},
    {0xABE80000, 0x131F00000},
    {0x8CA80000, 0x1F400000},
    {0x00080000, 0x2EE00000},
    {0x2EE80000, 0x2EE00000},
    {0x5DC80000, 0x2EE00000},
}};

// The partition number of a device path such as "\device\harddisk0\partition3",
// or nothing for other devices.
std::optional<std::size_t> partitionNumber(const std::string& devicePath) {
    constexpr std::string_view kPrefix = "\\device\\harddisk0\\partition";
    if (devicePath.size() != kPrefix.size() + 1 ||
        devicePath.compare(0, kPrefix.size(), kPrefix) != 0) {
        return std::nullopt;
    }
    const auto number = static_cast<std::size_t>(devicePath.back() - '0');
    return number < kPartitions.size() ? std::optional(number) : std::nullopt;
}

std::uint64_t partitionSize(const OpenFile& file) {
    const auto number = partitionNumber(file.devicePath);
    return number ? kPartitions[*number].size : kPartitions[1].size;
}

// Device control codes (IOCTLs) the game's libraries send.
constexpr std::uint32_t kIoctlDiskGetDriveGeometry = 0x00070000;
constexpr std::uint32_t kIoctlDiskGetPartitionInfo = 0x00074004;
constexpr std::uint64_t kDiscSectorSize = 2048;

// Seconds from 1601 (the kernel's time base) to 1970 (the host's).
constexpr std::uint64_t kUnits1601To1970 = 116444736000000000ull;

// ---- Reading and writing guest structures ----

// An ANSI_STRING / OBJECT_STRING: +0 length, +2 maximum length, +4 buffer.
std::string readCountedString(std::uint32_t address) {
    if (address == 0) {
        return {};
    }
    const std::uint16_t length = memory().read16(address);
    const std::uint32_t buffer = memory().read32(address + 4);
    std::string text(length, '\0');
    memory().readBytes(buffer, std::as_writable_bytes(std::span(text.data(), text.size())));
    return text;
}

void write64(std::uint32_t address, std::uint64_t value) {
    memory().write32(address, static_cast<std::uint32_t>(value));
    memory().write32(address + 4, static_cast<std::uint32_t>(value >> 32));
}

std::uint64_t read64(std::uint32_t address) {
    return memory().read32(address) | (std::uint64_t(memory().read32(address + 4)) << 32);
}

// An IO_STATUS_BLOCK: +0 status, +4 information (usually a byte count).
std::uint32_t finishIo(std::uint32_t ioStatusBlock, std::uint32_t status,
                       std::uint32_t information) {
    if (ioStatusBlock != 0) {
        memory().write32(ioStatusBlock, status);
        memory().write32(ioStatusBlock + 4, information);
    }
    return status;
}

// ---- Open files ----

OpenFile* fileFor(std::uint32_t handle) {
    const auto found = context().openFiles.find(objectForHandle(handle));
    return found == context().openFiles.end() ? nullptr : found->second.get();
}

// The full guest path an OBJECT_ATTRIBUTES names: +0 root directory handle,
// +4 name (counted string), +8 attributes.
std::optional<std::string> pathFromObjectAttributes(std::uint32_t objectAttributes) {
    const std::uint32_t root = memory().read32(objectAttributes);
    const std::string name = readCountedString(memory().read32(objectAttributes + 4));
    if (root == 0) {
        return name;
    }
    if (root == kDosDevicesDirectoryHandle) {
        return "\\??\\" + name;
    }
    const OpenFile* folder = fileFor(root);
    if (folder == nullptr) {
        return std::nullopt;
    }
    return folder->guestPath + "\\" + name;
}

std::uint64_t fileSize(const OpenFile& file) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(file.hostPath, error);
    return error ? 0 : static_cast<std::uint64_t>(size);
}

// A host file time as the kernel's 100-nanosecond units since 1601.
std::uint64_t kernelTime(std::filesystem::file_time_type time) {
    // file_clock has no portable conversion yet, so go through "now" on both clocks.
    const auto sinceNow = time - std::filesystem::file_time_type::clock::now();
    const auto system = std::chrono::system_clock::now() +
                        std::chrono::duration_cast<std::chrono::system_clock::duration>(sinceNow);
    const auto units =
        std::chrono::duration_cast<std::chrono::nanoseconds>(system.time_since_epoch()).count() /
        100;
    return units < 0 ? 0 : static_cast<std::uint64_t>(units) + kUnits1601To1970;
}

std::uint64_t lastWriteTime(const std::filesystem::path& path) {
    std::error_code error;
    const auto time = std::filesystem::last_write_time(path, error);
    return error ? 0 : kernelTime(time);
}

std::uint32_t attributesOf(bool isDirectory, bool readOnly) {
    if (isDirectory) {
        return kAttributeDirectory | (readOnly ? kAttributeReadOnly : 0);
    }
    return readOnly ? kAttributeReadOnly : kAttributeNormal;
}

// The four times of FILE_BASIC_INFORMATION and friends (creation, last access,
// last write, change). The host only reliably has the last write time.
void writeTimes(std::uint32_t address, std::uint64_t time) {
    for (std::uint32_t i = 0; i < 4; ++i) {
        write64(address + 8 * i, time);
    }
}

std::uint64_t roundUpToCluster(std::uint64_t size) {
    return (size + kHardDiskClusterSize - 1) / kHardDiskClusterSize * kHardDiskClusterSize;
}

bool openStream(OpenFile& file) {
    if (!file.readOnly) {
        file.stream.open(file.hostPath, std::ios::in | std::ios::out | std::ios::binary);
        if (file.stream.is_open()) {
            return true;
        }
        file.stream.clear();
        file.readOnly = true; // For example a file the host marks read-only.
    }
    file.stream.open(file.hostPath, std::ios::in | std::ios::binary);
    return file.stream.is_open();
}

// Gives the open file a kernel object and the game a handle to it.
std::uint32_t addOpenFile(std::unique_ptr<OpenFile> file) {
    const std::uint32_t object = allocateKernelObject(kDispatcherHeaderSize);
    memory().write8(object, object_type::kNotificationEvent);
    memory().write8(object + 2, kDispatcherHeaderSize / 4);
    memory().write32(object + kSignalStateOffset, 1);
    context().openFiles[object] = std::move(file);
    return createHandle(object);
}

// Signals the event a read or write was given, if any, the way the console
// does when the I/O finishes.
void signalCompletion(std::uint32_t eventHandle) {
    if (eventHandle == 0) {
        return;
    }
    const std::uint32_t event = objectForHandle(eventHandle);
    if (event != 0) {
        setSignalState(event, 1);
    }
}

void requireNoApc(std::uint32_t apcRoutine, std::string_view function) {
    if (apcRoutine != 0) {
        core::fatalError("kernel", std::string(function) +
                                       " was given a completion routine (APC). ReTricky "
                                       "does not support those yet.");
    }
}

// The shared part of NtCreateFile and NtOpenFile.
std::uint32_t createFile(std::uint32_t handleOut, std::uint32_t desiredAccess,
                         std::uint32_t objectAttributes, std::uint32_t ioStatusBlock,
                         std::uint32_t disposition, std::uint32_t options) {
    const std::optional<std::string> guestPath = pathFromObjectAttributes(objectAttributes);
    if (!guestPath) {
        return finishIo(ioStatusBlock, status::kInvalidHandle, 0);
    }
    const std::optional<ResolvedPath> resolved = context().fileSystem.resolve(*guestPath);
    if (!resolved) {
        core::logWarning("files", "The game opened " + *guestPath +
                                      ", which is on no device ReTricky knows");
        return finishIo(ioStatusBlock, status::kObjectPathNotFound, 0);
    }

    auto file = std::make_unique<OpenFile>();
    file->guestPath = *guestPath;
    file->hostPath = resolved->hostPath;
    file->readOnly = resolved->readOnly;
    file->isDeviceRoot = resolved->isDeviceRoot || resolved->isRawDevice;
    file->devicePath = resolved->devicePath;
    file->deleteOnClose = (options & kDeleteOnClose) != 0;

    std::error_code error;
    const bool exists = std::filesystem::exists(file->hostPath, error);
    const bool parentExists = std::filesystem::is_directory(file->hostPath.parent_path(), error);
    const bool wantsWrite = (desiredAccess & kWriteAccess) != 0;
    std::uint32_t information = kFileOpened;

    if (exists) {
        file->isDirectory = std::filesystem::is_directory(file->hostPath, error);
        if (disposition == kFileCreate) {
            return finishIo(ioStatusBlock, status::kObjectNameCollision, 0);
        }

        if ((options & kDirectoryFile) != 0 && !file->isDirectory) {
            return finishIo(ioStatusBlock, status::kNotADirectory, 0);
        }

        if ((options & kNonDirectoryFile) != 0 && file->isDirectory) {
            return finishIo(ioStatusBlock, status::kFileIsADirectory, 0);
        }

        const bool overwrite = disposition == kFileSupersede || disposition == kFileOverwrite ||
                               disposition == kFileOverwriteIf;
        if (overwrite) {
            if (file->isDirectory) {
                return finishIo(ioStatusBlock, status::kInvalidParameter, 0);
            }

            if (file->readOnly) {
                return finishIo(ioStatusBlock, status::kAccessDenied, 0);
            }

            std::filesystem::resize_file(file->hostPath, 0, error);
            information = disposition == kFileSupersede ? kFileSuperseded : kFileOverwritten;
        }
    } else {
        if (disposition == kFileOpen || disposition == kFileOverwrite) {
            core::logDebug("files", "Not found: " + *guestPath);
            return finishIo(
                ioStatusBlock,
                parentExists ? status::kObjectNameNotFound : status::kObjectPathNotFound, 0);
        }

        if (!parentExists) {
            return finishIo(ioStatusBlock, status::kObjectPathNotFound, 0);
        }

        if (file->readOnly) {
            return finishIo(ioStatusBlock, status::kMediaWriteProtected, 0);
        }

        if ((options & kDirectoryFile) != 0) {
            file->isDirectory = true;
            std::filesystem::create_directory(file->hostPath, error);
        } else {
            std::ofstream(file->hostPath, std::ios::binary);
        }

        information = kFileCreated;
        core::logInfo("files", "Created " + *guestPath);
    }

    if (wantsWrite && file->readOnly) {
        return finishIo(ioStatusBlock, status::kAccessDenied, 0);
    }
    if (!file->isDirectory && !openStream(*file)) {
        core::logWarning("files", "Could not open " + file->hostPath.string());
        return finishIo(ioStatusBlock, status::kAccessDenied, 0);
    }

    if (file->readOnly && !file->isDirectory) {
        // Files from the disc: few enough to show what the game is loading.
        core::logInfo("files", "Loading " + *guestPath);
    } else {
        core::logDebug("files", "Opened " + *guestPath + " as " + file->hostPath.string());
    }
    memory().write32(handleOut, addOpenFile(std::move(file)));
    return finishIo(ioStatusBlock, status::kSuccess, information);
}

// Where a read or write starts: the given offset or the current position.
std::uint64_t startOffset(const OpenFile& file, std::uint32_t byteOffsetAddress) {
    if (byteOffsetAddress == 0) {
        return file.position;
    }
    const std::uint64_t offset = read64(byteOffsetAddress);
    if (offset == kUseFilePointerPosition) {
        return file.position;
    }
    if (offset == kWriteToEndOfFile) {
        return fileSize(file);
    }
    return offset;
}

// Fills one FILE_DIRECTORY_INFORMATION entry. Returns false if it does not fit.
//   +0x00 next entry offset   +0x04 file index   +0x08 four times
//   +0x28 end of file         +0x30 allocation size
//   +0x38 attributes          +0x3C name length  +0x40 name (not terminated)
bool writeDirectoryEntry(const std::filesystem::directory_entry& entry, bool readOnly,
                         std::uint32_t address, std::uint32_t length) {
    constexpr std::uint32_t kNameOffset = 0x40;
    const std::string name = entry.path().filename().string();
    if (length < kNameOffset + name.size()) {
        return false;
    }
    std::error_code error;
    const bool isDirectory = entry.is_directory(error);
    const std::uint64_t size = isDirectory ? 0 : entry.file_size(error);

    memory().fill(address, kNameOffset, 0);
    writeTimes(address + 0x08, lastWriteTime(entry.path()));
    write64(address + 0x28, size);
    write64(address + 0x30, roundUpToCluster(size));
    memory().write32(address + 0x38, attributesOf(isDirectory, readOnly));
    memory().write32(address + 0x3C, static_cast<std::uint32_t>(name.size()));
    memory().writeBytes(address + kNameOffset, std::as_bytes(std::span(name.data(), name.size())));
    return true;
}

void startListing(OpenFile& folder, const std::string& pattern) {
    folder.listing.clear();
    folder.nextListingEntry = 0;
    folder.listingStarted = true;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(folder.hostPath, error)) {
        if (matchesWildcard(entry.path().filename().string(), pattern)) {
            folder.listing.push_back(entry);
        }
    }
    std::sort(folder.listing.begin(), folder.listing.end(), [](const auto& a, const auto& b) {
        return a.path().filename() < b.path().filename();
    });
}

} // namespace

void releaseFileObject(std::uint32_t object) {
    KernelContext& kernel = context();
    kernel.openSymbolicLinks.erase(object);

    const auto found = kernel.openFiles.find(object);
    if (found == kernel.openFiles.end()) {
        return;
    }
    OpenFile& file = *found->second;
    file.stream.close();
    if (file.deleteOnClose) {
        std::error_code error;
        std::filesystem::remove(file.hostPath, error);
        core::logInfo("files", "Deleted " + file.guestPath);
    }
    kernel.openFiles.erase(found);
}

void replaceFile(std::string_view guestPath, const std::filesystem::path& file) {
    context().fileSystem.replaceFile(guestPath, file);
}

void removeFileReplacement(std::string_view guestPath) {
    context().fileSystem.removeReplacement(guestPath);
}

std::optional<std::filesystem::path> hostPath(std::string_view guestPath) {
    const std::optional<ResolvedPath> resolved = context().fileSystem.resolve(guestPath);
    return resolved ? std::optional(resolved->hostPath) : std::nullopt;
}

void mountFolders(const std::filesystem::path& gameData, const std::filesystem::path& userData) {
    context().fileSystem.mount(gameData, userData);
}

// ---- Opening ----

std::uint64_t NtCreateFile(KernelCall& call) {
    // (handle out, access, object attributes, I/O status, allocation size,
    //  file attributes, share access, disposition, options)
    return createFile(call.argument(0), call.argument(1), call.argument(2), call.argument(3),
                      call.argument(7), call.argument(8));
}

std::uint64_t NtOpenFile(KernelCall& call) {
    // (handle out, access, object attributes, I/O status, share access, options)
    return createFile(call.argument(0), call.argument(1), call.argument(2), call.argument(3),
                      kFileOpen, call.argument(5));
}

// ---- Reading and writing ----

std::uint64_t NtReadFile(KernelCall& call) {
    // (handle, event, APC routine, APC context, I/O status, buffer, length, offset)
    OpenFile* file = fileFor(call.argument(0));
    const std::uint32_t ioStatusBlock = call.argument(4);
    const std::uint32_t buffer = call.argument(5);
    const std::uint32_t length = call.argument(6);
    requireNoApc(call.argument(2), "NtReadFile");

    if (file == nullptr) {
        return status::kInvalidHandle;
    }

    if (file->isDirectory && file->isDeviceRoot) {
        // Reading a hard-disk partition's raw sectors. The partition is a host
        // folder, so there are no sectors: they read as zeros (unformatted).
        memory().fill(buffer, length, 0);
        signalCompletion(call.argument(1));
        return finishIo(ioStatusBlock, status::kSuccess, length);
    }

    if (file->isDirectory) {
        return finishIo(ioStatusBlock, status::kInvalidDeviceRequest, 0);
    }

    const std::uint64_t offset = startOffset(*file, call.argument(7));
    const std::uint64_t size = fileSize(*file);
    if (offset >= size && length > 0) {
        signalCompletion(call.argument(1));
        return finishIo(ioStatusBlock, status::kEndOfFile, 0);
    }
    const auto count = static_cast<std::uint32_t>(std::min<std::uint64_t>(length, size - offset));

    std::vector<std::byte> data(count);
    file->stream.clear();
    file->stream.seekg(static_cast<std::streamoff>(offset));
    file->stream.read(reinterpret_cast<char*>(data.data()), count);
    const auto read = static_cast<std::uint32_t>(file->stream.gcount());
    memory().writeBytes(buffer, std::span(data.data(), read));
    file->position = offset + read;

    signalCompletion(call.argument(1));
    return finishIo(ioStatusBlock, status::kSuccess, read);
}

std::uint64_t NtWriteFile(KernelCall& call) {
    // (handle, event, APC routine, APC context, I/O status, buffer, length, offset)
    OpenFile* file = fileFor(call.argument(0));
    const std::uint32_t ioStatusBlock = call.argument(4);
    const std::uint32_t buffer = call.argument(5);
    const std::uint32_t length = call.argument(6);
    requireNoApc(call.argument(2), "NtWriteFile");

    if (file == nullptr) {
        return status::kInvalidHandle;
    }

    if (file->isDirectory && file->isDeviceRoot && !file->readOnly) {
        // Writing a hard-disk partition's raw sectors: the game formatting its
        // cache partition. The partition is a host folder, which needs no
        // formatting, so the data is accepted and dropped.
        core::logDebug("files", "Raw write to " + file->guestPath + " ignored (formatting)");
        signalCompletion(call.argument(1));
        return finishIo(ioStatusBlock, status::kSuccess, length);
    }

    if (file->isDirectory) {
        return finishIo(ioStatusBlock, status::kInvalidDeviceRequest, 0);
    }

    if (file->readOnly) {
        return finishIo(ioStatusBlock, status::kAccessDenied, 0);
    }

    const std::uint64_t offset = startOffset(*file, call.argument(7));
    std::vector<std::byte> data(length);
    memory().readBytes(buffer, data);
    file->stream.clear();
    file->stream.seekp(static_cast<std::streamoff>(offset));
    file->stream.write(reinterpret_cast<const char*>(data.data()), length);
    file->stream.flush(); // So file sizes and other handles see the new data at once.
    file->position = offset + length;

    signalCompletion(call.argument(1));
    return finishIo(ioStatusBlock, file->stream ? status::kSuccess : status::kAccessDenied, length);
}

std::uint64_t NtFlushBuffersFile(KernelCall& call) {
    // (handle, I/O status)
    OpenFile* file = fileFor(call.argument(0));
    if (file == nullptr) {
        return status::kInvalidHandle;
    }
    if (file->stream.is_open()) {
        file->stream.flush();
    }
    return finishIo(call.argument(1), status::kSuccess, 0);
}

// ---- File information ----

std::uint64_t NtQueryInformationFile(KernelCall& call) {
    // (handle, I/O status, buffer, length, information class)
    OpenFile* file = fileFor(call.argument(0));
    const std::uint32_t ioStatusBlock = call.argument(1);
    const std::uint32_t buffer = call.argument(2);
    const std::uint32_t length = call.argument(3);
    const std::uint32_t informationClass = call.argument(4);
    if (file == nullptr) {
        return status::kInvalidHandle;
    }

    const std::uint64_t size = file->isDirectory ? 0 : fileSize(*file);
    const std::uint32_t attributes = attributesOf(file->isDirectory, file->readOnly);
    const std::uint64_t time = lastWriteTime(file->hostPath);
    std::uint32_t needed = 0;

    switch (informationClass) {
    case kFileBasicInformation: // four times, attributes
        needed = 0x28;
        if (length >= needed) {
            memory().fill(buffer, needed, 0);
            writeTimes(buffer, time);
            memory().write32(buffer + 0x20, attributes);
        }
        break;
    case kFileStandardInformation: // allocation size, end of file, links, delete pending, folder
        needed = 0x18;

        if (length >= needed) {
            memory().fill(buffer, needed, 0);
            write64(buffer + 0x00, roundUpToCluster(size));
            write64(buffer + 0x08, size);
            memory().write32(buffer + 0x10, 1);
            memory().write8(buffer + 0x14, file->deleteOnClose ? 1 : 0);
            memory().write8(buffer + 0x15, file->isDirectory ? 1 : 0);
        }
        break;
    case kFilePositionInformation:
        needed = 8;

        if (length >= needed) {
            write64(buffer, file->position);
        }
        break;
    case kFileNetworkOpenInformation: // four times, allocation size, end of file, attributes
        needed = 0x38;

        if (length >= needed) {
            memory().fill(buffer, needed, 0);
            writeTimes(buffer, time);
            write64(buffer + 0x20, roundUpToCluster(size));
            write64(buffer + 0x28, size);
            memory().write32(buffer + 0x30, attributes);
        }
        break;
    default:
        core::logWarning("files", "NtQueryInformationFile: information class " +
                                      std::to_string(informationClass) + " is not supported");
        return finishIo(ioStatusBlock, status::kInvalidInfoClass, 0);
    }

    if (length < needed) {
        return finishIo(ioStatusBlock, status::kInfoLengthMismatch, 0);
    }

    return finishIo(ioStatusBlock, status::kSuccess, needed);
}

std::uint64_t NtSetInformationFile(KernelCall& call) {
    // (handle, I/O status, buffer, length, information class)
    OpenFile* file = fileFor(call.argument(0));
    const std::uint32_t ioStatusBlock = call.argument(1);
    const std::uint32_t buffer = call.argument(2);
    const std::uint32_t informationClass = call.argument(4);
    if (file == nullptr) {
        return status::kInvalidHandle;
    }
    std::error_code error;

    switch (informationClass) {
    case kFilePositionInformation:
        file->position = read64(buffer);
        break;
    case kFileBasicInformation:
    case kFileAllocationInformation:
        break; // Times, attributes and reserved space: nothing to keep on the host.
    case kFileEndOfFileInformation:
        if (file->readOnly || file->isDirectory) {
            return finishIo(ioStatusBlock, status::kAccessDenied, 0);
        }

        file->stream.flush();
        std::filesystem::resize_file(file->hostPath, read64(buffer), error);
        break;
    case kFileDispositionInformation:
        if (file->readOnly) {
            return finishIo(ioStatusBlock, status::kAccessDenied, 0);
        }

        file->deleteOnClose = memory().read8(buffer) != 0;
        if (file->deleteOnClose && file->isDirectory &&
            !std::filesystem::is_empty(file->hostPath, error)) {
            file->deleteOnClose = false;
            return finishIo(ioStatusBlock, status::kDirectoryNotEmpty, 0);
        }
        break;
    case kFileRenameInformation: {
        // +0 replace if exists, +4 root directory handle, +8 new name (counted string)
        if (file->readOnly) {
            return finishIo(ioStatusBlock, status::kAccessDenied, 0);
        }

        const bool replace = memory().read8(buffer) != 0;
        const std::uint32_t root = memory().read32(buffer + 4);
        std::string newPath = readCountedString(buffer + 8);
        if (root != 0) {
            const OpenFile* folder = fileFor(root);
            if (folder == nullptr) {
                return finishIo(ioStatusBlock, status::kInvalidHandle, 0);
            }

            newPath = folder->guestPath + "\\" + newPath;
        }

        const std::optional<ResolvedPath> target = context().fileSystem.resolve(newPath);
        if (!target || target->readOnly) {
            return finishIo(ioStatusBlock, status::kObjectPathNotFound, 0);
        }

        if (std::filesystem::exists(target->hostPath, error) && !replace) {
            return finishIo(ioStatusBlock, status::kObjectNameCollision, 0);
        }

        // Windows cannot rename an open file, so close it around the rename.
        file->stream.close();
        std::filesystem::rename(file->hostPath, target->hostPath, error);
        if (!error) {
            core::logInfo("files", "Renamed " + file->guestPath + " to " + newPath);
            file->hostPath = target->hostPath;
            file->guestPath = newPath;
        }

        if (!file->isDirectory) {
            openStream(*file);
        }

        if (error) {
            return finishIo(ioStatusBlock, status::kAccessDenied, 0);
        }
        break;
    }
    default:
        core::logWarning("files", "NtSetInformationFile: information class " +
                                      std::to_string(informationClass) + " is not supported");
        return finishIo(ioStatusBlock, status::kInvalidInfoClass, 0);
    }

    return finishIo(ioStatusBlock, status::kSuccess, 0);
}

std::uint64_t NtQueryVolumeInformationFile(KernelCall& call) {
    // (handle, I/O status, buffer, length, information class)
    OpenFile* file = fileFor(call.argument(0));
    const std::uint32_t ioStatusBlock = call.argument(1);
    const std::uint32_t buffer = call.argument(2);
    const std::uint32_t length = call.argument(3);
    const std::uint32_t informationClass = call.argument(4);
    if (file == nullptr) {
        return status::kInvalidHandle;
    }

    // The disc is full and has 2 KiB sectors; the hard disk partitions report
    // the host's free space, capped at a partition's size.
    const bool isDisc = file->readOnly;
    const std::uint64_t clusterSize = isDisc ? kDiscSectorSize : kHardDiskClusterSize;
    const std::uint64_t sectorSize = isDisc ? kDiscSectorSize : kHardDiskSectorSize;
    std::uint64_t freeBytes = 0;
    if (!isDisc) {
        std::error_code error;
        const std::filesystem::space_info space = std::filesystem::space(file->hostPath, error);
        freeBytes = error ? 0 : std::min<std::uint64_t>(space.available, partitionSize(*file));
    }
    const std::uint64_t totalClusters = partitionSize(*file) / clusterSize;
    const std::uint64_t freeClusters = freeBytes / clusterSize;
    const auto sectorsPerCluster = static_cast<std::uint32_t>(clusterSize / sectorSize);
    std::uint32_t needed = 0;

    switch (informationClass) {
    case kFsSizeInformation: // total, available, sectors per cluster, bytes per sector
        needed = 0x18;
        if (length >= needed) {
            write64(buffer + 0x00, totalClusters);
            write64(buffer + 0x08, freeClusters);
            memory().write32(buffer + 0x10, sectorsPerCluster);
            memory().write32(buffer + 0x14, static_cast<std::uint32_t>(sectorSize));
        }
        break;
    case kFsFullSizeInformation: // total, available to caller, actually available, ...
        needed = 0x20;

        if (length >= needed) {
            write64(buffer + 0x00, totalClusters);
            write64(buffer + 0x08, freeClusters);
            write64(buffer + 0x10, freeClusters);
            memory().write32(buffer + 0x18, sectorsPerCluster);
            memory().write32(buffer + 0x1C, static_cast<std::uint32_t>(sectorSize));
        }
        break;
    case kFsVolumeInformation: // creation time, serial number, label length, ..., label
        needed = 0x18;

        if (length >= needed) {
            memory().fill(buffer, needed, 0);
            memory().write32(buffer + 0x08, 0x52455452); // Any fixed serial number
        }
        break;
    case kFsAttributeInformation: { // attributes, longest name, name length, name
        const std::string name = isDisc ? "UDF" : "FATX";
        needed = 0x0C + static_cast<std::uint32_t>(name.size());

        if (length >= needed) {
            memory().write32(buffer + 0x00, 0);
            memory().write32(buffer + 0x04, 42); // FATX names are at most 42 characters
            memory().write32(buffer + 0x08, static_cast<std::uint32_t>(name.size()));
            memory().writeBytes(buffer + 0x0C, std::as_bytes(std::span(name.data(), name.size())));
        }
        break;
    }
    case kFsDeviceInformation: // device type, characteristics
        needed = 8;

        if (length >= needed) {
            memory().write32(buffer + 0, isDisc ? 0x02 /* CD-ROM */ : 0x07 /* disk */);
            memory().write32(buffer + 4, isDisc ? 0x01 /* removable */ : 0);
        }
        break;
    default:
        core::logWarning("files", "NtQueryVolumeInformationFile: information class " +
                                      std::to_string(informationClass) + " is not supported");
        return finishIo(ioStatusBlock, status::kInvalidInfoClass, 0);
    }

    if (length < needed) {
        return finishIo(ioStatusBlock, status::kInfoLengthMismatch, 0);
    }

    return finishIo(ioStatusBlock, status::kSuccess, needed);
}

// ---- Folders ----

std::uint64_t NtQueryDirectoryFile(KernelCall& call) {
    // (handle, event, APC routine, APC context, I/O status, buffer, length,
    //  information class, name pattern, restart)
    OpenFile* folder = fileFor(call.argument(0));
    const std::uint32_t ioStatusBlock = call.argument(4);
    const std::uint32_t buffer = call.argument(5);
    const std::uint32_t length = call.argument(6);
    const std::uint32_t informationClass = call.argument(7);
    const std::uint32_t pattern = call.argument(8);
    const bool restart = call.argument(9) != 0;
    requireNoApc(call.argument(2), "NtQueryDirectoryFile");

    if (folder == nullptr) {
        return status::kInvalidHandle;
    }

    if (!folder->isDirectory) {
        return finishIo(ioStatusBlock, status::kInvalidParameter, 0);
    }

    if (informationClass != kFileDirectoryInformation) {
        core::logWarning("files", "NtQueryDirectoryFile: information class " +
                                      std::to_string(informationClass) + " is not supported");
        return finishIo(ioStatusBlock, status::kInvalidInfoClass, 0);
    }

    const bool firstCall = !folder->listingStarted || restart;
    if (firstCall) {
        startListing(*folder, readCountedString(pattern));
    }

    signalCompletion(call.argument(1));
    if (folder->nextListingEntry >= folder->listing.size()) {
        return finishIo(ioStatusBlock, firstCall ? status::kNoSuchFile : status::kNoMoreFiles, 0);
    }

    // One entry per call, which is all the game's FindFirstFile/FindNextFile ask for.
    const auto& entry = folder->listing[folder->nextListingEntry];
    if (!writeDirectoryEntry(entry, folder->readOnly, buffer, length)) {
        return finishIo(ioStatusBlock, status::kBufferOverflow, 0);
    }

    ++folder->nextListingEntry;
    const std::uint32_t used =
        0x40 + static_cast<std::uint32_t>(entry.path().filename().string().size());
    return finishIo(ioStatusBlock, status::kSuccess, used);
}

// ---- Device control ----

std::uint64_t NtDeviceIoControlFile(KernelCall& call) {
    // (handle, event, APC routine, APC context, I/O status, control code,
    //  input buffer, input length, output buffer, output length)
    OpenFile* file = fileFor(call.argument(0));
    const std::uint32_t ioStatusBlock = call.argument(4);
    const std::uint32_t code = call.argument(5);
    const std::uint32_t output = call.argument(8);
    const std::uint32_t outputLength = call.argument(9);
    requireNoApc(call.argument(2), "NtDeviceIoControlFile");
    if (file == nullptr) {
        return status::kInvalidHandle;
    }
    const auto partition = partitionNumber(file->devicePath);

    if (code == kIoctlDiskGetDriveGeometry && partition) {
        // DISK_GEOMETRY: cylinders (64-bit), media type, tracks per cylinder,
        // sectors per track, bytes per sector. One sector per "cylinder".
        if (outputLength < 0x18) {
            return finishIo(ioStatusBlock, status::kBufferTooSmall, 0);
        }

        write64(output + 0x00, kPartitions[*partition].size / kHardDiskSectorSize);
        memory().write32(output + 0x08, 12); // Fixed hard disk
        memory().write32(output + 0x0C, 1);
        memory().write32(output + 0x10, 1);
        memory().write32(output + 0x14, static_cast<std::uint32_t>(kHardDiskSectorSize));
        signalCompletion(call.argument(1));
        return finishIo(ioStatusBlock, status::kSuccess, 0x18);
    }

    if (code == kIoctlDiskGetPartitionInfo && partition) {
        // PARTITION_INFORMATION: start offset, length (both 64-bit), hidden
        // sectors, partition number, type, boot flag, recognised, rewrite.
        if (outputLength < 0x20) {
            return finishIo(ioStatusBlock, status::kBufferTooSmall, 0);
        }

        memory().fill(output, 0x20, 0);
        write64(output + 0x00, kPartitions[*partition].offset);
        write64(output + 0x08, kPartitions[*partition].size);
        memory().write32(output + 0x14, static_cast<std::uint32_t>(*partition));
        memory().write8(output + 0x1A, 1);
        signalCompletion(call.argument(1));
        return finishIo(ioStatusBlock, status::kSuccess, 0x20);
    }

    core::logWarning("files", "NtDeviceIoControlFile: control code " + core::hex32(code) + " on " +
                                  file->guestPath + " is not supported");
    return finishIo(ioStatusBlock, status::kInvalidDeviceRequest, 0);
}

std::uint64_t NtFsControlFile(KernelCall& call) {
    // (handle, event, APC routine, APC context, I/O status, control code,
    //  input buffer, input length, output buffer, output length)
    // The game uses these to lock and unmount its cache partition around
    // formatting it. Host folders need neither.
    OpenFile* file = fileFor(call.argument(0));
    if (file == nullptr) {
        return status::kInvalidHandle;
    }
    core::logDebug("files", "File system control " + core::hex32(call.argument(5)) + " on " +
                                file->guestPath);
    signalCompletion(call.argument(1));
    return finishIo(call.argument(4), status::kSuccess, 0);
}

// ---- Symbolic links (drive letters) ----

std::uint64_t IoCreateSymbolicLink(KernelCall& call) {
    // (link name, device name)
    const std::string link = readCountedString(call.argument(0));
    const std::string target = readCountedString(call.argument(1));
    FileSystem& fileSystem = context().fileSystem;
    if (fileSystem.symbolicLinkTarget(link)) {
        return status::kObjectNameCollision;
    }
    fileSystem.createSymbolicLink(link, target);
    core::logInfo("files", "Linked " + link + " to " + target);
    return status::kSuccess;
}

std::uint64_t IoDeleteSymbolicLink(KernelCall& call) {
    // (link name)
    const std::string link = readCountedString(call.argument(0));
    return context().fileSystem.deleteSymbolicLink(link) ? status::kSuccess
                                                         : status::kObjectNameNotFound;
}

std::uint64_t NtOpenSymbolicLinkObject(KernelCall& call) {
    // (handle out, object attributes)
    const std::optional<std::string> name = pathFromObjectAttributes(call.argument(1));
    if (!name || !context().fileSystem.symbolicLinkTarget(*name)) {
        return status::kObjectNameNotFound;
    }
    const std::uint32_t object = allocateKernelObject(kDispatcherHeaderSize);
    context().openSymbolicLinks[object] = *name;
    memory().write32(call.argument(0), createHandle(object));
    return status::kSuccess;
}

std::uint64_t NtQuerySymbolicLinkObject(KernelCall& call) {
    // (handle, target string to fill, returned length out)
    const std::uint32_t target = call.argument(1);
    const std::uint32_t lengthOut = call.argument(2);

    const auto found = context().openSymbolicLinks.find(objectForHandle(call.argument(0)));
    if (found == context().openSymbolicLinks.end()) {
        return status::kInvalidHandle;
    }

    const std::string text = context().fileSystem.symbolicLinkTarget(found->second).value_or("");
    const auto size = static_cast<std::uint16_t>(text.size());
    if (lengthOut != 0) {
        memory().write32(lengthOut, size);
    }

    if (memory().read16(target + 2) < size) {
        return status::kBufferTooSmall;
    }

    memory().write16(target, size);
    memory().writeBytes(memory().read32(target + 4),
                        std::as_bytes(std::span(text.data(), text.size())));
    return status::kSuccess;
}

std::uint64_t IoDismountVolumeByName(KernelCall&) {
    // Host folders need no unmounting. The game does this before formatting its
    // cache partition, which needs nothing on the host either.
    return status::kSuccess;
}

} // namespace retricky::kernel
