#ifndef WEBTRANSPORT_H
#define WEBTRANSPORT_H

#include "communication/itransport.h"

#include <QByteArray>
#include <QTimer>

// ITransport backed by the browser's Web Serial API (see webserial.js).
// Same contract as the native Comms: request ids are monotonic and connectionClosed is only
// emitted for the most recent close() request.
class WebTransport : public ITransport
{
    Q_OBJECT
public:
    explicit WebTransport(QObject *parent = nullptr);
    ~WebTransport() override;

    quint64 close(bool restartScanner = true) override;
    void open(DeviceDescriptor device) override;
    bool getIsOpen() const override { return isOpen; }
    void scanForDevices() override;

private:
    static void onDataCallback(int length);
    static void onOpenedCallback(int success);
    static void onClosedCallback();
    static void onErrorCallback();
    static void onScanPortCallback(int portIndex, int length);
    static void onScanDoneCallback();

    void handleData(int length);
    void handleOpened(bool success);
    void handleClosed();
    void handleError();
    void handleScanPort(int portIndex, int length);
    void handleScanDone();
    void writeToBrowser(const QByteArray &data);
    void startScan(bool requestPermission);

    QByteArray rxBuffer;
    QTimer busFrameTimer;
    QList<DeviceDescriptor> scanResults;
    quint64 connectionRequest = 0;
    quint64 pendingCloseRequest = 0;
    bool activityEnabled = false;
    bool isOpen = false;
    bool supported = false;
    bool scanInProgress = false;
};

#endif // WEBTRANSPORT_H
