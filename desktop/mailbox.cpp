#include "mailbox.h"
#include "mbametadata.h"

#include <QRegularExpression>
#include <QSet>
#include <QThread>
#include <QDateTime>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QtEndian>
#include <stdexcept>

namespace {
constexpr int sectorSize = 512;
constexpr auto indexName = "MBASORT.LST";

quint32 u32(const QByteArray &bytes, int offset) {
    return qFromLittleEndian<quint32>(bytes.constData() + offset);
}

quint16 u16(const QByteArray &bytes, int offset) {
    return qFromLittleEndian<quint16>(bytes.constData() + offset);
}

QByteArray request(quint32 opcode, quint32 arg0 = 0, quint32 arg1 = 0) {
    QByteArray data(sectorSize, '\0');
    qToLittleEndian(opcode, data.data());
    qToLittleEndian(arg0, data.data() + 4);
    qToLittleEndian(arg1, data.data() + 8);
    return data;
}

QByteArray pathRequest(quint32 opcode, const QByteArray &path) {
    const int limit = opcode == 6 ? 30 : 41;
    if (path.size() > limit)
        throw std::runtime_error("Device path is too long");
    auto data = request(opcode);
    data.replace(4, path.size(), path);
    return data;
}

struct Entry {
    QByteArray name;
    quint32 length;
    bool directory;
};

class Mailbox {
public:
    explicit Mailbox(const SectorTransfer &transfer, int readChunkBytes = 4096)
        : transfer(transfer), readChunkBytes(readChunkBytes) {
        auto boot = read(0, 1);
        quint32 partition = 0;
        if (!fat16(boot) && u16(boot, 510) == 0xaa55) {
            for (int off = 446; off < 510; off += 16) {
                const auto type = quint8(boot[off + 4]);
                if (type == 0x04 || type == 0x06 || type == 0x0e) {
                    partition = u32(boot, off + 8);
                    break;
                }
            }
            if (partition) boot = read(partition, 1);
        }
        if (!fat16(boot))
            throw std::runtime_error("The console returned an unsupported USB volume");
        const quint32 rootSectors = (quint32(u16(boot, 17)) * 32 + 511) / 512;
        base = partition + u16(boot, 14) + quint8(boot[16]) * quint32(u16(boot, 22)) + rootSectors;
    }

    StorageInfo storageInfo() const {
        const auto data = exchange(request(mobigo_usb::storageInfoCommand));
        return mobigo_usb::decodeStorageInfo(reinterpret_cast<const uint8_t *>(data.constData()));
    }

    QList<Entry> list(const QByteArray &directory) const {
        QList<Entry> entries;
        QSet<quint16> pages;
        auto data = exchange(pathRequest(6, directory));
        for (int page = 0; page < 64; ++page) {
            quint16 token = 0;
            for (int offset = 0; offset + 28 <= data.size(); offset += 28) {
                token = u16(data, offset);
                if (qint16(token) < 0) return entries;
                auto name = data.mid(offset + 4, 14);
                const auto end = name.indexOf('\0');
                if (end != -1) name.truncate(end);
                const auto kind = u16(data, offset + 18);
                if (name.isEmpty() || (kind != 1 && kind != 2))
                    throw std::runtime_error("Invalid directory entry returned by the console");
                entries.append({name, u32(data, offset + 24), kind == 2});
            }
            if (pages.contains(token)) throw std::runtime_error("Directory pagination stalled");
            pages.insert(token);
            data = exchange(request(7, token));
        }
        throw std::runtime_error("Directory exceeds the number of supported pages");
    }

