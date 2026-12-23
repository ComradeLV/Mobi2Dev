#pragma once

#include "library.h"
#include "downloadbackup.h"
#include "gameinstall.h"
#include "../protocol/storage.h"
#include <functional>

// A transfer is relative to the beginning of the storage device. The client
// recognizes either a FAT16 volume or a disk with the volume in a partition.
using SectorTransfer = std::function<QByteArray(quint32 lba, int blocks, const QByteArray &output)>;
// The virtual transport can run a complete mailbox upload in the emulator.
// The writer must verify the uploaded bytes before returning.
using VerifiedFileUpload = std::function<void(const QByteArray &path, const QByteArray &data)>;

StorageInfo readLiveStorageInfo(const SectorTransfer &transfer);
Library readLiveDownloads(const SectorTransfer &transfer, const QString &source);
DownloadsBackup captureLiveDownloads(const SectorTransfer &transfer, int readChunkBytes = 4096);
RestorePlan previewLiveRestore(const SectorTransfer &transfer, const DownloadsBackup &backup,
                               int readChunkBytes = 4096);
void restoreLiveDownloads(const SectorTransfer &transfer, const RestorePlan &plan,
                          int readChunkBytes = 4096);
InstallPlan previewLiveInstall(const SectorTransfer &transfer, const QByteArray &game,
                               int readChunkBytes = 4096);
InstallPreview previewInstallOrCleanup(const SectorTransfer &transfer, const QByteArray &game,
                                       int readChunkBytes);
void removeLivePartial(const SectorTransfer &transfer, const PartialInstall &partial, int readChunkBytes);
void installLiveGame(const SectorTransfer &transfer, const InstallPlan &plan,
                     int readChunkBytes = 4096, const VerifiedFileUpload &upload = {});
void deleteLiveGame(const SectorTransfer &transfer, const Game &game);
