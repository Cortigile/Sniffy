#ifndef PROTOCOLCODEC_H
#define PROTOCOLCODEC_H

#include <QByteArray>
#include <QList>
#include <QString>

class ProtocolCodec
{
public:
    static QByteArray encode(const QByteArray &module, const QByteArray &feature, const QByteArray &param);
    static QByteArray encode(const QByteArray &module, const QByteArray &feature, int param);
    static QByteArray encode(const QByteArray &module, const QByteArray &command);
    static QByteArray frameDelimiter();
    // Splits the stream into frames (delimiter removed). Lengthened Bus replies
    // ("BUS_" type[4] len:u32BE payload CAFEFADE) are extracted by length so payload
    // bytes equal to the delimiter never split them; everything else splits on the delimiter.
    // A lost binary boundary requires a fresh link, never a delimiter search inside the payload.
    static QList<QByteArray> appendAndExtractFrames(QByteArray &buffer, const QByteArray &chunk,
                                                   bool *lostFraming = nullptr);
    static constexpr int busFrameTimeoutMs = 1500;

    // Bus instrument requests: "BUS_:" body_len:u32LE ":" body ";".
    static constexpr int busMaxRequestBody = 512;
    static constexpr int busMaxReplyPayload = 1008;
    static QByteArray encodeBusRequest(const QByteArray &body);
    static QByteArray encodeBusCommand(const QByteArray &command, quint8 bus, quint16 requestId,
                                       const QByteArray &args = QByteArray());
    static QByteArray busDiscoveryRequest();
    static bool isLengthedBusReplyType(const QByteArray &type);

    // Device identification handshake shared by every transport: "IDN?;" -> "SYST<name>" + delimiter.
    static constexpr int serialBaudRate = 921600;
    static QByteArray identificationRequest();
    static bool isIdentificationComplete(const QByteArray &received);
    static bool parseIdentification(const QByteArray &received, QString *deviceName);
};

#endif // PROTOCOLCODEC_H
