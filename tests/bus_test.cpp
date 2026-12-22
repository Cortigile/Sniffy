#include <QtTest>

#include "bus_test_frames.h"
#include "communication/protocolcodec.h"
#include "modules/bus/buscontroller.h"
#include "modules/bus/busrecordmodel.h"

using namespace BusTestFrames;
using Access = BusController::Access;
using OpState = BusController::OpState;

namespace {

QByteArray fromHex(const char *text)
{
    return QByteArray::fromHex(QByteArray(text).replace(' ', ""));
}

// Contract section 9 replies: strip "BUS_" and the CA FE FA DE delimiter like the mediator/codec do.
QByteArray golden(const char *text)
{
    QByteArray bytes = fromHex(text);
    return bytes.mid(4, bytes.size() - 8);
}

QByteArray i2cSniffData(quint16 id, quint32 seq, quint64 timeUs, const QByteArray &bytes)
{
    Writer record;
    const int ackBytes = (bytes.size() + 7) / 8;
    record.u16(quint16(18 + 4 + 1 + 1 + 2 + bytes.size() + ackBytes + 4))
        .u8(3).u8(0).u16(BusWire::FlagStart | BusWire::FlagEnd | BusWire::FlagHasAddr)
        .u32(seq).u64(timeUs);
    record.u32(seq).u8(0).u8(0).u16(quint16(bytes.size())).raw(bytes);
    for (int i = 0; i < ackBytes; ++i)
        record.u8(0xFF);
    record.u32(120);
    Writer w;
    w.u32(1).u16(1).u16(0).u16(16).u32(0).u32(0).u32(0).u32(0).raw(record.bytes);
    return reply("DATA", 1, id, w.bytes);
}

class Harness
{
public:
    BusController controller;
    QList<QByteArray> writes;
    QList<QPair<quint8, BusWire::Owned>> gateCalls;
    QString gateAnswer;

    Harness()
    {
        controller.setSender([this](const QByteArray &frame) { writes.append(frame); });
        controller.setResourceGate([this](quint8 bus, const BusWire::Owned &candidate) {
            gateCalls.append({bus, candidate});
            return gateAnswer;
        });
    }

    QList<Request> requests() const
    {
        QList<Request> out;
        for (const QByteArray &frame : writes)
            out.append(parseRequest(frame));
        return out;
    }

    Request last() const { return writes.isEmpty() ? Request() : parseRequest(writes.last()); }

    QList<Request> take()
    {
        const QList<Request> out = requests();
        writes.clear();
        return out;
    }

    // Probe, report the G474 capabilities and answer the start-up STATs with "nothing active".
    bool ready()
    {
        controller.probe();
        controller.handleFrame(g474Capabilities());
        for (const Request &r : take())
            if (r.command == "STAT")
                controller.handleFrame(status(r.bus, r.id));
        return controller.access() == Access::Ready && writes.isEmpty();
    }

    bool configureI2cController()
    {
        const BusController::Submit submit = controller.configureI2cController(100000, 25);
        if (!submit.ok())
            return false;
        controller.handleFrame(ackI2cController(last().id));
        writes.clear();
        return controller.session(BusWire::busI2c).mode == BusWire::modeController;
    }

    bool configureListeners()
    {
        if (!controller.configureI2cListener().ok())
            return false;
        controller.handleFrame(ackI2cListener(last().id));
        if (!controller.configureSpiListener(0, 0, BusWire::noChipSelect, 1000, 8).ok())
            return false;
        controller.handleFrame(ackSpiListener(last().id));
        return controller.session(BusWire::busI2c).state == 3 && controller.session(BusWire::busSpi).state == 3;
    }

    const BusController::Operation *op(quint64 id) const { return controller.operation(id); }
};

} // namespace

