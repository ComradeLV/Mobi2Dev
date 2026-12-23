#include "librarywindow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QtConcurrentRun>

#ifdef Q_OS_UNIX
#include <pwd.h>
#endif

QDir LibraryWindow::defaultFileDirectory() {
#ifdef Q_OS_UNIX
    bool identified = false;
    const auto uid = qEnvironmentVariableIntValue("SUDO_UID", &identified);
    if (identified && uid > 0) {
        if (const auto *user = getpwuid(uid_t(uid))) {
            const QDir home(QFile::decodeName(user->pw_dir));
            if (home.exists()) return home;
        }
    }
#endif
    return QDir::home();
}

void LibraryWindow::chooseFolder(const QString &title, const QString &initial,
                                 const std::function<void(const QString &)> &useFolder) {
    auto *picker = new QFileDialog(this);
    picker->setOption(QFileDialog::DontUseNativeDialog);
    picker->setFileMode(QFileDialog::Directory);
    picker->setWindowTitle(title);
    picker->setLabelText(QFileDialog::LookIn, "Location");
    picker->setLabelText(QFileDialog::FileName, "Folder");
    picker->setLabelText(QFileDialog::Accept, "Use this folder");
    picker->setDirectory(QFileInfo(initial).isDir() ? initial : defaultFileDirectory().absolutePath());
    if (auto *pathEntry = picker->findChild<QLineEdit *>())
        pathEntry->setPlaceholderText("Current folder or paste a folder path");
    picker->setAttribute(Qt::WA_DeleteOnClose);
    picker->setWindowModality(Qt::WindowModal);
    picker->layout()->setContentsMargins(20, 20, 20, 18);
    picker->layout()->setSpacing(10);
    picker->resize(720, 440);
    connect(picker, &QFileDialog::fileSelected, this, useFolder);
    picker->open();
}

