#include "macos_disk.h"

#import <Foundation/Foundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/storage/IOMedia.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <regex>
#include <sys/mount.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace macos_usb {
namespace {
int intProperty(io_registry_entry_t object, CFStringRef key) {
    auto property = IORegistryEntryCreateCFProperty(object, key, kCFAllocatorDefault, 0);
    int value = -1;
    if (property) {
        if (CFGetTypeID(property) == CFNumberGetTypeID())
            CFNumberGetValue(static_cast<CFNumberRef>(property), kCFNumberIntType, &value);
        CFRelease(property);
    }
    return value;
}

std::string stringProperty(io_registry_entry_t object, CFStringRef key) {
    auto property = IORegistryEntryCreateCFProperty(object, key, kCFAllocatorDefault, 0);
    char value[128]{};
    if (property) {
        if (CFGetTypeID(property) == CFStringGetTypeID())
            CFStringGetCString(static_cast<CFStringRef>(property), value, sizeof(value), kCFStringEncodingUTF8);
        CFRelease(property);
    }
    return value;
}

}

ConsoleMedia findConsoleMedia() {
    ConsoleMedia result;
    io_iterator_t devices = IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOUSBHostDevice"), &devices) != KERN_SUCCESS)
        return {{}, "macOS USB discovery is unavailable."};
    int count = 0;
    while (auto usb = IOIteratorNext(devices)) {
        if (intProperty(usb, CFSTR("idVendor")) == 0x0f88 && intProperty(usb, CFSTR("idProduct")) == 0x2d40) {
            ++count;
            io_iterator_t children = IO_OBJECT_NULL;
            if (IORegistryEntryCreateIterator(usb, kIOServicePlane, kIORegistryIterateRecursively, &children) == KERN_SUCCESS) {
                while (auto child = IOIteratorNext(children)) {
                    if (IOObjectConformsTo(child, kIOMediaClass)) {
                        Media disk;
                        disk.name = stringProperty(child, CFSTR("BSD Name"));
                        disk.content = stringProperty(child, CFSTR("Content"));
                        if (!disk.name.empty() &&
                            IORegistryEntryGetRegistryEntryID(child, &disk.registryId) == KERN_SUCCESS)
                            result.disks.push_back(std::move(disk));
                    }
                    IOObjectRelease(child);
                }
                IOObjectRelease(children);
            }
        }
        IOObjectRelease(usb);
    }
    IOObjectRelease(devices);
    if (count != 1)
        return {{}, count ? "Connect one MobiGo 2 at a time." : "Connect your MobiGo 2 by USB and turn it on."};
    return result;
}

std::string mountedPath(const std::string &name) {
    struct statfs *mounts = nullptr;
    const int count = getmntinfo(&mounts, MNT_NOWAIT);
    const auto node = "/dev/" + name;
    for (int i = 0; i < count; ++i) {
        if (node == mounts[i].f_mntfromname)
            return mounts[i].f_mntonname;
    }
    return {};
}

namespace {
using mobigo_usb::Sector;

bool sameMedia(const Media &target) {
    const auto current = findConsoleMedia();
    return std::any_of(current.disks.cbegin(), current.disks.cend(), [&target](const Media &disk) {
        return disk.registryId == target.registryId && disk.name == target.name;
    });
}

std::string diskutil(NSString *action, const Media &disk) {
    @autoreleasepool {
        NSTask *task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:@"/usr/sbin/diskutil"];
        task.arguments = @[action, [NSString stringWithFormat:@"/dev/%s", disk.name.c_str()]];
        task.standardOutput = [NSFileHandle fileHandleWithNullDevice];
        task.standardError = [NSFileHandle fileHandleWithNullDevice];
        dispatch_semaphore_t finished = dispatch_semaphore_create(0);
        task.terminationHandler = ^(NSTask *) { dispatch_semaphore_signal(finished); };
        NSError *error = nil;
        if (![task launchAndReturnError:&error])
            return error.localizedDescription.UTF8String ?: "macOS could not start diskutil.";
        if (dispatch_semaphore_wait(finished, dispatch_time(DISPATCH_TIME_NOW, 8 * NSEC_PER_SEC))) {
            if (task.running) [task terminate];
            // Reap the child before deciding whether the mount must be restored.
            [task waitUntilExit];
            return "macOS did not finish the disk operation.";
        }
        if (task.terminationReason == NSTaskTerminationReasonExit && task.terminationStatus == 0)
            return {};
        return "macOS rejected the MobiGo USB volume mount operation.";
    }
}

