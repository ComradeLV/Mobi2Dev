#include "virtualconsole.h"
#include "mailbox.h"

#include <QDeadlineTimer>
#include <QDateTime>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QThread>
#include <stdexcept>

namespace {
constexpr auto responsePrefix = "MOBI2DEV ";

[[noreturn]] void fail(const QString &message) {
    throw std::runtime_error(message.toStdString());
}

constexpr qint64 nandBytes = 138412032;

struct FirmwareFiles {
    QString rom;
    QString spi;
    QString nand;

    bool valid() const {
        const auto matches = [](const QString &path, qint64 size) {
            const QFileInfo file(path);
            return file.isFile() && file.isReadable() && file.size() == size;
        };
        return matches(rom, 131072) && matches(spi, 2097152) && matches(nand, nandBytes);
    }
};

FirmwareFiles firmwareFiles(const QString &path) {
    const QDir folder(path);
    auto nand = folder.filePath("nand.us-stitched.bin");
    if (!QFileInfo(nand).isFile()) nand = folder.filePath("nand.bin");
    return {folder.filePath("internalrom.bin"), folder.filePath("spi.bin"), nand};
}

void saveInitialProfile(const QString &path, QByteArray &image, const QByteArray &digest) {
    if (digest == "66e686225f709e07ca0d76b78b82374cb6fd27296c7a3d8b98c765da66442e7a") {
        // The known stitched dump keeps the tail of MGB_PTCH.BIN in the last
        // erase block. Relocate its logical tag to B0 and reserve it so a guest
        // allocation during a USB upload cannot shadow it. These offsets are dump-specific.
        image[0x19658f8] = 0;
        image.replace(0x1965a3e, 2, QByteArray::fromHex("e47f"));
        image[0x19c88f8] = 0;
        image.replace(0x19c8a3e, 2, QByteArray::fromHex("1d30"));
        image[0x509124c] = char(0x80);
        image[0x5091250] = char(0x81);
        image.replace(0x50913fe, 2, QByteArray::fromHex("2918"));
        for (int page = 0; page < 64; ++page) image[0x83df802 + page * 2112] = char(0xb0);
        if (QCryptographicHash::hash(image, QCryptographicHash::Sha256).toHex() !=
            "2cbc517a9c01b5a234b68b671d758125b567a514583741be54cb13d41593f612")
            fail("Could not verify the writable copy of the stitched NAND.");
    }

    QSaveFile profile(path);
    if (!profile.open(QIODevice::WriteOnly) || profile.write(image) != image.size() || !profile.commit())
        fail("Could not create virtual console storage. " + profile.errorString());
}
}

void VirtualConsole::logEvent(const QString &event) const {
    // Keep a small local history across restarts. Never log the wire data,
    // command arguments or MBA contents. A logging failure must not block USB.
    if (!profileLock || logPath.isEmpty()) return;
    constexpr qint64 limit = 64 * 1024;
    QFile old(logPath);
    if (QFileInfo(old).isSymLink()) return;
    QByteArray history;
    if (old.open(QIODevice::ReadOnly)) {
        history = old.read(limit);
        old.close();
    }
    history += QDateTime::currentDateTime().toString(Qt::ISODateWithMs).toUtf8()
               + ' ' + event.left(1024).simplified().toUtf8() + '\n';
    if (history.size() > limit) history.remove(0, history.indexOf('\n', limit / 2) + 1);
    QSaveFile file(logPath);
    if (file.open(QIODevice::WriteOnly) && file.write(history) == history.size())
        file.commit();
}

VirtualConsole::VirtualConsole(QObject *parent) : QObject(parent), process(this) {
    connect(&process, &QProcess::readyReadStandardError, this, [this] {
        errorTail = (errorTail + process.readAllStandardError()).right(1024);
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] {
        if (waitingForReply) return;
        while (process.canReadLine()) {
            if (process.readLine().trimmed() == "MOBI2DEV DETACHED" && connected) {
                connected = false;
                emit cableLost();
            }
        }
    });
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        connected = false;
        const auto result = status == QProcess::CrashExit ? "abnormal" : "normal";
        logEvent(QString("Emulator exit %1 code=%2 restart=%3").arg(result).arg(code).arg(restarting));
        if ((status == QProcess::CrashExit || code != 0) && !errorTail.isEmpty())
            logEvent("Emulator stderr " + QString::fromUtf8(errorTail));
        if (restarting) return;
        profileLock.reset();
        emit exited(status == QProcess::NormalExit && code == 0 ? QStringLiteral("Emulator closed.") :
                    QString("Emulator exited with code %1.").arg(code));
    });
}