    QByteArray readFile(const QByteArray &path, quint32 length, bool *readStatusUncertain = nullptr) const {
        if (!length) return {};
        auto open = pathRequest(2, path);
        qToLittleEndian<quint16>(1, open.data() + 46);
        const auto opened = exchange(open);
        const auto handle = u16(opened, 0);
        if (!handle || qint16(handle) < 0)
            throw std::runtime_error("The console could not open a Downloads file");
        QByteArray data;
        try {
            for (quint32 offset = 0; offset < length;) {
                const auto count = qMin<quint32>(readChunkBytes, length - offset);
                const int blocks = (count + 511) / 512;
                const quint32 wireBytes = blocks * sectorSize;
                const auto seek = exchange(request(0x0c, offset, handle));
                if (qint16(u16(seek, 0)) < 0) {
                    if (!readStatusUncertain)
                        throw std::runtime_error(("The console rejected seeking " + path +
                            " to byte " + QByteArray::number(offset) + ".").constData());
                    *readStatusUncertain = true;
                }
                if (readStatusUncertain) {
                    // This command is followed by a data phase, not a command
                    // reply. Set up that phase immediately for full-file reads.
                    beginRequest(request(3, handle, wireBytes));
                } else {
                    send(request(3, handle, wireBytes));
                }
                ring(0x3d28, blocks);
                data.append(read(base + 0x3b00, blocks).left(count));
                ring(0x3d28, 1);
                const auto ack = read(base + 0x3b00, 1);
                if (qint16(u16(ack, 0)) < 0) {
                    if (!readStatusUncertain)
                        throw std::runtime_error(("The console rejected reading " + path +
                            " at byte " + QByteArray::number(offset) + " (status " +
                            QByteArray::number(qint16(u16(ack, 0))) + ").").constData());
                    *readStatusUncertain = true;
                }
                offset += count;
            }
        } catch (...) {
            try { exchange(request(5, handle)); } catch (...) {}
            throw;
        }
        const auto closed = exchange(request(5, handle));
        if (qint16(u16(closed, 0)) < 0) {
            if (!readStatusUncertain) checkStatus(closed, "The console could not close a Downloads file");
            else *readStatusUncertain = true;
        }
        return data;
    }

    QByteArray readVerifiedFile(const QByteArray &path, quint32 length) const {
        bool uncertain = false;
        const auto first = readFile(path, length, &uncertain);
        // Firmware can return an error in the trailing status after delivering
        // a complete sector read. Require a second independent, exact read in
        // that case before using the payload in a backup.
        if (uncertain && readFile(path, length, &uncertain) != first)
            throw std::runtime_error(("The console returned inconsistent data for " + path + ".").constData());
        return first;
    }

    void requirePathType(const QByteArray &path, bool create) const {
        const auto stat = exchange(pathRequest(0x10, path));
        if (u16(stat, 0) != (create ? 0 : 1))
            throw std::runtime_error("The destination changed before the file could be written.");
    }

    void deleteFile(const QByteArray &path) const {
        requirePathType(path, false);
        checkStatus(exchange(pathRequest(8, path)), "The console rejected the game deletion.");
    }

    void writeFile(const QByteArray &path, const QByteArray &data, bool create) const {
        requirePathType(path, create);
        auto open = pathRequest(2, path);
        qToLittleEndian<quint16>(2, open.data() + 46);
        const auto opened = exchange(open);
        const auto handle = u16(opened, 0);
        if (!handle || qint16(handle) < 0)
            throw std::runtime_error("The console rejected the Downloads file write.");
        const auto change = [this](const QByteArray &command) {
            checkStatus(exchange(command), "The console rejected a Downloads file operation.");
        };
        try {
            change(request(0x0c, 0, handle));
            change(request(0x0d, handle | (create ? 0x004f0000u : 0)));
            if (create)
                change(request(0x0e, handle, quint32(QDateTime::currentSecsSinceEpoch())));
            for (qsizetype offset = 0; offset < data.size();) {
                auto chunk = data.mid(offset, 4096);
                offset += chunk.size();
                const int blocks = (chunk.size() + 511) / 512;
                chunk.resize(blocks * sectorSize, '\0');
                beginRequest(request(4, handle, chunk.size()));
                ring(0x3d2a, blocks);
                transfer(base + 0x3c00, blocks, chunk);
                ring(0x3d28, 1);
                // Firmware can return a negative payload status after accepting
                // the data. The caller must verify the complete file after close.
                read(base + 0x3b00, 1);
            }
            change(request(0x0c, quint32(data.size()), handle));
            change(request(0x0d, handle));
        } catch (...) {
            try { exchange(request(5, handle)); } catch (...) {}
            throw;
        }
        change(request(5, handle));
        if (create) {
            change(request(0x11, 0x41));
            change(request(0x11, 0x41));
        }
    }

