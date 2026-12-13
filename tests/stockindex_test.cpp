#include "library.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <stdexcept>
#ifndef Q_OS_WIN
#include <unistd.h>
#endif

static void check(bool result, const char *why) {
    if (!result) throw std::runtime_error(why);
}
static void save(const QString &path, const QByteArray &bytes) {
    QFile f(path);
    check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "fixture write");
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    QDir root(tmp.path());
    check(tmp.isValid() && root.mkdir("USENG") && root.mkdir("unrelated"), "temp directory");
    const auto index = root.filePath("USENG/MBASORT.LST");
    auto data = QByteArray("0002\r\n12345678.MBA 1\r\nTEST.MBA A\r\n");
    data.append('\0');
    save(index, data);
    QByteArray mba(2240, '\0');
    mba.replace(0, 8, "bM_gbMQa");
    mba.replace(0x80, 7, "Example");
    mba[0xa3] = 0x7c; // Palette entry 1, red.
    mba[0xc0] = 0x10; // Red pixel followed by transparent background.
    save(root.filePath("USENG/12345678.MBA"), mba);
    save(root.filePath("unrelated/MBASORT.LST"), "bad");
    check(QFile::setPermissions(index, QFileDevice::ReadOwner), "read-only fixture");
    auto games = scanVolume(tmp.path());
    check(games.loaded && games.games.size() == 2, "mounted list");
    const auto &game = games.games.front();
    check(game.title == "Example" && game.icon.size() == QSize(64, 64), "MBA metadata");
    check(game.icon.pixel(0, 0) == qRgb(255, 0, 0) && game.icon.pixel(1, 0) == 0,
          "icon palette and pixel order");
    check(games.games[1].title.isEmpty() && games.games[1].icon.isNull(), "index without MBA");
    save(root.filePath("USENG/12345678.MBA"), mba.left(160));
    check(readIndex(index).games[0].title == "Example" && readIndex(index).games[0].icon.isNull(),
          "short icon retains title");
    check(games.games[1].filename == "TEST.MBA" && games.games[1].version == "A" &&
          games.games[1].region == "USENG", "fields and menu order");
    QFile verify(index);
    check(verify.open(QIODevice::ReadOnly) && verify.readAll() == data, "source unchanged");
    verify.close();
#ifdef Q_OS_WIN
    check(QFile::setPermissions(index, QFileDevice::ReadOwner | QFileDevice::WriteOwner),
          "reset read-only fixture");
#endif
    check(QFile::remove(index), "remove fixture");
    check(!scanVolume(tmp.path()).loaded, "missing index");
    save(index, "0000\r\n");
    check(readIndex(index).loaded && readIndex(index).games.isEmpty(), "empty catalog");
    save(index, "0002\r\nONE.MBA 0\r\n");
    check(!readIndex(index).loaded, "truncated index");
    save(index, "0001\r\n../X.MBA 1\r\n");
    check(!readIndex(index).loaded, "invalid record");
    check(QFile::remove(index), "unlink fixture");
#ifndef Q_OS_WIN
    check(symlink("../unrelated/MBASORT.LST", QFile::encodeName(index).constData()) == 0, "symlink fixture");
    check(!readIndex(index).loaded && !scanVolume(tmp.path()).loaded, "skip symlink");
#endif
}
