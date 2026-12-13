#include "mbametadata.h"

#include <QtEndian>
#include <algorithm>

namespace mba {

constexpr int titleOffset = 0x80;

QRgb paletteColor(quint16 color) {
    if (color & 0x8000) return 0;
    const auto channel = [color](int shift) { return ((color >> shift) & 31) * 255 / 31; };
    return qRgb(channel(10), channel(5), channel(0));
}

QImage indexedPicture(const QByteArray &data, int offset, int width, int height,
                      int tileWidth, int bits, const QVector<QRgb> &palette) {
    QImage image(width, height, QImage::Format_ARGB32);
    const int rowBytes = tileWidth * bits / 8;
    const int tileBytes = rowBytes * height;
    for (int y = 0; y < height; ++y) {
        auto *row = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const int bit = (x % tileWidth) * bits;
            const int at = offset + x / tileWidth * tileBytes + y * rowBytes + bit / 8;
            const int value = quint8(data[at]) >> (8 - bits - bit % 8);
            row[x] = palette[value & ((1 << bits) - 1)];
        }
    }
    return image;
}

Metadata readMetadata(const QByteArray &header) {
    if (header.size() < 0xa0 || !header.startsWith("bM_gbMQa")) return {};
    Metadata metadata;
    const auto title = header.mid(titleOffset, 32);
    const auto end = title.indexOf('\0');
    if (end > 0 && std::all_of(title.begin(), title.begin() + end,
                               [](char c) { return c >= ' ' && c <= '~'; }))
        metadata.title = QString::fromLatin1(title.constData(), end);
    if (header.size() >= metadataBytes) {
        QVector<QRgb> palette{0};
        for (int i = 1; i < 16; ++i)
            palette.append(paletteColor(qFromLittleEndian<quint16>(header.constData() + 0xa0 + i * 2) & 0x7fff));
        metadata.icon = indexedPicture(header, iconOffset, 64, 64, 64, 4, palette);
    }
    return metadata;
}

} // namespace mba