    quint32 fileSize(const QByteArray &path) const {
        const auto info = exchange(pathRequest(9, path));
        checkStatus(info, "Could not read the restored file size.");
        return u32(info, 4);
    }

private:
    const SectorTransfer &transfer;
    const int readChunkBytes;
    quint32 base = 0;

    static bool fat16(const QByteArray &boot) {
        return u16(boot, 11) == sectorSize && u16(boot, 14) &&
               quint8(boot[16]) && u16(boot, 22) &&
               boot.mid(54, 8) == "FAT16   " && u16(boot, 510) == 0xaa55;
    }

    static void checkStatus(const QByteArray &data, const char *message) {
        if (qint16(u16(data, 0)) < 0) throw std::runtime_error(message);
    }

    QByteArray read(quint32 lba, int blocks) const {
        auto data = transfer(lba, blocks, {});
        if (data.size() != blocks * sectorSize)
            throw std::runtime_error("Incomplete virtual USB sector read");
        return data;
    }

    void ring(quint32 offset, int blocks) const {
        const auto setup = mobigo_usb::mailboxSetup(uint16_t(blocks));
        transfer(base + offset, 1, QByteArray(reinterpret_cast<const char *>(setup.data()), setup.size()));
    }

    void beginRequest(const QByteArray &command) const {
        ring(0x3d2a, 1);
        transfer(base + 0x3c00, 1, command);
    }

    void send(const QByteArray &command) const {
        beginRequest(command);
        QThread::msleep(100);
    }

    QByteArray exchange(const QByteArray &command) const {
        send(command);
        ring(0x3d28, 1);
        return read(base + 0x3b00, 1);
    }
};

struct LiveCatalog {
    QByteArray region;
    QByteArray bytes;
    QMap<QByteArray, quint32> files;