class RawDisk {
public:
    RawDisk() = default;
    RawDisk(const RawDisk &) = delete;
    RawDisk &operator=(const RawDisk &) = delete;
    ~RawDisk() { close(); }

    int open(const std::string &path, int access) {
        close();
        fd = ::open(path.c_str(), access | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) return errno;
        struct stat info{};
        if (fstat(fd, &info) == 0 && S_ISCHR(info.st_mode)) return 0;
        close();
        return ENODEV;
    }

    void close() {
        if (fd >= 0) ::close(fd);
        fd = -1;
    }

    void read(uint32_t lba, uint8_t *data, size_t size) const {
        if (pread(fd, data, size, off_t(lba) * Sector{}.size()) != ssize_t(size))
            throw std::runtime_error("Could not read the MobiGo USB transport.");
    }

    Sector read(uint32_t lba) const {
        Sector bytes{};
        read(lba, bytes.data(), bytes.size());
        return bytes;
    }

    void write(uint32_t lba, const uint8_t *data, size_t size = Sector{}.size()) const {
        if (pwrite(fd, data, size, off_t(lba) * Sector{}.size()) != ssize_t(size))
            throw std::runtime_error("Could not send the request to the MobiGo.");
    }

private:
    int fd = -1;
};

std::string accessError(int code, const std::string &path, const std::string &operation) {
    if (code == EPERM || code == EACCES)
        return "macOS denied " + operation + " on " + path + " (" + strerror(code) +
               "). Check Full Disk Access for the app used to launch mobi2dev.";
    if (code == EBUSY)
        return "The MobiGo USB disk is busy. Close other apps using it and try again.";
    return "macOS could not open " + path + " for " + operation + " (" + strerror(code) + ").";
}

uint32_t checkTransport(const Sector &boot) {
    const auto word = [&boot](int offset) { return mobigo_usb::le16(boot.data() + offset); };
    const auto reserved = word(14);
    const auto fats = boot[16];
    const auto fatSize = word(22);
    const auto end = word(19) ? uint32_t(word(19)) : mobigo_usb::le32(boot.data() + 32);
    if (memcmp(boot.data() + 3, "MSWIN4.1", 8) || word(11) != 512 || !reserved || fats != 2 ||
        fatSize < 64 || word(17) != 512 || memcmp(boot.data() + 54, "FAT16   ", 8) || word(510) != 0xaa55)
        throw std::runtime_error("The console does not expose a recognized VTech USB transport volume.");
    const uint32_t base = reserved + fats * uint32_t(fatSize) + 32;
    if (base + 0x3d2a >= end)
        throw std::runtime_error("The VTech mailbox is outside the USB transport volume.");
    return base;
}

StorageInfo queryStorage(const RawDisk &raw, uint32_t base) {
    constexpr auto setup = mobigo_usb::mailboxSetup(1);
    Sector request{};
    request[0] = mobigo_usb::storageInfoCommand;
    raw.write(base + mobigo_usb::writeSetupOffset, setup.data());
    raw.write(base + mobigo_usb::requestOffset, request.data());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    raw.write(base + mobigo_usb::readSetupOffset, setup.data());
    // Give the physical console time to replace the setup packet. Poll
    // only the reply sector so a retry does not resubmit the command.
    return mobigo_usb::waitForStorageInfo([&raw, base] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return raw.read(base + mobigo_usb::replyOffset);
    }, 20);
}

