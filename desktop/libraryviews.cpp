#include "librarywindow.h"
#include "appearance.h"
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <algorithm>

using Icon = appearance::Icon;

namespace {
class DevicePicker final : public QComboBox {
protected:
    void paintEvent(QPaintEvent *event) override {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#c5d6ef"), 1.5, Qt::SolidLine, Qt::RoundCap));
        const qreal x = width() - 15;
        const qreal y = height() / 2.0;
        const QPointF points[]{{x - 3.5, y - 2}, {x, y + 1.5}, {x + 3.5, y - 2}};
        painter.drawPolyline(points, 3);
    }
};

QLabel *label(const QString &text, const char *role = "") {
    auto *widget = new QLabel(text);
    widget->setTextFormat(Qt::PlainText);
    widget->setProperty("role", role);
    return widget;
}

QPushButton *button(const QString &text, const char *role = "", std::optional<Icon> icon = {}) {
    auto *widget = new QPushButton(text);
    widget->setProperty("role", role);
    widget->setCursor(Qt::PointingHandCursor);
    if (icon) {
        // Qt styles vary in how much space they leave between an icon and its caption.
        QPixmap spaced(46, 36);
        spaced.setDevicePixelRatio(2);
        spaced.fill(Qt::transparent);
        QPainter painter(&spaced);
        painter.drawPixmap(0, 0, appearance::glyph(*icon, QColor("#e6f0ff"), 18));
        painter.end();
        widget->setIcon(QIcon(spaced));
        widget->setIconSize(QSize(23, 18));
    }
    return widget;
}

QFrame *panel() {
    auto *card = new QFrame;
    card->setProperty("panel", true);
    return card;
}

QFrame *divider() {
    auto *line = new QFrame;
    line->setObjectName("Divider");
    return line;
}

QHBoxLayout *heading(QVBoxLayout *page, const QString &title, const QString &subtitle, QLabel **caption = nullptr) {
    auto *row = new QHBoxLayout;
    row->setSpacing(16);
    auto *text = new QVBoxLayout;
    text->setSpacing(5);
    text->addWidget(label(title, "heading"));
    auto *description = label(subtitle, "muted");
    if (caption) *caption = description;
    description->setWordWrap(true);
    text->addWidget(description);
    row->addLayout(text, 1);
    page->addLayout(row);
    return row;
}

}

QVBoxLayout *LibraryWindow::newPage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(18);
    workspacePages->addWidget(page);
    return layout;
}