LibraryWindow::LibraryWindow(QString emulator, QString firmware)
    : emulator(std::move(emulator)), firmware(std::move(firmware)) {
    setWindowTitle("Mobi2Dev");
    resize(1080, 690);
    setMinimumSize(820, 560);
    if (this->firmware.isEmpty()) this->firmware = settings.value("firmware").toString();
    packagePaths = settings.value("packages").toStringList();
    buildUi();
    reloadPackages();

    console = new VirtualConsole;
    console->moveToThread(&worker);
    connect(&worker, &QThread::finished, console, &QObject::deleteLater);
    connect(console, &VirtualConsole::exited, this, [this](const QString &message) {
        if (virtualBusy) return;
        running = connected = false;
        if (device->currentIndex() == Virtual) {
            storagePanel->hide();
            showResult({"Virtual MobiGo 2", message, {}, false});
        }
        updateActions();
    });
    connect(console, &VirtualConsole::cableLost, this, [this] {
        if (virtualBusy) return;
        connected = false;
        if (device->currentIndex() == Virtual) {
            storagePanel->hide();
            showResult(disconnected());
        }
        updateActions();
    });
    connect(console, &VirtualConsole::installRetrying, this, [this] {
        running = connected = false;
        storagePanel->hide();
        updateActions();
        railStatus->setText("Recovering…");
        setInfoMessage("Virtual USB timed out. Mobi2Dev is closing the emulator window to retry once "
                       "from saved Downloads. The window will reopen after verification.");
    });
    connect(console, &VirtualConsole::cableReconnected, this, [this] {
        running = connected = true;
        if (installing) setInfoMessage("Emulator restarted. Virtual USB reconnected.");
        updateActions();
    });
    worker.start();

    connect(device, &QComboBox::currentIndexChanged, this, [this] {
        clearConnectionInfo();
        browserSearch->clear();
        openAfterRead = device->currentIndex() == Virtual && connected;
        if (device->currentIndex() == Saved) queuedPackage.clear();
        showDevice();
    });
    connect(configure, &QPushButton::clicked, this, [this] {
        chooseFolder("Choose MobiGo 2 firmware folder", this->firmware, [this](const QString &directory) {
            if (!VirtualConsole::isFirmwareFolder(directory)) {
                setInfoMessage("Choose the folder containing internalrom.bin, spi.bin, and an assembled nand.bin or nand.us-stitched.bin.");
                return;
            }
            this->firmware = directory;
            settings.setValue("firmware", directory);
            setInfoMessage({});
            showDevice();
        });
    });
    connect(power, &QPushButton::clicked, this, [this] {
        const auto executable = this->emulator;
        const auto input = this->firmware;
        if (running) {
            operate("Stopping emulator…", [](VirtualConsole &session) {
                if (session.attached()) session.detach(false);
                session.stop();
                return Library{"Virtual MobiGo 2", "Emulator closed.", {}, false};
            });
        } else {
            const auto storage = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                .filePath("virtual-consoles");
            operate("Starting emulator…", [executable, input, storage](VirtualConsole &session) {
                session.start(executable, input, {}, storage);
                return disconnected();
            });
        }
    });
    connect(cable, &QPushButton::clicked, this, [this] {
        if (connected) {
            operate("Disconnecting virtual USB…", [](VirtualConsole &session) {
                session.detach();
                return disconnected();
            });
        } else {
            openAfterRead = true;
            operate("Connecting virtual USB and reading Downloads…", [](VirtualConsole &session) {
                session.attach();
                return session.downloads();
            }, true);
        }
    });
    connect(browserRefresh, &QPushButton::clicked, this, [this] {
        if (device->currentIndex() == Physical) {
            loadPhysicalDownloads();
        } else {
            showDevice();
        }
    });
    connect(initializeConnection, &QPushButton::clicked, this, [this] { checkPhysicalConnection(); });
    connect(&installPreviewWatcher, &QFutureWatcher<InstallPreview>::finished, this, [this] {
        confirmGameInstall(installPreviewWatcher.result());
    });
    connect(backupDownloads, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getSaveFileName(this, "Back up MobiGo Downloads",
            defaultFileDirectory().filePath("MobiGo Downloads.zip"), "Downloads backup (*.zip)");
        if (path.isEmpty()) return;
        archiveBusy = true;
        setInfoMessage("Reading the Downloads catalog and complete game files…");
        updateActions();
        archiveWatcher.setFuture(QtConcurrent::run([path] { return backupPhysicalDownloads(path); }));
    });
    connect(restoreDownloads, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Open MobiGo Downloads backup",
            defaultFileDirectory().absolutePath(), "Downloads backup (*.zip)");
        if (path.isEmpty()) return;
        restoreArchive = path;
        archiveBusy = true;
        setInfoMessage("Checking the backup and comparing it with the console…");
        updateActions();
        restorePreviewWatcher.setFuture(QtConcurrent::run([path] { return previewPhysicalRestore(path); }));
    });
    connect(&restorePreviewWatcher, &QFutureWatcher<RestorePreview>::finished, this, [this] {
        const auto result = restorePreviewWatcher.result();
        if (!result.plan) {
            archiveBusy = false;
            setInfoMessage(result.message);
            updateActions();
            return;
        }
        const auto &plan = *result.plan;
        if (plan.missing.isEmpty() && plan.currentCatalog == plan.backup.catalog) {
            archiveBusy = false;
            setInfoMessage("The connected console already matches this Downloads backup.");
            updateActions();
            return;
        }
        QMessageBox box(this);
        box.setWindowTitle("Restore Downloads");
        box.setIcon(QMessageBox::Warning);
        box.setTextFormat(Qt::PlainText);
        box.setText(QString("Restore %1 on the connected MobiGo 2?").arg(QString::fromLatin1(plan.backup.region)));
        const auto region = QString::fromLatin1(plan.backup.region);
        const auto current = parseStockIndex(plan.currentCatalog, {}, region);
        const auto proposed = parseStockIndex(plan.backup.catalog, {}, region);
        QStringList missingNames;
        for (const auto &name : plan.missing) missingNames.append(QString::fromLatin1(name));
        const auto transfer = missingNames.size() == 1
            ? QString("Copy %1.").arg(missingNames.first())
            : QString("Copy %1 missing MBA files.").arg(missingNames.size());
        box.setInformativeText(QString(
            "%1 My Downloads will go from %2 to %3 entries. "
            "A pre-restore ZIP will be saved next to this backup.")
            .arg(transfer).arg(current.games.size()).arg(proposed.games.size()));
        if (missingNames.size() > 1) box.setDetailedText(missingNames.join('\n'));
        auto *proceed = box.addButton("Restore Downloads", QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != proceed) {
            archiveBusy = false;
            setInfoMessage({});
            updateActions();
            return;
        }
        restoring = true;
        setInfoMessage("Saving a pre-restore ZIP before updating the console…");
        updateActions();
        const auto path = restoreArchive;
        archiveWatcher.setFuture(QtConcurrent::run([path, plan] { return restorePhysicalDownloads(path, plan); }));
    });
    connect(&archiveWatcher, &QFutureWatcher<BackupResult>::finished, this, [this] {
        const auto result = archiveWatcher.result();
        const bool wasDelete = deleting;
        const bool reload = wasDelete || ((restoring || installing || cleaning) && result.complete);
        const bool wasInstall = installing;
        const bool wasCleanup = cleaning;
        archiveBusy = restoring = installing = deleting = cleaning = false;
        if (wasCleanup) {
            storagePanel->hide();
            finishInstall(result.complete, result.message);
            taskTitle->setText(result.complete ? "Cleanup complete" : "Cleanup couldn’t finish");
        } else if (wasInstall) finishInstall(result.complete, result.message);
        else setInfoMessage(result.message);
        if (reload && device->currentIndex() == Virtual) {
            storagePanel->hide();
            showDevice();
        }
        else if (wasDelete) {
            storagePanel->hide();
            infoBusy = true;
            showResult({"Physical MobiGo 2", "Refreshing storage and Downloads…", {}, false});
            updateActions();
            infoWatcher.setFuture(QtConcurrent::run(readPhysicalDeviceInfo));
        }
        else if (reload) loadPhysicalDownloads();
        else updateActions();
    });
    connect(&infoWatcher, &QFutureWatcher<DeviceInfo>::finished, this, [this] {
        const auto result = infoWatcher.result();
        infoBusy = false;
        if (result.storage) {
            storageIdentity = result.deviceIdentity;
            showStorage(*result.storage);
        }
        connectionStatus->setText(result.storage && result.message.isEmpty()
            ? QStringLiteral("✓ Initialized") : QStringLiteral("✕ Connection error"));
        connectionStatus->show();
        if (!result.message.isEmpty())
            setInfoMessage(infoMessage->isHidden() ? result.message : infoMessage->text() + "\n" + result.message);
        if (result.storage && result.message.isEmpty()) loadPhysicalDownloads();
        else {
            openAfterRead = false;
            showResult({"Physical MobiGo 2", result.message, {}, false});
            updateActions();
        }
    });
    connect(open, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Open stock game index", {},
            "MobiGo game index (MBASORT.LST mbasort.lst)");
        if (!path.isEmpty()) openIndex(path);
    });
    connect(&watcher, &QFutureWatcher<Library>::finished, this, [this] {
        const auto result = watcher.result();
        if (storageIdentity && storageIdentity != result.deviceIdentity)
            clearConnectionInfo();
        catalogBusy = false;
        showResult(result);
        afterRead();
    });
    showDevice();
}

