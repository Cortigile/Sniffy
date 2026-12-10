#ifndef IFLASHER_H
#define IFLASHER_H

#include <QObject>
#include <QString>

// Firmware programming backend. The native app implements it with ST-Link over libusb;
// the browser build provides a different backend (or an "unavailable" stub).
class IFlasher : public QObject
{
    Q_OBJECT
public:
    explicit IFlasher(QObject *parent = nullptr) : QObject(parent) {}
    ~IFlasher() override = default;

    virtual bool isConnected() const = 0;
    // Blocking backends (libusb) must run off the GUI thread; event-driven ones must not.
    virtual bool requiresWorkerThread() const { return true; }

public slots:
    virtual void connectDevice() = 0;
    virtual void flashFirmware(const QString &filePath) = 0;
    virtual void disconnectDevice() = 0;
    virtual void stopAndCleanup() = 0;
    virtual void readDeviceUID() = 0;
    virtual void performMassErase() = 0;
    virtual QString getDetectedMcu() = 0;

signals:
    void logMessage(const QString &msg);
    void progressChanged(int value, int total);
    void operationStarted(const QString &operation);
    void operationFinished(bool success, const QString &message);
    void deviceConnected(const QString &info);
    void deviceDisconnected();
    void deviceUIDAvailable(const QString &uidHex, const QString &mcu);
    void deviceUIDError(const QString &message);
};

#endif // IFLASHER_H
