#include "connector.h"

Library browsePhysicalDownloads() {
    return {"Physical MobiGo 2",
            "Physical USB browsing is unavailable in this build.", {}, false};
}

Library readPhysicalDownloads() {
    return browsePhysicalDownloads();
}

DeviceInfo readPhysicalDeviceInfo() {
    return {std::nullopt, "Physical USB browsing is unavailable in this build."};
}

BackupResult backupPhysicalDownloads(const QString &) {
    return {"Physical USB backup is unavailable in this build.", false};
}

RestorePreview previewPhysicalRestore(const QString &) {
    return {std::nullopt, "Physical USB restore is unavailable in this build."};
}

BackupResult restorePhysicalDownloads(const QString &, const RestorePlan &) {
    return {"Physical USB restore is unavailable in this build.", false};
}

InstallPreview previewPhysicalInstall(const QString &) {
    return {std::nullopt, "Physical USB installation is unavailable in this build."};
}

BackupResult removePhysicalPartial(const QString &, const PartialInstall &) {
    return {"Physical USB cleanup is unavailable in this build.", false};
}

BackupResult installPhysicalGame(const QString &, const InstallPlan &, InstallBackup) {
    return {"Physical USB installation is unavailable in this build.", false};
}

BackupResult deletePhysicalGame(const QString &, const Game &, quint64) {
    return {"Physical USB deletion is unavailable in this build.", false};
}