LibraryWindow::~LibraryWindow() {
    archiveWatcher.waitForFinished();
    installPreviewWatcher.waitForFinished();
    restorePreviewWatcher.waitForFinished();
    infoWatcher.waitForFinished();
    watcher.waitForFinished();
    worker.requestInterruption();
    worker.quit();
    worker.wait();
}

void LibraryWindow::openIndex(const QString &path) {
    savedIndex = path;
    selectPage(BrowserPage);
    browserSearch->clear();
    if (device->currentIndex() == Saved) showDevice();
    else device->setCurrentIndex(Saved);
}

void LibraryWindow::selectInstallGame(const QString &path) {
    if (busy() || !canInstall()) {
        selectPage(DevicePage);
        return;
    }
    pendingInstall.reset();
    pendingCleanup.reset();
    showTask("Preparing installation", QFileInfo(path).fileName(),
             "Checking the MBA and reading the console’s Downloads catalog.", true);
    installFile = path;
    archiveBusy = true;
    setInfoMessage("Checking the game and reading the console’s Downloads catalog…");
    updateActions();
    if (device->currentIndex() == Physical) {
        installPreviewWatcher.setFuture(QtConcurrent::run([path] { return previewPhysicalInstall(path); }));
        return;
    }
    installPreviewWatcher.setFuture(QtConcurrent::run([session = console, path] {
        InstallPreview result;
        try {
            const auto game = readInstallGame(path);
            QMetaObject::invokeMethod(session, [&] {
                try {
                    result.plan = previewLiveInstall(session->sectorTransfer(), game);
                } catch (const std::exception &error) {
                    result.message = QString::fromUtf8(error.what());
                }
            }, Qt::BlockingQueuedConnection);
        } catch (const std::exception &error) {
            result.message = QString::fromUtf8(error.what());
        }
        return result;
    }));
}

