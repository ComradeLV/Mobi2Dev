#include "connector.h"
#include "macos_disk.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QUuid>

namespace {
constexpr int backupReadChunkBytes = 16 * 1024;

macos_usb::SessionResult useDownloads(
    const std::function<void(const SectorTransfer &)> &operation,
    quint64 expectedDevice = 0, const std::vector<std::string> &restorePaths = {},
    const std::string &deletePath = {}) {
    return macos_usb::usePhysicalDownloads([&operation](const macos_usb::SectorTransfer &usb) {
        const auto transfer = [&usb](quint32 lba, int blocks, const QByteArray &output) {
            const auto *begin = reinterpret_cast<const uint8_t *>(output.constData());
            const auto reply = usb(lba, blocks, {begin, begin + output.size()});
            if (reply.empty()) return QByteArray{};
            return QByteArray(reinterpret_cast<const char *>(reply.data()), reply.size());
        };
        operation(transfer);
    }, expectedDevice, restorePaths, deletePath);
}

void checkLocalBackupPath(const QString &path) {
    const auto parent = QFileInfo(path).dir().canonicalPath();
    const auto media = macos_usb::findConsoleMedia();
    for (const auto &disk : media.disks) {
        const auto mount = QString::fromStdString(macos_usb::mountedPath(disk.name));
        if (!mount.isEmpty() && (parent == mount || parent.startsWith(mount + "/")))
            throw std::runtime_error("Choose a backup location outside the MobiGo USB volume.");
    }
}
}

Library browsePhysicalDownloads() {
    Library result{"Connected console", {}, {}, false};
    const auto media = macos_usb::findConsoleMedia();
    if (!media.error.empty()) {
        result.message = QString::fromStdString(media.error);
        return result;
    }
    QStringList volumes;
    for (const auto &disk : media.disks) {
        const auto mount = QString::fromStdString(macos_usb::mountedPath(disk.name));
        if (!mount.isEmpty()) volumes.append(mount);
    }
    if (volumes.isEmpty()) {
        result.message = "MobiGo 2 detected. No readable mounted game volume is available.";
        return result;
    }
    for (const auto &mount : volumes) {
        const auto part = scanVolume(mount);
        if (!part.loaded) {
            if (volumes.size() == 1) return part;
            result.message += mount + ": " + part.message + "\n";
            continue;
        }
        result.loaded = true;
        result.games.append(part.games);
    }
    result.source = "MobiGo 2 · " + volumes.join(", ");
    return result;
}

DeviceInfo readPhysicalDeviceInfo() {
    const auto result = macos_usb::queryPhysicalStorage();
    return {result.storage, QString::fromStdString(result.message), result.registryId};
}

Library readPhysicalDownloads() {
    Library result{"Physical MobiGo 2 · USB mailbox", {}, {}, false};
    const auto session = useDownloads([&result](const SectorTransfer &transfer) {
        result = readLiveDownloads(transfer, result.source);
    });
    result.deviceIdentity = session.registryId;
    if (!session.message.empty()) {
        if (!result.message.isEmpty()) result.message += "\n";
        result.message += QString::fromStdString(session.message);
    }
    return result;
}

BackupResult backupPhysicalDownloads(const QString &path) {
    try {
        checkLocalBackupPath(path);
        std::optional<DownloadsBackup> backup;
        const auto session = useDownloads([&backup](const SectorTransfer &transfer) {
            backup = captureLiveDownloads(transfer, backupReadChunkBytes);
        });
        if (!backup) return {QString::fromStdString(session.message), false};
        checkLocalBackupPath(path);
        saveDownloadsBackup(path, *backup);
        const auto verified = loadDownloadsBackup(path);
        if (verified.region != backup->region || verified.catalog != backup->catalog || verified.games != backup->games)
            return {"The ZIP did not match the files read from the console.", false};
        QString message = QString("Backed up %1 game files to %2.").arg(backup->games.size()).arg(path);
        if (!session.message.empty()) message += "\n" + QString::fromStdString(session.message);
        return {message, true};
    } catch (const std::exception &error) {
        return {QString::fromUtf8(error.what()), false};
    }
}

RestorePreview previewPhysicalRestore(const QString &path) {
    try {
        const auto archive = loadDownloadsBackup(path);
        std::optional<RestorePlan> plan;
        const auto session = useDownloads([&](const SectorTransfer &transfer) {
            plan = previewLiveRestore(transfer, archive, backupReadChunkBytes);
        });
        if (!session.message.empty())
            return {std::nullopt, QString::fromStdString(session.message)};
        if (!plan) return {std::nullopt, "Could not read the console’s Downloads catalog."};
        plan->deviceIdentity = session.registryId;
        return {std::move(plan), {}};
    } catch (const std::exception &error) {
        return {std::nullopt, QString::fromUtf8(error.what())};
    }
}

