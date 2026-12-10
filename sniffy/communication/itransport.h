#ifndef ITRANSPORT_H
#define ITRANSPORT_H

#include <QObject>

#include "devicedescriptor.h"

class ITransport : public QObject
{
    Q_OBJECT

public:
    explicit ITransport(QObject *parent = nullptr) : QObject(parent) {}
    ~ITransport() override = default;

    virtual quint64 close(bool restartScanner = true) = 0;
    virtual void open(DeviceDescriptor device) = 0;
    virtual bool getIsOpen() const = 0;
    virtual void scanForDevices() = 0;
    // USB serial number of the adapter behind `port`; used to find the same board again after
    // a firmware operation. Transports that cannot tell return an empty string.
    virtual QString serialNumberForPort(const QString &port) const { Q_UNUSED(port); return QString(); }

    void write(QByteArray module, QByteArray feature, QByteArray param);
    void write(QByteArray module, QByteArray feature, int param);
    void write(QByteArray module, QByteArray command);
    void write(QByteArray data);

signals:
    void dataWrite(const QByteArray &data);
    void newData(QByteArray message);
    void devicesScaned(QList<DeviceDescriptor> deviceList);
    void communicationError(QByteArray error);
    void connectionOpened(bool success);
    void connectionClosed(quint64 requestId);
};

#endif // ITRANSPORT_H
