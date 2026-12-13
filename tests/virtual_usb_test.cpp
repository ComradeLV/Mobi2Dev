#include "virtualconsole.h"
#include "../protocol/downloads_access.h"

#include <QCoreApplication>
#include <QThread>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QtEndian>
#include <iostream>

static void checkInstall(VirtualConsole &console, const QString &emulator, const QString &firmware,
                         const QString &mba, const QString &profile, bool windowed) {
    const auto game = readInstallGame(mba);
    const QStringList args = windowed ? QStringList{} : QStringList{"--no-cap", "--no-window"};
    std::cout << "Starting virtual storage profile…" << std::endl;
    console.start(emulator, firmware, args, profile);
    console.attach();
    const auto original = console.downloads();
    if (windowed) QThread::sleep(5); // Simulate selecting the MBA in the desktop file picker.
    const auto usb = console.sectorTransfer();
    const auto plan = previewLiveInstall(usb, game);
    if (!original.loaded || original.games.size() != 2 || !plan.copyGame ||
        plan.currentCatalog == plan.proposedCatalog)
        throw std::runtime_error("Expected stock Downloads and one game ready to install");
    std::cout << "Installing and verifying the MBA over USB…" << std::endl;
    if (windowed) QThread::sleep(3); // Allow the confirmation dialog to remain open.
    console.installGame(plan);
    std::cout << "Saving and rebooting virtual storage…" << std::endl;
    console.detach();
    if (!console.running() || console.attached())
        throw std::runtime_error("Install disconnect must leave the restarted emulator available for play");
    console.attach();
    const auto after = console.downloads();
    if (!after.loaded || after.games.size() != 3 ||
        after.games[0].filename != original.games[0].filename ||
        after.games[1].filename != original.games[1].filename ||
        after.games[2].filename.toLatin1() != plan.filename || after.games[2].title != plan.title)
        throw std::runtime_error("The new entry or a stock entry is missing after reboot");
    if (windowed) {
        console.detach();
        console.stop();
        std::cout << "PASS: windowed install, cold boot, preserve stock entries\n";
        return;
    }
    const auto alreadyInstalled = previewLiveInstall(usb, game);
    if (alreadyInstalled.copyGame || alreadyInstalled.currentCatalog != alreadyInstalled.proposedCatalog)
        throw std::runtime_error("The same game should be treated as already installed");
    auto collision = game;
    collision[collision.size() - 1] = char(collision.back() ^ 1);
    bool blocked = false;
    try {
        previewLiveInstall(usb, collision);
    } catch (const std::runtime_error &error) {
        blocked = QByteArray(error.what()).contains("already uses");
    }
    if (!blocked) throw std::runtime_error("Install did not reject a different file with the same ID");
    console.detach();
    console.stop();
    std::cout << "PASS: install over virtual USB, save, cold boot, preserve stock entries, reject collision\n";
}

static QByteArray sampleGame() {
    QByteArray game(9000, '\0');
    for (qsizetype offset = 0; offset < game.size(); ++offset)
        game[offset] = char((offset * 31 + offset / 113) & 0xff);
    game.replace(0, 8, "bM_gbMQa");
    qToLittleEndian<quint32>(4500, game.data() + 8);
    game.replace(0x80, 16, QByteArray("Test restore MBA"));
    game[0x90] = '\0';
    qToLittleEndian<quint32>(4999998, game.data() + 0x10);
    // CRC-CCITT of the exact 60 header bytes in this synthetic MBA.
    qToLittleEndian<quint16>(0xf34c, game.data() + 0x3c);
    return game;
}

