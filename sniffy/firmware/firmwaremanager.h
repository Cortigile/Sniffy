#ifndef FIRMWAREMANAGER_H
#define FIRMWAREMANAGER_H

#include <QObject>
#include <QThread>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QColor>
#include <QFile>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QDateTime>

#include "flasher/iflasher.h"
#include "auth/authenticator.h"
#include "firmwarecompatibility.h"

class FirmwareManager : public QObject
{
    Q_OBJECT
public:
    explicit FirmwareManager(Authenticator *auth, QObject *parent = nullptr);
    ~FirmwareManager();

    enum StatusMessageType {
        MsgInfo = 0,
        MsgError,
        MsgSuccess,
        MsgLoginRequired
    };
    Q_ENUM(StatusMessageType)

    void startUpdateProcess();
    // Flashes the unlicensed demo firmware (Scope + Signal generator). Needs no login.
    void startDemoUpdateProcess();
    void startMassErase();
    bool isFlashInProgress() const;

signals:
    void progressChanged(int value, int total);
    void statusMessage(const QString &msg, const QColor &color, int msgType = MsgInfo);
    void logMessage(const QString &msg);
    void operationStarted();
    void operationFinished(bool success);
    void firmwareFlashed();

private slots:
    // Flasher slots
    void onDeviceConnected(const QString &info);
    void onFlashProgress(int value, int total);
    void onFlashLog(const QString &msg);
    void onFlashFinished(bool success, const QString &msg);
    void onDeviceDisconnected();
    void onOperationStarted(const QString &operation);
    void onDeviceUIDAvailable(const QString &uidHex, const QString &mcu);
    void onDeviceUIDError(const QString &message);

    // Network slots
    void onFirmwareDownloadFinished(QNetworkReply *reply);

private:
    friend class DeviceMediatorTest;
    void startFlash(bool demo);
    void finishOperation(bool success);
    void failOperation(const QString &msg, int msgType = MsgError);
    QString cachedFirmwarePath(const QString &uidHex) const;
    QString cachedFirmwareMetadataPath(const QString &uidHex) const;
    bool loadCachedFirmwareManifest(const QString &uidHex, FirmwareCompatibility::ReleaseManifest *manifest) const;
    bool saveCachedFirmwareManifest(const QString &uidHex, const FirmwareCompatibility::ReleaseManifest &manifest) const;
    bool isManifestCompatible(const FirmwareCompatibility::ReleaseManifest &manifest, QString *message) const;
    bool validateFirmwareReplyHeaders(QNetworkReply *reply, const QString &expectedMcu, QString *message) const;
    void requestLatestFirmwareManifest(const QString &uidHex, const QString &mcu);
    void requestFirmwareBinary(const QString &uidHex, const QString &mcu);
    void requestDemoFirmwareManifest(const QString &mcu);
    void requestDemoFirmwareBinary(const QString &mcu);
    void handleDemoManifestReply(QNetworkReply *reply);
    void handleDemoBinaryReply(QNetworkReply *reply);

    IFlasher *m_flasher;
    QThread *m_flasherThread = nullptr;
    QNetworkAccessManager *m_networkManager;

    bool m_flashInProgress;
    bool m_finishingOperation = false;
    bool m_operationSucceeded = false;
    bool m_demoFlash = false;
    QString m_lastReadUidHex;
    QString m_lastReadMcu;
    FirmwareCompatibility::ReleaseManifest m_pendingManifest;

    enum OperationType {
        OpNone,
        OpFlash,
        OpErase
    };
    OperationType m_currentOperation = OpNone;
};

#endif // FIRMWAREMANAGER_H
