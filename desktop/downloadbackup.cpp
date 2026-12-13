#include "downloadbackup.h"
#include "library.h"

#include <archive.h>
#include <archive_entry.h>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QtEndian>
#include <memory>
#include <stdexcept>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace {
constexpr auto manifestName = "manifest.json";
constexpr auto indexName = "MBASORT.LST";

[[noreturn]] void fail(const QString &message) {
    throw std::runtime_error(message.toStdString());
}

void checkArchive(int status, archive *zip) {
    if (status != ARCHIVE_OK) {
        const auto error = archive_error_string(zip);
        fail(error ? QString::fromUtf8(error) : QStringLiteral("Could not read or write the backup ZIP."));
    }
}

QString hash(const QByteArray &data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

la_ssize_t writeZip(archive *, void *context, const void *bytes, size_t count) {
    return static_cast<QSaveFile *>(context)->write(static_cast<const char *>(bytes), count);
}

void addEntry(archive *zip, const QByteArray &name, const QByteArray &bytes) {
    std::unique_ptr<archive_entry, decltype(&archive_entry_free)> entry(archive_entry_new(), archive_entry_free);
    if (!entry) fail("Could not create a backup entry.");
    archive_entry_set_pathname(entry.get(), name.constData());
    archive_entry_set_filetype(entry.get(), AE_IFREG);
    archive_entry_set_perm(entry.get(), 0600);
    archive_entry_set_size(entry.get(), bytes.size());
    checkArchive(archive_write_header(zip, entry.get()), zip);
    if (archive_write_data(zip, bytes.constData(), bytes.size()) != bytes.size())
        fail("Could not write a complete backup entry.");
    checkArchive(archive_write_finish_entry(zip), zip);
}

void checkZipDirectory(QFile &file) {
    // The backups fit within the classic ZIP directory limits. Require the
    // complete end record before allowing libarchive to stream any entries.
    constexpr int footerBytes = 22;
    const auto tailBytes = qMin(file.size(), qint64(footerBytes + 65535));
    if (!file.seek(file.size() - tailBytes)) fail("Could not read the backup ZIP directory.");
    const auto tail = file.read(tailBytes);
    for (qsizetype offset = tail.size() - footerBytes; offset >= 0; --offset) {
        const char *footer = tail.constData() + offset;
        if (qFromLittleEndian<quint32>(footer) != 0x06054b50) continue;
        const auto comment = qFromLittleEndian<quint16>(footer + 20);
        const quint64 directorySize = qFromLittleEndian<quint32>(footer + 12);
        const quint64 directoryOffset = qFromLittleEndian<quint32>(footer + 16);
        if (offset + footerBytes + comment == tail.size() &&
            directorySize + directoryOffset == quint64(file.size() - tail.size() + offset) &&
            qFromLittleEndian<quint32>(footer + 4) == 0 &&
            qFromLittleEndian<quint16>(footer + 8) == qFromLittleEndian<quint16>(footer + 10) &&
            file.seek(0))
            return;
    }
    fail("The backup ZIP directory is incomplete or invalid.");
}
}

bool isDownloadsRegion(const QByteArray &region) {
    static const QRegularExpression isRegion("^[A-Z]{5}$");
    return isRegion.match(QString::fromLatin1(region)).hasMatch();
}

bool isDownloadFilename(const QByteArray &name) {
    static const QRegularExpression isName("^[A-Z0-9_~-]{1,8}\\.MBA$");
    return isName.match(QString::fromLatin1(name)).hasMatch();
}

void validateDownloadsBackup(const DownloadsBackup &backup) {
    if (!isDownloadsRegion(backup.region)) fail("The ZIP has an invalid Downloads region.");
    if (!backup.expectedCatalogSha256.isEmpty()) {
        static const QRegularExpression isDigest("^[a-f0-9]{64}$");
        if (!isDigest.match(QString::fromLatin1(backup.expectedCatalogSha256)).hasMatch())
            fail("The trial ZIP has an invalid original catalog checksum.");
    }
    const auto index = parseStockIndex(backup.catalog, "Backup", QString::fromLatin1(backup.region));
    if (!index.loaded) fail(index.message);
    for (const auto &game : index.games) {
        if (!backup.games.contains(game.filename.toLatin1().toUpper()))
            fail(QString("The backup is missing %1, which is listed in its Downloads catalog.").arg(game.filename));
    }
    qsizetype total = backup.catalog.size();
    for (auto it = backup.games.cbegin(); it != backup.games.cend(); ++it) {
        if (!isDownloadFilename(it.key()) || it.value().isEmpty())
            fail("The backup contains an invalid game filename or an empty game file.");
        total += it.value().size();
        if (total > maxDownloadsBytes) fail("The complete Downloads backup is too large to open.");
    }
}