namespace {
QLineEdit *searchField() {
    auto *field = new QLineEdit;
    field->setPlaceholderText("Search games…");
    field->setAccessibleName("Search games");
    field->setClearButtonEnabled(true);
    field->addAction(QIcon(appearance::glyph(Icon::Search, QColor("#acbfd8"), 15)),
                     QLineEdit::LeadingPosition);
    field->setMinimumWidth(200);
    field->setMaximumWidth(280);
    return field;
}

QVBoxLayout *scrollRows(QVBoxLayout *page) {
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    content->setObjectName("RowCanvas");
    auto *rows = new QVBoxLayout(content);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(12);
    rows->setAlignment(Qt::AlignTop);
    area->setWidget(content);
    content->setAutoFillBackground(false);
    area->viewport()->setAutoFillBackground(false);
    page->addWidget(area, 1);
    return rows;
}

void clearRows(QVBoxLayout *rows) {
    while (auto *item = rows->takeAt(0)) {
        if (auto *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

QString dataSize(qint64 bytes) { return QLocale().formattedDataSize(bytes, 1); }
static QString gameName(const Game &game) { return game.title.isEmpty() ? game.filename : game.title; }

bool matches(const Game &game, const QString &query) {
    return gameName(game).contains(query, Qt::CaseInsensitive) ||
           game.filename.contains(query, Qt::CaseInsensitive);
}

QPixmap gameArt(const Game &game, int size) {
    if (game.icon.isNull())
        return appearance::glyph(Icon::Library, QColor("#9db9dd"), size);
    return QPixmap::fromImage(game.icon).scaled(size, size, Qt::KeepAspectRatio, Qt::FastTransformation);
}

QString metadata(const Game &game) {
    QStringList parts;
    if (!game.version.isEmpty()) parts.append("v" + game.version);
    if (game.bytes > 0) parts.append(dataSize(game.bytes));
    parts.append(game.filename);
    return parts.join("  ·  ");
}

QPushButton *gameRow(QVBoxLayout *rows, const Game &game, const QString &action,
                            const char *style, QPushButton *secondary = nullptr) {
    auto *card = new QFrame;
    card->setProperty("row", true);
    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(16, 13, 16, 13);
    layout->setSpacing(14);
    auto *art = label({}, "gameArt");
    art->setAlignment(Qt::AlignCenter);
    art->setFixedSize(56, 56);
    art->setPixmap(gameArt(game, 46));
    layout->addWidget(art);
    auto *text = new QVBoxLayout;
    text->setSpacing(5);
    auto *title = label(gameName(game), "game");
    title->setWordWrap(true);
    text->addWidget(title);
    auto *details = label(metadata(game), "small");
    details->setWordWrap(true);
    text->addWidget(details);
    layout->addLayout(text, 1);
    auto *actionButton = button(action, style);
    actionButton->setAccessibleName(action + " " + gameName(game));
    if (secondary) layout->addWidget(secondary);
    layout->addWidget(actionButton, 0, Qt::AlignVCenter);
    rows->addWidget(card);
    return actionButton;
}

}

void LibraryWindow::emptyState(QVBoxLayout *rows, Icon icon, const QString &title, const QString &hint,
                const QString &action) {
    auto *card = panel();
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(26, 34, 26, 34);
    layout->setSpacing(16);
    auto *picture = label({}, "pill");
    picture->setAlignment(Qt::AlignCenter);
    picture->setFixedSize(64, 59);
    picture->setPixmap(appearance::glyph(icon, QColor("#84c7ff"), 35));
    layout->addWidget(picture, 0, Qt::AlignHCenter);
    auto *name = label(title, "title");
    name->setAlignment(Qt::AlignCenter);
    layout->addWidget(name);
    auto *description = label(hint, "muted");
    description->setWordWrap(true);
    description->setAlignment(Qt::AlignCenter);
    layout->addWidget(description);
    if (!action.isEmpty()) {
        auto *go = button(action, "primary");
        layout->addWidget(go, 0, Qt::AlignHCenter);
        connect(go, &QPushButton::clicked, this, [this] { selectPage(DevicePage); });
    }
    rows->addWidget(card);
}

void LibraryWindow::buildUi() {
    auto *shell = new QFrame;
    shell->setObjectName("Shell");
    auto *layout = new QHBoxLayout(shell);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *rail = new QFrame;
    rail->setObjectName("Rail");
    rail->setFixedWidth(212);
    auto *railLayout = new QVBoxLayout(rail);
    railLayout->setContentsMargins(18, 26, 18, 24);
    railLayout->setSpacing(9);
    auto *brand = new QHBoxLayout;
    brand->setSpacing(8);
    auto *mark = label({});
    mark->setPixmap(appearance::glyph(Icon::Gamepad, QColor("#72cbff"), 36));
    brand->addWidget(mark);
    brand->addWidget(label("Mobi2Dev", "brand"), 1);
    railLayout->addLayout(brand);
    railLayout->addSpacing(14);
    railLayout->addWidget(divider());
    railLayout->addSpacing(13);
    auto *navigation = new QButtonGroup(this);
    auto addLink = [&](Page page, const QString &name, Icon icon, QVBoxLayout *parent) {
        auto *link = button(name, "nav", icon);
        link->setCheckable(true);
        navigation->addButton(link, page);
        nav.append(link);
        parent->addWidget(link);
    };
    auto *group = new QFrame;
    group->setObjectName("DeviceGroup");
    auto *children = new QVBoxLayout(group);
    children->setContentsMargins(12, 0, 0, 0);
    children->setSpacing(6);
    auto *groupTitle = label("DEVICE", "caps");
    groupTitle->setContentsMargins(1, 0, 0, 3);
    railLayout->addWidget(groupTitle);
    railLayout->addWidget(group);
    addLink(DevicePage, "Connection", Icon::Device, children);
    addLink(BrowserPage, "Game browser", Icon::Browse, children);
    railLayout->addSpacing(8);
    railLayout->addWidget(divider());
    railLayout->addSpacing(8);
    addLink(LibraryPage, "Game Library", Icon::Library, railLayout);
    addLink(SettingsPage, "Settings", Icon::Settings, railLayout);
    connect(navigation, &QButtonGroup::idClicked, this, [this](int page) { selectPage(Page(page)); });
    railLayout->addStretch();
    railLayout->addWidget(divider());
    railLayout->addSpacing(7);
    deviceBadge = label("Virtual MobiGo 2", "game");
    deviceBadge->setWordWrap(true);
    railLayout->addWidget(deviceBadge);
    auto *connection = new QHBoxLayout;
    connection->setSpacing(6);
    railDot = label("●", "small");
    railStatus = label("Disconnected", "small");
    connection->addWidget(railDot);
    connection->addWidget(railStatus, 1);
    railLayout->addLayout(connection);
    layout->addWidget(rail);

    auto *workspace = new QFrame;
    workspace->setObjectName("Workspace");
    auto *content = new QVBoxLayout(workspace);
    content->setContentsMargins(28, 26, 28, 24);
    content->setSpacing(10);
    infoMessage = label({}, "message");
    infoMessage->setWordWrap(true);
    infoMessage->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoMessage->hide();
    content->addWidget(infoMessage);
    workspacePages = new QStackedWidget;
    content->addWidget(workspacePages, 1);
    layout->addWidget(workspace, 1);
    setCentralWidget(shell);

    buildDevice();
    buildBrowser();
    buildCatalog(library);
    buildSettings();
    buildCatalog(picker);
    buildTask();

    applyTheme(settings.value("purple", false).toBool());
    selectPage(DevicePage);
}

void LibraryWindow::buildBrowser() {
    auto *page = newPage();
    auto *header = heading(page, "Game browser", {}, &browserSubtitle);
    chooseGame = button("Install game…", "primary");
    header->addWidget(chooseGame, 0, Qt::AlignVCenter);
    auto *controls = new QHBoxLayout;
    controls->setSpacing(12);
    browserSearch = searchField();
    controls->addWidget(browserSearch, 1);
    controls->addStretch();
    browserCount = label({}, "muted");
    controls->addWidget(browserCount);
    browserRefresh = button("Refresh", "", Icon::Refresh);
    controls->addWidget(browserRefresh);
    page->addLayout(controls);
    browserRows = scrollRows(page);
    browserFooter = label({}, "muted");
    browserFooter->setWordWrap(true);
    page->addWidget(divider());
    auto *footer = new QHBoxLayout;
    footer->setSpacing(12);
    footer->addWidget(browserFooter, 1);
    browserDisconnect = button("Disconnect USB");
    footer->addWidget(browserDisconnect);
    page->addLayout(footer);
    connect(browserDisconnect, &QPushButton::clicked, this, [this] {
        if (!busy() && connected && device->currentIndex() == Virtual) {
            selectPage(DevicePage);
            cable->click();
        }
    });
    connect(chooseGame, &QPushButton::clicked, this, [this] {
        picker.search->clear();
        selectPage(PickerPage);
    });
    connect(browserSearch, &QLineEdit::textChanged, this, [this] { renderBrowser(); });
}

void LibraryWindow::buildCatalog(CatalogView &view) {
    const bool choosing = &view == &picker;
    auto *page = newPage();
    auto *header = choosing ? heading(page, "Choose a game", {}, &pickerSubtitle)
                           : heading(page, "Game Library", "Games you’ve added from this computer");
    if (choosing) {
        auto *back = button("Back to browser");
        header->addWidget(back, 0, Qt::AlignVCenter);
        connect(back, &QPushButton::clicked, this, [this] { selectPage(BrowserPage); });
    }
    auto *controls = new QHBoxLayout;
    controls->setSpacing(10);
    view.search = searchField();
    controls->addWidget(view.search, 1);
    controls->addStretch();
    auto *folderButton = button("Open folder…", "", Icon::Folder);
    auto *add = button("Add MBA files…", choosing ? "" : "primary");
    controls->addWidget(folderButton);
    controls->addWidget(add);
    page->addLayout(controls);
    view.rows = scrollRows(page);
    view.count = label({}, "muted");
    page->addWidget(divider());
    page->addWidget(view.count);
    connect(view.search, &QLineEdit::textChanged, this, [this, &view] { renderCatalog(view); });
    connect(add, &QPushButton::clicked, this, [this] {
        auto *files = new QFileDialog(this);
        files->setOption(QFileDialog::DontUseNativeDialog);
        files->setFileMode(QFileDialog::ExistingFiles);
        files->setNameFilter("MobiGo game (*.mba *.MBA)");
        files->setWindowTitle("Add games to Game Library");
        files->setDirectory(defaultFileDirectory());
        files->setAttribute(Qt::WA_DeleteOnClose);
        files->setWindowModality(Qt::WindowModal);
        files->layout()->setContentsMargins(20, 20, 20, 18);
        files->layout()->setSpacing(10);
        files->resize(720, 440);
        connect(files, &QFileDialog::filesSelected, this, [this](const QStringList &paths) {
            if (!paths.isEmpty()) addPackages(paths);
        });
        files->open();
    });
    connect(folderButton, &QPushButton::clicked, this, [this] {
        chooseFolder("Add a folder of MBA games", {}, [this](const QString &folder) {
            QStringList paths;
            for (const auto &entry : QDir(folder).entryInfoList(QDir::Files | QDir::Readable | QDir::NoSymLinks,
                                                               QDir::Name | QDir::IgnoreCase)) {
                if (entry.suffix().compare("MBA", Qt::CaseInsensitive) == 0) paths.append(entry.absoluteFilePath());
            }
            if (paths.isEmpty()) setInfoMessage("No MBA files were found in this folder.");
            else addPackages(paths);
        });
    });
}

void LibraryWindow::buildDevice() {
    auto *page = newPage();
    auto *header = heading(page, "Connection", "Choose a device to browse its games");
    device = new DevicePicker;
    device->setAccessibleName("Device target");
    device->addItems({"Virtual MobiGo 2", "Physical MobiGo 2", "Saved index"});
    header->addWidget(device, 0, Qt::AlignVCenter);

    auto *panels = scrollRows(page);
    panels->setSpacing(16);
    queuedRow = panel();
    auto *queued = new QHBoxLayout(queuedRow);
    queued->setContentsMargins(20, 14, 20, 14);
    queued->setSpacing(12);
    queuedTitle = label({}, "game");
    queuedTitle->setWordWrap(true);
    queued->addWidget(queuedTitle, 1);
    auto *cancel = button("Cancel");
    queued->addWidget(cancel);
    connect(cancel, &QPushButton::clicked, this, [this] {
        queuedPackage.clear();
        selectPage(LibraryPage);
    });
    panels->addWidget(queuedRow);
    auto *card = panel();
    auto *connection = new QVBoxLayout(card);
    connection->setContentsMargins(20, 18, 20, 18);
    connection->setSpacing(12);
    auto *title = new QHBoxLayout;
    title->setSpacing(9);
    auto *symbol = label({});
    symbol->setPixmap(appearance::glyph(Icon::Device, QColor("#a6ceff"), 22));
    title->addWidget(symbol);
    title->addWidget(label("Device setup", "title"), 1);
    connectionStatus = label({}, "pill");
    connectionStatus->hide();
    title->addWidget(connectionStatus);
    connection->addLayout(title);
    deviceInstructions = label({}, "muted");
    deviceInstructions->setWordWrap(true);
    connection->addWidget(deviceInstructions);
    auto *firmwareCard = new QFrame;
    firmwareCard->setObjectName("FirmwareRow");
    firmwareRow = firmwareCard;
    auto *firmwareLayout = new QHBoxLayout(firmwareRow);
    firmwareLayout->setContentsMargins(12, 9, 12, 9);
    firmwareLayout->setSpacing(12);
    auto *firmwareText = new QVBoxLayout;
    firmwareText->setSpacing(3);
    firmwareText->addWidget(label("Firmware folder", "game"));
    firmwarePath = label({}, "small");
    firmwarePath->setWordWrap(true);
    firmwarePath->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    firmwarePath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    firmwareText->addWidget(firmwarePath);
    firmwareLayout->addLayout(firmwareText, 1);
    configure = button("Choose firmware…", "", Icon::Folder);
    firmwareLayout->addWidget(configure, 0, Qt::AlignVCenter);
    connection->addWidget(firmwareRow);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(10);
    power = button("Start emulator");
    cable = button("Connect USB", "primary");
    initializeConnection = button("Initialize connection", "primary");
    open = button("Open index…", "primary", Icon::Folder);
    browseDevice = button("Browse games", "primary");
    for (auto *action : {power, cable, initializeConnection, open})
        actions->addWidget(action);
    actions->addStretch();
    actions->addWidget(browseDevice);
    connect(browseDevice, &QPushButton::clicked, this, [this] { selectPage(BrowserPage); });
    connection->addLayout(actions);
    deviceSource = label({}, "small");
    deviceSource->setWordWrap(true);
    connection->addWidget(deviceSource);
    panels->addWidget(card);

    storagePanel = panel();
    auto *storage = new QVBoxLayout(storagePanel);
    storage->setContentsMargins(20, 18, 20, 18);
    storage->setSpacing(10);
    storage->addWidget(label("Storage", "title"));
    storageGauge = new QProgressBar;
    storageGauge->setObjectName("StorageBar");
    storageGauge->setAccessibleName("Used device storage");
    storageGauge->setTextVisible(false);
    storage->addWidget(storageGauge);
    auto *amounts = new QHBoxLayout;
    for (const auto &name : { "Total storage", "Used", "Free" }) {
        auto *part = new QVBoxLayout;
        part->setSpacing(1);
        auto *value = label({}, "value");
        value->setAccessibleName(name);
        storageValues.append(value);
        part->addWidget(label(name, "small"));
        part->addWidget(value);
        amounts->addLayout(part, 1);
    }
    storage->addLayout(amounts);
    panels->addWidget(storagePanel);
    storagePanel->hide();

    recoveryPanel = panel();
    auto *recovery = new QHBoxLayout(recoveryPanel);
    recovery->setContentsMargins(20, 18, 20, 18);
    recovery->setSpacing(10);
    auto *text = new QVBoxLayout;
    text->setSpacing(5);
    text->addWidget(label("Backup and restore", "title"));
    auto *detail = label("Save or restore a ZIP of your Downloads catalog and MBA files.", "muted");
    detail->setWordWrap(true);
    text->addWidget(detail);
    recovery->addLayout(text, 1);
    backupDownloads = button("Backup…");
    restoreDownloads = button("Restore…");
    recovery->addWidget(backupDownloads);
    recovery->addWidget(restoreDownloads);
    panels->addWidget(recoveryPanel);
}

void LibraryWindow::buildSettings() {
    auto *page = newPage();
    heading(page, "Settings", "Choose how Mobi2Dev looks");
    auto *card = panel();
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(13);
    layout->addWidget(label("Appearance", "title"));
    auto *themes = new QHBoxLayout;
    themes->setSpacing(14);
    auto *buttons = new QButtonGroup(this);
    const QStringList names{"Blue / Orange", "Purple / Pink"};
    for (int i = 0; i < names.size(); ++i) {
        auto *choice = button(names[i], "theme");
        choice->setCheckable(true);
        choice->setIcon(QIcon(appearance::themePreview(i == 1)));
        choice->setIconSize(QSize(112, 62));
        choice->setMinimumHeight(79);
        buttons->addButton(choice, i);
        themeButtons.append(choice);
        themes->addWidget(choice, 1);
    }
    connect(buttons, &QButtonGroup::idClicked, this, [this](int id) { applyTheme(id == 1); });
    layout->addLayout(themes);
    page->addWidget(card);
    page->addStretch();
}

void LibraryWindow::buildTask() {
    auto *page = newPage();
    heading(page, "Install Game", "Install an MBA into My Downloads → Games");
    auto *card = panel();
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(24, 21, 24, 21);
    layout->setSpacing(16);
    taskIcon = label({}, "pill");
    taskIcon->setAlignment(Qt::AlignCenter);
    taskIcon->setFixedSize(63, 58);
    layout->addWidget(taskIcon, 0, Qt::AlignLeft);
    taskTitle = label({}, "title");
    taskTitle->setWordWrap(true);
    layout->addWidget(taskTitle);
    taskGame = label({}, "game");
    taskGame->setWordWrap(true);
    layout->addWidget(taskGame);
    taskMessage = label({}, "muted");
    taskMessage->setWordWrap(true);
    taskMessage->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(taskMessage);
    auto *backupOptions = new QVBoxLayout;
    backupOptions->setSpacing(4);
    taskBackup = new appearance::CheckBox("Back up Downloads before installing");
    taskBackup->setObjectName("installBackup");
    backupOptions->addWidget(taskBackup, 0, Qt::AlignLeft);
    taskBackupHint = label({}, "checkHint");
    taskBackupHint->setIndent(0);
    taskBackupHint->setWordWrap(true);
    backupOptions->addWidget(taskBackupHint);
    layout->addLayout(backupOptions);
    taskProgress = new QProgressBar;
    taskProgress->setTextVisible(false);
    taskProgress->setRange(0, 0);
    taskProgress->setAccessibleName("Installation in progress");
    layout->addWidget(taskProgress);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(12);
    taskCancel = button("Cancel");
    taskBack = button("Back");
    taskConfirm = button("Install Game", "primary");
    // Keep Cancel in place when the backup option changes the confirmation text.
    taskConfirm->setMinimumWidth(180);
    taskBrowser = button("View on device", "primary");
    buttons->addStretch();
    for (auto *action : {taskCancel, taskBack, taskConfirm, taskBrowser}) buttons->addWidget(action);
    layout->addLayout(buttons);
    page->addWidget(card);
    page->addStretch();
    connect(taskBackup, &QCheckBox::toggled, this, [this](bool checked) {
        taskConfirm->setText(checked ? "Install Game" : "Install without backup");
        taskBackupHint->setText(checked ?
            "Saves a verified ZIP beside the MBA. This can take several minutes." :
            "Skip this step only if you already have a current backup.");
        taskBackup->setAccessibleDescription(taskBackupHint->text());
    });
    connect(taskConfirm, &QPushButton::clicked, this, [this] { commitGameInstall(); });
    connect(taskCancel, &QPushButton::clicked, this, [this] {
        pendingInstall.reset();
        pendingCleanup.reset();
        archiveBusy = false;
        returnFromInstall();
    });
    connect(taskBack, &QPushButton::clicked, this, [this] { returnFromInstall(); });
    connect(taskBrowser, &QPushButton::clicked, this, [this] {
        browserSearch->clear();
        selectPage(BrowserPage);
    });
}

void LibraryWindow::returnFromInstall() {
    selectPage(installOrigin == PickerPage && !canInstall() ? BrowserPage : installOrigin);
}

void LibraryWindow::applyTheme(bool purple) {
    qApp->setStyleSheet(appearance::stylesheet(purple));
    themeButtons[purple ? 1 : 0]->setChecked(true);
    settings.setValue("purple", purple);
}

void LibraryWindow::selectPage(Page page) {
    if (workspacePages->currentIndex() != page) infoMessage->hide();
    if (page != DevicePage) {
        openAfterRead = false;
        queuedPackage.clear();
    }
    workspacePages->setCurrentIndex(page);
    const auto section = page == TaskPage || page == PickerPage ? BrowserPage : page;
    nav[section]->setChecked(true);
    updateActions();
}

void LibraryWindow::showTask(const QString &title, const QString &game, const QString &message, bool progress) {
    infoMessage->hide();
    taskTitle->setText(title);
    taskGame->setText(game);
    taskGame->setVisible(!game.isEmpty());
    taskMessage->setText(message);
    taskBackup->hide();
    taskBackupHint->hide();
    taskBackup->setChecked(true);
    taskConfirm->setText("Install Game");
    taskIcon->setPixmap(appearance::glyph(Icon::Browse, QColor("#a6ceff"), 34));
    taskProgress->setVisible(progress);
    for (auto *button : {taskCancel, taskBack, taskConfirm, taskBrowser}) button->hide();
    selectPage(TaskPage);
}

void LibraryWindow::finishInstall(bool complete, const QString &message) {
    showTask(complete ? "Installation complete" : "Installation couldn’t finish",
             taskGame->text(), message, false);
    taskIcon->setPixmap(appearance::glyph(complete ? Icon::Check : Icon::Alert,
                        complete ? QColor("#76e3a8") : QColor("#ffba83"), 34));
    taskBack->setText(installOrigin == LibraryPage ? "Back to Library" :
                      canInstall() ? "Choose another game" : "Back to browser");
    taskBack->show();
    taskBrowser->setVisible(complete);
}

void LibraryWindow::showStorage(const StorageInfo &storage) {
    const quint32 amounts[]{storage.total, storage.total - storage.free, storage.free};
    for (qsizetype i = 0; i < storageValues.size(); ++i) {
        storageValues[i]->setText(dataSize(amounts[i]));
        storageValues[i]->setToolTip(QLocale().toString(amounts[i]) + " bytes");
    }
    storageGauge->setValue(storage.total ? int(quint64(amounts[1]) * 100 / storage.total) : 0);
    storagePanel->show();
}

void LibraryWindow::showGameDetails(const Game &game) {
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setWindowTitle("Game details");
    dialog->setMinimumWidth(416);
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(24, 24, 24, 22);
    layout->setSpacing(18);
    auto *header = new QHBoxLayout;
    header->setSpacing(16);
    auto *symbol = label({}, "gameArt");
    symbol->setFixedSize(72, 72);
    symbol->setAlignment(Qt::AlignCenter);
    symbol->setPixmap(gameArt(game, 58));
    header->addWidget(symbol);
    auto *name = label(gameName(game), "title");
    name->setWordWrap(true);
    header->addWidget(name, 1);
    layout->addLayout(header);
    layout->addWidget(divider());
    auto *fields = new QGridLayout;
    int fieldRow = 0;
    fields->setHorizontalSpacing(24);
    fields->setVerticalSpacing(12);
    fields->setColumnStretch(1, 1);
    auto field = [&](const QString &key, const QString &value) {
        if (value.isEmpty()) return;
        const int row = fieldRow++;
        fields->addWidget(label(key, "muted"), row, 0);
        auto *data = label(value);
        data->setTextInteractionFlags(Qt::TextSelectableByMouse);
        data->setWordWrap(true);
        fields->addWidget(data, row, 1, Qt::AlignRight);
    };
    field("Filename", game.filename);
    field("Version", game.version);
    if (game.bytes > 0) field("Size", dataSize(game.bytes));
    field("Downloads folder", game.region);
    layout->addLayout(fields);
    layout->addWidget(divider());
    auto *done = button("Done", "primary");
    done->setMinimumWidth(88);
    done->setDefault(true);
    layout->addWidget(done, 0, Qt::AlignRight);
    connect(done, &QPushButton::clicked, dialog, &QDialog::accept);
    dialog->open();
}

void LibraryWindow::confirmDeletion(const Game &game) {
    if (busy() || !canInstall() || game.catalog.isEmpty()) return;
    const auto target = device->currentIndex();
    const auto identity = currentLibrary.deviceIdentity;
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Delete game");
    dialog->setMinimumWidth(420);
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(24, 24, 24, 22);
    layout->setSpacing(16);
    auto *header = new QHBoxLayout;
    header->setSpacing(14);
    auto *art = label({}, "gameArt");
    art->setFixedSize(60, 60);
    art->setAlignment(Qt::AlignCenter);
    art->setPixmap(gameArt(game, 48));
    header->addWidget(art);
    auto *title = label("Delete " + gameName(game) + "?", "title");
    title->setWordWrap(true);
    header->addWidget(title, 1);
    layout->addLayout(header);
    auto *prompt = label(QString("This removes %1 from My Downloads on %2. Your local Game Library stays unchanged.")
                         .arg(game.filename, device->currentText()));
    prompt->setWordWrap(true);
    layout->addWidget(prompt);
    auto *backup = label(target == Physical ?
        "A recovery ZIP will be saved in your home folder and verified first. Keep USB connected until the operation finishes." :
        "A backup of the saved virtual console will replace the previous deletion backup for this profile.", "muted");
    backup->setWordWrap(true);
    layout->addWidget(backup);
    layout->addWidget(divider());
    auto *actions = new QHBoxLayout;
    actions->setSpacing(12);
    actions->addStretch();
    auto *cancel = button("Cancel");
    auto *confirm = button("Delete game", "danger");
    cancel->setDefault(true);
    confirm->setAutoDefault(false);
    actions->addWidget(cancel);
    actions->addWidget(confirm);
    layout->addLayout(actions);
    connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
    connect(confirm, &QPushButton::clicked, dialog, &QDialog::accept);
    connect(dialog, &QDialog::accepted, this, [this, game, target, identity] {
        if (busy() || !canInstall() || target != device->currentIndex() || identity != currentLibrary.deviceIdentity) {
            setInfoMessage("Connection changed. Refresh Downloads before deleting a game.");
            return;
        }
        deleteGame(game);
    });
    dialog->open();
}

void LibraryWindow::renderBrowser() {
    deleteButtons.clear();
    clearRows(browserRows);
    const auto count = currentLibrary.games.size();
    const bool saved = device->currentIndex() == Saved;
    browserSubtitle->setText(saved ? "Saved index  ·  Read only" :
        device->currentText() + "  ·  My Downloads → Games");
    pickerSubtitle->setText("From Game Library to " + device->currentText());
    browserCount->setText(currentLibrary.loaded ?
        QString("%1 %2").arg(count).arg(saved ? "entries" : "installed") : QString());
    const auto query = browserSearch->text().trimmed();
    int visible = 0;
    qint64 bytes = 0;
    for (const auto &game : currentLibrary.games) {
        bytes += game.bytes;
        if (!matches(game, query)) continue;
        QPushButton *remove = nullptr;
        if (canInstall() && !game.catalog.isEmpty()) {
            remove = button("Delete…", "danger");
            remove->setAccessibleName("Delete " + gameName(game) + " from device");
            remove->setEnabled(!busy());
            deleteButtons.append(remove);
            connect(remove, &QPushButton::clicked, this, [this, game] { confirmDeletion(game); });
        }
        auto *details = gameRow(browserRows, game, "Details", "", remove);
        connect(details, &QPushButton::clicked, this, [this, game] { showGameDetails(game); });
        ++visible;
    }
    if (!visible) {
        if (count) emptyState(browserRows, Icon::Search, "No matching games", "Try another title or filename.");
        else if (currentLibrary.loaded)
            emptyState(browserRows, Icon::Library, saved ? "No games in this index" : "No games installed",
                       canInstall() ? "Choose Install game to add a game from your library." : "This catalog is empty.");
        else if (virtualBusy || catalogBusy || infoBusy)
            emptyState(browserRows, Icon::Device, "Reading your console", currentLibrary.message);
        else
            emptyState(browserRows, Icon::Gamepad, saved ? "Open a saved index" : "Connect your console",
                       currentLibrary.message, "Go to Connection");
    }
    QString summary;
    if (currentLibrary.loaded) {
        summary = QString("%1 %2").arg(count).arg(count == 1 ? "game" : "games");
        if (bytes > 0) summary += "  ·  " + dataSize(bytes);
        if (!currentLibrary.message.trimmed().isEmpty()) summary += "  ·  " + currentLibrary.message.trimmed();
    } else {
        summary = device->currentIndex() == Saved ? "Saved catalog" : device->currentText();
    }
    browserFooter->setText(summary);
}

void LibraryWindow::reloadPackages() {
    packages.clear();
    for (const auto &path : packagePaths) {
        try {
            packages.append({inspectInstallGame(path), path});
        } catch (const std::exception &) {
            // The file may have moved since the last session.
        }
    }
}

void LibraryWindow::addPackages(const QStringList &paths) {
    int rejected = 0;
    QString lastError;
    for (const auto &path : paths) {
        const auto absolute = QFileInfo(path).absoluteFilePath();
        try {
            auto game = inspectInstallGame(absolute);
            auto it = std::find_if(packages.begin(), packages.end(),
                [&](const LocalPackage &entry) { return entry.path == absolute; });
            if (it == packages.end()) packages.append({game, absolute});
            else it->game = game;
            if (!packagePaths.contains(absolute)) packagePaths.append(absolute);
        } catch (const std::exception &error) {
            ++rejected;
            lastError = QString::fromUtf8(error.what());
        }
    }
    settings.setValue("packages", packagePaths);
    library.search->clear();
    picker.search->clear();
    renderPackages();
    updateActions();
    setInfoMessage(rejected == 0 ? QString() : rejected == 1 ? lastError :
        QString("%1 files were skipped. %2").arg(rejected).arg(lastError));
}

void LibraryWindow::renderPackages() {
    renderCatalog(library);
    renderCatalog(picker);
}

void LibraryWindow::renderCatalog(CatalogView &view) {
    clearRows(view.rows);
    view.actions.clear();
    const bool choosing = &view == &picker;
    int visible = 0;
    for (const auto &package : packages) {
        if (!matches(package.game, view.search->text().trimmed())) continue;
        const bool listed = canInstall() && std::any_of(currentLibrary.games.cbegin(), currentLibrary.games.cend(),
            [&](const Game &game) { return game.filename.compare(package.game.filename, Qt::CaseInsensitive) == 0; });
        const auto name = listed ? "Verify…" : canInstall() ? "Install…" : "Connect to install";
        auto *details = choosing ? nullptr : button("Details");
        if (details) connect(details, &QPushButton::clicked, this, [this, game = package.game] { showGameDetails(game); });
        auto *action = gameRow(view.rows, package.game, name, listed ? "" : "primary", details);
        action->setToolTip(package.path);
        action->setEnabled(!busy());
        connect(action, &QPushButton::clicked, this, [this, package, choosing] {
            installOrigin = choosing ? PickerPage : LibraryPage;
            if (canInstall()) {
                selectInstallGame(package.path);
            } else {
                queuedPackage = package.path;
                queuedTitle->setText("Connect to review the installation of " + gameName(package.game));
                selectPage(DevicePage);
            }
        });
        view.actions.append(action);
        ++visible;
    }
    if (!visible)
        emptyState(view.rows, packages.isEmpty() ? Icon::Folder : Icon::Search,
            packages.isEmpty() ? "Add your first game" : "No matching games",
            packages.isEmpty() ? "Add MBA files or open a folder to build your game library." :
                                 "Try another title or filename.");
    view.count->setText(QString("%1 local %2").arg(packages.size())
        .arg(packages.size() == 1 ? "game" : "games"));
}
