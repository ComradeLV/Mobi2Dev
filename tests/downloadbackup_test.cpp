#include "downloadbackup.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc == 2) {
        const auto backup = loadDownloadsBackup(QString::fromUtf8(argv[1]));
        std::cout << backup.region.constData() << ": verified " << backup.games.size() << " complete MBA files\n";
        return 0;
    }
    QTemporaryDir directory;
    if (!directory.isValid()) return 1;
    const auto path = directory.filePath("Downloads.zip");
    const DownloadsBackup original{"GBENG", "0001\r\n03000059.MBA 2\r\n",
        {{"03000059.MBA", QByteArray(8197, 'a')}, {"UNLISTED.MBA", QByteArray(2260, 'b')}},
        QByteArray(64, 'a')};
    saveDownloadsBackup(path, original);
    const auto restored = loadDownloadsBackup(path);
    if (restored.region != original.region || restored.catalog != original.catalog || restored.games != original.games ||
        restored.expectedCatalogSha256 != original.expectedCatalogSha256)
        throw std::runtime_error("The ZIP did not preserve the exact catalog and complete game files.");

    auto incomplete = original;
    incomplete.games.remove("03000059.MBA");
    try {
        saveDownloadsBackup(directory.filePath("Incomplete.zip"), incomplete);
        return 2;
    } catch (const std::runtime_error &) {}

    QFile zip(path);
    if (!zip.open(QIODevice::ReadWrite) || !zip.resize(zip.size() / 2))
        return 3;
    zip.close();
    try {
        loadDownloadsBackup(path);
        return 4;
    } catch (const std::runtime_error &) {}
}