namespace {
BackupResult updatePhysicalDownloads(const QDir &backupFolder, const QByteArray &region,
                                     const QByteArray &currentCatalog, const QList<QByteArray> &newNames,
                                     quint64 identity, const QString &action, const QString &success,
                                     const std::function<void(const SectorTransfer &)> &apply,
                                     const Game *deletion = nullptr) {
    const auto recoveryName = QString("Before %1 %2-%3.zip")
        .arg(action, QDateTime::currentDateTime().toString("yyyy-MM-dd HHmmss"),
             QUuid::createUuid().toString(QUuid::Id128).left(8));
    const auto recoveryPath = backupFolder.absoluteFilePath(recoveryName);
    bool savedRecovery = false;
    try {
        checkLocalBackupPath(recoveryPath);
        const auto recoverySession = useDownloads([&](const SectorTransfer &transfer) {
            const auto current = captureLiveDownloads(transfer, backupReadChunkBytes);
            if (current.region != region || current.catalog != currentCatalog)
                throw std::runtime_error("The console’s Downloads catalog changed after the preview.");
            if (deletion) {
                const auto bytes = current.games.value(deletion->filename.toLatin1().toUpper());
                if (bytes.size() != deletion->bytes || !bytes.startsWith(deletion->mbaHeader))
                    throw std::runtime_error("The selected game changed or is missing from the recovery backup.");
            }
            saveDownloadsBackup(recoveryPath, current);
            const auto verified = loadDownloadsBackup(recoveryPath);
            if (verified.region != current.region || verified.catalog != current.catalog || verified.games != current.games)
                throw std::runtime_error("The recovery ZIP failed verification.");
            savedRecovery = true;
        }, identity);
        if (!recoverySession.message.empty())
            return {QString::fromStdString(recoverySession.message), false};
        if (!savedRecovery)
            return {"Could not save the recovery ZIP.", false};

        const std::string folder = "A:\\" + region.toStdString() + "\\";
        std::vector<std::string> paths{folder + "MBASORT.LST"};
        for (const auto &name : newNames) paths.push_back(folder + name.toStdString());
        const auto target = deletion ? folder + deletion->filename.toUpper().toStdString() : std::string{};
        const auto session = useDownloads(apply, identity, paths, target);
        if (!session.message.empty())
            return {QString("%1\nRecovery ZIP: %2").arg(QString::fromStdString(session.message), recoveryPath), false};
        return {QString("%1 Recovery ZIP: %2").arg(success, recoveryPath), true};
    } catch (const std::exception &error) {
        auto message = QString::fromUtf8(error.what());
        if (savedRecovery) message += "\nRecovery ZIP: " + recoveryPath;
        return {message, false};
    }
}
}

BackupResult restorePhysicalDownloads(const QString &sourcePath, const RestorePlan &plan) {
    return updatePhysicalDownloads(QFileInfo(sourcePath).dir(), plan.backup.region, plan.currentCatalog, plan.missing,
        plan.deviceIdentity, "restore", "Downloads restored and verified.",
        [&](const SectorTransfer &transfer) { restoreLiveDownloads(transfer, plan, backupReadChunkBytes); });
}

InstallPreview previewPhysicalInstall(const QString &path) {
    try {
        const auto game = readInstallGame(path);
        std::optional<InstallPlan> plan;
        const auto session = useDownloads([&](const SectorTransfer &transfer) {
            plan = previewLiveInstall(transfer, game, backupReadChunkBytes);
        });
        if (!session.message.empty()) return {std::nullopt, QString::fromStdString(session.message)};
        if (!plan) return {std::nullopt, "Could not read the console’s Downloads catalog."};
        plan->deviceIdentity = session.registryId;
        return {std::move(plan), {}};
    } catch (const std::exception &error) {
        return {std::nullopt, QString::fromUtf8(error.what())};
    }
}

BackupResult installPhysicalGame(const QString &sourcePath, const InstallPlan &plan) {
    if (!plan.deviceIdentity) return {"No physical console was verified for this install.", false};
    const QList<QByteArray> newNames = plan.copyGame ? QList<QByteArray>{plan.filename} : QList<QByteArray>{};
    return updatePhysicalDownloads(QFileInfo(sourcePath).dir(), plan.region, plan.currentCatalog, newNames,
        plan.deviceIdentity, "install", "Game installed and verified. Once the list refreshes, eject the console and unplug USB. Turn the MobiGo off and on before the first launch.",
        [&](const SectorTransfer &transfer) { installLiveGame(transfer, plan, backupReadChunkBytes); });
}

BackupResult deletePhysicalGame(const QString &backupDirectory, const Game &game, quint64 identity) {
    if (!identity || game.catalog.isEmpty() || game.mbaHeader.isEmpty())
        return {"Refresh Downloads to verify the game before deleting it.", false};
    return updatePhysicalDownloads(QDir(backupDirectory), game.region.toLatin1(), game.catalog, {},
        identity, "delete", "Game deleted and verified. Eject the console before disconnecting USB.",
        [&](const SectorTransfer &transfer) { deleteLiveGame(transfer, game); }, &game);
}
