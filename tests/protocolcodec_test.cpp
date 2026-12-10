#include <QtTest>

#include "communication/protocolcodec.h"

class ProtocolCodecTest : public QObject
{
    Q_OBJECT

private slots:
    void encodesCommands()
    {
        QCOMPARE(ProtocolCodec::encode("SYST", "INFO", "value"), QByteArray("SYST:INFO:value;"));
        QCOMPARE(ProtocolCodec::encode("SYST", "IDN?"), QByteArray("SYST:IDN?;"));
        QCOMPARE(ProtocolCodec::encode("SYST", "RATE", 0x12345678),
                 QByteArray("SYST:RATE \x78\x56\x34\x12;", 15));
    }

    void extractsCompleteFrames()
    {
        QByteArray buffer;
        const QByteArray delimiter = ProtocolCodec::frameDelimiter();
        const auto frames = ProtocolCodec::appendAndExtractFrames(
            buffer, QByteArray("first") + delimiter + delimiter + QByteArray("second") + delimiter);

        QCOMPARE(frames, QList<QByteArray>({QByteArray("first"), QByteArray("second")}));
        QVERIFY(buffer.isEmpty());
    }

    void retainsPartialFrameAcrossChunks()
    {
        QByteArray buffer;
        const QByteArray delimiter = ProtocolCodec::frameDelimiter();

        QCOMPARE(ProtocolCodec::appendAndExtractFrames(buffer, QByteArray("partial") + delimiter.left(2)).size(), 0);
        QCOMPARE(buffer, QByteArray("partial") + delimiter.left(2));

        const auto frames = ProtocolCodec::appendAndExtractFrames(buffer, delimiter.mid(2) + QByteArray("next") + delimiter);
        QCOMPARE(frames, QList<QByteArray>({QByteArray("partial"), QByteArray("next")}));
        QVERIFY(buffer.isEmpty());
    }

    void parsesIdentificationResponses()
    {
        const QByteArray delimiter = ProtocolCodec::frameDelimiter();
        const QByteArray valid = QByteArray("SYSTNucleo-F303RE-Sniffy") + delimiter;
        QString name;

        QCOMPARE(ProtocolCodec::identificationRequest(), QByteArray("IDN?;"));
        QVERIFY(ProtocolCodec::isIdentificationComplete(valid));
        QVERIFY(!ProtocolCodec::isIdentificationComplete(valid.left(valid.size() - 1)));
        QVERIFY(ProtocolCodec::parseIdentification(valid, &name));
        QCOMPARE(name, QStringLiteral("Nucleo-F303RE-Sniffy"));

        QVERIFY(!ProtocolCodec::parseIdentification(QByteArray("SYSTshort") + delimiter, &name));
        QVERIFY(!ProtocolCodec::parseIdentification(QByteArray("XXXXNucleo-F303RE-Sniffy") + delimiter, &name));
        QVERIFY(!ProtocolCodec::parseIdentification(QByteArray("SYSTNucleo-F303RE-Sniffy"), &name));
    }
};

QTEST_APPLESS_MAIN(ProtocolCodecTest)
#include "protocolcodec_test.moc"