void LibraryWindow::confirmGameInstall(const InstallPreview &result) {
    if (result.partial) {
        const auto &partial = *result.partial;
        if (device->currentIndex() != Physical || !canInstall() || !partial.deviceIdentity ||
            currentLibrary.deviceIdentity != partial.deviceIdentity) {
            archiveBusy = false;
            finishInstall(false, "Connection changed. Refresh Downloads before cleanup.");
            updateActions();
            return;
        }
        pendingCleanup = partial;
        showTask("Remove incomplete file?", QString::fromLatin1(partial.filename) + "   →   " + device->currentText(),
            QString("This file is absent from Games in %1. All %2 bytes match the start of the selected %3-byte MBA.\n\n"
                    "Mobi2Dev will save and verify a Downloads ZIP in your home folder, then remove only this incomplete file. "
                    "The Games menu stays unchanged. Installation is a separate step.")
                .arg(QString::fromLatin1(partial.region)).arg(partial.partialBytes).arg(partial.game.size()), false);
        taskConfirm->setText("Remove incomplete file");
        taskConfirm->setEnabled(true);
        taskConfirm->show();
        taskCancel->show();
        taskCancel->setFocus();
        return;
    }
    if (!result.plan || result.plan->currentCatalog == result.plan->proposedCatalog) {
        archiveBusy = false;
        finishInstall(bool(result.plan), result.plan ? "This game is already in My Downloads." : result.message);
        updateActions();
        return;
    }
    pendingInstall = result.plan;
    const auto &plan = *pendingInstall;
    const auto name = QString::fromLatin1(plan.filename);
    const auto title = plan.title.isEmpty() ? name : plan.title;
    const auto message = (plan.copyGame ?
        QString("%1 will be added to My Downloads → Games in %2.") :
        QString("%1 is already in %2 and matches the selected MBA exactly. Only the missing Games menu entry will be added."))
        .arg(name, QString::fromLatin1(plan.region));
    showTask("Check and confirm", title + "   →   " + device->currentText(), message, false);
    const bool physical = device->currentIndex() == Physical;
    taskBackup->setVisible(physical);
    taskBackupHint->setVisible(physical);
    taskConfirm->setEnabled(canInstall());
    taskConfirm->show();
    taskCancel->show();
}

