#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

struct StorageInfo {
    uint32_t total;
    uint32_t free;
};

namespace mobigo_usb {
constexpr uint8_t storageInfoCommand = 0x11;
using Sector = std::array<uint8_t, 512>;

constexpr Sector mailboxSetup(uint16_t sectors) {
    Sector setup{};
    setup[1] = 0x28;
    setup[4] = 0x06;
    setup[6] = uint8_t(sectors >> 8);
    setup[7] = uint8_t(sectors);
    return setup;
}

inline uint16_t le16(const uint8_t *bytes) {
    return uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8);
}

inline uint32_t le32(const uint8_t *bytes) {
    return uint32_t(le16(bytes)) | (uint32_t(le16(bytes + 2)) << 16);
}

inline bool isStorageSetupEcho(const uint8_t *bytes) {
    // The setup record for one reply sector has a control word at the
    // same offset as the total byte count in a filesystem reply.
    return le32(bytes + 4) == 0x01000006 && le32(bytes + 8) == 0;
}

// The mailbox returns a full sector. Status and both counters precede padding.
inline StorageInfo decodeStorageInfo(const uint8_t *bytes) {
    if (isStorageSetupEcho(bytes))
        throw std::runtime_error("The console returned the USB setup packet instead of storage totals.");
    if (le16(bytes) & 0x8000)
        throw std::runtime_error("The console rejected the storage information request.");
    const StorageInfo info{le32(bytes + 4), le32(bytes + 8)};
    if (!info.total || info.free > info.total)
        throw std::runtime_error("The console returned invalid storage totals.");
    return info;
}

template<typename ReadReply>
StorageInfo waitForStorageInfo(ReadReply readReply, std::size_t attempts) {
    for (std::size_t attempt = 0; attempt < attempts; ++attempt) {
        const Sector reply = readReply();
        const bool empty = le32(reply.data()) == 0 && le32(reply.data() + 4) == 0 &&
                           le32(reply.data() + 8) == 0;
        if (!empty && !isStorageSetupEcho(reply.data()))
            return decodeStorageInfo(reply.data());
    }
    throw std::runtime_error("The USB mailbox did not return valid storage totals.");
}
}
