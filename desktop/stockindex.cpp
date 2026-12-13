#include "library.h"
#include "mbametadata.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#endif

namespace {
constexpr int maxIndexBytes = 256 * 1024;
Library failure(const QString &source, const QString &message) {
    return {source, message, {}, false};
}

#ifndef Q_OS_WIN
constexpr int readFlags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC;

void readMetadata(int folder, Game &game) {
    const int fd = openat(folder, QFile::encodeName(game.filename).constData(), readFlags);
    if (fd < 0) return;
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        close(fd);
        return;
    }
    struct stat status{};
    if (fstat(fd, &status) != 0 || !S_ISREG(status.st_mode)) return;
    auto metadata = mba::readMetadata(file.read(mba::metadataBytes));
    game.title = std::move(metadata.title);
    game.icon = std::move(metadata.icon);
    game.bytes = status.st_size;
}

Library parseFile(int folder, int fd, const QString &path) {
    if (fd < 0)
        return failure(path, QString::fromLocal8Bit(strerror(errno)));
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        close(fd);
        return failure(path, file.errorString());
    }
    struct stat status{};
    if (fstat(fd, &status) != 0 || !S_ISREG(status.st_mode))
        return failure(path, "The index must be a regular file.");
    if (status.st_size > maxIndexBytes)
        return failure(path, "The index exceeds the supported size.");
    auto data = file.read(maxIndexBytes + 1);
    if (file.error() != QFileDevice::NoError || data.size() != status.st_size)
        return failure(path, "Incomplete index read. Reconnect or refresh.");
    auto result = parseStockIndex(data, path, QFileInfo(path).dir().dirName());
    for (auto &game : result.games) readMetadata(folder, game);
    return result;
}
#else
// The Windows reader accepts ordinary files only. Open the final path
// component itself so a symlink or another reparse point cannot redirect it.
QByteArray readRegularFile(const QString &path, int limit, bool complete, QString &error) {
    const auto name = QDir::toNativeSeparators(path).toStdWString();
    const HANDLE file = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = QString("Windows could not open the file (error %1).").arg(GetLastError());
        return {};
    }
    BY_HANDLE_FILE_INFORMATION info{};
    QByteArray data;
    if (GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        error = "Expected a regular file.";
    } else {
        const quint64 size = (quint64(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
        if (complete && size > quint64(limit)) {
            error = "The index exceeds the supported size.";
        } else {
            data.resize(qMin(size, quint64(limit)));
            DWORD count = 0;
            if (!ReadFile(file, data.data(), DWORD(data.size()), &count, nullptr) ||
                count != DWORD(data.size())) {
                error = "Incomplete file read. Reconnect or refresh.";
                data.clear();
            }
        }
    }
    CloseHandle(file);
    return data;
}
#endif
}

Library parseStockIndex(QByteArray data, const QString &path, const QString &region) {
    if (data.size() > maxIndexBytes)
        return failure(path, "The index exceeds the supported size.");
    // The OEM writer may pad its final transfer with a NUL byte.
    while (data.endsWith('\0')) data.chop(1);
    auto lines = data.replace("\r\n", "\n").split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    static const QRegularExpression countPattern("^[0-9]{4}$");
    if (lines.isEmpty() || !countPattern.match(QString::fromLatin1(lines.first())).hasMatch())
        return failure(path, "Unrecognized stock game index header.");
    const int count = lines.takeFirst().toInt();
    if (lines.size() != count)
        return failure(path, QString("Incomplete index: expected %1 records, found %2.").arg(count).arg(lines.size()));

    Library result{path, {}, {}, true};
    // Learning Lodge emits a device filename, a space, and one base-36 version character.
    static const QRegularExpression entry("^([A-Za-z0-9_~-]{1,8}\\.[Mm][Bb][Aa]) ([0-9A-Za-z])$");
    for (const auto &line : lines) {
        const auto match = entry.match(QString::fromLatin1(line));
        if (!match.hasMatch())
            return failure(path, QString("Unrecognized game record on line %1.").arg(result.games.size() + 2));
        result.games.append({match.captured(1), match.captured(2), region});
    }
    return result;
}

Library readIndex(const QString &path) {
    if (QFileInfo(path).fileName().compare("MBASORT.LST", Qt::CaseInsensitive) != 0)
        return failure(path, "Select a file named MBASORT.LST.");
    const QFileInfo info(path);
#ifdef Q_OS_WIN
    if (QFileInfo(info.absolutePath()).isSymLink() || QFileInfo(info.absolutePath()).isJunction())
        return failure(path, "The index folder must be a regular directory.");
    QString error;
    const auto data = readRegularFile(info.absoluteFilePath(), maxIndexBytes, true, error);
    if (!error.isEmpty()) return failure(path, error);
    auto result = parseStockIndex(data, path, info.dir().dirName());
    for (auto &game : result.games) {
        QString metadataError;
        const auto bytes = readRegularFile(info.dir().filePath(game.filename), mba::metadataBytes,
                                           false, metadataError);
        auto metadata = mba::readMetadata(bytes);
        game.title = std::move(metadata.title);
        game.icon = std::move(metadata.icon);
    }
    return result;
#else
    const int folder = open(QFile::encodeName(info.absolutePath()).constData(),
                            O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (folder < 0) return failure(path, QString::fromLocal8Bit(strerror(errno)));
    const int fd = openat(folder, QFile::encodeName(info.fileName()).constData(), readFlags);
    auto result = parseFile(folder, fd, path);
    close(folder);
    return result;
#endif
}

Library scanVolume(const QString &mount) {
    Library result{mount, {}, {}, false};
    QDir root(mount);
    if (!root.exists() || !root.isReadable())
        return failure(mount, "The MobiGo volume is unavailable.");
    // Only the root and country/language directories (e.g. USENG) can be stock
    // locations. Never recursively search volumes or follow directory symlinks.
    QStringList folders{mount};
    static const QRegularExpression region("^[A-Za-z]{5}$");
    for (const auto &info : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        if (region.match(info.fileName()).hasMatch())
            folders.append(info.absoluteFilePath());
    }
    for (const auto &folder : folders) {
#ifdef Q_OS_WIN
        const auto path = QDir(folder).filePath("MBASORT.LST");
        if (!QFileInfo::exists(path)) continue;
        auto index = readIndex(path);
#else
        const int parent = open(QFile::encodeName(folder).constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (parent < 0) return failure(folder, QString::fromLocal8Bit(strerror(errno)));
        const int fd = openat(parent, "MBASORT.LST", readFlags);
        if (fd < 0 && errno == ENOENT) {
            close(parent);
            continue;
        }
        auto index = parseFile(parent, fd, folder + "/MBASORT.LST");
        close(parent);
#endif
        if (!index.loaded) return index;
        result.loaded = true;
        result.games.append(index.games);
    }
    if (!result.loaded)
        result.message = "Stock game index unavailable on this volume. It may expose only the VTech USB mailbox.";
    return result;
}