void LibraryWindow::commitGameInstall() {
    if (pendingCleanup) {
        const auto partial = *pendingCleanup;
        if (!canInstall() || device->currentIndex() != Physical ||
            currentLibrary.deviceIdentity != partial.deviceIdentity) return;
        pendingCleanup.reset();
        cleaning = true;
        showTask("Cleaning up interrupted install", taskGame->text(),
            "Backing up Downloads, then rechecking and removing the incomplete file. Keep USB connected…", true);
        const auto directory = defaultFileDirectory().absolutePath();
        archiveWatcher.setFuture(QtConcurrent::run([directory, partial] {
            return removePhysicalPartial(directory, partial);
        }));
        return;
    }
    if (!pendingInstall || !canInstall()) return;
    const auto plan = *pendingInstall;
    pendingInstall.reset();
    const bool physical = device->currentIndex() == Physical;
    const auto backup = taskBackup->isChecked() ? InstallBackup::Create : InstallBackup::SkipOnce;
    QString progress = "Copying and verifying the game over virtual USB…";
    if (physical)
        progress = backup == InstallBackup::Create ?
            "Saving a recovery ZIP, then installing and verifying the game. Keep USB connected…" :
            "Installing and verifying the game without a new backup. Keep USB connected…";
    showTask("Installing game", taskGame->text(), progress, true);
    installing = true;
    updateActions();
    if (physical) {
        archiveWatcher.setFuture(QtConcurrent::run([path = installFile, plan, backup] {
            return installPhysicalGame(path, plan, backup);
        }));
        return;
    }
    archiveWatcher.setFuture(QtConcurrent::run([session = console, plan] {
        BackupResult outcome;
        QMetaObject::invokeMethod(session, [&] {
            try {
                session->installGame(plan);
                outcome = {"Game installed and saved. Disconnect USB to restart the emulator, then open My Downloads → Games.", true};
            } catch (const std::exception &error) {
                outcome.message = QString::fromUtf8(error.what());
            }
        }, Qt::BlockingQueuedConnection);
        return outcome;
    }));
}

void LibraryWindow::deleteGame(const Game &game) {
    archiveBusy = deleting = true;
    const bool physical = device->currentIndex() == Physical;
    setInfoMessage(physical ? "Backing up Downloads, then deleting the game. Keep USB connected…" :
                              "Backing up virtual storage, then deleting the game…");
    updateActions();
    if (physical) {
        const auto directory = defaultFileDirectory().absolutePath();
        archiveWatcher.setFuture(QtConcurrent::run([directory, game, identity = currentLibrary.deviceIdentity] {
            return deletePhysicalGame(directory, game, identity);
        }));
        return;
    }
    archiveWatcher.setFuture(QtConcurrent::run([session = console, game] {
        BackupResult result;
        QMetaObject::invokeMethod(session, [&] {
            try {
                const auto backup = session->deleteGame(game);
                result = {"Game deleted and saved. Recovery image: " + backup, true};
            } catch (const std::exception &error) {
                result.message = QString::fromUtf8(error.what());
            }
        }, Qt::BlockingQueuedConnection);
        return result;
    }));
}

void LibraryWindow::checkPhysicalConnection() {
    clearConnectionInfo();
    openAfterRead = true;
    infoBusy = true;
    showResult({"Physical MobiGo 2", "Initializing connection…", {}, false});
    updateActions();
    infoWatcher.setFuture(QtConcurrent::run(readPhysicalDeviceInfo));
}

void LibraryWindow::setInfoMessage(const QString &message) {
    if (workspacePages->currentIndex() == TaskPage && archiveBusy) {
        taskMessage->setText(message);
        return;
    }
    infoMessage->setText(message);
    infoMessage->setVisible(!message.isEmpty());
}

void LibraryWindow::loadPhysicalDownloads() {
    catalogBusy = true;
    showResult({"Physical MobiGo 2", "Reading Downloads over USB…", {}, false});
    updateActions();
    watcher.setFuture(QtConcurrent::run(readPhysicalDownloads));
}