static void checkRestore(VirtualConsole &console) {
    const auto game = sampleGame();
    const DownloadsBackup backup{"DEGER", "0001\r\n04999998.MBA 1\r\n",
                                 {{"04999998.MBA", game}}};

    constexpr quint32 base = 176; // Whole-disk private FAT window for the test fixture.
    const std::vector<std::string> paths{"A:\\DEGER\\04999998.MBA", "A:\\DEGER\\MBASORT.LST"};
    mobigo_usb::DownloadsRestoreAccess access(paths);
    const auto usb = console.sectorTransfer();
    const SectorTransfer guarded = [&](quint32 lba, int blocks, const QByteArray &output) {
        const auto *begin = reinterpret_cast<const uint8_t *>(output.constData());
        const bool bootRead = output.isEmpty() && blocks == 1 && lba < base;
        if (!bootRead && !access.allows(base, lba, blocks, {begin, begin + output.size()}))
            throw std::runtime_error("The physical restore boundary rejected an emulator request");
        return usb(lba, blocks, output);
    };

    const auto plan = previewLiveRestore(guarded, backup);
    if (plan.missing != QList<QByteArray>{"04999998.MBA"})
        throw std::runtime_error("Expected one missing game in restore preview");

    auto staleTrial = backup;
    staleTrial.expectedCatalogSha256 = QByteArray(64, '0');
    bool blockedStaleTrial = false;
    try {
        previewLiveRestore(guarded, staleTrial);
    } catch (const std::runtime_error &error) {
        blockedStaleTrial = QByteArray(error.what()).contains("requires the exact original Downloads catalog");
    }
    if (!blockedStaleTrial)
        throw std::runtime_error("Restore preview did not block a stale trial catalog");

    auto systemFileBackup = backup;
    systemFileBackup.games.insert("SYSTEM.MBA", game);
    bool blockedSystemFile = false;
    try {
        previewLiveRestore(guarded, systemFileBackup);
    } catch (const std::runtime_error &error) {
        blockedSystemFile = QByteArray(error.what()).contains("Restore cannot create SYSTEM.MBA");
    }
    if (!blockedSystemFile)
        throw std::runtime_error("Restore preview did not block a missing named system file");

    restoreLiveDownloads(guarded, plan);
    const auto checked = previewLiveRestore(guarded, backup);
    if (!checked.missing.isEmpty() || checked.currentCatalog != backup.catalog)
        throw std::runtime_error("Restore catalog or game verification failed");
    const auto restored = console.downloads();
    if (!restored.loaded || restored.games.size() != 1 || restored.games[0].title != "Test restore MBA")
        throw std::runtime_error("Restored game is missing from the stock Downloads browser");
    restoreLiveDownloads(guarded, checked);
    std::cout << "PASS: missing game restored, catalog verified, and repeat is a no-op\n";

    auto other = backup;
    other.catalog = "0000\r\n";
    const auto change = previewLiveRestore(guarded, other);
    bool catalogWriteStarted = false;
    bool verifyPending = false;
    bool faultInjected = false;
    const SectorTransfer interrupted = [&](quint32 lba, int blocks, const QByteArray &output) {
        auto reply = guarded(lba, blocks, output);
        if (lba == base + mobigo_usb::requestOffset && output.size() == 512 && !faultInjected) {
            const auto *data = reinterpret_cast<const uint8_t *>(output.constData());
            if (mobigo_usb::le32(data) == 2 && mobigo_usb::le16(data + 46) == 2)
                catalogWriteStarted = true;
            if (catalogWriteStarted && mobigo_usb::le32(data) == 6)
                verifyPending = true;
        }
        if (verifyPending && !faultInjected && lba == base + mobigo_usb::replyOffset) {
            faultInjected = true;
            throw std::runtime_error("Simulated failure verifying the catalog after writing it.");
        }
        return reply;
    };
    bool recovered = false;
    try {
        restoreLiveDownloads(interrupted, change);
    } catch (const std::runtime_error &error) {
        recovered = QByteArray(error.what()).contains("original catalog was recovered and verified");
    }
    if (!faultInjected || !recovered || previewLiveRestore(guarded, backup).currentCatalog != backup.catalog)
        throw std::runtime_error("The original catalog was not recovered after the simulated verification failure");
    std::cout << "PASS: verification failure restored the exact original catalog\n";

    const auto selected = restored.games.first();
    if (selected.catalog != backup.catalog)
        throw std::runtime_error("Numbered test game was not eligible for deletion");
    bool refused = false;
    try {
        deleteLiveGame(guarded, selected); // Restore access must reject delete.
    } catch (const std::runtime_error &error) {
        refused = QByteArray(error.what()).contains("original catalog was restored");
    }
    if (!refused || console.downloads().games.size() != 1)
        throw std::runtime_error("Rejected delete did not restore the catalog");
    access = mobigo_usb::DownloadsRestoreAccess({paths[1]}, paths[0]);
    deleteLiveGame(guarded, selected);
    const auto deleted = previewLiveRestore(guarded, backup);
    if (deleted.currentCatalog != "0000\r\n" || deleted.missing != plan.missing)
        throw std::runtime_error("Expected empty catalog and missing MBA after deletion");
    std::cout << "PASS: rejected deletion recovered, authorized deletion freed the MBA and emptied the catalog\n";

}