class BusTest : public QObject
{
    Q_OBJECT
private slots:
    void decodesContractGoldenReplies()
    {
        BusWire::Reply reply;
        QVERIFY(BusWire::splitReply(golden("42 55 53 5F 41 43 4B 5F 00 00 00 22 01 00 01 49 4E 49 54 01 00 01 86 A0 00 19"
                                           " 04 00 00 00 00 00 00 00 00 00 03 00 00 00 00 00 00 00 00 00 CA FE FA DE"),
                                    reply));
        QCOMPARE(reply.type, QByteArray("ACK_"));
        QCOMPARE(reply.bus, BusWire::busI2c);
        QCOMPARE(reply.requestId, quint16(1));
        BusWire::Ack ack;
        QVERIFY(BusWire::parseAck(reply.bus, reply.body, ack));
        QCOMPARE(ack.command, QByteArray("INIT"));
        QCOMPARE(ack.mode, BusWire::modeController);
        QCOMPARE(ack.speedHz, quint32(100000));
        QCOMPARE(ack.timeoutMs, quint16(25));
        QCOMPARE(ack.owned.resources, i2cResource);
        QCOMPARE(ack.owned.gpio[1], quint32(0x300));

        QVERIFY(BusWire::splitReply(golden("42 55 53 5F 52 45 41 44 00 00 00 0B 01 00 02 48 01 00 0F 00 02 12 34"
                                           " CA FE FA DE"),
                                    reply));
        BusWire::ReadResult read;
        QVERIFY(BusWire::parseRead(reply.body, read));
        QCOMPARE(read.addr, quint8(0x48));
        QCOMPARE(read.reg, quint16(0x0F));
        QCOMPARE(read.data, fromHex("1234"));

        QVERIFY(BusWire::splitReply(golden("42 55 53 5F 44 41 54 41 00 00 00 1D 02 00 07 00 00 00 01 00 00 00 00 00 10"
                                           " 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 CA FE FA DE"),
                                    reply));
        BusWire::DataBatch batch;
        QVERIFY(BusWire::parseData(reply.bus, reply.body, batch));
        QCOMPARE(reply.requestId, quint16(7));
        QCOMPARE(batch.epoch, quint32(1));
        QCOMPARE(batch.count, quint16(0));
        QCOMPARE(batch.capacity, quint16(16));

        QVERIFY(BusWire::splitReply(golden("42 55 53 5F 46 49 52 51 00 00 00 0D 00 00 00 01 01 00 08 00 10 00 00 00 00"
                                           " CA FE FA DE"),
                                    reply));
        QList<BusWire::FirqEntry> firq;
        QVERIFY(BusWire::parseFirq(reply.body, firq));
        QCOMPARE(firq.size(), 1);
        QCOMPARE(firq.first().bus, BusWire::busI2c);
        QCOMPARE(firq.first().occupancy, quint16(8));

        QVERIFY(BusWire::splitReply("IACT", reply));
        QCOMPARE(reply.type, QByteArray("IACT"));

        const QByteArray wrongLength =
            golden("42 55 53 5F 52 45 41 44 00 00 00 0C 01 00 02 48 01 00 0F 00 02 12 34 CA FE FA DE");
        QVERIFY(!BusWire::splitReply(wrongLength, reply));
    }

    void parsesG474Capabilities()
    {
        BusWire::Reply reply;
        QVERIFY(BusWire::splitReply(g474Capabilities(), reply));
        BusWire::Capabilities caps;
        QString error;
        QVERIFY2(BusWire::parseCapabilities(reply.body, caps, &error), qPrintable(error));
        QCOMPARE(caps.i2c.speeds, (QList<quint32>{100000, 400000}));
        QCOMPARE(caps.i2c.pins.size(), 2);
        QCOMPARE(caps.i2c.pins.at(0).gpio, QStringLiteral("PB8"));
        QCOMPARE(caps.i2c.pins.at(0).label, QStringLiteral("D15"));
        QCOMPARE(caps.spi.csLabels, (QStringList{"CS0", "CS1", "CS2"}));
        QCOMPARE(caps.spi.sniffCs, (QList<quint8>{0}));
        QCOMPARE(caps.spi.sck.first(), quint32(10500000));
        QVERIFY(caps.pairAllowed(BusWire::modeListener, BusWire::modeListener));

        // SPI controller owns only enabled CS lines; the listener adds the observed CS input.
        const BusWire::Owned ctrl = caps.candidate(BusWire::busSpi, BusWire::modeController, 0x1);
        QCOMPARE(ctrl.gpio[0], quint32(0x400));
        QCOMPARE(ctrl.gpio[1], quint32(0xA020));
        QCOMPARE(ctrl.gpio[3], quint32(0));
        const BusWire::Owned listen = caps.candidate(BusWire::busSpi, BusWire::modeListener, 0, 0);
        QCOMPARE(listen.resources, quint32(0));
        QCOMPARE(listen.gpio[1], quint32(0xA020));
        QCOMPARE(caps.ownedPins(BusWire::busSpi, ctrl).size(), 4);

        QVERIFY(!BusWire::parseCapabilities(reply.body.chopped(1), caps, &error));
        QVERIFY(!BusWire::parseCapabilities(reply.body + '\0', caps, &error));
    }

