#pragma once

#include "mailbox.h"
#include <QObject>
#include <QProcess>
#include <QLockFile>
#include <memory>

class VirtualConsole final : public QObject {
    Q_OBJECT
public:
    explicit VirtualConsole(QObject *parent = nullptr);
    ~VirtualConsole() override;
    static bool isFirmwareFolder(const QString &path);
    void start(const QString &emulator, const QString &firmware,
               const QStringList &extraArguments = {}, const QString &profileDirectory = {});
    void stop();
    void attach();
    void detach(bool returningToPlay = true);
    void installGame(const InstallPlan &plan);
    QString deleteGame(const Game &game);
    Library downloads();
    StorageInfo storageInfo();
    SectorTransfer sectorTransfer();
    bool running() const;
    bool attached() const { return connected; }

signals:
    void cableLost();
    void exited(const QString &message);
    void installRetrying();
    void cableReconnected();

private:
    QProcess process;
    std::unique_ptr<QLockFile> profileLock;
    bool connected = false;
    bool restarting = false;
    bool installedSinceBoot = false;
    bool waitingForReply = false;
    QString logPath;
    QByteArray errorTail;
    void logEvent(const QString &event) const;
    void startProcess();
    void retryInstall(const InstallPlan &plan);
    QByteArray waitForReply(int timeoutMs);
    QByteArray command(const QByteArray &request, int timeoutMs = 8000);
    QByteArray transfer(quint32 lba, int blocks, const QByteArray &output);
    void uploadFile(const QByteArray &devicePath, const QByteArray &data);
};