    QByteArray folder() const { return "A:\\" + region + "\\"; }
};

bool validNumberedGame(const QByteArray &name, const QByteArray &game) {
    static const QRegularExpression numbered("^[0-9]{8}\\.MBA$");
    if (!numbered.match(QString::fromLatin1(name)).hasMatch() ||
        game.size() < mba::metadataBytes || !game.startsWith("bM_gbMQa") ||
        u32(game, 0x10) != name.left(8).toUInt())
        return false;
    quint16 checksum = 0xffff;
    for (unsigned char byte : game.first(0x3c)) {
        checksum ^= quint16(byte) << 8;
        for (int bit = 0; bit < 8; ++bit)
            checksum = quint16((checksum << 1) ^ ((checksum & 0x8000) ? 0x1021 : 0));
    }
    return checksum == u16(game, 0x3c);
}

LiveCatalog locateCatalog(const Mailbox &mailbox, const QByteArray &region = {}) {
    LiveCatalog found;
    for (const auto &folder : mailbox.list("A:\\")) {
        if (!folder.directory || !isDownloadsRegion(folder.name) ||
            (!region.isEmpty() && folder.name != region))
            continue;
        LiveCatalog candidate{folder.name, {}, {}};
        const auto entries = mailbox.list(candidate.folder());
        const auto index = std::find_if(entries.cbegin(), entries.cend(), [](const Entry &file) {
            return !file.directory && file.name == indexName;
        });
        if (index == entries.cend()) continue;
        if (!found.region.isEmpty())
            throw std::runtime_error("More than one Downloads catalog is on this console.");
        if (!index->length || index->length > maxCatalogBytes)
            throw std::runtime_error("The Downloads catalog has an unsupported size.");
        for (const auto &file : entries) {
            const auto upper = file.name.toUpper();
            if (!file.directory && isDownloadFilename(upper)) {
                if (candidate.files.contains(upper))
                    throw std::runtime_error("The Downloads folder contains ambiguous MBA filenames.");
                candidate.files.insert(upper, file.length);
            }
        }
        candidate.bytes = mailbox.readFile(candidate.folder() + indexName, index->length);
        const auto parsed = parseStockIndex(candidate.bytes, "Downloads", QString::fromLatin1(folder.name));
        if (!parsed.loaded)
            throw std::runtime_error(parsed.message.toStdString());
        found = std::move(candidate);
    }
    if (found.region.isEmpty())
        throw std::runtime_error("Could not find the matching Downloads catalog on this console.");
    return found;
}

RestorePlan previewRestore(const Mailbox &mailbox, const DownloadsBackup &backup) {
    validateDownloadsBackup(backup);
    const auto current = locateCatalog(mailbox, backup.region);
    if (!backup.expectedCatalogSha256.isEmpty() && current.bytes != backup.catalog &&
        QCryptographicHash::hash(current.bytes, QCryptographicHash::Sha256).toHex() != backup.expectedCatalogSha256)
        throw std::runtime_error("This trial ZIP requires the exact original Downloads catalog. Back up the current catalog before preparing a new trial.");
    RestorePlan plan{backup, current.bytes, {}, 0};
    quint64 missingBytes = 0;
    QSet<quint32> newIds;
    for (auto it = backup.games.cbegin(); it != backup.games.cend(); ++it) {
        const auto existing = current.files.constFind(it.key());
        if (existing == current.files.cend()) {
            if (!validNumberedGame(it.key(), it.value()))
                throw std::runtime_error(("Restore cannot create " + it.key() +
                    ". Only numbered Downloads games with a matching ID and valid header checksum can be created.").constData());
            plan.missing.append(it.key());
            missingBytes += it.value().size();
            newIds.insert(u32(it.value(), 0x10));
        } else if (*existing != it.value().size() ||
                   mailbox.readVerifiedFile(current.folder() + it.key(), *existing) != it.value()) {
            throw std::runtime_error(("Restore would overwrite a different copy of " + it.key() + ".").constData());
        }
    }
    if (!newIds.isEmpty()) {
        for (auto it = current.files.cbegin(); it != current.files.cend(); ++it) {
            const auto backedUp = backup.games.constFind(it.key());
            const auto header = backedUp != backup.games.cend() ? backedUp->first(0x14) :
                mailbox.readFile(current.folder() + it.key(), qMin(it.value(), quint32(0x14)));
            if (header.size() == 0x14 && header.startsWith("bM_gbMQa") && newIds.contains(u32(header, 0x10)))
                throw std::runtime_error(("A game already on the console uses the content ID planned for restore: " +
                    it.key() + ".").constData());
        }
    }
    if ((missingBytes || current.bytes != backup.catalog) &&
        mailbox.storageInfo().free < missingBytes + backup.catalog.size())
        throw std::runtime_error("The console has insufficient free space to restore Downloads.");
    return plan;
}

QByteArray installFilename(const QByteArray &header, qint64 size) {
    if (header.size() < mba::metadataBytes || size < mba::metadataBytes ||
        size > maxDownloadsBytes || (size & 1) || u32(header, 0x08) != quint32(size / 2))
        throw std::runtime_error("The MBA file size does not match its header.");
    const auto id = u32(header, 0x10);
    const auto name = QByteArray::number(id).rightJustified(8, '0') + ".MBA";
    if (!id || !validNumberedGame(name, header))
        throw std::runtime_error("The MBA must have an eight-digit content ID and a valid header checksum.");
    return name;
}

bool removableGame(const QByteArray &name, const QByteArray &header, qint64 size) {
    return validNumberedGame(name, header) && u32(header, 0x10) != 0 &&
           size >= mba::metadataBytes && size <= maxDownloadsBytes && size == 2LL * u32(header, 8);
}

QByteArray withoutGame(const QByteArray &catalog, const QByteArray &name) {
    const auto parsed = parseStockIndex(catalog, "Downloads", {});
    if (!parsed.loaded) throw std::runtime_error("Invalid Downloads catalog.");
    // Keep the exact line endings, other version codes and OEM NUL padding.
    qsizetype start = catalog.indexOf('\n') + 1;
    qsizetype end = catalog.size();
    while (end && catalog[end - 1] == '\0') --end;
    QByteArray result;
    for (const auto &entry : parsed.games) {
        const auto newline = catalog.indexOf('\n', start);
        const auto next = newline < 0 ? end : newline + 1;
        if (entry.filename.toLatin1().toUpper() == name) {
            if (!result.isEmpty()) throw std::runtime_error("Duplicate Downloads entry. Deletion cancelled.");
            result = catalog;
            result.remove(start, next - start);
        }
        start = next;
    }
    if (result.isEmpty()) throw std::runtime_error("Game missing from Downloads. Refresh and try again.");
    result.replace(0, 4, QByteArray::number(parsed.games.size() - 1).rightJustified(4, '0'));
    if (result.size() % 2) result.append('\0');
    if (!parseStockIndex(result, "Downloads", {}).loaded)
        throw std::runtime_error("Could not verify the new Downloads catalog.");
    return result;
}

void validateInstallName(const QFileInfo &info, const QByteArray &header) {
    const auto name = installFilename(header, info.size());
    if (info.fileName().toLatin1().toUpper() != name)
        throw std::runtime_error(("Select an install-ready MBA named " + name +
            " to match its content ID.").constData());
}

QByteArray appendInstallEntry(const QByteArray &catalog, qsizetype count, const QByteArray &name) {
    if (count >= 9999) throw std::runtime_error("The Downloads catalog is full.");
    auto result = catalog;
    while (result.endsWith('\0')) result.chop(1);
    const auto padding = catalog.size() - result.size();
    const QByteArray newline = result.contains("\r\n") || !result.contains('\n') ? "\r\n" : "\n";
    if (!result.endsWith('\n')) result += newline;
    result.replace(0, 4, QByteArray::number(count + 1).rightJustified(4, '0'));
    result += name + " 1" + newline;
    result.append(padding, '\0');
    return result;
}

bool inGames(const Library &index, const QByteArray &name) {
    if (!index.loaded) throw std::runtime_error("Invalid Downloads catalog.");
    return std::any_of(index.games.cbegin(), index.games.cend(), [&name](const Game &entry) {
        return entry.filename.toLatin1().toUpper() == name;
    });
}

bool matchesPartial(const Mailbox &mailbox, const LiveCatalog &current,
                    const QByteArray &name, const QByteArray &game, qsizetype length) {
    if (length < mba::metadataBytes || length >= game.size() ||
        current.files.value(name) != length || inGames(parseStockIndex(current.bytes, "Downloads", {}), name))
        return false;
    const auto bytes = mailbox.readVerifiedFile(current.folder() + name, length);
    if (bytes != game.first(length))
        throw std::runtime_error(("The console already uses " + name + " for a shorter file. Its contents do not "
            "match the start of this MBA. Cleanup blocked. No file was removed.").constData());
    return true;
}

InstallPlan previewInstall(const Mailbox &mailbox, const QByteArray &game, const LiveCatalog &current) {
    const auto name = installFilename(game, game.size());
    const auto index = parseStockIndex(current.bytes, "Downloads", QString::fromLatin1(current.region));
    const auto listed = inGames(index, name);
    const auto existing = current.files.constFind(name);
    const bool copy = existing == current.files.cend();
    if (copy && listed)
        throw std::runtime_error(("Games lists " + name + " but the file is missing from " +
            current.region + ". Installation stopped. Check your Downloads backup.").constData());
    if (!copy) {
        const auto location = listed ? "Games lists this file." : "This file is absent from the Games menu.";
        const auto conflict = [&](const QByteArray &detail) {
            throw std::runtime_error(("The console already uses " + name + " in " + current.region + ". " +
                location + "\n" + detail + "\nNo file was overwritten.").constData());
        };
        if (*existing != game.size()) {
            const auto sizes = "Console: " + QByteArray::number(*existing) + " bytes. Selected MBA: " +
                QByteArray::number(game.size()) + " bytes.";
            conflict(*existing < game.size() ? sizes + " The transfer may have been interrupted." : sizes);
        }
        const auto bytes = mailbox.readVerifiedFile(current.folder() + name, *existing);
        if (bytes != game) {
            const auto fingerprint = [](const QByteArray &data) {
                return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex().left(12);
            };
            conflict("The files have the same size but different contents. SHA-256 prefixes: console " +
                fingerprint(bytes) + ", selected MBA " + fingerprint(game) + ".");
        }
    }

    if (!listed) {
        for (auto file = current.files.cbegin(); file != current.files.cend(); ++file) {
            if (file.key() == name || file.value() < 0x14) continue;
            const auto header = mailbox.readFile(current.folder() + file.key(), 0x14);
            if (header.startsWith("bM_gbMQa") && u32(header, 0x10) == u32(game, 0x10))
                throw std::runtime_error(("The console already uses this content ID in " + file.key() + ".").constData());
        }
    }

    const auto proposed = listed ? current.bytes : appendInstallEntry(current.bytes, index.games.size(), name);
    if (proposed.size() > maxCatalogBytes)
        throw std::runtime_error("The updated Downloads catalog is too large.");
    const auto required = (copy ? game.size() : 0) + (listed ? 0 : proposed.size());
    if (required && mailbox.storageInfo().free < required)
        throw std::runtime_error("The console has insufficient free space to install this game.");
    const auto title = mba::readMetadata(game.first(mba::metadataBytes)).title;
    return {current.region, current.bytes, proposed, name, game, title, copy, 0};
}

void commitDownloads(const Mailbox &mailbox, const QByteArray &region,
                     const QByteArray &currentCatalog, const QByteArray &proposedCatalog,
                     const QMap<QByteArray, QByteArray> &newGames,
                     const VerifiedFileUpload &upload = {}) {
    const QByteArray folder = "A:\\" + region + "\\";
    const auto write = [&](const QByteArray &path, const QByteArray &data, bool create) {
        if (upload) {
            mailbox.requirePathType(path, create);
            upload(path, data);
        } else {
            mailbox.writeFile(path, data, create);
        }
    };
    for (auto item = newGames.cbegin(); item != newGames.cend(); ++item) {
        const auto &name = item.key();
        const auto &bytes = item.value();
        write(folder + name, bytes, true);
        const auto length = mailbox.fileSize(folder + name);
        if (length != bytes.size())
            throw std::runtime_error(("The console listed " + name + " with " + QByteArray::number(length) +
                                      " bytes after writing " + QByteArray::number(bytes.size()) +
                                      " bytes. The Downloads catalog was left intact.").constData());
        if (upload) continue;
        const auto readBack = mailbox.readVerifiedFile(folder + name, bytes.size());
        if (readBack != bytes)
            throw std::runtime_error(("Read-back of " + name + " first differs at byte " +
                QByteArray::number(std::mismatch(bytes.cbegin(), bytes.cend(), readBack.cbegin()).first - bytes.cbegin()) +
                ". The Downloads catalog was left intact.").constData());
    }

    const auto latest = locateCatalog(mailbox, region);
    if (latest.bytes != currentCatalog)
        throw std::runtime_error("The Downloads catalog changed before the final update.");
    if (latest.bytes == proposedCatalog) return;

    try {
        write(folder + indexName, proposedCatalog, false);
        if (locateCatalog(mailbox, region).bytes != proposedCatalog)
            throw std::runtime_error("The updated Downloads catalog failed read-back.");
    } catch (const std::exception &error) {
        try {
            write(folder + indexName, currentCatalog, false);
            if (locateCatalog(mailbox, region).bytes != currentCatalog)
                throw std::runtime_error("The original catalog failed read-back.");
        } catch (...) {
            throw std::runtime_error("Could not verify the updated catalog or recover the original.");
        }
        throw std::runtime_error(std::string(error.what()) + " The original catalog was recovered and verified.");
    }
}
}

