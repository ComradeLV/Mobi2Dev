#pragma once

#include "downloadbackup.h"
#include "library.h"

struct InstallPlan {
    QByteArray region;
    QByteArray currentCatalog;
    QByteArray proposedCatalog;
    QByteArray filename;
    QByteArray game;
    QString title;
    bool copyGame = false;
    quint64 deviceIdentity = 0;
};

// A cleanup can only remove an incomplete unlisted file. It cannot install a game.
struct PartialInstall {
    QByteArray region;
    QByteArray catalog;
    QByteArray filename;
    QByteArray game;
    qsizetype partialBytes;
    quint64 deviceIdentity = 0;
};

struct InstallPreview {
    std::optional<InstallPlan> plan;
    QString message;
    std::optional<PartialInstall> partial;
};

QByteArray readInstallGame(const QString &path);
Game inspectInstallGame(const QString &path);
