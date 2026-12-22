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

    void encodesBusGoldenRequests()
    {
        QCOMPARE(ProtocolCodec::busDiscoveryRequest(),
                 QByteArray::fromHex("4255535F3A040000003A4346473F3B"));
        QCOMPARE(ProtocolCodec::encodeBusCommand("INIT", 1, 1, QByteArray::fromHex("01A08601001900")),
                 QByteArray::fromHex("4255535F3A0F0000003A494E49543A01010001A086010019003B"));
        QCOMPARE(ProtocolCodec::encodeBusCommand("WRIT", 1, 3, QByteArray::fromHex("4801010002003B3A")),
                 QByteArray::fromHex("4255535F3A100000003A575249543A0103004801010002003B3A3B"));
        QCOMPARE(ProtocolCodec::encodeBusCommand("XFER", 2, 4, QByteArray::fromHex("0004009F000000")),
                 QByteArray::fromHex("4255535F3A0F0000003A584645523A0204000004009F0000003B"));
        QCOMPARE(ProtocolCodec::encodeBusCommand("NEXT", 2, 7, QByteArray::fromHex("1000")),
                 QByteArray::fromHex("4255535F3A0A0000003A4E4558543A02070010003B"));
    }

    void extractsBusFramesByLength()
    {
        const QByteArray delimiter = ProtocolCodec::frameDelimiter();
        // XFER reply whose rx bytes contain the delimiter, ';' and "BUS_".
        const QByteArray payload = QByteArray::fromHex("020004000010") + delimiter + QByteArray(";BUS_") + QByteArray(7, '\0');
        QByteArray header("BUS_XFER");
        header.append(char(0)).append(char(0)).append(char(0)).append(char(payload.size()));
        const QByteArray reply = header + payload;
        const QByteArray legacy = QByteArray("SYSTinfo");
        const QByteArray denial = QByteArray("BUS_IACT");
        const QByteArray stream = legacy + delimiter + reply + delimiter + denial + delimiter;

        QByteArray buffer;
        QCOMPARE(ProtocolCodec::appendAndExtractFrames(buffer, stream),
                 QList<QByteArray>({legacy, reply, denial}));
        QVERIFY(buffer.isEmpty());

        QList<QByteArray> frames;
        for (char byte : stream)
            frames += ProtocolCodec::appendAndExtractFrames(buffer, QByteArray(1, byte));
        QCOMPARE(frames, QList<QByteArray>({legacy, reply, denial}));
        QVERIFY(buffer.isEmpty());
    }

    void extractsBusGoldenReplies()
    {
        const QByteArray read = QByteArray::fromHex("4255535F524541440000000B0100024801000F00021234");
        const QByteArray firq = QByteArray::fromHex("4255535F465249510000000D00000001010008001000000000");
        QByteArray buffer;
        const auto frames = ProtocolCodec::appendAndExtractFrames(
            buffer, read + ProtocolCodec::frameDelimiter() + firq + ProtocolCodec::frameDelimiter());
        QCOMPARE(frames, QList<QByteArray>({read, firq}));
        QVERIFY(buffer.isEmpty());
    }

    void lostBusFramingNeverDispatchesEmbeddedBytes()
    {
        const QByteArray delimiter = ProtocolCodec::frameDelimiter();
        const QByteArray body = delimiter + QByteArray("BUS_IACT") + delimiter;
        const QByteArray broken = QByteArray("BUS_DATA") + QByteArray::fromHex("00000010") + body;
        QByteArray buffer;
        bool lost = false;
        const auto frames = ProtocolCodec::appendAndExtractFrames(
            buffer, "SYSTok" + delimiter + broken + "oops" + delimiter, &lost);
        QCOMPARE(frames, QList<QByteArray>({QByteArray("SYSTok")}));
        QVERIFY(lost);
        QVERIFY(buffer.isEmpty());

        const QByteArray oversized = QByteArray("BUS_DATA") + QByteArray::fromHex("00001000") + QByteArray("x");
        lost = false;
        QVERIFY(ProtocolCodec::appendAndExtractFrames(buffer, oversized + body, &lost).isEmpty());
        QVERIFY(lost);
        QVERIFY(buffer.isEmpty());
    }

    void waitsForIncompleteBusFrame()
    {
        const QByteArray delimiter = ProtocolCodec::frameDelimiter();
        QByteArray buffer;
        // SCAN payload whose bytes contain the delimiter; the first chunk stops just before the last payload byte.
        const QByteArray partial = QByteArray("BUS_SCAN") + QByteArray::fromHex("00000008") + QByteArray::fromHex("010001") + delimiter;
        QVERIFY(ProtocolCodec::appendAndExtractFrames(buffer, partial).isEmpty());
        QCOMPARE(buffer, partial);
        const auto frames = ProtocolCodec::appendAndExtractFrames(buffer, QByteArray::fromHex("48") + delimiter);
        QCOMPARE(frames, QList<QByteArray>({partial + QByteArray::fromHex("48")}));
        QVERIFY(buffer.isEmpty());
    }
};

QTEST_APPLESS_MAIN(ProtocolCodecTest)
#include "protocolcodec_test.moc"
