#include "../protocol/downloads_access.h"

#include <iostream>

int main() {
    using namespace mobigo_usb;

    // VTech's wire format stores the address and sector count big endian.
    const Sector expectedSetup{0x00, 0x28, 0x00, 0x00, 0x06, 0x00, 0x00, 0x01};
    if (mailboxSetup(1) != expectedSetup) {
        std::cerr << "The encoded mailbox setup differs from the VTech wire format\n";
        return 1;
    }

    // The physical console echoed the mailbox setup word as 16,777,222
    // total bytes and zero free bytes. It is not a storage reply.
    const Sector echo{0x00, 0x00, 0x28, 0x00, 0x06, 0x00, 0x00, 0x01};
    try {
        decodeStorageInfo(echo.data());
        std::cerr << "The storage decoder accepted a mailbox setup packet\n";
        return 1;
    } catch (const std::runtime_error &) {}

    const Sector fullDisk{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00};
    const std::array<Sector, 4> replies{Sector{}, echo, expectedSetup, fullDisk};
    std::size_t next = 0;
    const auto info = waitForStorageInfo([&] { return replies.at(next++); }, replies.size());
    if (info.total != 4194304 || info.free != 0 || next != replies.size()) {
        std::cerr << "Expected the actual storage reply after the transient packets\n";
        return 1;
    }

    try {
        waitForStorageInfo([&] { return echo; }, 3);
        std::cerr << "Expected a timeout when every read returns the setup packet\n";
        return 1;
    } catch (const std::runtime_error &) {}

    constexpr uint32_t base = 176;
    const Payload setup(expectedSetup.begin(), expectedSetup.end());
    Payload request(512, 0);
    request[0] = 2;
    request[4] = 'A';
    request[5] = ':';
    request[6] = '\\';
    request[46] = 1;
    if (!allowsDownloadsTransfer(base, base + writeSetupOffset, 1, setup) ||
        !allowsDownloadsTransfer(base, base + requestOffset, 1, request) ||
        !allowsDownloadsTransfer(base, base + replyOffset, 5, {}) ||
        allowsDownloadsTransfer(base, 0, 1, setup) ||
        allowsDownloadsTransfer(base, base + replyOffset, 33, {})) {
        std::cerr << "The physical Downloads transfer boundary rejected a valid read or allowed an invalid transfer\n";
        return 1;
    }

    request[46] = 2;
    if (allowsDownloadsTransfer(base, base + requestOffset, 1, request)) {
        std::cerr << "The physical Downloads transfer boundary allowed opening a file for writing\n";
        return 1;
    }
    request[0] = 4;
    if (allowsDownloadsTransfer(base, base + requestOffset, 1, request)) {
        std::cerr << "The physical Downloads transfer boundary allowed a file write\n";
        return 1;
    }

    const std::string allowedPath = "A:\\GBENG\\03000059.MBA";
    const std::vector<std::string> paths{allowedPath};
    DownloadsRestoreAccess restore(paths);
    request[0] = 2;
    std::copy(allowedPath.begin(), allowedPath.end(), request.begin() + 4);
    request[46] = 2;
    if (!restore.allows(base, base + requestOffset, 1, request)) {
        std::cerr << "Restore could not open the planned Downloads file\n";
        return 1;
    }
    request[7] = 'D';
    if (restore.allows(base, base + requestOffset, 1, request)) {
        std::cerr << "Restore allowed a write outside the planned Downloads files\n";
        return 1;
    }

    const std::string catalog = "A:\\GBENG\\MBASORT.LST";
    DownloadsRestoreAccess deletion({catalog}, allowedPath);
    const auto remove = [&](DownloadsRestoreAccess &access, const std::string &path, uint8_t tail = 0) {
        Payload packet(512, 0);
        packet[0] = 8;
        std::copy(path.begin(), path.end(), packet.begin() + 4);
        packet.back() = tail;
        return access.allows(base, base + requestOffset, 1, packet);
    };
    DownloadsRestoreAccess system({catalog}, "A:\\GBENG\\MM.MBA");
    DownloadsRestoreAccess cleanup({}, allowedPath);
    Payload writeCatalog(512, 0);
    writeCatalog[0] = 2;
    writeCatalog[46] = 2;
    std::copy(catalog.begin(), catalog.end(), writeCatalog.begin() + 4);
    if (cleanup.allows(base, base + requestOffset, 1, writeCatalog) ||
        remove(cleanup, catalog) || remove(cleanup, "A:\\GBENG\\03000050.MBA") ||
        !remove(cleanup, allowedPath) || remove(cleanup, allowedPath)) {
        std::cerr << "Cleanup must allow only a single removal and no catalog writes\n";
        return 1;
    }
    DownloadsRestoreAccess mismatch({"A:\\DEGER\\MBASORT.LST"}, allowedPath);
    if (remove(restore, allowedPath) || remove(system, "A:\\GBENG\\MM.MBA") ||
        remove(mismatch, allowedPath) || remove(deletion, catalog) ||
        remove(deletion, "A:\\GBENG\\03000050.MBA") || remove(deletion, allowedPath, 1) ||
        !remove(deletion, allowedPath) || remove(deletion, allowedPath)) {
        std::cerr << "USB deletion must allow only the exact authorized game once\n";
        return 1;
    }
}
