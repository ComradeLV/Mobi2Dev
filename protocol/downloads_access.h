#pragma once

#include "storage.h"

#include <algorithm>
#include <string>
#include <vector>

namespace mobigo_usb {

using Payload = std::vector<uint8_t>;
inline constexpr uint32_t replyOffset = 0x3b00;
inline constexpr uint32_t requestOffset = 0x3c00;
inline constexpr uint32_t readSetupOffset = 0x3d28;
inline constexpr uint32_t writeSetupOffset = 0x3d2a;

inline bool allowsDownloadsTransfer(uint32_t base, uint32_t lba, int blocks, const Payload &output) {
    if (blocks < 1 || blocks > 32) return false;
    if (output.empty()) return (lba == 0 && blocks == 1) || lba == base + replyOffset;
    if (blocks != 1 || output.size() != Sector{}.size()) return false;
    if (lba == base + writeSetupOffset || lba == base + readSetupOffset) {
        const auto count = (uint16_t(output[6]) << 8) | output[7];
        if (count < 1 || count > 32 || (lba == base + writeSetupOffset && count != 1))
            return false;
        const auto setup = mailboxSetup(uint16_t(count));
        return std::equal(setup.begin(), setup.end(), output.begin());
    }
    if (lba != base + requestOffset) return false;

    switch (le32(output.data())) {
    case 2: // Open a stock MBA or its index for reading.
        return output[4] == 'A' && output[5] == ':' && output[6] == '\\' &&
               le16(output.data() + 46) == 1;
    case 3: { // Read a single bounded window from an open file.
        const auto bytes = le32(output.data() + 8);
        return bytes && bytes <= 32 * 512 && bytes % 512 == 0;
    }
    case 5:    // Close
    case 7:    // Next directory page
    case 0x0c: // Seek
        return true;
    case 6: // List the root or region folder.
    case 9: // Read the file size.
    case 0x10: // Check the path type.
        return output[4] == 'A' && output[5] == ':' && output[6] == '\\';
    case storageInfoCommand:
        return le32(output.data() + 4) == 0;
    default:
        return false;
    }
}

class DownloadsRestoreAccess {
public:
    explicit DownloadsRestoreAccess(const std::vector<std::string> &paths, const std::string &remove = {})
        : paths(paths) {
        if (remove.size() == 21 && remove.substr(0, 3) == "A:\\" && remove[8] == '\\' &&
            remove.substr(17) == ".MBA" &&
            // Partial-file cleanup permits no file writes, even to the catalog.
            (paths.empty() || (paths.size() == 1 && paths.front() == remove.substr(0, 9) + "MBASORT.LST")) &&
            std::all_of(remove.begin() + 3, remove.begin() + 8, [](char c) { return c >= 'A' && c <= 'Z'; }) &&
            std::all_of(remove.begin() + 9, remove.begin() + 17, [](char c) { return c >= '0' && c <= '9'; })) {
            deletion.assign(Sector{}.size(), 0);
            deletion[0] = 8;
            std::copy(remove.begin(), remove.end(), deletion.begin() + 4);
        }
    }

    bool allows(uint32_t base, uint32_t lba, int blocks, const Payload &output) {
        if (output.empty()) return allowsDownloadsTransfer(base, lba, blocks, output);
        if (payloadBlocks) {
            if (lba == base + writeSetupOffset && blocks == 1 && output.size() == Sector{}.size()) {
                const auto setup = mailboxSetup(payloadBlocks);
                return std::equal(setup.begin(), setup.end(), output.begin());
            }
            if (lba != base + requestOffset || blocks != payloadBlocks ||
                output.size() != payloadBlocks * Sector{}.size())
                return false;
            payloadBlocks = 0;
            return true;
        }
        if (lba != base + requestOffset || blocks != 1 || output.size() != Sector{}.size())
            return allowsDownloadsTransfer(base, lba, blocks, output);
        const auto opcode = le32(output.data());
        if (opcode == 8) {
            if (writing || output != deletion) return false;
            deletion.clear();
            return true;
        }
        if (opcode == 2 && le16(output.data() + 46) == 2) {
            const auto begin = output.begin() + 4;
            const auto end = std::find(begin, output.begin() + 46, uint8_t(0));
            writing = std::find(paths.begin(), paths.end(), std::string(begin, end)) != paths.end();
            return writing;
        }
        if (opcode == 4 && writing) {
            const auto size = le32(output.data() + 8);
            if (!size || size > 4096 || size % 512) return false;
            payloadBlocks = uint16_t(size / 512);
            return true;
        }
        if (opcode == 0x0d || opcode == 0x0e) return writing;
        if (opcode == 5) writing = false;
        if (opcode == storageInfoCommand && !paths.empty() && le32(output.data() + 4) == 0x41)
            return true;
        return allowsDownloadsTransfer(base, lba, blocks, output);
    }

private:
    std::vector<std::string> paths;
    Payload deletion;
    bool writing = false;
    uint16_t payloadBlocks = 0;
};
}