    void spiListenerWordBoundaries()
    {
        Harness h;
        QVERIFY(h.ready());
        const auto configure = [&h](quint8 bits) {
            return h.controller.configureSpiListener(0, 0, BusWire::noChipSelect, 1000, bits);
        };
        QCOMPARE(configure(17).errorName, QStringLiteral("INVALID_PARAM"));
        QVERIFY(h.writes.isEmpty());
        QVERIFY(configure(12).ok());
        QCOMPARE(h.last().args, fromHex("02 00 00 FF E8 03 00 00 0C"));
        h.controller.handleFrame(ackSpiListener(h.last().id, 1000, 12));
        QCOMPARE(h.controller.session(2).settings.wordBits, 12);
        QCOMPARE(configure(8).errorName, QStringLiteral("STATE"));

        Writer body;
        body.u32(1).u16(1).u16(0).u16(16).u32(0).u32(0).u32(0).u32(0)
            .u16(43).u8(4).u8(0).u16(BusWire::FlagPartial | BusWire::FlagEnd).u32(1).u64(700)
            .u32(9).u8(0xff).u8(11).u16(0x723).u16(0x456).u8(12).u16(2)
            .u16(0xabc).u16(0x123).u16(0x456).u16(0x789).u32(88);
        BusWire::DataBatch batch;
        QVERIFY(BusWire::parseData(2, body.bytes, batch));
        BusRecordModel model;
        model.addRecords(2, batch.records);
        const auto record = model.page(0, 1, 2).value("rows").toArray().first().toObject();
        QCOMPARE(record.value("word_bits").toInt(), 12);
        QCOMPARE(record.value("mosi_hex").toString(), QStringLiteral("0abc0123"));
        QCOMPARE(record.value("miso_hex").toString(), QStringLiteral("04560789"));
        QCOMPARE(record.value("partial_mosi").toInt(), 0x723);
        QVERIFY(model.details(*model.visibleRow(0)).contains("0ABC 0123"));
        body.bytes[26 + 23] = 12;
        QVERIFY(!BusWire::parseData(2, body.bytes, batch));
    }

    void probeBecomesReadyAndChecksForLeftoverSessions()
    {
        Harness h;
        h.controller.probe();
        QCOMPARE(h.controller.access(), Access::Probing);
        QCOMPARE(h.writes, QList<QByteArray>{ProtocolCodec::busDiscoveryRequest()});
        h.writes.clear();

        h.controller.handleFrame(g474Capabilities());
        QCOMPARE(h.controller.access(), Access::Ready);
        const QList<Request> stats = h.take();
        QCOMPARE(stats.size(), 2);
        QCOMPARE(stats.at(0).command, QByteArray("STAT"));
        QCOMPARE(stats.at(0).bus, BusWire::busI2c);
        QCOMPARE(stats.at(1).bus, BusWire::busSpi);

        h.controller.handleFrame(status(BusWire::busI2c, stats.at(0).id));
        h.controller.handleFrame(status(BusWire::busSpi, stats.at(1).id));
        QVERIFY(h.writes.isEmpty());
        QVERIFY(!h.controller.hasActiveSession());
        QTest::qWait(BusController::normalPullMs * 2);
        QVERIFY(h.writes.isEmpty()); // nothing to pull without a session
    }

    void probeWithoutAnswerIsUnsupported()
    {
        Harness h;
        h.controller.probe();
        QTRY_COMPARE_WITH_TIMEOUT(h.controller.access(), Access::Unsupported, BusController::probeTimeoutMs + 1000);
        QVERIFY(h.controller.configureI2cListener().errorName == QLatin1String("NOT_READY"));
    }

