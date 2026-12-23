#pragma once

#include "connector.h"
#include "virtualconsole.h"
#include <QFutureWatcher>
#include <QMainWindow>
#include <QSettings>
#include <QThread>

class QCheckBox;
class QComboBox;
class QDir;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

namespace appearance { enum class Icon; }

class LibraryWindow final : public QMainWindow {
public:
    LibraryWindow(QString emulator, QString firmware);
    ~LibraryWindow() override;
    void openIndex(const QString &path);

private:
    enum Device { Virtual, Physical, Saved };
    enum Page { DevicePage, BrowserPage, LibraryPage, SettingsPage, PickerPage, TaskPage };
    using Operation = std::function<Library(VirtualConsole &)>;
    using Icon = appearance::Icon;
    struct LocalPackage { Game game; QString path; };

    static QDir defaultFileDirectory();
    void chooseFolder(const QString &title, const QString &initial,
                      const std::function<void(const QString &)> &useFolder);

    void selectInstallGame(const QString &path);
    void confirmGameInstall(const InstallPreview &result);
    void commitGameInstall();
    void confirmDeletion(const Game &game);
    void deleteGame(const Game &game);
    void checkPhysicalConnection();
    void setInfoMessage(const QString &message);
    void loadPhysicalDownloads();
    void clearConnectionInfo();
    static Library disconnected();
    void showDevice();
    void operate(const QString &message, Operation operation, bool readStorage = false);
    void updateActions();
    bool busy() const;
    bool canInstall() const;
    void showResult(const Library &result);

    QVBoxLayout *newPage();
    void emptyState(QVBoxLayout *rows, Icon icon, const QString &title, const QString &hint,
                    const QString &action = {});
    void buildUi();
    void buildBrowser();
    struct CatalogView {
        QLineEdit *search;
        QVBoxLayout *rows;
        QLabel *count;
        QList<QPushButton *> actions;
    };
    void buildCatalog(CatalogView &view);
    void renderCatalog(CatalogView &view);
    void afterRead();
    void returnFromInstall();
    void buildDevice();
    void buildSettings();
    void buildTask();
    void applyTheme(bool purple);
    void selectPage(Page page);
    void showTask(const QString &title, const QString &game, const QString &message, bool progress);
    void finishInstall(bool complete, const QString &message);
    void showStorage(const StorageInfo &storage);
    void showGameDetails(const Game &game);
    void renderBrowser();
    void reloadPackages();
    void addPackages(const QStringList &paths);
    void renderPackages();

    QSettings settings{QSettings::defaultFormat(), QSettings::UserScope, "mobi2dev", "mobi2dev"};
    QStackedWidget *workspacePages;
    QList<QPushButton *> nav;
    QList<QPushButton *> themeButtons;
    CatalogView library, picker;
    Page installOrigin = LibraryPage;
    bool openAfterRead = false;
    QString queuedPackage;
    QWidget *queuedRow;
    QLabel *queuedTitle;
    QLabel *browserSubtitle;
    QLabel *pickerSubtitle;
    QPushButton *browseDevice;
    QPushButton *chooseGame;
    QLabel *deviceBadge;
    QLabel *railDot;
    QLabel *railStatus;
    QLabel *firmwarePath;
    QWidget *firmwareRow;
    QLabel *deviceInstructions;
    QLabel *deviceSource;
    QWidget *recoveryPanel;
    QProgressBar *storageGauge;
    QLineEdit *browserSearch;
    QVBoxLayout *browserRows;
    QList<QPushButton *> deleteButtons;
    QLabel *browserCount;
    QLabel *browserFooter;
    QPushButton *browserRefresh;
    QPushButton *browserDisconnect;
    QLabel *taskIcon;
    QLabel *taskTitle;
    QLabel *taskGame;
    QLabel *taskMessage;
    QCheckBox *taskBackup;
    QLabel *taskBackupHint;
    QProgressBar *taskProgress;
    QPushButton *taskConfirm;
    QPushButton *taskCancel;
    QPushButton *taskBack;
    QPushButton *taskBrowser;
    std::optional<InstallPlan> pendingInstall;
    std::optional<PartialInstall> pendingCleanup;
    Library currentLibrary;
    QStringList packagePaths;
    QList<LocalPackage> packages;
    bool physicalReady = false;

    const QString emulator;
    QString firmware;
    QString savedIndex;
    QWidget *storagePanel;
    QList<QLabel *> storageValues;
    QLabel *infoMessage;
    quint64 storageIdentity = 0;
    QComboBox *device;
    QPushButton *configure;
    QPushButton *power;
    QPushButton *cable;
    QPushButton *open;
    QPushButton *initializeConnection;
    QPushButton *backupDownloads;
    QPushButton *restoreDownloads;
    QLabel *connectionStatus;
    QThread worker;
    VirtualConsole *console;
    bool running = false;
    bool connected = false;
    bool virtualBusy = false;
    bool catalogBusy = false;
    bool infoBusy = false;
    bool archiveBusy = false;
    bool restoring = false;
    bool installing = false;
    bool cleaning = false;
    bool deleting = false;
    QString installFile;
    QString restoreArchive;
    QFutureWatcher<BackupResult> archiveWatcher;
    QFutureWatcher<InstallPreview> installPreviewWatcher;
    QFutureWatcher<RestorePreview> restorePreviewWatcher;
    QFutureWatcher<Library> watcher;
    QFutureWatcher<DeviceInfo> infoWatcher;
};