SessionResult usePhysicalMailbox(const std::function<void(const RawDisk &, uint32_t)> &read,
                                 uint64_t expectedDevice = 0) {
    const auto media = findConsoleMedia();
    if (!media.error.empty()) return {media.error};

    const std::regex partition("^disk[0-9]+s[0-9]+$");
    std::vector<Media> candidates;
    for (const auto &disk : media.disks) {
        if (disk.content == "DOS_FAT_16_S" && std::regex_match(disk.name, partition))
            candidates.push_back(disk);
    }
    if (candidates.size() != 1)
        return {"Could not identify one MobiGo FAT16 USB transport partition."};

    if (geteuid() != 0)
        return {"Quit mobi2dev and launch its executable with sudo to read the console over USB."};

    const auto &disk = candidates.front();
    if (expectedDevice && disk.registryId != expectedDevice)
        return {"The connected console changed since the operation was prepared."};
    const auto path = "/dev/r" + disk.name;
    RawDisk raw;
    const auto initialAccess = raw.open(path, O_RDONLY);
    if (initialAccess) return {accessError(initialAccess, path, "the initial disk read")};

    SessionResult result{{}, disk.registryId};
    bool remount = false;
    try {
        checkTransport(raw.read(0));
        raw.close();
        if (!sameMedia(disk))
            throw std::runtime_error("The MobiGo disconnected during the USB session.");

        const bool mounted = !mountedPath(disk.name).empty();
        const int probe = raw.open(path, O_RDWR);
        if (probe && (probe != EBUSY || !mounted))
            throw std::runtime_error(accessError(probe, path, "mailbox access"));

        if (mounted) {
            raw.close();
            if (!sameMedia(disk))
                throw std::runtime_error("The MobiGo disconnected during the USB session.");
            remount = true;
            const auto error = diskutil(@"unmount", disk);
            if (!error.empty())
                throw std::runtime_error(error);
            if (!sameMedia(disk))
                throw std::runtime_error("The MobiGo disconnected during the USB session.");
            if (const auto code = raw.open(path, O_RDWR))
                throw std::runtime_error(accessError(code, path, "mailbox access"));
        }

        if (!sameMedia(disk) || !mountedPath(disk.name).empty())
            throw std::runtime_error("The MobiGo USB disk is no longer available for the USB session.");
        const auto boot = raw.read(0);
        read(raw, checkTransport(boot));
    } catch (const std::exception &error) {
        result.message = error.what();
    }
    raw.close();

    if (remount && sameMedia(disk) && mountedPath(disk.name).empty()) {
        const auto error = diskutil(@"mount", disk);
        if (!error.empty()) {
            if (!result.message.empty()) result.message += "\n\n";
            result.message += "macOS could not remount the MobiGo USB volume. Reconnect the console.";
        }
    }
    return result;
}
}

QueryResult queryPhysicalStorage() {
    QueryResult result;
    const auto session = usePhysicalMailbox([&result](const RawDisk &raw, uint32_t base) {
        result.storage = queryStorage(raw, base);
    });
    result.message = session.message;
    result.registryId = session.registryId;
    return result;
}

SessionResult usePhysicalDownloads(const std::function<void(const SectorTransfer &)> &operation,
    uint64_t expectedDevice, const std::vector<std::string> &restorePaths,
    const std::string &deletePath) {
    return usePhysicalMailbox([&](const RawDisk &raw, uint32_t base) {
        mobigo_usb::DownloadsRestoreAccess access(restorePaths, deletePath);
        operation([&raw, &access, base](uint32_t lba, int blocks, const mobigo_usb::Payload &output) {
            if (!access.allows(base, lba, blocks, output))
                throw std::runtime_error("The physical USB connector blocked a request outside the permitted Downloads operations.");
            if (!output.empty()) {
                raw.write(lba, output.data(), output.size());
                return mobigo_usb::Payload{};
            }
            mobigo_usb::Payload input(size_t(blocks) * Sector{}.size());
            const auto setup = mobigo_usb::mailboxSetup(uint16_t(blocks));
            for (int attempt = 0; attempt < 20; ++attempt) {
                if (lba == base + mobigo_usb::replyOffset)
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                raw.read(lba, input.data(), input.size());
                if (lba == 0 || !std::equal(setup.begin(), setup.end(), input.begin()))
                    return input;
            }
            throw std::runtime_error("The console returned only the setup packet during the Downloads read.");
        });
    }, expectedDevice);
}
}