void saveDownloadsBackup(const QString &path, const DownloadsBackup &backup) {
    validateDownloadsBackup(backup);
    QJsonObject checksums{{indexName, hash(backup.catalog)}};
    for (auto it = backup.games.cbegin(); it != backup.games.cend(); ++it)
        checksums.insert(QString::fromLatin1(it.key()), hash(it.value()));
    QJsonObject manifest{{"format", "mobi2dev-downloads-1"},
        {"region", QString::fromLatin1(backup.region)}, {"sha256", checksums}};
    if (!backup.expectedCatalogSha256.isEmpty())
        manifest.insert("expected_catalog_sha256", QString::fromLatin1(backup.expectedCatalogSha256));

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) fail(file.errorString());
#ifdef Q_OS_UNIX
    // Keep an archive created from a sudo session with the person who ran it.
    bool uidOk = false;
    bool gidOk = false;
    const auto uid = qEnvironmentVariableIntValue("SUDO_UID", &uidOk);
    const auto gid = qEnvironmentVariableIntValue("SUDO_GID", &gidOk);
    if (geteuid() == 0 && uidOk && gidOk && uid > 0 && gid >= 0 &&
        fchown(file.handle(), uid_t(uid), gid_t(gid)) < 0)
        fail("Could not assign the backup ZIP to the user who launched mobi2dev.");
#endif
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        fail("Could not restrict the backup ZIP to its owner.");
    std::unique_ptr<archive, decltype(&archive_write_free)> zip(archive_write_new(), archive_write_free);
    if (!zip) fail("Could not create the backup ZIP.");
    checkArchive(archive_write_set_format_zip(zip.get()), zip.get());
    checkArchive(archive_write_set_bytes_in_last_block(zip.get(), 1), zip.get());
    checkArchive(archive_write_open(zip.get(), &file, nullptr, writeZip, nullptr), zip.get());
    addEntry(zip.get(), manifestName, QJsonDocument(manifest).toJson());
    addEntry(zip.get(), indexName, backup.catalog);
    for (auto it = backup.games.cbegin(); it != backup.games.cend(); ++it)
        addEntry(zip.get(), it.key(), it.value());
    checkArchive(archive_write_close(zip.get()), zip.get());
    if (!file.commit()) fail(file.errorString());
}

DownloadsBackup loadDownloadsBackup(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) fail(file.errorString());
    if (file.size() > maxDownloadsBytes + 4 * 1024 * 1024) fail("The backup ZIP is too large.");
    checkZipDirectory(file);
    std::unique_ptr<archive, decltype(&archive_read_free)> zip(archive_read_new(), archive_read_free);
    if (!zip) fail("Could not open the backup ZIP.");
    checkArchive(archive_read_support_format_zip_seekable(zip.get()), zip.get());
    checkArchive(archive_read_open_fd(zip.get(), file.handle(), 64 * 1024), zip.get());
    DownloadsBackup backup;
    QByteArray metadata;
    QMap<QByteArray, bool> seen;
    qsizetype total = 0;

    archive_entry *entry = nullptr;
    for (int status; (status = archive_read_next_header(zip.get(), &entry)) != ARCHIVE_EOF;) {
        checkArchive(status, zip.get());
        const QByteArray name = archive_entry_pathname(entry);
        const auto length = archive_entry_size(entry);
        const bool smallEntry = name == manifestName || name == indexName;
        if (archive_entry_filetype(entry) != AE_IFREG || archive_entry_symlink(entry) ||
            archive_entry_hardlink(entry) || seen.contains(name) || seen.size() >= 1154 ||
            (!smallEntry && !isDownloadFilename(name)) || length <= 0 ||
            length > (smallEntry ? maxCatalogBytes : maxDownloadsBytes) ||
            (name != manifestName && length > maxDownloadsBytes - total))
            fail("The ZIP contains an unexpected, oversized, or duplicate entry.");
        seen.insert(name, true);
        if (name != manifestName) total += length;
        QByteArray bytes(qsizetype(length), Qt::Uninitialized);
        for (qsizetype offset = 0; offset < bytes.size();) {
            const auto count = archive_read_data(zip.get(), bytes.data() + offset, bytes.size() - offset);
            if (count <= 0) fail("A backup entry could not be read completely.");
            offset += count;
        }
        char extra;
        if (archive_read_data(zip.get(), &extra, 1) != 0)
            fail("A backup entry failed its ZIP integrity check.");
        if (name == manifestName) metadata = std::move(bytes);
        else if (name == indexName) backup.catalog = std::move(bytes);
        else backup.games.insert(name, std::move(bytes));
    }

    const auto manifest = QJsonDocument::fromJson(metadata).object();
    const auto checksums = manifest.value("sha256").toObject();
    backup.region = manifest.value("region").toString().toLatin1();
    if (manifest.contains("expected_catalog_sha256")) {
        backup.expectedCatalogSha256 = manifest.value("expected_catalog_sha256").toString().toLatin1();
        if (backup.expectedCatalogSha256.isEmpty())
            fail("The trial ZIP has no original catalog checksum.");
    }
    if (manifest.value("format").toString() != "mobi2dev-downloads-1" ||
        checksums.size() != backup.games.size() + 1 ||
        checksums.value(indexName).toString() != hash(backup.catalog))
        fail("The backup manifest or catalog checksum is invalid.");
    for (auto it = backup.games.cbegin(); it != backup.games.cend(); ++it) {
        if (checksums.value(QString::fromLatin1(it.key())).toString() != hash(it.value()))
            fail(QString("The backup checksum for %1 does not match.").arg(QString::fromLatin1(it.key())));
    }
    validateDownloadsBackup(backup);
    return backup;
}