    void leftoverSessionIsReleased()
    {
        Harness h;
        h.controller.probe();
        h.writes.clear();
        h.controller.handleFrame(g474Capabilities());
        const QList<Request> stats = h.take();
        QCOMPARE(stats.size(), 2);
        h.controller.handleFrame(status(BusWire::busI2c, stats.at(0).id, BusWire::modeController, 1));
        const Request dein = h.last();
        QCOMPARE(dein.command, QByteArray("DEIN"));
        QCOMPARE(dein.bus, BusWire::busI2c);

        h.controller.handleFrame(ack(BusWire::busI2c, dein.id, "DEIN"));
        QCOMPARE(h.controller.session(BusWire::busI2c).mode, BusWire::modeOff);
        QVERIFY(h.controller.published().isEmpty());
    }

    void configureClaimsThroughGateUntilAcknowledged()
    {
        Harness h;
        QVERIFY(h.ready());
        QSignalSpy ownership(&h.controller, &BusController::ownershipChanged);

        h.gateAnswer = QStringLiteral("Logic analyzer owns PB8.");
        const BusController::Submit refused = h.controller.configureI2cController(100000, 25);
        QCOMPARE(refused.errorName, QStringLiteral("RESOURCE"));
        QCOMPARE(refused.error, h.gateAnswer);
        QVERIFY(h.writes.isEmpty());

        h.gateAnswer.clear();
        h.gateCalls.clear();
        const BusController::Submit submit = h.controller.configureI2cController(100000, 25);
        QVERIFY(submit.ok());
        QCOMPARE(h.gateCalls.size(), 1);
        QCOMPARE(h.gateCalls.first().first, BusWire::busI2c);
        QVERIFY(h.gateCalls.first().second == h.controller.capabilities().i2c.controller);
        QVERIFY(h.controller.published() == h.controller.capabilities().i2c.controller);
        QCOMPARE(ownership.count(), 1);

        const Request init = h.last();
        QCOMPARE(init.command, QByteArray("INIT"));
        QCOMPARE(init.args, BusWire::initI2cControllerArgs(100000, 25));

        h.controller.handleFrame(ackI2cController(init.id));
        const BusController::Session &s = h.controller.session(BusWire::busI2c);
        QCOMPARE(s.mode, BusWire::modeController);
        QVERIFY(s.reserved.isEmpty());
        QCOMPARE(s.owned.resources, i2cResource);
        QVERIFY(h.controller.published() == s.owned);
        QCOMPARE(h.op(submit.operationId)->state, OpState::Succeeded);
        QCOMPARE(h.op(submit.operationId)->result, h.controller.sessionJson(1));
        QCOMPARE(s.fifoCapacity, 16);
    }

