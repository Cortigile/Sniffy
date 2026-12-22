#ifndef DEVICE_H
#define DEVICE_H

#include "communication/itransport.h"
#include "communication/commands.h"
#include "settingsdialog.h"
#include "modules/device/device.h"
#include "modules/scope/scope.h"
#include "modules/counter/counter.h"
#include "modules/voltmeter/voltmeter.h"
#include "modules/syncpwm/syncpwm.h"
#include "modules/arbgenerator/arbgenerator.h"
#include "modules/patterngenerator/patterngenerator.h"
#include "modules/voltagesource/voltagesource.h"
#include "modules/template/templatemodule.h"
#include "modules/resourcemanager.h"
#include "modules/frequencyanalysis/frequencyanalysis.h"
#include "modules/bus/busmodule.h"

// Forward declaration to avoid including the header here
class Authenticator;


class DeviceMediator : public QObject
{
    Q_OBJECT
public:
    explicit DeviceMediator(Authenticator *authenticator, QObject *parent = nullptr, ITransport *transport = nullptr);
    ~DeviceMediator();
    QList<QSharedPointer<AbstractModule>> createModulesList();
    QList<QSharedPointer<AbstractModule>> getModulesList();   
    void ShowDeviceModule();
    bool getIsConnected() const;
    bool getIsDemoMode() const;
    // True when the connected board runs the unlicensed demo firmware (reported through SYST:CONF).
    bool getIsDemoFirmware() const;
    QString getDeviceName();
    QString getMcuId();

    ResourceSet getResourcesInUse() const;
    void setResourcesInUse(ResourceSet res);
    void disableModules();
    void closeModules();
    ITransport *getComms() const { return communication; }

    // Accessors used by AgentBridge for device selection RPCs
    QList<DeviceDescriptor> getDeviceList() const { return deviceList; }
    void setDeviceList(const QList<DeviceDescriptor> &list) { deviceList = list; }
    Device *getDevice() const { return device; }
    BusModule *getBusModule() const { return busModule; }

signals:
    void loadLayoutUponOpen(QString Devicename);
    void saveLayoutUponExit(void);
    void popupMessageRequested(const QString &message);
    void firmwareOperationReady();

private:
    friend class DeviceMediatorTest;
    void wireRemainingModules();
    quint64 shutdownConnection(bool restartScanner);
    void requestDeviceSpecification();
    void beginTokenAuthentication();
    void refreshDeviceToken();
    void chooseFirstToken();
    void onRenewalDeadline();
    void onAuthenticationSucceeded(const QDateTime &, const QByteArray &, bool);
    void onAuthenticationFailed(const QString &code, const QString &message);
    void applyPendingGrant();
    void failDeviceOpen(const QString &message);
    void openDemoFirmware();

    QList<DeviceDescriptor> deviceList;
    QList<QSharedPointer<AbstractModule>> modules;
    Device *device;  
    FrequencyAnalysisModule *frequencyAnalysis = nullptr;
    BusModule *busModule = nullptr;

    ITransport *communication;

    bool isConnected = false;
    bool isDemoMode = false;
    bool isDemoFirmware = false;
    int currentDeviceIndex = -1;

    // Manager handling legacy resources + GPIO masks aggregation and conflicts
    ResourceManager resourceManager;

    // Shared async authenticator (runs in GUI thread, non-blocking)
    Authenticator *authenticator = nullptr;

    QDateTime lastTokenRefresh;
    QString lastRefreshAccount;
    QString lastRefreshMcu;
    QTimer *renewalWaitTimer = nullptr;
    bool waitingForRenewal = false;
    bool firstTokenChosen = false;
    bool pendingGrantApplication = false;
    CustomSettings::LicenseTier sentTier = CustomSettings::LicenseTier::Unknown;
    QString tokenAccount;
    QString grantReopenAccount;
    QString grantReopenMcu;

    // Deterministic authentication: wait for FW token ACK before wiring modules
    bool waitingForTokenAck = false;
    QTimer *tokenAckTimer = nullptr;
    bool waitingForDeviceSpecification = false;
    bool waitingForAuthRecovery = false;
    QTimer *deviceSpecificationTimer = nullptr;
    quint64 connectionGeneration = 0;
    quint64 pendingReconnectRequest = 0;
    QString pendingDevName;      // device name saved while waiting for ACK
    int     pendingDeviceIndex = -1; // device index saved while waiting for ACK

    // Auto-connect when exactly one device is found.
    // true at startup and after user clicks Scan; false after manual disconnect
    // (so the user isn't immediately reconnected to the device they just left).
    bool autoConnectOnSingleDevice = true;
    bool remainingModulesWired = false;
    bool firmwareOperationPending = false;
    quint64 pendingFirmwareCloseRequest = 0;
    DeviceDescriptor firmwareTarget;
    QString firmwareTargetSerial;
    bool hasFirmwareTarget = false;
    bool reconnectFirmwareTarget = false;

private slots:
    void parseData(QByteArray data);
    void newDeviceList(QList<DeviceDescriptor> deviceList);
    void handleError(QByteArray error);
    void ScanDevices();
    void openDevice(int deviceIndex);
    quint64 disconnectDevice(bool restartScanner = true);
    void blockConflictingModulesCallback(QString moduleName, int resources);
    void releaseConflictingModulesCallback(QString moduleName, int resources);
    void onDeviceSpecificationReady();
    void finalizeDeviceOpen(int deviceIndex, QString devName);
    void onConnectionOpened(bool success);
    void onConnectionClosed(quint64 requestId);
    void onTokenAckTimeout();
    void onDeviceSpecificationTimeout();

public slots:
    void prepareFirmwareOperation();
    void finishFirmwareOperation(bool success, bool flashed);
    void close();
    void closeApp();
    void reopenDeviceAfterLogin();
};

#endif // DEVICE_H
