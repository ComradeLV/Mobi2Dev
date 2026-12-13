#include "librarywindow.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QtEndian>
#include <atomic>
#include <iostream>
#include <stdexcept>

// The UI test links this connector instead of a platform USB implementation.
static std::atomic_int installs{0}, deletions{0};
Library browsePhysicalDownloads() { return {"Test", "Waiting for connection", {}, false}; }
DeviceInfo readPhysicalDeviceInfo() { return {StorageInfo{100000, 90000}, {}, 42}; }
Library readPhysicalDownloads() {
    Library result{"Test", {}, {{"03000001.MBA", "1", "GBENG", "Original"}}, true, 42};
    if (installs && !deletions)
        result.games.append({"04999998.MBA", "1", "GBENG", "Practice", {}, 9000, "new", "header"});
    return result;
}
InstallPreview previewPhysicalInstall(const QString &) {
    return {InstallPlan{"GBENG", "old", "new", "04999998.MBA", {}, "Practice", true, 42}, {}};
}
BackupResult installPhysicalGame(const QString &, const InstallPlan &) {
    ++installs;
    return {"Installed", true};
}
BackupResult deletePhysicalGame(const QString &directory, const Game &game, quint64 identity) {
    if (directory.isEmpty() || identity != 42 || game.filename != "04999998.MBA" || game.catalog != "new")
        return {"Unexpected deletion target", false};
    ++deletions;
    return {"Game deleted", true};
}
BackupResult backupPhysicalDownloads(const QString &) { return {}; }
RestorePreview previewPhysicalRestore(const QString &) { return {}; }
BackupResult restorePhysicalDownloads(const QString &, const RestorePlan &) { return {}; }

static void check(bool valid, const char *description) {
    if (!valid) throw std::runtime_error(description);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setStyle("Fusion");
    QTemporaryDir tmp;
    try {
        check(tmp.isValid(), "Temporary folder unavailable");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());
        QFile game(tmp.filePath("04999998.MBA"));
        QByteArray data(9000, '\0');
        data.replace(0, 8, "bM_gbMQa");
        qToLittleEndian<quint32>(4500, data.data() + 8);
        qToLittleEndian<quint32>(4999998, data.data() + 16);
        qToLittleEndian<quint16>(0x7703, data.data() + 60); // CRC of this test header.
        data.replace(128, 8, "Practice");
        check(game.open(QIODevice::WriteOnly) && game.write(data) == data.size(), "Game fixture");
        game.close();
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, "mobi2dev", "mobi2dev");
        settings.setValue("packages", QStringList{game.fileName()});

        LibraryWindow window({}, {});
        window.resize(820, 560);
        window.show();
        auto find = [&](const QString &name) -> QPushButton * {
            for (auto *button : window.findChildren<QPushButton *>())
                if (button->text() == name && button->isVisible()) return button;
            return nullptr;
        };
        auto wait = [&](const QString &name) {
            QElapsedTimer timer;
            timer.start();
            do {
                app.processEvents();
                if (auto *button = find(name); button && button->isEnabled()) return button;
                QThread::msleep(5);
            } while (timer.elapsed() < 3000);
            throw std::runtime_error("Missing action: " + name.toStdString());
        };
        auto click = [&](const QString &name) { wait(name)->click(); };
        check(wait("Connection")->isChecked(), "Expected device setup first");
        click("Game Library");
        click("Connect to install");
        check(wait("Connection")->isChecked(), "Expected connection before install");
        window.findChild<QComboBox *>()->setCurrentIndex(1);
        click("Initialize connection");
        wait("Install Game");
        check(installs == 0, "Connection must never commit a game");
        click("Cancel");
        check(wait("Game Library")->isChecked(), "Cancel must restore library");
        click("Game browser");
        click("Install game…");
        click("Install…");
        click("Cancel");
        wait("Back to browser");
        check(installs == 0, "Cancel must leave the device intact");
        click("Install…");
        click("Install Game");
        click("View on device");
        wait("Refresh");
        wait("Details");
        int rows = 0;
        for (auto *button : window.findChildren<QPushButton *>())
            if (button->isVisible() && button->text() == "Details") ++rows;
        if (rows != 2 || installs != 1) std::cerr << "Rows " << rows << ", installs " << installs << "\n";
        check(rows == 2 && installs == 1, "Expected exactly one addition and a refreshed browser");
        click("Details");
        click("Done");
        click("Delete…");
        check(wait("Cancel")->isDefault(), "Cancel must be the default deletion action");
        click("Cancel");
        check(deletions == 0, "Cancel must not delete a game");
        click("Delete…");
        click("Delete game");
        wait("Refresh");
        wait("Details");
        check(deletions == 1, "Confirmation must delete the selected game exactly once");
        check(!find("Delete…"), "The deleted entry must disappear from the browser");
        click("Install game…");
        wait("Install…");
        click("Back to browser");
        QFile index(tmp.filePath("MBASORT.LST"));
        check(index.open(QIODevice::WriteOnly) && index.write("0001\r\n04999998.MBA 1\r\n") > 0, "Saved index fixture");
        index.close();
        window.openIndex(index.fileName());
        wait("Details");
        check(!find("Delete…") && !find("Install game…") && wait("Game browser")->isChecked(), "Index must be read only");
        check(window.width() == 820 && window.height() == 560, "Compact layout expanded the window");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