StorageInfo readLiveStorageInfo(const SectorTransfer &transfer) {
    return Mailbox(transfer).storageInfo();
}

Library readLiveDownloads(const SectorTransfer &transfer, const QString &source) {
    constexpr auto root = "A:\\";
    const Mailbox mailbox(transfer);
    const auto rootEntries = mailbox.list(root);
    const QRegularExpression regionPattern("^[A-Za-z]{5}$");
    QList<QByteArray> folders{root};
    for (const auto &entry : rootEntries) {
        if (entry.directory && regionPattern.match(QString::fromLatin1(entry.name)).hasMatch())
            folders.append(QByteArray(root) + entry.name + "\\");
    }

    Library library{source, "Stock Downloads index unavailable.", {}, false};
    for (const auto &folder : folders) {
        const auto entries = folder == root ? rootEntries : mailbox.list(folder);
        const auto findFile = [&entries](const QByteArray &name) {
            return std::find_if(entries.cbegin(), entries.cend(), [&name](const Entry &entry) {
                return !entry.directory && entry.name.compare(name, Qt::CaseInsensitive) == 0;
            });
        };
        const auto index = findFile("MBASORT.LST");
        if (index == entries.cend()) continue;
        if (index->length > maxCatalogBytes)
            return {source, "The index exceeds the supported size.", {}, false};
        const auto region = folder == root ? QStringLiteral("Root") :
            QString::fromLatin1(folder.mid(3, folder.size() - 4));
        const auto catalog = mailbox.readFile(folder + index->name, index->length);
        auto parsed = parseStockIndex(catalog, source, region);
        if (!parsed.loaded) return parsed;
        for (auto &game : parsed.games) {
            const auto file = findFile(game.filename.toLatin1());
            if (file == entries.cend()) {
                library.message = "Some games are missing their MBA file.";
                continue;
            }
            const auto header = mailbox.readFile(folder + file->name, qMin(file->length, quint32(mba::metadataBytes)));
            const auto meta = mba::readMetadata(header);
            if (isDownloadsRegion(region.toLatin1()) && removableGame(file->name, header, file->length)) {
                game.catalog = catalog;
                game.mbaHeader = header;
            }
            game.title = meta.title;
            game.icon = meta.icon;
            game.bytes = file->length;
        }
        if (!library.loaded && library.message == "Stock Downloads index unavailable.")
            library.message.clear();
        library.loaded = true;
        library.games.append(parsed.games);
    }
    return library;
}