VirtualConsole::~VirtualConsole() { stop(); }

bool VirtualConsole::running() const {
    return process.state() != QProcess::NotRunning;
}

bool VirtualConsole::isFirmwareFolder(const QString &path) {
    return !path.isEmpty() && firmwareFiles(path).valid();
}

void VirtualConsole::start(const QString &emulator, const QString &firmware,
                           const QStringList &extraArguments, const QString &profileDirectory) {
    const auto files = firmwareFiles(firmware);
    if (firmware.isEmpty() || !files.valid())
        fail("Choose a firmware folder with internalrom.bin, spi.bin and an assembled MobiGo 2 NAND.");
    if (!QFileInfo(emulator).isExecutable())
        fail("The mobi2dev emulator companion could not be found.");
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("MOBI2DEV_USB_PIPE", "1");
    environment.remove("MOBI2DEV_NAND_PROFILE");
    auto nand = files.nand;
    if (!profileDirectory.isEmpty()) {
        if (extraArguments.contains("--nand"))
            fail("A virtual console profile must use the NAND selected in the firmware folder.");
        QFile source(nand);
        if (!source.open(QIODevice::ReadOnly)) fail(source.errorString());
        auto image = source.read(nandBytes + 1);
        if (image.size() != nandBytes || source.error())
            fail("Could not read the complete source NAND.");
        const auto digest = QCryptographicHash::hash(image, QCryptographicHash::Sha256).toHex();
        const QDir folder(profileDirectory);
        if (!folder.mkpath(".")) fail("Could not create the virtual console storage folder.");
        nand = folder.filePath(QString::fromLatin1(digest) + ".nand");
        auto lock = std::make_unique<QLockFile>(nand + ".lock");
        lock->setStaleLockTime(0);
        if (!lock->tryLock()) fail("Another emulator is using this virtual console storage.");
        if (!QFileInfo::exists(nand)) saveInitialProfile(nand, image, digest);
        if (QFileInfo(nand).size() != nandBytes)
            fail("The saved virtual NAND has an unexpected size.");
        environment.insert("MOBI2DEV_NAND_PROFILE", QFileInfo(nand).absoluteFilePath());
        profileLock = std::move(lock);
        logPath = nand + ".usb.log";
    }
    process.setProcessEnvironment(environment);
    process.setProgram(emulator);
    process.setArguments(QStringList{"--rom", files.rom, "--spi", files.spi, "--nand", nand, "--audio"} +
                         extraArguments);
    startProcess();
}

void VirtualConsole::startProcess() {
    QScopedValueRollback awaiting(waitingForReply, true);
    installedSinceBoot = false;
    errorTail.clear();
    logEvent("Starting emulator");
    process.start();
    try {
        if (!process.waitForStarted(5000)) fail(process.errorString());
        logEvent(QString("Emulator started pid=%1").arg(process.processId()));
        const auto hello = waitForReply(10000);
        if (hello != "HELLO 3" && (profileLock || (hello != "HELLO 2" && hello != "HELLO 1")))
            fail("Use the updated mobi2dev emulator companion for virtual installs.");
    } catch (...) {
        stop();
        throw;
    }
}

void VirtualConsole::stop() {
    connected = false;
    if (!running()) {
        if (!restarting) profileLock.reset();
        return;
    }
    logEvent("Mobi2Dev requested emulator shutdown");
    process.closeWriteChannel();
    if (!process.waitForFinished(1500)) {
        logEvent("Mobi2Dev forced shutdown after 1500 ms");
        process.kill();
        process.waitForFinished(1500);
    }
}

