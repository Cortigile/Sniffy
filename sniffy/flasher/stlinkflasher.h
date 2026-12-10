#ifndef STLINKFLASHER_H
#define STLINKFLASHER_H

#include <QObject>
#include <QString>
#include <QThread>
#include <QMutex>

#include "iflasher.h"
#include "stlinkconnector.h"
#include "stlinkwriter.h"
#include "stlinkeraser.h"
#include "stlinkinspector.h"

class StLinkFlasher : public IFlasher
{
    Q_OBJECT
public:
    explicit StLinkFlasher(QObject *parent = nullptr);
    ~StLinkFlasher() override;

    bool isConnected() const override;

public slots:
    void connectDevice() override;
    void flashFirmware(const QString &filePath) override;
    void disconnectDevice() override;
    void stopAndCleanup() override; // thread-safe cleanup
    void readDeviceUID() override;  // Read 96-bit UID and emit signal
    void performMassErase() override; // Perform mass erase (with RDP regression if needed)
    QString getDetectedMcu() override; // Get detected MCU string (e.g. F303RE)

private:
    StLinkConnector m_connector;
    StLinkWriter m_writer;
    StLinkEraser m_eraser;
    StLinkInspector m_inspector;

    bool m_flashing; // true while a flash operation is in progress
    QMutex m_mutex;

    // Non-copyable
    StLinkFlasher(const StLinkFlasher&) = delete;
    StLinkFlasher& operator=(const StLinkFlasher&) = delete;
};

#endif // STLINKFLASHER_H