void deleteLiveGame(const SectorTransfer &transfer, const Game &game) {
    const auto name = game.filename.toLatin1().toUpper();
    const auto region = game.region.toLatin1();
    if (!isDownloadsRegion(region) || !removableGame(name, game.mbaHeader, game.bytes))
        throw std::runtime_error("Only verified numbered Downloads games can be deleted.");
    const auto proposed = withoutGame(game.catalog, name);
    const Mailbox mailbox(transfer);
    const auto current = locateCatalog(mailbox);
    const auto path = current.folder() + name;
    const auto sameGame = [&] {
        return mailbox.readFile(path, mba::metadataBytes) == game.mbaHeader;
    };
    if (current.region != region || current.bytes != game.catalog ||
        current.files.value(name) != game.bytes || !sameGame())
        throw std::runtime_error("The game or catalog changed. Refresh Downloads and try again.");

    // Unlist first. A failed catalog write can be rolled back while the MBA is intact.
    commitDownloads(mailbox, region, current.bytes, proposed, {});
    auto expected = current.files;
    expected.remove(name);
    QString failure;
    try {
        mailbox.deleteFile(path);
    } catch (const std::exception &error) {
        // Never repeat an ambiguous delete. Verify the actual state instead.
        failure = QString::fromUtf8(error.what());
    }
    const auto checked = locateCatalog(mailbox, region);
    if (checked.bytes == proposed && checked.files == expected) {
        mailbox.requirePathType(path, true);
        return;
    }
    if (checked.bytes == proposed && checked.files == current.files && sameGame()) {
        commitDownloads(mailbox, region, proposed, current.bytes, {});
        throw std::runtime_error((failure + " The game remains installed. The original catalog was restored.").trimmed().toStdString());
    }
    throw std::runtime_error("Could not verify game deletion. Check Downloads before using the recovery backup.");
}

