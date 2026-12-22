#include "protocolcodec.h"

QByteArray ProtocolCodec::encode(const QByteArray &module, const QByteArray &feature, const QByteArray &param)
{
    return module + ":" + feature + ":" + param + ";";
}

QByteArray ProtocolCodec::encode(const QByteArray &module, const QByteArray &feature, int param)
{
    const quint32 value = static_cast<quint32>(param);
    const char bytes[] = {
        static_cast<char>(value & 0xff),
        static_cast<char>((value >> 8) & 0xff),
        static_cast<char>((value >> 16) & 0xff),
        static_cast<char>((value >> 24) & 0xff)
    };
    return module + ":" + feature + " " + QByteArray(bytes, sizeof(bytes)) + ";";
}

QByteArray ProtocolCodec::encode(const QByteArray &module, const QByteArray &command)
{
    return module + ":" + command + ";";
}

QByteArray ProtocolCodec::frameDelimiter()
{
    return QByteArray::fromRawData("\xCA\xFE\xFA\xDE", 4);
}

bool ProtocolCodec::isLengthedBusReplyType(const QByteArray &type)
{
    static const QByteArray types[] = {"ACK_", "FAIL", "SCAN", "READ", "XFER",
                                       "STAT", "DATA", "FIRQ", "CFG_"};
    for (const QByteArray &known : types) {
        if (type == known)
            return true;
    }
    return false;
}

QList<QByteArray> ProtocolCodec::appendAndExtractFrames(QByteArray &buffer, const QByteArray &chunk, bool *lostFraming)
{
    if (lostFraming)
        *lostFraming = false;
    buffer.append(chunk);
    const QByteArray delimiter = frameDelimiter();
    QList<QByteArray> frames;

    for (;;) {
        if (buffer.startsWith("BUS_")) {
            if (buffer.size() < 8)
                break;
            if (isLengthedBusReplyType(buffer.mid(4, 4))) {
                if (buffer.size() < 12)
                    break;
                const auto *p = reinterpret_cast<const uchar *>(buffer.constData());
                const quint32 length = (quint32(p[8]) << 24) | (quint32(p[9]) << 16)
                                       | (quint32(p[10]) << 8) | quint32(p[11]);
                if (length <= quint32(busMaxReplyPayload)) {
                    const int frameSize = 12 + int(length);
                    if (buffer.size() < frameSize + delimiter.size())
                        break;
                    if (buffer.mid(frameSize, delimiter.size()) == delimiter) {
                        frames.append(buffer.left(frameSize));
                        buffer.remove(0, frameSize + delimiter.size());
                        continue;
                    }
                }
                if (lostFraming)
                    *lostFraming = true;
                buffer.clear();
                break;
            }
        }

        const int index = buffer.indexOf(delimiter);
        if (index < 0)
            break;
        if (index > 0)
            frames.append(buffer.left(index));
        buffer.remove(0, index + delimiter.size());
    }

    return frames;
}

QByteArray ProtocolCodec::encodeBusRequest(const QByteArray &body)
{
    const quint32 length = static_cast<quint32>(body.size());
    QByteArray frame("BUS_:");
    frame.append(static_cast<char>(length & 0xff));
    frame.append(static_cast<char>((length >> 8) & 0xff));
    frame.append(static_cast<char>((length >> 16) & 0xff));
    frame.append(static_cast<char>((length >> 24) & 0xff));
    frame.append(':');
    frame.append(body);
    frame.append(';');
    return frame;
}

QByteArray ProtocolCodec::encodeBusCommand(const QByteArray &command, quint8 bus, quint16 requestId,
                                           const QByteArray &args)
{
    QByteArray body = command.left(4);
    body.append(':');
    body.append(static_cast<char>(bus));
    body.append(static_cast<char>(requestId & 0xff));
    body.append(static_cast<char>((requestId >> 8) & 0xff));
    body.append(args);
    return encodeBusRequest(body);
}

QByteArray ProtocolCodec::busDiscoveryRequest()
{
    return encodeBusRequest(QByteArrayLiteral("CFG?"));
}

QByteArray ProtocolCodec::identificationRequest()
{
    return QByteArrayLiteral("IDN?;");
}

bool ProtocolCodec::isIdentificationComplete(const QByteArray &received)
{
    return received.size() > 4 && received.right(4) == frameDelimiter();
}

bool ProtocolCodec::parseIdentification(const QByteArray &received, QString *deviceName)
{
    if (received.length() <= 16 || received.left(4) != "SYST" || received.right(4) != frameDelimiter())
        return false;
    if (deviceName)
        *deviceName = QString::fromLatin1(received.mid(4, received.length() - 8));
    return true;
}