    void activeSessionRejectsDifferentSettings()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureI2cController());
        h.gateCalls.clear();

        QCOMPARE(h.controller.configureI2cController(400000, 25).errorName, QStringLiteral("STATE"));
        QCOMPARE(h.controller.configureI2cListener().errorName, QStringLiteral("STATE"));
        QVERIFY(h.writes.isEmpty());

        QVERIFY(h.controller.configureI2cController(100000, 25).ok());
        QCOMPARE(h.last().command, QByteArray("INIT"));
        QVERIFY(h.gateCalls.isEmpty()); // re-initialising the same session claims nothing new
    }

    void spiControllerSendsAnAdvertisedClock()
    {
        Harness h;
        QVERIFY(h.ready());
        const BusController::Submit submit = h.controller.configureSpiController(0, 0, 2000000, 0x1);
        QVERIFY(submit.ok());
        QCOMPARE(h.last().args, BusWire::initSpiControllerArgs(0, 0, 1312500, 0x1));
        QCOMPARE(h.controller.configureSpiController(0, 0, 1000, 0x1).errorName, QStringLiteral("INVALID_PARAM"));
    }

    void readCorrelatesByRequestId()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureI2cController());
        const BusController::Submit submit = h.controller.i2cRead(0x48, 1, 0x0F, 2);
        QVERIFY(submit.ok());
        const Request read = h.last();
        QCOMPARE(read.command, QByteArray("READ"));
        QCOMPARE(read.args, BusWire::readArgs(0x48, 1, 0x0F, 2));
        QCOMPARE(h.controller.i2cRead(0x48, 1, 0x0F, 2).errorName, QStringLiteral("BUSY"));

        Writer body;
        body.u8(0x48).u8(1).u16(0x0F).u16(2).raw(fromHex("1234"));
        h.controller.handleFrame(reply("READ", BusWire::busI2c, quint16(read.id + 100), body.bytes));
        QCOMPARE(h.op(submit.operationId)->state, OpState::Pending);

        h.controller.handleFrame(reply("READ", BusWire::busI2c, read.id, body.bytes));
        const BusController::Operation *op = h.op(submit.operationId);
        QCOMPARE(op->state, OpState::Succeeded);
        QCOMPARE(op->result.value("data_hex").toString(), QStringLiteral("1234"));

        const QJsonArray rows = h.controller.model()->page(0, 1000, BusWire::busI2c).value("rows").toArray();
        bool found = false;
        for (const QJsonValue &row : rows)
            found |= row.toObject().value("operation").toString() == QLatin1String("READ")
                     && row.toObject().value("rx_hex").toString() == QLatin1String("1234");
        QVERIFY(found);
    }

    void unansweredRequestTimesOutAndReconciles()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureI2cController());
        const BusController::Submit submit = h.controller.i2cWrite(0x48, 1, 0x01, fromHex("0002"));
        QVERIFY(submit.ok());
        QTRY_COMPARE_WITH_TIMEOUT(h.op(submit.operationId)->state, OpState::Failed,
                                  BusController::controlTimeoutMs + 1500);
        QCOMPARE(h.op(submit.operationId)->errorName, QStringLiteral("NO_REPLY"));
        QCOMPARE(h.last().command, QByteArray("STAT"));
        QCOMPARE(h.last().bus, BusWire::busI2c);
    }

    void mismatchedResponseCannotCompleteAnExchange()
    {
        Harness h;
        QVERIFY(h.ready());
        const auto init = h.controller.configureSpiController(0, 0, 1312500, 1);
        h.controller.handleFrame(ackSpiController(h.last().id));
        QCOMPARE(h.op(init.operationId)->state, OpState::Succeeded);
        const auto transfer = h.controller.spiTransfer(0, fromHex("9f 00 00 00"));
        QVERIFY(transfer.ok());
        h.controller.handleFrame(reply("XFER", 2, h.last().id, fromHex("00 00 01 ff")));
        QCOMPARE(h.op(transfer.operationId)->errorName, QStringLiteral("PROTOCOL"));
        h.controller.handleFrame("IACT");
        QVERIFY(!h.op(transfer.operationId));
    }

    void deviceFailureIsReported()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureI2cController());
        const BusController::Submit submit = h.controller.i2cWrite(0x50, 0, 0, fromHex("AA"));
        QVERIFY(submit.ok());
        h.controller.handleFrame(failure(BusWire::busI2c, h.last().id, "WRIT", BusWire::ErrNackAddr));
        const BusController::Operation *op = h.op(submit.operationId);
        QCOMPARE(op->state, OpState::Failed);
        QCOMPARE(op->errorName, QStringLiteral("NACK_ADDR"));
        QCOMPARE(op->errorCode, quint16(BusWire::ErrNackAddr));
        QCOMPARE(h.controller.session(BusWire::busI2c).manualOperation, quint64(0));
    }

    void framingErrorFailsPendingThenReconcilesBothBuses()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureI2cController());
        const BusController::Submit submit = h.controller.i2cScan();
        QVERIFY(submit.ok());
        h.writes.clear();

        h.controller.handleFrame(failure(0, 0, "????", BusWire::ErrFraming, 1));
        QCOMPARE(h.op(submit.operationId)->state, OpState::Failed);
        QCOMPARE(h.op(submit.operationId)->errorName, QStringLiteral("FRAMING"));
        QVERIFY(h.writes.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(h.writes.size(), 2, BusController::framingRecoveryMs + 1000);
        QCOMPARE(h.requests().at(0).command, QByteArray("STAT"));
        QCOMPARE(h.requests().at(0).bus, BusWire::busI2c);
        QCOMPARE(h.requests().at(1).bus, BusWire::busSpi);
    }

    void deniedFailsPendingAndEndsSessions()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureI2cController());
        const BusController::Submit submit = h.controller.i2cRead(0x48, 0, 0, 1);
        QVERIFY(submit.ok());

        const auto epoch = h.controller.model()->hostEpoch();
        h.controller.handleFrame("IACT");
        h.controller.handleFrame(g474Capabilities());
        h.controller.handleFrame(i2cSniffData(33, 1, 77, fromHex("90 0F")));
        QCOMPARE(h.controller.model()->hostEpoch(), epoch + 1);
        QCOMPARE(h.controller.model()->storedRows(), 1); // only the denial notice
        QCOMPARE(h.controller.access(), Access::Denied);
        QCOMPARE(h.op(submit.operationId)->errorName, QStringLiteral("DENIED"));
        QCOMPARE(h.controller.session(BusWire::busI2c).mode, BusWire::modeOff);
        QVERIFY(h.controller.published().isEmpty());
        QCOMPARE(h.controller.i2cScan().errorName, QStringLiteral("NOT_READY"));
    }

    void listenersArePulledInTurn()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureListeners());
        h.writes.clear();

        QList<quint8> order;
        for (int i = 0; i < 3; ++i) {
            QTRY_VERIFY_WITH_TIMEOUT(!h.writes.isEmpty(), BusController::normalPullMs * 3);
            const Request next = h.last();
            QCOMPARE(next.command, QByteArray("NEXT"));
            QCOMPARE(next.args, BusWire::nextArgs(16));
            order.append(next.bus);
            h.writes.clear();
            h.controller.handleFrame(emptyData(next.bus, next.id));
        }
        QCOMPARE(order, (QList<quint8>{BusWire::busI2c, BusWire::busSpi, BusWire::busI2c}));
    }

    void fifoWarningPrioritisesItsBus()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureListeners());
        h.writes.clear();
        QTRY_VERIFY_WITH_TIMEOUT(!h.writes.isEmpty(), BusController::normalPullMs * 3);
        const Request first = h.take().last();
        QCOMPARE(first.bus, BusWire::busI2c);

        QSignalSpy warnings(&h.controller, &BusController::fifoWarning);
        h.controller.handleFrame(firq(BusWire::busI2c, 8));
        QCOMPARE(warnings.count(), 1);
        h.controller.handleFrame(emptyData(first.bus, first.id, 9));
        QElapsedTimer timer;
        timer.start();
        QTRY_VERIFY_WITH_TIMEOUT(!h.writes.isEmpty(), BusController::normalPullMs * 3);
        QVERIFY(timer.elapsed() < BusController::normalPullMs);
        QCOMPARE(h.last().bus, BusWire::busI2c);
    }

    void pausedPullOnlyRunsOnRequest()
    {
        Harness h;
        QVERIFY(h.ready());
        h.controller.setLive(false);
        QVERIFY(h.configureListeners());
        h.writes.clear();
        QTest::qWait(BusController::normalPullMs * 2);
        QVERIFY(h.writes.isEmpty());

        QVERIFY(h.controller.requestPull(BusWire::busSpi));
        QTRY_VERIFY_WITH_TIMEOUT(!h.writes.isEmpty(), BusController::normalPullMs * 3);
        QCOMPARE(h.last().command, QByteArray("NEXT"));
        QCOMPARE(h.last().bus, BusWire::busSpi);
        h.controller.handleFrame(emptyData(BusWire::busSpi, h.last().id));
        h.writes.clear();
        QTest::qWait(BusController::normalPullMs * 2);
        QVERIFY(h.writes.isEmpty());
    }

    void pulledRecordsEnterHistory()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureListeners());
        h.writes.clear();
        QTRY_VERIFY_WITH_TIMEOUT(!h.writes.isEmpty(), BusController::normalPullMs * 3);
        const Request next = h.last();
        QCOMPARE(next.bus, BusWire::busI2c);
        h.controller.handleFrame(i2cSniffData(next.id, 5, 1000, fromHex("90 0F")));

        const QJsonObject page = h.controller.model()->page(0, 1000, BusWire::busI2c);
        QJsonObject record;
        for (const QJsonValue &row : page.value("rows").toArray())
            if (row.toObject().value("type").toString() == QLatin1String("record"))
                record = row.toObject();
        QCOMPARE(record.value("kind").toString(), QStringLiteral("i2c_sniff"));
        QCOMPARE(record.value("bytes_hex").toString(), QStringLiteral("900f"));
        QCOMPARE(record.value("seq").toDouble(), 5.0);
        QCOMPARE(h.controller.session(BusWire::busI2c).records, quint64(1));
    }

    void lossInFirstEmptyBatchIsReportedOnceEvenWhilePaused()
    {
        Harness h;
        QVERIFY(h.ready());
        h.controller.setLive(false);
        QVERIFY(h.configureI2cController());
        h.controller.handleFrame(firq(1, 8));
        h.writes.clear();
        QTRY_VERIFY_WITH_TIMEOUT(!h.writes.isEmpty(), 1800);
        QCOMPARE(h.last().command, QByteArray("STAT"));
        Writer w;
        w.u32(1).u16(0).u16(0).u16(16).u32(2).u32(1).u32(3).u32(0);
        for (int i = 0; i < 2; ++i) {
            h.writes.clear();
            QVERIFY(h.controller.requestPull(1));
            QTRY_VERIFY_WITH_TIMEOUT(!h.writes.isEmpty(), 500);
            QCOMPARE(h.last().command, QByteArray("NEXT"));
            h.controller.handleFrame(reply("DATA", 1, h.last().id, w.bytes));
        }
        QStringList notes;
        for (const auto &row : h.controller.model()->page(0, 100, 1).value("rows").toArray())
            notes.append(row.toObject().value("title").toString());
        QCOMPARE(notes.count("DROPPED"), 1);
        QCOMPARE(notes.count("OVERRUN"), 1);
        QCOMPARE(notes.count("MISSED"), 1);
    }

    void historyPagesByCursorAndEvicts()
    {
        BusRecordModel model;
        for (int i = 0; i < 5; ++i)
            model.addNote(i % 2 ? BusWire::busSpi : BusWire::busI2c, QStringLiteral("N%1").arg(i), QString(), 0);

        QJsonObject page = model.page(0, 2, 0);
        QCOMPARE(page.value("rows").toArray().size(), 2);
        QCOMPARE(page.value("next_cursor").toDouble(), 2.0);
        QVERIFY(page.value("more").toBool());
        page = model.page(2, 100, 0);
        QCOMPARE(page.value("rows").toArray().size(), 3);
        QVERIFY(!page.value("more").toBool());
        QCOMPARE(model.page(0, 100, BusWire::busSpi).value("rows").toArray().size(), 2);
        QVERIFY(model.page(0, 100, 0, model.hostEpoch() + 1).value("stale").toBool());

        model.setLimits(0, 1 << 20); // clamps to the 100-row minimum
        QCOMPARE(model.maxRows(), 100);
        for (int i = 5; i < 103; ++i)
            model.addNote(BusWire::busI2c, QStringLiteral("N%1").arg(i), QString(), 0);
        QCOMPARE(model.storedRows(), 100);
        page = model.page(0, 100, 0);
        QVERIFY(page.value("evicted").toBool());
        QCOMPARE(page.value("oldest_cursor").toDouble(), 4.0);
        QCOMPARE(page.value("evicted_rows").toDouble(), 3.0);
        QCOMPARE(page.value("rows").toArray().first().toObject().value("cursor").toDouble(), 4.0);

        model.clearView();
        page = model.page(103, 100, 0);
        QCOMPARE(page.value("rows").toArray().size(), 0);
        QCOMPARE(page.value("cleared_rows").toDouble(), 100.0);
        model.addNote(BusWire::busI2c, QStringLiteral("after"), QString(), 0);
        QCOMPARE(model.page(103, 100, 0).value("rows").toArray().first().toObject().value("cursor").toDouble(), 104.0);
    }

    void resetForgetsSessionsAndStartsNewEpoch()
    {
        Harness h;
        QVERIFY(h.ready());
        QVERIFY(h.configureI2cController());
        const quint32 epoch = h.controller.model()->hostEpoch();
        const BusController::Submit submit = h.controller.i2cScan();
        h.controller.reset(QStringLiteral("The board was disconnected."));
        QCOMPARE(h.controller.access(), Access::Unknown);
        QCOMPARE(h.op(submit.operationId)->errorName, QStringLiteral("DISCONNECTED"));
        QVERIFY(h.controller.published().isEmpty());
        QCOMPARE(h.controller.model()->hostEpoch(), epoch + 1);
    }
};

QTEST_GUILESS_MAIN(BusTest)
#include "bus_test.moc"