static void checkDelete(VirtualConsole &console, const QString &emulator, const QString &firmware) {
    QTemporaryDir profile;
    if (!profile.isValid()) throw std::runtime_error("No temporary storage for delete test");
    const auto boot = [&] {
        console.start(emulator, firmware, {"--no-cap", "--no-window"}, profile.path());
        console.attach();
    };
    boot();
    const auto game = sampleGame();
    const auto usb = console.sectorTransfer();
    const auto plan = previewLiveInstall(usb, game);
    if (!plan.copyGame) throw std::runtime_error("Test game must be new");
    console.installGame(plan);
    const auto installed = console.downloads();
    if (installed.games.isEmpty() || installed.games.last().filename.toLatin1() != plan.filename)
        throw std::runtime_error("Missing test game before delete");
    const auto selected = installed.games.last();
    auto stale = selected;
    stale.catalog.replace("04999998.MBA 1", "04999998.MBA 2");
    bool blocked = false;
    try {
        deleteLiveGame(usb, stale);
    } catch (const std::runtime_error &error) {
        blocked = QByteArray(error.what()).contains("catalog changed");
    }
    if (!blocked) throw std::runtime_error("Stale deletion was not blocked");
    const auto recovery = console.deleteGame(selected);
    if (QFileInfo(recovery).size() != 138412032) throw std::runtime_error("Missing rollback image");
    console.detach();
    if (!console.running() || console.attached())
        throw std::runtime_error("Expected a running emulator with USB detached after install");
    console.attach();
    const auto again = previewLiveInstall(console.sectorTransfer(), game);
    if (!again.copyGame || again.currentCatalog != plan.currentCatalog)
        throw std::runtime_error("The game cannot be reinstalled or another catalog entry changed");
    console.detach();
    console.stop();
    std::cout << "PASS: delete persisted after cold boot, original catalog intact and ID reusable\n";
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc == 2 && QString::fromUtf8(argv[1]) == "--missing-firmware") {
        QTemporaryDir empty;
        if (!empty.isValid()) return 1;
        VirtualConsole console;
        try {
            console.start(QString(), empty.path(), {});
        } catch (const std::runtime_error &error) {
            return !console.running() && QByteArray(error.what()).contains("firmware folder") ? 0 : 1;
        }
        return 1;
    }
    const auto testMode = argc > 3 ? QString::fromUtf8(argv[3]) : QString();
    if (argc == 6 && (testMode == "--install-test" || testMode == "--windowed-install-test")) {
        try {
            VirtualConsole console;
            checkInstall(console, QString::fromUtf8(argv[1]), QString::fromUtf8(argv[2]),
                         QString::fromUtf8(argv[4]), QString::fromUtf8(argv[5]), testMode == "--windowed-install-test");
        } catch (const std::exception &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }
    if (argc < 3 || argc > 5 || (argc == 5 && QString::fromUtf8(argv[3]) != "--restore-test")) {
        std::cerr << "usage: virtual_usb_test emulator firmware-directory "
                     "[--visible | --delete-test | --restore-test writable-nand | --install-test MBA profile-directory"
                     " | --windowed-install-test MBA profile-directory]\n";
        return 2;
    }
    try {
        VirtualConsole console;
        if (testMode == "--delete-test") {
            checkDelete(console, QString::fromUtf8(argv[1]), QString::fromUtf8(argv[2]));
            return 0;
        }
        QStringList args{"--no-cap"};
        if (argc != 4) args.append("--no-window");
        if (argc == 5) args.append({"--nand", QString::fromUtf8(argv[4])});
        console.start(QString::fromUtf8(argv[1]), QString::fromUtf8(argv[2]), args);
        for (int pass = 0; pass < 2; ++pass) {
            std::cout << "Attaching USB (pass " << pass + 1 << ")…" << std::endl;
            console.attach();
            if (!console.attached()) throw std::runtime_error("USB cable did not connect");
            const auto storage = console.storageInfo();
            std::cout << "Storage: " << storage.total << " bytes total, " << storage.free << " bytes free\n";
            const auto library = console.downloads();
            if (!library.loaded) throw std::runtime_error(library.message.toStdString());
            if (library.games.size() != 2 || library.games[0].title != "Hangman" ||
                library.games[1].title != "Food Fun")
                throw std::runtime_error("Unexpected titles in the stock Downloads index");
            for (const auto &game : library.games) {
                if (game.icon.isNull()) throw std::runtime_error("Missing game icon");
                std::cout << game.title.toStdString() << " (" << game.filename.toStdString() << ")\n";
            }
            if (argc == 5 && pass == 1) checkRestore(console);
            std::cout << "Detaching USB…" << std::endl;
            console.detach();
            if (console.attached() || !console.running())
                throw std::runtime_error("Disconnect should keep the emulator running");
        }
        console.stop();
        if (console.running()) throw std::runtime_error("Emulator did not stop");
        std::cout << "PASS: two live USB sessions with stock titles and icons\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