void LibraryWindow::clearConnectionInfo() {
    storageIdentity = 0;
    physicalReady = false;
    connectionStatus->hide();
    storagePanel->hide();
    infoMessage->hide();
}

Library LibraryWindow::disconnected() {
    return {"Virtual MobiGo 2 · USB disconnected",
            "Connect USB to browse Downloads from the running console.", {}, false};
}

void LibraryWindow::showDevice() {
    if (device->currentIndex() == Virtual) {
        if (connected) {
            operate("Reading Downloads over virtual USB…", [](VirtualConsole &session) {
                return session.downloads();
            }, storagePanel->isHidden());
        } else if (running) {
            showResult(disconnected());
        } else {
            showResult({"Virtual MobiGo 2", firmware.isEmpty() ?
                "Choose the folder containing your MobiGo 2 firmware." :
                "Start the emulator to boot the console.", {}, false});
        }
    } else if (device->currentIndex() == Physical) {
        catalogBusy = true;
        showResult({"Physical MobiGo 2", "Looking for a connected MobiGo 2…", {}, false});
        watcher.setFuture(QtConcurrent::run(browsePhysicalDownloads));
    } else if (!savedIndex.isEmpty()) {
        catalogBusy = true;
        showResult({"Saved index", "Reading game index…", {}, false});
        watcher.setFuture(QtConcurrent::run([path = savedIndex] { return readIndex(path); }));
    } else {
        showResult({"Saved index", "Open an MBASORT.LST file to browse it.", {}, false});
    }
    updateActions();
}

