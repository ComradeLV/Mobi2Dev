#pragma once
#include <QImage>
#include <QList>
#include <QString>

struct Game {
    QString filename;
    QString version;
    QString region;
    QString title;
    QImage icon;
    qint64 bytes = 0;
    // Only a live, validated numbered download can carry a deletion snapshot.
    QByteArray catalog;
    QByteArray mbaHeader;
};
struct Library {
    QString source;
    QString message;
    QList<Game> games;
    bool loaded = false;
    quint64 deviceIdentity = 0;
};

Library parseStockIndex(QByteArray data, const QString &source, const QString &region);
Library readIndex(const QString &path);
Library scanVolume(const QString &mount);
