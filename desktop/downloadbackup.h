#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <optional>

struct DownloadsBackup {
    QByteArray region;
    QByteArray catalog;
    QMap<QByteArray, QByteArray> games;
    QByteArray expectedCatalogSha256;
};

struct BackupResult {
    QString message;
    bool complete = false;
};

struct RestorePlan {
    DownloadsBackup backup;
    QByteArray currentCatalog;
    QList<QByteArray> missing;
    quint64 deviceIdentity = 0;
};

struct RestorePreview {
    std::optional<RestorePlan> plan;
    QString message;
};

inline constexpr qsizetype maxCatalogBytes = 256 * 1024;
inline constexpr qsizetype maxDownloadsBytes = 128 * 1024 * 1024;

bool isDownloadsRegion(const QByteArray &region);
bool isDownloadFilename(const QByteArray &name);
void validateDownloadsBackup(const DownloadsBackup &backup);
void saveDownloadsBackup(const QString &path, const DownloadsBackup &backup);
DownloadsBackup loadDownloadsBackup(const QString &path);