void LibraryWindow::operate(const QString &message, Operation operation, bool readStorage) {
    virtualBusy = true;
    showResult({"Virtual MobiGo 2", message, {}, false});
    updateActions();
    QMetaObject::invokeMethod(console, [this, operation = std::move(operation), readStorage] {
        Library result;
        try {
            result = operation(*console);
        } catch (const std::exception &error) {
            result = {"Virtual MobiGo 2", QString::fromUtf8(error.what()), {}, false};
        }
        std::optional<StorageInfo> storage;
        if (readStorage && result.loaded) {
            try { storage = console->storageInfo(); } catch (...) {}
        }
        const bool alive = console->running();
        const bool attached = console->attached();
        QMetaObject::invokeMethod(this, [this, result = std::move(result), alive, attached, storage] {
            virtualBusy = false;
            running = alive;
            connected = attached;
            if (storage && attached) showStorage(*storage);
            if (!attached) storagePanel->hide();
            showResult(result);
            afterRead();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void LibraryWindow::afterRead() {
    const bool advance = openAfterRead && currentLibrary.loaded;
    openAfterRead = false;
    updateActions();
    if (!advance) return;
    if (!queuedPackage.isEmpty() && canInstall()) {
        const auto path = queuedPackage;
        selectInstallGame(path);
    } else {
        browserSearch->clear();
        selectPage(BrowserPage);
    }
}

void LibraryWindow::updateActions() {
    const bool locked = busy();
    const int selected = device->currentIndex();
    const bool loaded = currentLibrary.loaded;
    const bool ready = canInstall();
    queuedRow->setVisible(!queuedPackage.isEmpty());
    recoveryPanel->setVisible(selected == Physical);
    device->setEnabled(!locked);
    configure->setVisible(selected == Virtual);
    configure->setEnabled(!locked && !running);
    power->setVisible(selected == Virtual && !firmware.isEmpty());
    power->setEnabled(!locked && (running || !firmware.isEmpty()));
    power->setText(running ? "Stop emulator" : "Start emulator");
    cable->setVisible(selected == Virtual && running);
    cable->setEnabled(!locked && running);
    cable->setText(connected ? "Disconnect USB" : "Connect USB");
    const auto primary = [](QPushButton *action, bool active) {
        const QString role = active ? "primary" : "";
        if (action->property("role").toString() == role) return;
        action->setProperty("role", role);
        action->style()->unpolish(action);
        action->style()->polish(action);
        action->update();
    };
    primary(configure, firmware.isEmpty());
    primary(power, !firmware.isEmpty() && !running);
    primary(cable, running && !connected);
    initializeConnection->setVisible(selected == Physical);
    primary(initializeConnection, !ready);
    initializeConnection->setEnabled(!locked);
    initializeConnection->setText(infoBusy ? "Initializing connection…" : ready ? "Reconnect" : "Initialize connection");
    backupDownloads->setVisible(selected == Physical);
    backupDownloads->setEnabled(!locked);
    restoreDownloads->setVisible(selected == Physical);
    restoreDownloads->setEnabled(!locked);
    open->setVisible(selected == Saved);
    open->setEnabled(!locked);
    primary(open, !loaded);
    browseDevice->setVisible(loaded);
    browseDevice->setEnabled(!locked);
    browserDisconnect->setVisible(selected == Virtual && connected);
    browserDisconnect->setEnabled(!locked);
    browserRefresh->setEnabled(!locked && ((selected == Physical && loaded) ||
        (selected == Virtual && connected) || (selected == Saved && !savedIndex.isEmpty())));
    chooseGame->setVisible(ready);
    chooseGame->setEnabled(!locked);
    browserSearch->setEnabled(loaded);
    deviceBadge->setText(device->currentText());
    const auto path = QDir::toNativeSeparators(firmware);
    firmwarePath->setText(firmware.isEmpty() ? "Select the folder with your firmware files" : path);
    firmwarePath->setToolTip(path);
    firmwareRow->setVisible(selected == Virtual);
    QString instructions;
    if (selected == Saved) {
        instructions = "Open an MBASORT.LST file to view a saved catalog in read-only mode.";
    } else if (ready) {
        instructions = selected == Virtual ? "Disconnect USB to play games in the emulator." :
                                              "Browse games or back up your Downloads before making changes.";
    } else if (selected == Virtual) {
        instructions = currentLibrary.message;
    } else {
        instructions = "Power on your MobiGo 2, connect the USB cable and initialize the connection.";
    }
    deviceInstructions->setText(instructions);
    deviceInstructions->setVisible(!instructions.isEmpty());
    const auto source = selected == Saved && !savedIndex.isEmpty() ? savedIndex :
        selected == Physical && !loaded && !infoBusy && infoMessage->isHidden() ? currentLibrary.message : QString();
    deviceSource->setText(source);
    deviceSource->setVisible(!source.isEmpty());
    if (selected == Virtual) {
        connectionStatus->setText(ready ? "✓ Connected" : running ? "Emulator running" : "Offline");
        connectionStatus->show();
    }
    railStatus->setText(ready ? "Connected" : selected == Saved ? "Read only" :
                        locked ? "Working…" : "Disconnected");
    railDot->setStyleSheet(QString("color: %1").arg(ready ? "#65d88d" : "#8093b0"));
    for (auto *button : nav) button->setEnabled(!archiveBusy);
    for (auto *button : deleteButtons) button->setEnabled(!locked && ready);
    for (auto *view : {&library, &picker})
        for (auto *action : view->actions) action->setEnabled(!locked);
}

bool LibraryWindow::busy() const { return virtualBusy || catalogBusy || infoBusy || archiveBusy; }
bool LibraryWindow::canInstall() const {
    return currentLibrary.loaded && (device->currentIndex() == Physical ? physicalReady :
                                     device->currentIndex() == Virtual && connected);
}

void LibraryWindow::showResult(const Library &result) {
    currentLibrary = result;
    physicalReady = device->currentIndex() == Physical && result.loaded && result.deviceIdentity;
    if (workspacePages->currentIndex() == PickerPage && !canInstall()) selectPage(BrowserPage);
    if ((pendingInstall || pendingCleanup) && !canInstall()) {
        taskConfirm->setEnabled(false);
        taskMessage->setText("The connection was lost. Cancel and reconnect before installing.");
    }
    renderBrowser();
    renderPackages();
}
