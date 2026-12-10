#ifndef COMMS_H
#define COMMS_H

#include <QMutex>
#include "connectiontype.h"
#include "itransport.h"
#include "serialLine.h"
#include "devicescanner.h"
#include <memory>



class Comms : public ITransport
{
    Q_OBJECT

//#define DEBUG_COMMS

public:
    explicit Comms(QObject *parent = nullptr);
    ~Comms() override;
    quint64 close(bool restartScanner = true) override;
    void open(DeviceDescriptor device) override;
    bool getIsOpen() const override;
    void scanForDevices() override;
    QString serialNumberForPort(const QString &port) const override;

signals:
    void openLine(DeviceDescriptor desc);
    void closeLine(quint64 requestId);

private slots:
    void parseMessage(QByteArray message);
    void errorReceived(QByteArray error);
    void devicesScanned(QList<DeviceDescriptor> deviceList);

private:
    void finishCloseIfReady(quint64 requestId);
    std::unique_ptr<SerialLine> serial; // owned resource
    QThread *serialThread;              // Qt parented (this)
    DeviceScanner devScanner;           // QThread subclass member
    quint64 connectionRequest = 0;
    bool restartScannerOnClose = false;
    bool serialActivityEnabled = false;
    quint64 serialClosedRequest = 0;
    quint64 scannerPausedRequest = 0;
};

#endif // COMMS_H
