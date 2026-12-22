#include "webtransport.h"

#include "communication/protocolcodec.h"

#include <QDebug>
#include <QTimer>

extern "C" {
int sniffy_serial_supported();
void sniffy_serial_init(unsigned char *staging, int stagingSize,
                        void (*onData)(int), void (*onOpened)(int), void (*onClosed)(),
                        void (*onError)(), void (*onScanPort)(int, int), void (*onScanDone)());
void sniffy_serial_scan(int requestPermission, int baud, const char *idn, int idnLen,
                        const char *delimiter, int delimiterLen);
void sniffy_serial_open(int index, int baud, int bufferSize);
void sniffy_serial_close();
void sniffy_serial_write(const char *data, int length);
}

namespace {

constexpr int kStagingSize = 64 * 1024;
// Web Serial's receive buffer. One full scope burst at 921600 baud must fit while the main
// thread is busy rendering (browser default is only 255 bytes).
constexpr int kBrowserBufferSize = 64 * 1024;
const char kPortPrefix[] = "web:";

unsigned char g_staging[kStagingSize];
WebTransport *g_instance = nullptr;

}

WebTransport::WebTransport(QObject *parent) : ITransport(parent)
{
    g_instance = this;
    supported = sniffy_serial_supported() != 0;
    rxBuffer.reserve(8192);

    if (!supported) {
        qWarning() << "Web Serial is not available in this browser (use Chrome or Edge over HTTPS/localhost).";
        return;
    }

    sniffy_serial_init(g_staging, kStagingSize, &WebTransport::onDataCallback,
                       &WebTransport::onOpenedCallback, &WebTransport::onClosedCallback,
                       &WebTransport::onErrorCallback, &WebTransport::onScanPortCallback,
                       &WebTransport::onScanDoneCallback);

    connect(this, &ITransport::dataWrite, this, &WebTransport::writeToBrowser);
    busFrameTimer.setSingleShot(true);
    connect(&busFrameTimer, &QTimer::timeout, this, &WebTransport::handleError);

    // Ports the user already granted show up without another prompt, like auto-detect on desktop.
    QTimer::singleShot(0, this, [this] { startScan(false); });
}

WebTransport::~WebTransport()
{
    if (isOpen && supported)
        sniffy_serial_close();
    if (g_instance == this)
        g_instance = nullptr;
}

void WebTransport::open(DeviceDescriptor device)
{
    if (device.connType != Connection::SERIAL || !device.port.startsWith(QLatin1String(kPortPrefix)))
        return;

    ++connectionRequest;
    activityEnabled = true;
    busFrameTimer.stop();
    rxBuffer.clear();
    const int index = device.port.mid(int(sizeof(kPortPrefix)) - 1).toInt();
    sniffy_serial_open(index, device.speed > 0 ? device.speed : ProtocolCodec::serialBaudRate, kBrowserBufferSize);
}

quint64 WebTransport::close(bool restartScanner)
{
    const quint64 requestId = ++connectionRequest;
    pendingCloseRequest = requestId;
    activityEnabled = false;
    busFrameTimer.stop();
    isOpen = false;
    Q_UNUSED(restartScanner); // granted ports are only re-probed on an explicit scan
    if (supported) {
        sniffy_serial_close();
    } else {
        QTimer::singleShot(0, this, [this] { handleClosed(); });
    }
    return requestId;
}

// An explicit scan comes from a button click, which gives the browser the user gesture it needs
// to show the port chooser.
void WebTransport::scanForDevices()
{
    startScan(true);
}

void WebTransport::startScan(bool requestPermission)
{
    if (!supported) {
        QTimer::singleShot(0, this, [this] { emit devicesScaned(QList<DeviceDescriptor>()); });
        return;
    }
    if (scanInProgress)
        return;
    scanInProgress = true;
    scanResults.clear();

    const QByteArray idn = ProtocolCodec::identificationRequest();
    const QByteArray delimiter = ProtocolCodec::frameDelimiter();
    sniffy_serial_scan(requestPermission ? 1 : 0, ProtocolCodec::serialBaudRate,
                       idn.constData(), int(idn.size()), delimiter.constData(), int(delimiter.size()));
}

void WebTransport::writeToBrowser(const QByteArray &data)
{
    if (isOpen)
        sniffy_serial_write(data.constData(), int(data.size()));
    else
        qWarning() << "Web Serial port is closed; dropping" << data.size() << "bytes";
}

void WebTransport::handleOpened(bool success)
{
    isOpen = success;
    if (activityEnabled)
        emit connectionOpened(success);
}

void WebTransport::handleClosed()
{
    isOpen = false;
    if (pendingCloseRequest != 0 && pendingCloseRequest == connectionRequest) {
        const quint64 requestId = pendingCloseRequest;
        pendingCloseRequest = 0;
        emit connectionClosed(requestId);
    }
}

void WebTransport::handleData(int length)
{
    if (!activityEnabled)
        return;
    bool lostFraming;
    const auto frames = ProtocolCodec::appendAndExtractFrames(
        rxBuffer, QByteArray(reinterpret_cast<const char *>(g_staging), length), &lostFraming);
    if (rxBuffer.startsWith("BUS_"))
        busFrameTimer.start(ProtocolCodec::busFrameTimeoutMs);
    else
        busFrameTimer.stop();
    for (const QByteArray &frame : frames) {
        if (!activityEnabled)
            break;
        emit newData(frame);
    }
    if (lostFraming)
        handleError();
}

void WebTransport::handleError()
{
    if (!activityEnabled)
        return;
    const quint64 requestId = connectionRequest;
    emit communicationError("SerialLine Error");
    if (requestId == connectionRequest)
        close();
}

void WebTransport::handleScanPort(int portIndex, int length)
{
    const QByteArray response(reinterpret_cast<const char *>(g_staging), length);
    QString deviceName;
    if (!ProtocolCodec::parseIdentification(response, &deviceName))
        return;

    DeviceDescriptor desc;
    desc.deviceName = deviceName;
    desc.port = QString::fromLatin1(kPortPrefix) + QString::number(portIndex);
    desc.speed = ProtocolCodec::serialBaudRate;
    desc.connType = Connection::SERIAL;
    desc.index = scanResults.size();
    scanResults.append(desc);
}

void WebTransport::handleScanDone()
{
    scanInProgress = false;
    emit devicesScaned(scanResults);
}

void WebTransport::onDataCallback(int length) { if (g_instance) g_instance->handleData(length); }
void WebTransport::onOpenedCallback(int success) { if (g_instance) g_instance->handleOpened(success != 0); }
void WebTransport::onClosedCallback() { if (g_instance) g_instance->handleClosed(); }
void WebTransport::onErrorCallback() { if (g_instance) g_instance->handleError(); }
void WebTransport::onScanPortCallback(int portIndex, int length) { if (g_instance) g_instance->handleScanPort(portIndex, length); }
void WebTransport::onScanDoneCallback() { if (g_instance) g_instance->handleScanDone(); }
