#pragma once

#include "library.h"
#include "mailbox.h"
#include <optional>

// The desktop calls this from a background worker. This module owns discovery
// and device access. Backends with mailbox access use the shared catalog client.
Library browsePhysicalDownloads();
Library readPhysicalDownloads();

struct DeviceInfo {
    std::optional<StorageInfo> storage;
    QString message;
    quint64 deviceIdentity = 0;
};

DeviceInfo readPhysicalDeviceInfo();
BackupResult backupPhysicalDownloads(const QString &path);
RestorePreview previewPhysicalRestore(const QString &path);
BackupResult restorePhysicalDownloads(const QString &sourcePath, const RestorePlan &plan);
InstallPreview previewPhysicalInstall(const QString &path);
BackupResult removePhysicalPartial(const QString &backupDirectory, const PartialInstall &partial);
enum class InstallBackup { Create, SkipOnce };
BackupResult installPhysicalGame(const QString &sourcePath, const InstallPlan &plan,
                                 InstallBackup backup = InstallBackup::Create);
BackupResult deletePhysicalGame(const QString &backupDirectory, const Game &game, quint64 identity);