DownloadsBackup captureLiveDownloads(const SectorTransfer &transfer, int readChunkBytes) {
    const Mailbox mailbox(transfer, readChunkBytes);
    const auto current = locateCatalog(mailbox);
    DownloadsBackup backup{current.region, current.bytes, {}};
    qsizetype total = current.bytes.size();
    for (auto it = current.files.cbegin(); it != current.files.cend(); ++it) {
        if (!it.value() || it.value() > maxDownloadsBytes - total)
            throw std::runtime_error("The complete Downloads backup is too large or contains an empty game.");
        backup.games.insert(it.key(), mailbox.readVerifiedFile(current.folder() + it.key(), it.value()));
        total += it.value();
    }
    const auto checked = locateCatalog(mailbox, current.region);
    if (checked.bytes != current.bytes || checked.files != current.files)
        throw std::runtime_error("Downloads changed during the backup. Try again.");
    validateDownloadsBackup(backup);
    return backup;
}

RestorePlan previewLiveRestore(const SectorTransfer &transfer, const DownloadsBackup &backup,
                               int readChunkBytes) {
    return previewRestore(Mailbox(transfer, readChunkBytes), backup);
}

void restoreLiveDownloads(const SectorTransfer &transfer, const RestorePlan &plan, int readChunkBytes) {
    const Mailbox mailbox(transfer, readChunkBytes);
    const auto fresh = previewRestore(mailbox, plan.backup);
    if (fresh.currentCatalog != plan.currentCatalog || fresh.missing != plan.missing)
        throw std::runtime_error("Downloads changed after the restore preview. Open the backup again.");

    QMap<QByteArray, QByteArray> newGames;
    for (const auto &name : plan.missing) newGames.insert(name, plan.backup.games.value(name));
    commitDownloads(mailbox, plan.backup.region, plan.currentCatalog, plan.backup.catalog, newGames);
}

