#pragma once

#include "../protocol/downloads_access.h"
#include <functional>
#include <optional>
#include <string>
#include <sys/types.h>
#include <vector>

namespace macos_usb {
struct Media {
    std::string name;
    std::string content;
    uint64_t registryId = 0;
};

struct ConsoleMedia {
    std::vector<Media> disks;
    std::string error;
};

struct QueryResult {
    std::optional<StorageInfo> storage;
    std::string message;
    uint64_t registryId = 0;
};

ConsoleMedia findConsoleMedia();
std::string mountedPath(const std::string &name);
struct SessionResult {
    std::string message;
    uint64_t registryId = 0;
};

using SectorTransfer = std::function<mobigo_usb::Payload(uint32_t, int, const mobigo_usb::Payload &)>;
SessionResult usePhysicalDownloads(const std::function<void(const SectorTransfer &)> &operation,
    uint64_t expectedDevice = 0, const std::vector<std::string> &restorePaths = {},
    const std::string &deletePath = {});
QueryResult queryPhysicalStorage();
}
