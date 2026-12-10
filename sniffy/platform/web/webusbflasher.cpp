#include "webusbflasher.h"

#include <QByteArray>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

extern "C" {
int sniffy_stlink_supported();
void sniffy_stlink_init(char *staging, int stagingSize, void (*onEvent)(int, int, int));
void sniffy_stlink_connect();
void sniffy_stlink_read_uid();
void sniffy_stlink_flash(const char *data, int length);
void sniffy_stlink_erase();
void sniffy_stlink_disconnect();
}

namespace {

constexpr int kStagingSize = 8192;
char g_staging[kStagingSize];
WebUsbFlasher *g_instance = nullptr;

QString unsupportedMessage()
{
    return QObject::tr("Firmware flashing needs WebUSB. Open Sniffy in Chrome or Edge (HTTPS), or use the Sniffy desktop app.");
}

}

WebUsbFlasher::WebUsbFlasher(QObject *parent) : IFlasher(parent)
{
    g_instance = this;
    supported = sniffy_stlink_supported() != 0;
    if (supported)
        sniffy_stlink_init(g_staging, kStagingSize, &WebUsbFlasher::onEventCallback);
    else
        qWarning() << "WebUSB is not available in this browser; firmware flashing is disabled.";
}

WebUsbFlasher::~WebUsbFlasher()
{
    if (supported && (connected || busy))
        sniffy_stlink_disconnect();
    if (g_instance == this)
        g_instance = nullptr;
}

void WebUsbFlasher::failOperation(const QString &message)
{
    emit logMessage(message);
    emit operationFinished(false, message);
}

void WebUsbFlasher::connectDevice()
{
    if (!supported) {
        failOperation(unsupportedMessage());
        return;
    }
    if (busy) {
        emit logMessage(QStringLiteral("Flash in progress; ignoring connect request"));
        return;
    }
    if (connected) {
        emit deviceConnected(QStringLiteral("Already connected"));
        return;
    }
    // Starts the browser's device chooser when no ST-Link has been authorised yet, so this must run
    // directly from the user's click.
    sniffy_stlink_connect();
}

void WebUsbFlasher::readDeviceUID()
{
    if (!connected) {
        emit deviceUIDError(QStringLiteral("Device not connected"));
        return;
    }
    sniffy_stlink_read_uid();
}

void WebUsbFlasher::flashFirmware(const QString &filePath)
{
    if (!connected) {
        emit operationFinished(false, QStringLiteral("Device not connected"));
        return;
    }

    emit operationStarted(QStringLiteral("Flashing"));
    emit logMessage(QStringLiteral("Flashing file: ") + QFileInfo(filePath).fileName());

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        emit operationFinished(false, QStringLiteral("Could not open firmware file"));
        return;
    }
    const QByteArray data = file.readAll();
    file.close();
    if (data.isEmpty()) {
        emit operationFinished(false, QStringLiteral("Firmware file is empty"));
        return;
    }

    busy = true;
    sniffy_stlink_flash(data.constData(), int(data.size()));
}

void WebUsbFlasher::performMassErase()
{
    if (!connected) {
        emit operationFinished(false, QStringLiteral("Device not connected"));
        return;
    }
    emit operationStarted(QStringLiteral("Mass Erase"));
    emit logMessage(QStringLiteral("Starting Mass Erase..."));
    busy = true;
    sniffy_stlink_erase();
}

void WebUsbFlasher::disconnectDevice()
{
    if (!supported || (!connected && !busy)) {
        // Nothing is open; still report completion so the caller's state machine finishes.
        QTimer::singleShot(0, this, [this] { emit deviceDisconnected(); });
        return;
    }
    sniffy_stlink_disconnect();
}

void WebUsbFlasher::stopAndCleanup()
{
    disconnectDevice();
}

void WebUsbFlasher::handleEvent(int type, int a, int b)
{
    switch (type) {
    case EventLog:
        emit logMessage(QString::fromUtf8(g_staging, a));
        break;
    case EventProgress:
        emit progressChanged(a, b);
        break;
    case EventConnected:
        connected = true;
        emit deviceConnected(QString::fromUtf8(g_staging, a));
        break;
    case EventConnectFailed:
        connected = false;
        failOperation(QString::fromUtf8(g_staging, a));
        break;
    case EventUid: {
        const QString payload = QString::fromUtf8(g_staging, a);
        const int split = payload.indexOf(QLatin1Char('\n'));
        detectedMcu = split >= 0 ? payload.mid(split + 1) : QString();
        emit logMessage(QStringLiteral("MCU: ") + detectedMcu);
        emit deviceUIDAvailable(split >= 0 ? payload.left(split) : payload, detectedMcu);
        break;
    }
    case EventUidError:
        emit deviceUIDError(QString::fromUtf8(g_staging, b > 0 ? b : a));
        break;
    case EventFinished:
        busy = false;
        emit operationFinished(a != 0, QString::fromUtf8(g_staging, b));
        break;
    case EventDisconnected:
        connected = false;
        busy = false;
        emit deviceDisconnected();
        break;
    default:
        break;
    }
}

void WebUsbFlasher::onEventCallback(int type, int a, int b)
{
    if (g_instance)
        g_instance->handleEvent(type, a, b);
}
