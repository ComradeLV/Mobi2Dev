#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVector>

namespace mba {

constexpr int iconOffset = 0xc0;
constexpr int metadataBytes = 0x8c0;

struct Metadata {
    QString title;
    QImage icon;
};

Metadata readMetadata(const QByteArray &header);
QRgb paletteColor(quint16 color);
QImage indexedPicture(const QByteArray &data, int offset, int width, int height,
                      int tileWidth, int bits, const QVector<QRgb> &palette);

} // namespace mba
