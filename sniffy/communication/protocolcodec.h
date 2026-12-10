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
    static QList<QByteArray> appendAndExtractFrames(QByteArray &buffer, const QByteArray &chunk);

    // Device identification handshake shared by every transport: "IDN?;" -> "SYST<name>" + delimiter.
    static constexpr int serialBaudRate = 921600;
    static QByteArray identificationRequest();
    static bool isIdentificationComplete(const QByteArray &received);
    static bool parseIdentification(const QByteArray &received, QString *deviceName);
};

#endif // PROTOCOLCODEC_H