QByteArray readInstallGame(const QString &path) {
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink() || info.size() > maxDownloadsBytes)
        throw std::runtime_error("Select a regular MBA file within the supported size.");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error(file.errorString().toStdString());
    const auto game = file.read(maxDownloadsBytes + 1);
    if (file.error() || game.size() != info.size())
        throw std::runtime_error("Could not read the complete MBA file.");
    validateInstallName(info, game);
    return game;
}

Game inspectInstallGame(const QString &path) {
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink())
        throw std::runtime_error("Select a regular MBA file.");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error(file.errorString().toStdString());
    const auto header = file.read(mba::metadataBytes);
    validateInstallName(info, header);
    const auto meta = mba::readMetadata(header);
    return {info.fileName(), {}, {}, meta.title, meta.icon, info.size()};
}

InstallPlan previewLiveInstall(const SectorTransfer &transfer, const QByteArray &game, int readChunkBytes) {
    const Mailbox mailbox(transfer, readChunkBytes);
    return previewInstall(mailbox, game, locateCatalog(mailbox));
}

InstallPreview previewInstallOrCleanup(const SectorTransfer &transfer, const QByteArray &game, int readChunkBytes) {
    const auto name = installFilename(game, game.size());
    const Mailbox mailbox(transfer, readChunkBytes);
    const auto current = locateCatalog(mailbox);
    const auto length = current.files.value(name);
    if (matchesPartial(mailbox, current, name, game, length))
        return {std::nullopt, {}, PartialInstall{current.region, current.bytes, name, game, length}};
    return {previewInstall(mailbox, game, current), {}};
}

void removeLivePartial(const SectorTransfer &transfer, const PartialInstall &partial, int readChunkBytes) {
    const auto name = installFilename(partial.game, partial.game.size());
    const Mailbox mailbox(transfer, readChunkBytes);
    const auto current = locateCatalog(mailbox);
    if (name != partial.filename || current.region != partial.region || current.bytes != partial.catalog ||
        !matchesPartial(mailbox, current, name, partial.game, partial.partialBytes))
        throw std::runtime_error("The partial file or catalog changed. No file was removed.");

    const auto path = current.folder() + name;
    auto expected = current.files;
    expected.remove(name);
    // At most one delete request. A lost reply must never trigger a retry.
    mailbox.deleteFile(path);
    const auto checked = locateCatalog(mailbox);
    if (checked.region != current.region || checked.bytes != current.bytes || checked.files != expected)
        throw std::runtime_error("Could not verify cleanup. Refresh Downloads before making further changes.");
    mailbox.requirePathType(path, true);
}

void installLiveGame(const SectorTransfer &transfer, const InstallPlan &plan, int readChunkBytes,
                     const VerifiedFileUpload &upload) {
    const Mailbox mailbox(transfer, readChunkBytes);
    const auto fresh = previewInstall(mailbox, plan.game, locateCatalog(mailbox));
    if (fresh.region != plan.region || fresh.currentCatalog != plan.currentCatalog ||
        fresh.proposedCatalog != plan.proposedCatalog || fresh.filename != plan.filename ||
        fresh.copyGame != plan.copyGame)
        throw std::runtime_error("Downloads changed after the install preview. Select the game again.");
    QMap<QByteArray, QByteArray> newGames;
    if (plan.copyGame) newGames.insert(plan.filename, plan.game);
    commitDownloads(mailbox, plan.region, plan.currentCatalog, plan.proposedCatalog, newGames, upload);
}