void VirtualConsole::retryInstall(const InstallPlan &plan) {
    const QTemporaryDir staging;
    if (!staging.isValid()) fail("Could not stage the virtual USB retry.");
    const auto stage = [&staging](const QString &name, const QByteArray &data) {
        const auto path = staging.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.flush())
            fail("Could not stage the virtual USB retry. " + file.errorString());
        return path;
    };
    const auto game = stage("game.MBA", plan.game);
    const auto original = stage("original.LST", plan.currentCatalog);
    const auto updated = stage("updated.LST", plan.proposedCatalog);
    const auto options = process.arguments();
    const auto profile = process.processEnvironment().value("MOBI2DEV_NAND_PROFILE");
    const auto executable = process.program();
    QScopedValueRollback recovering(restarting, true);
    logEvent("Planned restart for isolated USB recovery");
    stop();
    if (running()) fail("Could not stop the emulator for USB recovery.");

    QProcess retry;
    retry.setProcessChannelMode(QProcess::MergedChannels);
    retry.start(executable, {"--recover-download-install", options.value(1), options.value(3),
        profile, QString::fromLatin1(plan.region), QString::fromLatin1(plan.filename),
        game, original, updated, plan.copyGame ? "copy" : "index"});
    if (!retry.waitForStarted(5000)) fail(retry.errorString());
    logEvent(QString("Recovery started pid=%1").arg(retry.processId()));
    if (!retry.waitForFinished(180000)) {
        retry.kill();
        retry.waitForFinished(1500);
        fail("The isolated virtual USB retry timed out.");
    }
    logEvent(QString("Recovery exit abnormal=%1 code=%2")
                 .arg(retry.exitStatus() == QProcess::CrashExit).arg(retry.exitCode()));
    if (retry.exitStatus() != QProcess::NormalExit || retry.exitCode()) {
        const auto detail = QString::fromUtf8(retry.readAll()).trimmed();
        fail(detail.isEmpty() ? QString("Recovery exited with code %1.").arg(retry.exitCode()) : detail);
    }

    logEvent("Recovery saved the verified virtual storage. Reconnecting");
    startProcess();
    attach();
    emit cableReconnected();
}

void VirtualConsole::installGame(const InstallPlan &plan) {
    if (!profileLock) fail("Virtual console storage has not been configured.");
    logEvent(QString("Install started bytes=%1").arg(plan.game.size()));
    bool uploadStarted = false;
    try {
        installLiveGame(sectorTransfer(), plan, 4096,
            [this, &uploadStarted](const QByteArray &path, const QByteArray &data) {
                uploadStarted = true;
                uploadFile(path, data);
            });
        command("SAVE", 25000);
        installedSinceBoot = true;
        logEvent("Install verified and saved");
    } catch (const std::exception &error) {
        logEvent("Install error " + QString::fromUtf8(error.what()));
        if (!uploadStarted) throw;
        auto message = QString::fromUtf8(error.what());
        if (message.contains("USB", Qt::CaseInsensitive) && message.contains("timed out", Qt::CaseInsensitive)) {
            try {
                emit installRetrying();
                retryInstall(plan);
                installedSinceBoot = true;
                logEvent("Install recovered and USB reconnected");
                return;
            } catch (const std::exception &retryError) {
                logEvent("Recovery error " + QString::fromUtf8(retryError.what()));
                message = QString("Virtual USB timed out. The retry from saved storage failed.\n%1")
                    .arg(QString::fromUtf8(retryError.what()));
            }
        }
        if (!running()) emit exited("Emulator stopped.");
        stop();
        fail(message + "\nStart the emulator again to load the last saved Downloads.");
    }
}

QString VirtualConsole::deleteGame(const Game &game) {
    if (!profileLock || !attached()) fail("Connect the virtual console first.");
    const auto profile = process.processEnvironment().value("MOBI2DEV_NAND_PROFILE");
    const auto backup = profile + ".before-delete";
    // Keep one rolling recovery image per profile. Never modify the source firmware.
    QFile source(profile);
    QSaveFile copy(backup);
    if (!source.open(QIODevice::ReadOnly) || source.size() != nandBytes || !copy.open(QIODevice::WriteOnly))
        fail("Could not open the virtual console storage for backup.");
    QCryptographicHash digest(QCryptographicHash::Sha256);
    for (qint64 left = nandBytes; left > 0;) {
        const auto chunk = source.read(qMin<qint64>(left, 1024 * 1024));
        if (chunk.isEmpty() || copy.write(chunk) != chunk.size()) fail("Could not back up virtual storage.");
        digest.addData(chunk);
        left -= chunk.size();
    }
    source.close();
    QFile check(backup);
    QCryptographicHash verified(QCryptographicHash::Sha256);
    if (!copy.commit() || !check.open(QIODevice::ReadOnly) || !verified.addData(&check) ||
        verified.result() != digest.result())
        fail("The virtual storage backup failed verification.");
    try {
        deleteLiveGame(sectorTransfer(), game);
        command("SAVE", 25000);
    } catch (const std::exception &error) {
        stop();
        fail(QString::fromUtf8(error.what()) + "\nVirtual console stopped. Recovery image: " + backup);
    }
    return backup;
}

