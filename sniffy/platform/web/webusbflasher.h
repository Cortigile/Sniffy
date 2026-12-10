#ifndef WEBUSBFLASHER_H
#define WEBUSBFLASHER_H

#include "flasher/iflasher.h"

// Firmware programming through WebUSB (Chromium). The ST-Link protocol and flash algorithms are
// implemented in JavaScript (platform/web/webstlink.js, bridged by webusbflasher.js); this class
// adapts them to IFlasher. Everything is event driven on the GUI thread, so no worker thread.
class WebUsbFlasher : public IFlasher
{
    Q_OBJECT
public:
    explicit WebUsbFlasher(QObject *parent = nullptr);
    ~WebUsbFlasher() override;

    bool isConnected() const override { return connected; }
    bool requiresWorkerThread() const override { return false; }

public slots:
    void connectDevice() override;
    void flashFirmware(const QString &filePath) override;
    void disconnectDevice() override;
    void stopAndCleanup() override;
    void readDeviceUID() override;
    void performMassErase() override;
    QString getDetectedMcu() override { return detectedMcu; }

private:
    enum EventType {
        EventLog = 0,
        EventProgress = 1,
        EventConnected = 2,
        EventConnectFailed = 3,
        EventUid = 4,
        EventUidError = 5,
        EventFinished = 6,
        EventDisconnected = 7
    };

    static void onEventCallback(int type, int a, int b);
    void handleEvent(int type, int a, int b);
    void failOperation(const QString &message);

    bool supported = false;
    bool connected = false;
    bool busy = false;
    QString detectedMcu;
};

#endif // WEBUSBFLASHER_H
