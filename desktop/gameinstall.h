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

struct InstallPreview {
    std::optional<InstallPlan> plan;
    QString message;
};

QByteArray readInstallGame(const QString &path);
Game inspectInstallGame(const QString &path);