void VirtualConsole::uploadFile(const QByteArray &devicePath, const QByteArray &data) {
    QTemporaryFile staged;
    if (!staged.open() || staged.write(data) != data.size() || !staged.flush())
        fail("Could not stage the game for virtual USB transfer. " + staged.errorString());
    try {
        logEvent(QString("Uploading %1 bytes=%2").arg(QString::fromLatin1(devicePath)).arg(data.size()));
        command("UPLOAD " + devicePath + ' ' + QFile::encodeName(staged.fileName()).toHex(), 180000);
        logEvent("Upload verified " + QString::fromLatin1(devicePath));
    } catch (const std::exception &error) {
        fail(QString("Virtual USB could not upload %1. %2")
            .arg(QString::fromLatin1(devicePath), QString::fromUtf8(error.what())));
    }
}

void VirtualConsole::attach() {
    try {
        command("ATTACH", 65000);
        connected = true;
        logEvent("Virtual USB attached");
    } catch (...) {
        stop();
        throw;
    }
}

void VirtualConsole::detach(bool returningToPlay) {
    try {
        command("DETACH", 25000);
        connected = false;
        // A game can fail on its first launch from the post-USB Downloads
        // screen. Reopen the verified profile with fresh CPU and RAM state.
        // Keep the profile lock across the process handoff.
        if (returningToPlay && installedSinceBoot) {
            logEvent("Planned restart after install on USB disconnect");
            QScopedValueRollback handoff(restarting, true);
            stop();
            if (running()) fail("Could not stop the emulator for a clean start.");
            startProcess();
        }
    } catch (...) {
        stop();
        throw;
    }
}

QByteArray VirtualConsole::waitForReply(int timeoutMs) {
    QDeadlineTimer deadline(timeoutMs);
    while (!deadline.hasExpired()) {
        while (process.canReadLine()) {
            auto line = process.readLine().trimmed();
            if (!line.startsWith(responsePrefix)) continue;
            line.remove(0, sizeof("MOBI2DEV ") - 1);
            if (line == "DETACHED") {
                connected = false;
                emit cableLost();
                continue;
            }
            return line;
        }
        if (!running()) fail("The emulator closed the virtual USB connection.");
        if (QThread::currentThread()->isInterruptionRequested())
            fail("The virtual USB operation was cancelled.");
        process.waitForReadyRead(qMin<qint64>(100, deadline.remainingTime()));
    }
    fail("The emulator did not reply in time.");
}

QByteArray VirtualConsole::command(const QByteArray &request, int timeoutMs) {
    QScopedValueRollback awaiting(waitingForReply, true);
    const auto data = request + '\n';
    if (process.write(data) != data.size()) fail("Could not send request to the emulator.");
    QByteArray reply;
    try {
        reply = waitForReply(timeoutMs);
    } catch (const std::exception &error) {
        logEvent(QString::fromLatin1(request.split(' ').first()) + " failed " + QString::fromUtf8(error.what()));
        // A late reply must never be treated as the reply to a new request.
        stop();
        throw;
    }
    if (reply == "OK") return {};
    if (reply.startsWith("OK ")) return reply.mid(3);
    if (reply.startsWith("ERR ")) fail(QString::fromUtf8(reply.mid(4)));
    fail("Unrecognized response from the emulator.");
}

QByteArray VirtualConsole::transfer(quint32 lba, int blocks, const QByteArray &output) {
    auto request = (output.isEmpty() ? "READ " : "WRITE ") + QByteArray::number(lba) +
                   ' ' + QByteArray::number(blocks);
    if (!output.isEmpty()) request += ' ' + output.toHex();
    try {
        return QByteArray::fromHex(command(request));
    } catch (const std::exception &error) {
        fail(QString("Virtual USB %1 failed at sector %2 (%3 blocks). %4")
            .arg(output.isEmpty() ? "read" : "write").arg(lba).arg(blocks)
            .arg(QString::fromUtf8(error.what())));
    }
}

SectorTransfer VirtualConsole::sectorTransfer() {
    return [this](quint32 lba, int blocks, const QByteArray &output) {
        return transfer(lba, blocks, output);
    };
}

StorageInfo VirtualConsole::storageInfo() {
    return readLiveStorageInfo(sectorTransfer());
}

Library VirtualConsole::downloads() {
    try {
        return readLiveDownloads(sectorTransfer(), "Virtual MobiGo 2");
    } catch (...) {
        if (connected && running()) {
            try { detach(false); } catch (...) {}
        }
        throw;
    }
}
