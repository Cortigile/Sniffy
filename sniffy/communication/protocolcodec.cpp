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

QList<QByteArray> ProtocolCodec::appendAndExtractFrames(QByteArray &buffer, const QByteArray &chunk)
{
    buffer.append(chunk);
    const QByteArray delimiter = frameDelimiter();
    QList<QByteArray> frames;

    int index = buffer.indexOf(delimiter);
    while (index >= 0) {
        if (index > 0)
            frames.append(buffer.left(index));
        buffer.remove(0, index + delimiter.size());
        index = buffer.indexOf(delimiter);
    }

    return frames;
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
