#include "buscontroller.h"

#include "busrecordmodel.h"
#include "communication/protocolcodec.h"

#include <algorithm>

using namespace BusWire;

namespace {

QString hexByte(int value, int width = 2)
{
    return QStringLiteral("0x%1").arg(value, width, 16, QLatin1Char('0'));
}

QString i2cTarget(quint8 addr, quint8 regSize, quint16 reg)
{
    QString text = hexByte(addr);
    if (regSize > 0)
        text += QStringLiteral(" reg ") + hexByte(reg, regSize * 2);
    return text;
}

bool isManualCommand(const QByteArray &command)
{
    return command == "SCAN" || command == "READ" || command == "WRIT" || command == "XFER";
}

bool changesState(const QByteArray &command)
{
    return command == "INIT" || command == "STOP" || command == "DEIN" || command == "CLER"
           || command == "RD_P" || command == "XF_P" || command == "WRIT" || command == "SYNC"
           || command == "READ" || command == "XFER" || command == "SCAN";
}

bool matchesAck(const BusController::Operation &op, const Ack &ack)
{
    if (ack.command != op.command)
        return false;
    if (ack.command == "INIT") {
        if (ack.owned != op.candidate)
            return false;
        if (op.bus == busI2c)
            return op.args == (ack.mode == modeController ? initI2cControllerArgs(ack.speedHz, ack.timeoutMs)
                                                          : initListenerArgs());
        return op.args == (ack.mode == modeController
                               ? initSpiControllerArgs(ack.spiMode, ack.bitOrder, ack.sckHz, ack.csMask)
                               : initSpiListenerArgs(ack.spiMode, ack.bitOrder, ack.csInput, ack.gapUs, ack.wordBits));
    }
    if (ack.command == "WRIT")
        return op.args.left(6) == readArgs(ack.addr, ack.regSize, ack.reg, ack.length);
    if (ack.command == "RD_P" || ack.command == "XF_P")
        return ack.key == op.task.key && ack.periodMs == op.task.periodMs;
    if (ack.command == "STOP")
        return op.args.isEmpty() ? ack.key == wholeSession : ack.key == quint8(op.args.at(0));
    return true;
}

int failureSeverity(const QString &name)
{
    if (name == QLatin1String("NACK_ADDR") || name == QLatin1String("NACK_DATA")
        || name == QLatin1String("ABORTED"))
        return 1;
    return 2;
}

quint32 pickSck(const SpiCapabilities &spi, quint32 requested)
{
    for (quint32 sck : spi.sck)
        if (sck <= requested)
            return sck;
    return 0;
}

int ms(quint64 us)
{
    return int(qMin<quint64>((us + 999) / 1000, 3600000));
}

} // namespace

BusController::BusController(QObject *parent)
    : QObject(parent), m_model(new BusRecordModel(this))
{
    m_clock.start();
    m_sessions[0].bus = busI2c;
    m_sessions[1].bus = busSpi;
    m_deadlineTimer.setSingleShot(true);
    m_probeTimer.setSingleShot(true);
    m_pullTimer.setSingleShot(true);
    m_pullTimer.setTimerType(Qt::PreciseTimer);
    m_statusTimer.setInterval(1000);
    connect(&m_statusTimer, &QTimer::timeout, this, [this] {
        for (const Session &s : m_sessions) {
            if (s.mode != modeOff && !s.initOperation && !s.releaseOperation && !s.manualOperation)
                reconcile(s.bus);
        }
    });
    m_recoveryTimer.setSingleShot(true);
    connect(&m_deadlineTimer, &QTimer::timeout, this, &BusController::onDeadline);
    connect(&m_pullTimer, &QTimer::timeout, this, &BusController::onPullTimer);
    connect(&m_probeTimer, &QTimer::timeout, this, [this]() {
        if (m_access != Access::Probing)
            return;
        m_access = Access::Unsupported;
        m_accessMessage = tr("The connected firmware did not answer the Bus discovery request.");
        emit accessChanged();
    });
    connect(&m_recoveryTimer, &QTimer::timeout, this, [this]() {
        if (m_access != Access::Ready)
            return;
        reconcile(busI2c);
        reconcile(busSpi);
        schedulePull();
    });
}

void BusController::setSender(Sender sender)
{
    m_sender = std::move(sender);
}

void BusController::setResourceGate(ResourceGate gate)
{
    m_gate = std::move(gate);
}

int BusController::sessionIndex(quint8 bus)
{
    return bus == busSpi ? 1 : 0;
}

BusController::Session &BusController::sessionRef(quint8 bus)
{
    return m_sessions[sessionIndex(bus)];
}

const BusController::Session &BusController::session(quint8 bus) const
{
    return m_sessions[sessionIndex(bus)];
}

BusWire::Owned BusController::published() const
{
    Owned owned;
    for (const Session &s : m_sessions)
        owned = owned.united(s.owned).united(s.reserved);
    return owned;
}

bool BusController::hasActiveSession() const
{
    for (const Session &s : m_sessions)
        if (s.mode != modeOff || s.initOperation || !s.reserved.isEmpty())
            return true;
    return false;
}

void BusController::reset(const QString &reason)
{
    m_access = Access::Unknown;
    m_accessMessage.clear();
    m_probeTimer.stop();
    m_pullTimer.stop();
    m_statusTimer.stop();
    m_recoveryTimer.stop();
    failAllPending(QStringLiteral("DISCONNECTED"), reason);
    m_retiredIds.fill(false);
    for (int i = 0; i < 2; ++i) {
        const quint8 bus = m_sessions[i].bus;
        m_sessions[i] = Session();
        m_sessions[i].bus = bus;
        m_cleanupPending[i] = false;
    }
    m_caps = Capabilities();
    m_pullOperation = 0;
    m_lastPullMs = -1;
    m_backoffMs = 0;
    m_priorityBus = 0;
    m_manualPull = false;
    m_manualBus = 0;
    m_model->beginEpoch(reason);
    emit accessChanged();
    emit ownershipChanged();
    emit sessionChanged(busI2c);
    emit sessionChanged(busSpi);
    emit pullStateChanged();
}

void BusController::setUnavailable(const QString &reason)
{
    m_probeTimer.stop();
    m_access = Access::Unsupported;
    m_accessMessage = reason;
    emit accessChanged();
}

void BusController::probe()
{
    if (!m_sender)
        return;
    m_access = Access::Probing;
    m_accessMessage.clear();
    emit accessChanged();
    send(ProtocolCodec::busDiscoveryRequest());
    m_probeTimer.start(probeTimeoutMs);
}

void BusController::send(const QByteArray &frame)
{
    if (m_sender)
        m_sender(frame);
}

// ---------------------------------------------------------------------------------------------
// Submission

BusController::Submit BusController::reject(const QString &name, const QString &message) const
{
    Submit result;
    result.errorName = name;
    result.error = message;
    return result;
}

QString BusController::readiness() const
{
    if (m_recoveryTimer.isActive())
        return tr("Waiting for Bus framing to recover.");
    switch (m_access) {
    case Access::Ready: return QString();
    case Access::Denied: return tr("Bus access is denied for this device (license tier or debugger attached).");
    case Access::Unsupported: return m_accessMessage.isEmpty() ? tr("The connected firmware has no Bus instrument.")
                                                               : m_accessMessage;
    default: return tr("The Bus instrument is not ready yet.");
    }
}

quint16 BusController::allocateRequestId()
{
    for (int attempt = 0; attempt < 65535; ++attempt) {
        const quint16 id = m_nextRequestId;
        m_nextRequestId = m_nextRequestId == 65535 ? 1 : quint16(m_nextRequestId + 1);
        if (!m_pending.contains(id) && !m_retiredIds.testBit(id))
            return id;
    }
    return 0;
}

BusController::Submit BusController::begin(quint8 bus, const QByteArray &command, const QByteArray &args,
                                           int timeoutMs, const QJsonObject &request, bool internal)
{
    if (8 + args.size() > ProtocolCodec::busMaxRequestBody)
        return reject(QStringLiteral("INVALID_PARAM"), tr("The request is too large."));
    const quint16 requestId = allocateRequestId();
    if (!requestId)
        return reject(QStringLiteral("BUSY"), tr("Too many outstanding Bus requests."));
    Operation op;
    op.id = m_nextOperation++;
    op.requestId = requestId;
    op.bus = bus;
    op.command = command;
    op.args = args;
    op.internal = internal;
    op.timeoutMs = timeoutMs;
    op.deadlineMs = m_clock.elapsed() + timeoutMs;
    op.request = request;
    m_operations.insert(op.id, op);
    m_pending.insert(requestId, op.id);
    prune();
    send(ProtocolCodec::encodeBusCommand(command, bus, requestId, args));
    armDeadlines();
    Submit result;
    result.operationId = op.id;
    return result;
}

BusController::Submit BusController::beginInit(quint8 bus, quint8 mode, const QByteArray &args,
                                               const Owned &candidate, const QJsonObject &request)
{
    Session &s = sessionRef(bus);
    const bool fresh = s.mode == modeOff || s.releaseOperation;
    if (fresh) {
        if (m_gate) {
            const QString why = m_gate(bus, candidate);
            if (!why.isEmpty())
                return reject(QStringLiteral("RESOURCE"), why);
        }
        const Session &other = session(bus == busI2c ? busSpi : busI2c);
        if (candidate.overlaps(other.owned.united(other.reserved)))
            return reject(QStringLiteral("RESOURCE"), tr("The other Bus session uses the same pins."));
    }
    Submit result = begin(bus, "INIT", args, controlTimeoutMs, request);
    if (!result.ok())
        return result;
    Operation &op = m_operations[result.operationId];
    op.candidate = candidate;
    s.initOperation = result.operationId;
    s.pendingMode = mode;
    if (fresh) {
        s.reserved = candidate;
        emit ownershipChanged();
    }
    emit sessionChanged(bus);
    return result;
}

BusController::Submit BusController::checkPeriod(quint8, quint32 periodMs) const
{
    const quint32 minMs = m_caps.periodMinMs ? m_caps.periodMinMs : 1;
    const quint32 maxMs = m_caps.periodMaxMs ? m_caps.periodMaxMs : 3600000;
    if (periodMs < minMs || periodMs > maxMs)
        return reject(QStringLiteral("INVALID_PARAM"),
                      tr("The period must be between %1 and %2 ms.").arg(minMs).arg(maxMs));
    return Submit();
}

BusController::Submit BusController::configureI2cController(quint32 speedHz, quint16 timeoutMs)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    const I2cCapabilities &c = m_caps.i2c;
    if (!m_caps.modeAvailable(busI2c, modeController))
        return reject(QStringLiteral("UNSUPPORTED"), tr("This board does not offer an I2C controller."));
    if (!c.speeds.contains(speedHz))
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unsupported I2C speed %1 Hz.").arg(speedHz));
    if (timeoutMs < c.timeoutMin || timeoutMs > c.timeoutMax)
        return reject(QStringLiteral("INVALID_PARAM"),
                      tr("The I2C timeout must be between %1 and %2 ms.").arg(c.timeoutMin).arg(c.timeoutMax));
    const Session &s = session(busI2c);
    if (s.initOperation)
        return reject(QStringLiteral("BUSY"), tr("The I2C session is still being configured."));
    if (!m_caps.pairAllowed(modeController, session(busSpi).mode))
        return reject(QStringLiteral("STATE"), tr("This board cannot combine an I2C controller with the active SPI mode."));
    if (s.mode != modeOff && !s.releaseOperation) {
        const bool same = s.mode == modeController && s.settings.speedHz == speedHz
                          && s.settings.timeoutMs == timeoutMs && s.state != 5;
        if (!same)
            return reject(QStringLiteral("STATE"), tr("Release the I2C session before changing its mode or settings."));
    }
    QJsonObject request{{"bus", "i2c"}, {"mode", "controller"}, {"speed_hz", qint64(speedHz)},
                        {"timeout_ms", timeoutMs}};
    return beginInit(busI2c, modeController, initI2cControllerArgs(speedHz, timeoutMs),
                     m_caps.candidate(busI2c, modeController), request);
}

BusController::Submit BusController::configureI2cListener()
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    if (!m_caps.modeAvailable(busI2c, modeListener))
        return reject(QStringLiteral("UNSUPPORTED"), tr("This board does not offer an I2C listener."));
    const Session &s = session(busI2c);
    if (s.initOperation)
        return reject(QStringLiteral("BUSY"), tr("The I2C session is still being configured."));
    if (!m_caps.pairAllowed(modeListener, session(busSpi).mode))
        return reject(QStringLiteral("STATE"), tr("This board cannot combine an I2C listener with the active SPI mode."));
    if (s.mode != modeOff && !s.releaseOperation && (s.mode != modeListener || s.state == 5))
        return reject(QStringLiteral("STATE"), tr("Release the I2C session before changing its mode or settings."));
    QJsonObject request{{"bus", "i2c"}, {"mode", "listener"}};
    return beginInit(busI2c, modeListener, initListenerArgs(), m_caps.candidate(busI2c, modeListener), request);
}

BusController::Submit BusController::configureSpiController(quint8 spiMode, quint8 bitOrder, quint32 sckHz,
                                                            quint8 csMask)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    const SpiCapabilities &c = m_caps.spi;
    if (!m_caps.modeAvailable(busSpi, modeController))
        return reject(QStringLiteral("UNSUPPORTED"), tr("This board does not offer an SPI controller."));
    if (spiMode > 3 || !(c.modeMask & (1u << spiMode)))
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unsupported SPI mode %1.").arg(spiMode));
    if (bitOrder > 1 || !(c.orderMask & (1u << bitOrder)))
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unsupported bit order."));
    const quint32 picked = pickSck(c, sckHz);
    if (!picked)
        return reject(QStringLiteral("INVALID_PARAM"), tr("The SPI clock is below the slowest supported rate."));
    const quint8 validCs = quint8((1u << qMin(c.csLabels.size(), 8)) - 1u);
    if (!csMask || (csMask & ~validCs))
        return reject(QStringLiteral("INVALID_PARAM"), tr("Enable at least one valid chip-select line."));
    const Session &s = session(busSpi);
    if (s.initOperation)
        return reject(QStringLiteral("BUSY"), tr("The SPI session is still being configured."));
    if (!m_caps.pairAllowed(session(busI2c).mode, modeController))
        return reject(QStringLiteral("STATE"), tr("This board cannot combine an SPI controller with the active I2C mode."));
    if (s.mode != modeOff && !s.releaseOperation) {
        const bool same = s.mode == modeController && s.settings.spiMode == spiMode
                          && s.settings.bitOrder == bitOrder && s.settings.sckHz == picked
                          && s.settings.csMask == csMask && s.state != 5;
        if (!same)
            return reject(QStringLiteral("STATE"), tr("Release the SPI session before changing its mode or settings."));
    }
    QJsonObject request{{"bus", "spi"}, {"mode", "controller"}, {"spi_mode", spiMode},
                        {"bit_order", bitOrder ? "lsb" : "msb"}, {"sck_hz", qint64(picked)},
                        {"requested_sck_hz", qint64(sckHz)}, {"cs_mask", csMask}};
    return beginInit(busSpi, modeController, initSpiControllerArgs(spiMode, bitOrder, picked, csMask),
                     m_caps.candidate(busSpi, modeController, csMask), request);
}

BusController::Submit BusController::configureSpiListener(quint8 spiMode, quint8 bitOrder, quint8 csInput,
                                                          quint32 gapUs, quint8 wordBits)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    const SpiCapabilities &c = m_caps.spi;
    if (!m_caps.modeAvailable(busSpi, modeListener))
        return reject(QStringLiteral("UNSUPPORTED"), tr("This board does not offer an SPI listener."));
    if (spiMode > 3 || !(c.modeMask & (1u << spiMode)))
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unsupported SPI mode %1.").arg(spiMode));
    if (bitOrder > 1 || !(c.orderMask & (1u << bitOrder)))
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unsupported bit order."));
    if (csInput != noChipSelect && !c.sniffCs.contains(csInput))
        return reject(QStringLiteral("INVALID_PARAM"), tr("That chip-select line cannot be observed."));
    if (wordBits < c.wordMin || wordBits > c.wordMax)
        return reject(QStringLiteral("INVALID_PARAM"),
                      tr("SPI word width must be between %1 and %2 bits.").arg(c.wordMin).arg(c.wordMax));
    if (gapUs < c.gapMin || gapUs > c.gapMax)
        return reject(QStringLiteral("INVALID_PARAM"),
                      tr("The burst gap must be between %1 and %2 us.").arg(c.gapMin).arg(c.gapMax));
    const Session &s = session(busSpi);
    if (s.initOperation)
        return reject(QStringLiteral("BUSY"), tr("The SPI session is still being configured."));
    if (!m_caps.pairAllowed(session(busI2c).mode, modeListener))
        return reject(QStringLiteral("STATE"), tr("This board cannot combine an SPI listener with the active I2C mode."));
    if (s.mode != modeOff && !s.releaseOperation) {
        const bool same = s.mode == modeListener && s.settings.spiMode == spiMode
                          && s.settings.bitOrder == bitOrder && s.settings.csInput == csInput
                          && s.settings.gapUs == gapUs && s.settings.wordBits == wordBits && s.state != 5;
        if (!same)
            return reject(QStringLiteral("STATE"), tr("Release the SPI session before changing its mode or settings."));
    }
    QJsonObject request{{"bus", "spi"}, {"mode", "listener"}, {"spi_mode", spiMode},
                        {"bit_order", bitOrder ? "lsb" : "msb"}, {"word_bits", wordBits}, {"gap_us", qint64(gapUs)}};
    request.insert("cs_input", csInput == noChipSelect ? QJsonValue() : QJsonValue(csInput));
    return beginInit(busSpi, modeListener, initSpiListenerArgs(spiMode, bitOrder, csInput, gapUs, wordBits),
                     m_caps.candidate(busSpi, modeListener, 0, csInput), request);
}

namespace {

QString i2cAddressError(const I2cCapabilities &c, quint8 addr, quint8 regSize, quint16 reg)
{
    if (addr < c.addrMin || addr > c.addrMax)
        return BusController::tr("The I2C address must be between %1 and %2.")
            .arg(hexByte(c.addrMin), hexByte(c.addrMax));
    if (regSize > 2)
        return BusController::tr("The register size must be 0, 1 or 2 bytes.");
    if ((regSize == 0 && reg != 0) || (regSize == 1 && reg > 0xFF))
        return BusController::tr("The register does not fit the register size.");
    return QString();
}

} // namespace

BusController::Submit BusController::i2cScan()
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    Session &s = sessionRef(busI2c);
    if (s.mode != modeController || s.releaseOperation)
        return reject(QStringLiteral("STATE"), tr("Initialize the I2C controller first."));
    if (s.state == 5)
        return reject(QStringLiteral("STATE"), tr("The I2C session is faulted; release and initialize it again."));
    if (!s.tasks.isEmpty())
        return reject(QStringLiteral("STATE"), tr("Stop the periodic reads before scanning."));
    if (s.manualOperation)
        return reject(QStringLiteral("BUSY"), tr("Another I2C request is still running."));
    const int span = m_caps.i2c.addrMax >= m_caps.i2c.addrMin ? m_caps.i2c.addrMax - m_caps.i2c.addrMin + 1 : 112;
    const int timeout = controlTimeoutMs + 1000 + span * (s.settings.timeoutMs + 2);
    Submit result = begin(busI2c, "SCAN", QByteArray(), timeout, QJsonObject{{"bus", "i2c"}});
    if (result.ok()) {
        Operation &op = m_operations[result.operationId];
        op.manualTitle = QStringLiteral("SCAN");
        op.manualTarget = hexByte(m_caps.i2c.addrMin) + QLatin1Char('-') + hexByte(m_caps.i2c.addrMax);
        s.manualOperation = result.operationId;
        emit sessionChanged(busI2c);
    }
    return result;
}

BusController::Submit BusController::i2cRead(quint8 addr, quint8 regSize, quint16 reg, quint16 length)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    Session &s = sessionRef(busI2c);
    if (s.mode != modeController || s.releaseOperation)
        return reject(QStringLiteral("STATE"), tr("Initialize the I2C controller first."));
    const QString error = i2cAddressError(m_caps.i2c, addr, regSize, reg);
    if (!error.isEmpty())
        return reject(QStringLiteral("INVALID_PARAM"), error);
    if (length < 1 || length > m_caps.i2c.readMax)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Read length must be 1..%1 bytes.").arg(m_caps.i2c.readMax));
    if (s.state == 5)
        return reject(QStringLiteral("STATE"), tr("The I2C session is faulted; release and initialize it again."));
    if (s.manualOperation)
        return reject(QStringLiteral("BUSY"), tr("Another I2C request is still running."));
    const int timeout = controlTimeoutMs
                        + 2 * (ms(i2cWireTimeUs(s.settings.speedHz, regSize, length, true)) + s.settings.timeoutMs);
    QJsonObject request{{"bus", "i2c"}, {"addr", addr}, {"reg_size", regSize}, {"reg", reg}, {"length", length}};
    Submit result = begin(busI2c, "READ", readArgs(addr, regSize, reg, length), timeout, request);
    if (result.ok()) {
        Operation &op = m_operations[result.operationId];
        op.manualTitle = QStringLiteral("READ");
        op.manualTarget = i2cTarget(addr, regSize, reg);
        s.manualOperation = result.operationId;
        emit sessionChanged(busI2c);
    }
    return result;
}

BusController::Submit BusController::i2cWrite(quint8 addr, quint8 regSize, quint16 reg, const QByteArray &data)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    Session &s = sessionRef(busI2c);
    if (s.mode != modeController || s.releaseOperation)
        return reject(QStringLiteral("STATE"), tr("Initialize the I2C controller first."));
    const QString error = i2cAddressError(m_caps.i2c, addr, regSize, reg);
    if (!error.isEmpty())
        return reject(QStringLiteral("INVALID_PARAM"), error);
    if (data.size() > m_caps.i2c.writeMax)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Write data must be at most %1 bytes.").arg(m_caps.i2c.writeMax));
    if (data.isEmpty() && regSize == 0)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Write at least one byte or a register."));
    if (s.state == 5)
        return reject(QStringLiteral("STATE"), tr("The I2C session is faulted; release and initialize it again."));
    if (s.manualOperation)
        return reject(QStringLiteral("BUSY"), tr("Another I2C request is still running."));
    const int timeout = controlTimeoutMs
                        + 2 * (ms(i2cWireTimeUs(s.settings.speedHz, regSize, quint16(data.size()), false))
                               + s.settings.timeoutMs);
    QJsonObject request{{"bus", "i2c"}, {"addr", addr}, {"reg_size", regSize}, {"reg", reg},
                        {"data_hex", QString::fromLatin1(data.toHex())}};
    Submit result = begin(busI2c, "WRIT", writeArgs(addr, regSize, reg, data), timeout, request);
    if (result.ok()) {
        Operation &op = m_operations[result.operationId];
        op.manualTitle = QStringLiteral("WRITE");
        op.manualTarget = i2cTarget(addr, regSize, reg);
        op.manualTx = data;
        s.manualOperation = result.operationId;
        emit sessionChanged(busI2c);
    }
    return result;
}

BusController::Submit BusController::i2cPeriodic(quint8 addr, quint8 regSize, quint16 reg, quint16 length,
                                                 quint32 periodMs)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    const Session &s = session(busI2c);
    if (s.mode != modeController || s.releaseOperation)
        return reject(QStringLiteral("STATE"), tr("Initialize the I2C controller first."));
    const QString error = i2cAddressError(m_caps.i2c, addr, regSize, reg);
    if (!error.isEmpty())
        return reject(QStringLiteral("INVALID_PARAM"), error);
    if (length < 1 || length > m_caps.i2c.readMax)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Read length must be 1..%1 bytes.").arg(m_caps.i2c.readMax));
    const Submit period = checkPeriod(busI2c, periodMs);
    if (!period.errorName.isEmpty())
        return period;
    if (s.state == 5)
        return reject(QStringLiteral("STATE"), tr("The I2C session is faulted; release and initialize it again."));
    if (!s.tasks.contains(addr) && s.tasks.size() >= m_caps.i2c.periodicMax)
        return reject(QStringLiteral("TASK_LIMIT"), tr("All %1 periodic read slots are in use.").arg(m_caps.i2c.periodicMax));
    QJsonObject request{{"bus", "i2c"}, {"addr", addr}, {"reg_size", regSize}, {"reg", reg},
                        {"length", length}, {"period_ms", qint64(periodMs)}};
    Submit result = begin(busI2c, "RD_P", readPeriodicArgs(addr, regSize, reg, length, periodMs),
                          controlTimeoutMs, request);
    if (result.ok()) {
        Task &task = m_operations[result.operationId].task;
        task.key = addr;
        task.periodMs = periodMs;
        task.regSize = regSize;
        task.reg = reg;
        task.length = length;
    }
    return result;
}

BusController::Submit BusController::spiTransfer(quint8 cs, const QByteArray &tx)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    Session &s = sessionRef(busSpi);
    if (s.mode != modeController || s.releaseOperation)
        return reject(QStringLiteral("STATE"), tr("Initialize the SPI controller first."));
    if (cs > 7 || !(s.settings.csMask & (1u << cs)))
        return reject(QStringLiteral("INVALID_PARAM"), tr("That chip-select line is not enabled."));
    if (tx.isEmpty() || tx.size() > m_caps.spi.xferMax)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Transfer length must be 1..%1 bytes.").arg(m_caps.spi.xferMax));
    if (s.state == 5)
        return reject(QStringLiteral("STATE"), tr("The SPI session is faulted; release and initialize it again."));
    if (s.manualOperation)
        return reject(QStringLiteral("BUSY"), tr("Another SPI transfer is still running."));
    const int timeout = controlTimeoutMs + 2 * (ms(spiWireTimeUs(s.settings.sckHz, quint16(tx.size()))) + 10);
    QJsonObject request{{"bus", "spi"}, {"cs", cs}, {"tx_hex", QString::fromLatin1(tx.toHex())}};
    Submit result = begin(busSpi, "XFER", transferArgs(cs, tx), timeout, request);
    if (result.ok()) {
        Operation &op = m_operations[result.operationId];
        op.manualTitle = QStringLiteral("XFER");
        op.manualTarget = m_caps.spi.csLabels.value(cs, QStringLiteral("CS%1").arg(cs));
        op.manualTx = tx;
        s.manualOperation = result.operationId;
        emit sessionChanged(busSpi);
    }
    return result;
}

BusController::Submit BusController::spiPeriodic(quint8 cs, quint32 periodMs, const QByteArray &tx)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    const Session &s = session(busSpi);
    if (s.mode != modeController || s.releaseOperation)
        return reject(QStringLiteral("STATE"), tr("Initialize the SPI controller first."));
    if (cs > 7 || !(s.settings.csMask & (1u << cs)))
        return reject(QStringLiteral("INVALID_PARAM"), tr("That chip-select line is not enabled."));
    if (tx.isEmpty() || tx.size() > m_caps.spi.xferMax)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Transfer length must be 1..%1 bytes.").arg(m_caps.spi.xferMax));
    const Submit period = checkPeriod(busSpi, periodMs);
    if (!period.errorName.isEmpty())
        return period;
    if (s.state == 5)
        return reject(QStringLiteral("STATE"), tr("The SPI session is faulted; release and initialize it again."));
    if (!s.tasks.contains(cs) && s.tasks.size() >= m_caps.spi.periodicMax)
        return reject(QStringLiteral("TASK_LIMIT"), tr("All %1 periodic transfer slots are in use.").arg(m_caps.spi.periodicMax));
    QJsonObject request{{"bus", "spi"}, {"cs", cs}, {"period_ms", qint64(periodMs)},
                        {"tx_hex", QString::fromLatin1(tx.toHex())}};
    Submit result = begin(busSpi, "XF_P", transferPeriodicArgs(cs, periodMs, tx), controlTimeoutMs, request);
    if (result.ok()) {
        Task &task = m_operations[result.operationId].task;
        task.key = cs;
        task.periodMs = periodMs;
        task.length = quint16(tx.size());
        task.tx = tx;
    }
    return result;
}

BusController::Submit BusController::spiResync()
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    const Session &s = session(busSpi);
    if (s.mode != modeListener || s.state != 3 || s.settings.csInput != noChipSelect)
        return reject(QStringLiteral("STATE"), tr("Resync needs a listening SPI listener without chip select."));
    return begin(busSpi, "SYNC", QByteArray(), controlTimeoutMs, QJsonObject{{"bus", "spi"}});
}

BusController::Submit BusController::stop(quint8 bus, int key)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    if (bus != busI2c && bus != busSpi)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unknown bus."));
    const Session &s = session(bus);
    if (s.mode == modeOff)
        return reject(QStringLiteral("STATE"), tr("No %1 session is active.").arg(busName(bus)));
    QJsonObject request{{"bus", bus == busI2c ? "i2c" : "spi"}};
    if (key >= 0) {
        if (key > 0xFE)
            return reject(QStringLiteral("INVALID_PARAM"), tr("Invalid task key."));
        if (s.mode != modeController)
            return reject(QStringLiteral("STATE"), tr("Only controller sessions have periodic tasks."));
        if (!s.tasks.contains(quint8(key)))
            return reject(QStringLiteral("NO_TASK"), tr("No periodic task with that key."));
        request.insert("key", key);
    }
    return begin(bus, "STOP", stopArgs(key), controlTimeoutMs, request);
}

BusController::Submit BusController::release(quint8 bus)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    if (bus != busI2c && bus != busSpi)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unknown bus."));
    Session &s = sessionRef(bus);
    if (s.releaseOperation)
        return Submit{s.releaseOperation, QString(), QString()};
    Submit result = begin(bus, "DEIN", QByteArray(), controlTimeoutMs,
                          QJsonObject{{"bus", bus == busI2c ? "i2c" : "spi"},
                                      {"discarded_estimate", s.fifoCount}});
    if (result.ok()) {
        s.releaseOperation = result.operationId;
        emit sessionChanged(bus);
    }
    return result;
}

BusController::Submit BusController::clearMcu(quint8 bus)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    if (bus != busI2c && bus != busSpi)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unknown bus."));
    if (session(bus).mode == modeOff)
        return reject(QStringLiteral("STATE"), tr("No %1 session is active.").arg(busName(bus)));
    return begin(bus, "CLER", QByteArray(), controlTimeoutMs, QJsonObject{{"bus", bus == busI2c ? "i2c" : "spi"}});
}

BusController::Submit BusController::requestStatus(quint8 bus)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty())
        return reject(QStringLiteral("NOT_READY"), notReady);
    if (bus != busI2c && bus != busSpi)
        return reject(QStringLiteral("INVALID_PARAM"), tr("Unknown bus."));
    return begin(bus, "STAT", QByteArray(), controlTimeoutMs, QJsonObject{{"bus", bus == busI2c ? "i2c" : "spi"}});
}

void BusController::releaseAll()
{
    if (m_access != Access::Ready)
        return;
    for (const quint8 bus : {busI2c, busSpi}) {
        const Session &s = session(bus);
        if (s.mode != modeOff || s.initOperation || !s.reserved.isEmpty())
            release(bus);
    }
}

bool BusController::statPending(quint8 bus) const
{
    for (const Operation &op : m_operations)
        if (op.state == OpState::Pending && op.bus == bus && op.command == "STAT")
            return true;
    return false;
}

void BusController::reconcile(quint8 bus)
{
    if (m_access != Access::Ready || m_recoveryTimer.isActive() || statPending(bus))
        return;
    begin(bus, "STAT", QByteArray(), controlTimeoutMs, QJsonObject{{"bus", bus == busI2c ? "i2c" : "spi"}}, true);
}

// ---------------------------------------------------------------------------------------------
// Completion

void BusController::finish(Operation &op, const QJsonObject &result)
{
    op.state = OpState::Succeeded;
    op.result = result;
    completed(op);
}

void BusController::fail(Operation &op, const QString &name, quint16 code, quint16 detail, const QString &message)
{
    op.state = OpState::Failed;
    if (name == QLatin1String("NO_REPLY") || name == QLatin1String("FRAMING"))
        m_retiredIds.setBit(op.requestId);
    op.errorName = name;
    op.errorCode = code;
    op.errorDetail = detail;
    op.errorMessage = message;
    completed(op);
}

void BusController::completed(Operation &op)
{
    const quint64 id = op.id;
    const quint8 bus = op.bus;
    const bool failed = op.state == OpState::Failed;
    Session &s = sessionRef(bus);
    bool ownership = false;
    if (s.initOperation == id) {
        s.initOperation = 0;
        s.pendingMode = modeOff;
        if (!s.reserved.isEmpty()) {
            s.reserved = Owned();
            ownership = true;
        }
    }
    if (s.manualOperation == id)
        s.manualOperation = 0;
    if (s.releaseOperation == id)
        s.releaseOperation = 0;
    if (!failed && op.command == "INIT")
        op.result = sessionJson(bus);
    if (!hasActiveSession())
        m_statusTimer.stop();
    else if (m_access == Access::Ready && !m_statusTimer.isActive())
        m_statusTimer.start();
    if (failed && !op.manualTitle.isEmpty())
        m_model->addManual(bus, op.manualTitle, op.manualTarget, op.manualTx, QByteArray(), op.errorName,
                           op.errorMessage, failureSeverity(op.errorName));
    bool pullDone = false;
    if (id == m_pullOperation) {
        m_pullOperation = 0;
        pullDone = true;
        if (failed && op.errorName == QLatin1String("NO_REPLY")) {
            if (m_backoffMs == 0)
                m_model->addNote(bus, QStringLiteral("PULL"),
                                 tr("No reply to a buffer pull; retrying with backoff."), 1);
            m_backoffMs = m_backoffMs ? qMin(m_backoffMs * 2, int(maxBackoffMs)) : int(firstBackoffMs);
        } else if (!failed) {
            m_backoffMs = 0;
        }
    }
    if (ownership)
        emit ownershipChanged();
    emit sessionChanged(bus);
    emit operationFinished(id);
    if (pullDone)
        emit pullStateChanged();
    schedulePull();
}

void BusController::afterFailure(Operation &op)
{
    if (op.command == "STAT" || op.command == "NEXT")
        return;
    static const QStringList reconcileOn = {"NO_REPLY", "STATE", "STUCK", "BUS_ERROR", "ARB_LOST",
                                            "TIMEOUT", "RESOURCE", "ABORTED"};
    if (changesState(op.command) && reconcileOn.contains(op.errorName))
        reconcile(op.bus);
}

void BusController::failAllPending(const QString &name, const QString &message)
{
    const QList<quint64> ids = m_pending.values();
    m_pending.clear();
    m_deadlineTimer.stop();
    for (quint64 id : ids) {
        auto it = m_operations.find(id);
        if (it != m_operations.end() && it->state == OpState::Pending)
            fail(*it, name, 0, 0, message);
    }
}

void BusController::prune()
{
    int finished = 0;
    for (const Operation &op : std::as_const(m_operations))
        if (op.state != OpState::Pending)
            ++finished;
    for (auto it = m_operations.begin(); finished > keptOperations && it != m_operations.end();) {
        if (it->state != OpState::Pending) {
            it = m_operations.erase(it);
            --finished;
        } else {
            ++it;
        }
    }
}

void BusController::armDeadlines()
{
    qint64 next = -1;
    for (const Operation &op : std::as_const(m_operations))
        if (op.state == OpState::Pending && (next < 0 || op.deadlineMs < next))
            next = op.deadlineMs;
    if (next < 0) {
        m_deadlineTimer.stop();
        return;
    }
    m_deadlineTimer.start(int(qMax<qint64>(0, next - m_clock.elapsed())));
}

void BusController::onDeadline()
{
    const qint64 now = m_clock.elapsed();
    QList<quint64> expired;
    for (const Operation &op : std::as_const(m_operations))
        if (op.state == OpState::Pending && op.deadlineMs <= now)
            expired.append(op.id);
    for (quint64 id : expired) {
        auto it = m_operations.find(id);
        if (it == m_operations.end())
            continue;
        m_pending.remove(it->requestId);
        const int timeoutMs = it->timeoutMs;
        fail(*it, QStringLiteral("NO_REPLY"), 0, 0,
             tr("No reply from the device within %1 ms.").arg(timeoutMs));
        it = m_operations.find(id);
        if (it != m_operations.end())
            afterFailure(*it);
    }
    armDeadlines();
}

// ---------------------------------------------------------------------------------------------
// Replies

void BusController::handleFrame(const QByteArray &frame)
{
    Reply reply;
    QString error;
    if (!splitReply(frame, reply, &error)) {
        m_model->addNote(0, QStringLiteral("PROTOCOL"), tr("Invalid Bus reply: %1").arg(error), 2);
        return;
    }
    if (reply.type == "IACT") {
        handleDenied();
        return;
    }
    if (reply.type == "CFG_") {
        if (m_access == Access::Probing && !reply.bus && !reply.requestId)
            handleCapabilities(reply.body);
        return;
    }
    if (m_access != Access::Ready)
        return;
    if (reply.type == "FIRQ") {
        handleFirq(reply.body);
        return;
    }
    const quint64 id = m_pending.value(reply.requestId, 0);
    auto it = id ? m_operations.find(id) : m_operations.end();
    if (reply.requestId == 0 || it == m_operations.end() || it->bus != reply.bus) {
        handleUncorrelated(reply);
        return;
    }
    m_pending.remove(reply.requestId);
    handleReply(*it, reply);
    armDeadlines();
}

void BusController::handleDenied()
{
    m_probeTimer.stop();
    const bool wasReady = m_access == Access::Ready;
    m_access = Access::Denied;
    m_accessMessage = tr("Bus access is denied for this device (license tier or debugger attached).");
    m_pullTimer.stop();
    m_statusTimer.stop();
    m_recoveryTimer.stop();
    m_operations.removeIf([](auto it) { return it->state != OpState::Pending; });
    failAllPending(QStringLiteral("DENIED"), m_accessMessage);
    m_manualPull = false;
    m_manualBus = 0;
    m_priorityBus = 0;
    m_backoffMs = 0;
    m_caps = Capabilities();
    if (wasReady) {
        for (Session &s : m_sessions)
            if (s.mode != modeOff)
                sessionOff(s);
        m_model->clearView();
        m_model->beginEpoch(m_accessMessage);
        m_model->addNote(0, QStringLiteral("DENIED"), m_accessMessage, 2);
        emit ownershipChanged();
        emit sessionChanged(busI2c);
        emit sessionChanged(busSpi);
    }
    emit accessChanged();
}

void BusController::handleCapabilities(const QByteArray &body)
{
    m_probeTimer.stop();
    Capabilities caps;
    QString error;
    if (!parseCapabilities(body, caps, &error)) {
        m_access = Access::Unsupported;
        m_accessMessage = tr("Unsupported Bus capability report: %1").arg(error);
        emit accessChanged();
        return;
    }
    const bool first = m_access != Access::Ready;
    m_caps = caps;
    m_access = Access::Ready;
    m_accessMessage.clear();
    emit accessChanged();
    if (first && !hasActiveSession()) {
        for (int i = 0; i < 2; ++i) {
            m_cleanupPending[i] = true;
            reconcile(m_sessions[i].bus);
        }
    }
}

void BusController::handleFirq(const QByteArray &body)
{
    QList<FirqEntry> entries;
    QString error;
    if (!parseFirq(body, entries, &error)) {
        m_model->addNote(0, QStringLiteral("PROTOCOL"), tr("Invalid FIFO warning: %1").arg(error), 2);
        return;
    }
    for (const FirqEntry &entry : entries) {
        if (entry.bus != busI2c && entry.bus != busSpi)
            continue;
        Session &s = sessionRef(entry.bus);
        if (s.mode == modeOff)
            continue;
        s.pressure = true;
        s.fifoCount = entry.occupancy;
        s.fifoCapacity = entry.capacity;
        m_priorityBus = entry.bus;
        m_model->addNote(entry.bus, QStringLiteral("FIFO"),
                         m_live ? tr("Device buffer filling (%1/%2); pulling faster.").arg(entry.occupancy).arg(entry.capacity)
                                : tr("Device buffer filling (%1/%2) while paused; oldest records will be dropped.")
                                      .arg(entry.occupancy).arg(entry.capacity),
                         1);
        emit fifoWarning(entry.bus, entry.occupancy, entry.capacity);
        emit sessionChanged(entry.bus);
    }
    schedulePull();
}

void BusController::handleUncorrelated(const Reply &reply)
{
    if (reply.type == "FAIL") {
        Fail failure;
        if (parseFail(reply.body, failure) && failure.code == ErrFraming) {
            m_model->addNote(0, QStringLiteral("FRAMING"), errorDescription(ErrFraming, failure.detail), 2);
            m_pullTimer.stop();
            m_recoveryTimer.start(framingRecoveryMs);
            failAllPending(QStringLiteral("FRAMING"), errorDescription(ErrFraming, failure.detail));
            return;
        }
        m_model->addNote(reply.bus, QStringLiteral("PROTOCOL"),
                         tr("Uncorrelated failure %1 for request %2.")
                             .arg(errorName(failure.code)).arg(reply.requestId),
                         2);
    } else if (reply.type == "DATA" && (reply.bus == busI2c || reply.bus == busSpi)) {
        m_model->addNote(reply.bus, QStringLiteral("GAP"), tr("Unmatched buffer reply discarded; records may be missing."), 1);
    } else {
        m_model->addNote(reply.bus, QStringLiteral("PROTOCOL"),
                         tr("Unexpected %1 reply for request %2.")
                             .arg(QString::fromLatin1(reply.type)).arg(reply.requestId),
                         1);
    }
    if (reply.bus == busI2c || reply.bus == busSpi)
        reconcile(reply.bus);
}

void BusController::handleReply(Operation &op, const Reply &reply)
{
    QString error;
    if (reply.type == "FAIL") {
        Fail failure;
        if (!parseFail(reply.body, failure, &error) || failure.command != op.command) {
            fail(op, QStringLiteral("PROTOCOL"), 0, 0, error.isEmpty() ? tr("Failure for the wrong command.") : error);
            return;
        }
        const quint64 id = op.id;
        fail(op, errorName(failure.code), failure.code, failure.detail,
             errorDescription(failure.code, failure.detail));
        auto it = m_operations.find(id);
        if (it != m_operations.end())
            afterFailure(*it);
        return;
    }

    const QByteArray &cmd = op.command;
    if (reply.type == "ACK_") {
        Ack ack;
        if (!parseAck(op.bus, reply.body, ack, &error) || !matchesAck(op, ack)) {
            const quint8 bus = op.bus;
            fail(op, QStringLiteral("PROTOCOL"), 0, 0,
                 error.isEmpty() ? tr("Acknowledgement does not match the requested settings.") : error);
            reconcile(bus);
            return;
        }
        applyAck(op, ack);
        return;
    }
    if (reply.type == "SCAN" && cmd == "SCAN") {
        QList<quint8> found;
        if (!parseScan(reply.body, found, &error)) {
            fail(op, QStringLiteral("PROTOCOL"), 0, 0, error);
            return;
        }
        QJsonArray addresses, hex;
        QStringList text;
        QByteArray raw;
        for (quint8 addr : found) {
            addresses.append(addr);
            hex.append(hexByte(addr));
            text.append(hexByte(addr));
            raw.append(char(addr));
        }
        m_model->addManual(busI2c, op.manualTitle, op.manualTarget, QByteArray(), raw, QStringLiteral("OK"),
                           found.isEmpty() ? tr("No device acknowledged.")
                                           : tr("%n device(s): %1", nullptr, int(found.size())).arg(text.join(' ')),
                           0);
        finish(op, QJsonObject{{"addresses", addresses}, {"addresses_hex", hex}});
        return;
    }
    if (reply.type == "READ" && cmd == "READ") {
        ReadResult read;
        if (!parseRead(reply.body, read, &error) || readArgs(read.addr, read.regSize, read.reg, read.length) != op.args) {
            fail(op, QStringLiteral("PROTOCOL"), 0, 0, error.isEmpty() ? tr("Read descriptor mismatch.") : error);
            return;
        }
        m_model->addManual(busI2c, op.manualTitle, op.manualTarget, QByteArray(), read.data, QStringLiteral("OK"),
                           QString(), 0);
        finish(op, QJsonObject{{"addr", read.addr}, {"reg_size", read.regSize}, {"reg", read.reg},
                               {"length", read.length}, {"data_hex", QString::fromLatin1(read.data.toHex())}});
        return;
    }
    if (reply.type == "XFER" && cmd == "XFER") {
        XferResult xfer;
        if (!parseXfer(reply.body, xfer, &error) || xfer.cs != quint8(op.args.at(0)) || xfer.rx.size() != op.manualTx.size()) {
            fail(op, QStringLiteral("PROTOCOL"), 0, 0, error.isEmpty() ? tr("SPI CS or exchange length mismatch.") : error);
            return;
        }
        m_model->addManual(busSpi, op.manualTitle, op.manualTarget, op.manualTx, xfer.rx, QStringLiteral("OK"),
                           QString(), 0);
        finish(op, QJsonObject{{"cs", xfer.cs}, {"tx_hex", QString::fromLatin1(op.manualTx.toHex())},
                               {"rx_hex", QString::fromLatin1(xfer.rx.toHex())}});
        return;
    }
    if (reply.type == "STAT" && cmd == "STAT") {
        Status status;
        if (!parseStatus(reply.body, status, &error)) {
            fail(op, QStringLiteral("PROTOCOL"), 0, 0, error);
            return;
        }
        if (op.bus == busSpi && status.mode == modeListener
            && (status.settings[3] < m_caps.spi.wordMin || status.settings[3] > m_caps.spi.wordMax)) {
            fail(op, QStringLiteral("PROTOCOL"), 0, 0, tr("Invalid SPI listener word width in status."));
            return;
        }
        applyStatus(op, status);
        return;
    }
    if (reply.type == "DATA" && cmd == "NEXT") {
        DataBatch batch;
        if (!BusWire::parseData(op.bus, reply.body, batch, &error)) {
            fail(op, QStringLiteral("PROTOCOL"), 0, 0, error);
            return;
        }
        applyData(op.bus, batch);
        finish(op, QJsonObject{{"count", batch.count}, {"remaining", batch.remaining},
                               {"epoch", qint64(batch.epoch)}});
        return;
    }
    fail(op, QStringLiteral("PROTOCOL"), 0, 0,
         tr("Unexpected %1 reply to %2.").arg(QString::fromLatin1(reply.type), QString::fromLatin1(cmd)));
}

void BusController::applyAck(Operation &op, const Ack &ack)
{
    Session &s = sessionRef(op.bus);
    const QByteArray &cmd = op.command;
    QJsonObject result;
    bool ownership = false;
    if (cmd == "INIT") {
        const bool fromOff = s.mode == modeOff;
        s.mode = ack.mode;
        s.settings = ack;
        if (s.owned != ack.owned) {
            s.owned = ack.owned;
            ownership = true;
        }
        if (fromOff) {
            s.tasks.clear();
            s.epochKnown = false;
            s.hasStatus = false;
            s.drain = false;
            s.pressure = false;
            s.fifoCount = 0;
            s.fifoCapacity = m_caps.fifoCapacity;
            s.records = 0;
        }
        s.state = ack.mode == modeController ? 1 : 3;
        s.lastError.clear();
        QString text = modeName(ack.mode);
        if (op.bus == busI2c && ack.mode == modeController)
            text += tr(" %1 kHz").arg(ack.speedHz / 1000);
        else if (op.bus == busSpi && ack.mode == modeController)
            text += tr(" mode %1, %2 Hz").arg(ack.spiMode).arg(ack.sckHz);
        else if (op.bus == busSpi)
            text += tr(" mode %1, %2-bit words").arg(ack.spiMode).arg(ack.wordBits);
        m_model->addNote(op.bus, QStringLiteral("SESSION"), text, 0);
    } else if (cmd == "WRIT") {
        m_model->addManual(busI2c, op.manualTitle, op.manualTarget, op.manualTx, QByteArray(), QStringLiteral("OK"),
                           QString(), 0);
        result = QJsonObject{{"addr", ack.addr}, {"reg_size", ack.regSize}, {"reg", ack.reg}, {"length", ack.length}};
    } else if (cmd == "RD_P" || cmd == "XF_P") {
        Task task = op.task;
        task.key = ack.key;
        task.revision = ack.revision;
        task.periodMs = ack.periodMs;
        task.runs = 0;
        task.missed = 0;
        s.tasks.insert(ack.key, task);
        result = QJsonObject{{"key", ack.key}, {"revision", ack.revision}, {"period_ms", qint64(ack.periodMs)}};
        const QString target = op.bus == busI2c ? i2cTarget(task.key, task.regSize, task.reg)
                                                : m_caps.spi.csLabels.value(task.key, QStringLiteral("CS%1").arg(task.key));
        m_model->addNote(op.bus, QStringLiteral("PERIODIC"),
                         tr("%1 every %2 ms (revision %3)").arg(target).arg(ack.periodMs).arg(ack.revision), 0);
    } else if (cmd == "STOP") {
        if (ack.key == wholeSession) {
            s.tasks.clear();
            s.state = s.mode == modeController ? 1 : 4;
        } else {
            s.tasks.remove(ack.key);
        }
        s.drain = true;
        result = QJsonObject{{"key", ack.key == wholeSession ? QJsonValue() : QJsonValue(ack.key)}};
    } else if (cmd == "CLER") {
        s.fifoCount = 0;
        s.drain = false;
        s.pressure = false;
        if (s.epochKnown)
            s.cleared += ack.cleared;
        if (ack.cleared)
            m_model->addNote(op.bus, QStringLiteral("CLEARED"),
                             tr("Discarded %1 record(s) from the device buffer.").arg(ack.cleared), 1);
        result = QJsonObject{{"cleared", ack.cleared}};
    } else if (cmd == "DEIN") {
        const bool had = s.mode != modeOff;
        ownership = !s.owned.isEmpty();
        sessionOff(s);
        if (had)
            m_model->addNote(op.bus, QStringLiteral("SESSION"), tr("Released"), 0);
    }
    if (ownership)
        emit ownershipChanged();
    finish(op, result);
}

void BusController::applyStatus(Operation &op, const Status &st)
{
    const quint8 bus = op.bus;
    Session &s = sessionRef(bus);
    const int index = sessionIndex(bus);
    m_model->noteMcuTime(st.nowUs);
    if (m_cleanupPending[index]) {
        m_cleanupPending[index] = false;
        if (s.mode == modeOff && !s.initOperation && (st.mode != modeOff || st.fifoCount > 0)) {
            m_model->addNote(bus, QStringLiteral("SESSION"),
                             tr("Released a session left by a previous connection."), 1);
            finish(op, QJsonObject{{"stale_session", true}});
            release(bus);
            return;
        }
    }
    bool ownership = false;
    const quint8 previousState = s.state;
    if (st.mode == modeOff) {
        if (s.mode != modeOff && !s.initOperation) {
            m_model->addNote(bus, QStringLiteral("SESSION"), tr("The device ended the session."), 1);
            ownership = !s.owned.isEmpty();
            sessionOff(s);
        }
    } else {
        Ack settings;
        settings.mode = st.mode;
        if (bus == busI2c && st.mode == modeController) {
            settings.speedHz = st.value0;
            settings.timeoutMs = quint16(st.value1);
        } else if (bus == busSpi) {
            settings.spiMode = st.settings[0];
            settings.bitOrder = st.settings[1];
            if (st.mode == modeController) {
                settings.csMask = st.settings[2];
                settings.sckHz = st.value0;
            } else {
                settings.csInput = st.settings[2];
                settings.wordBits = st.settings[3];
                settings.gapUs = st.value0;
            }
        }
        if (s.mode != st.mode) {
            const Owned owned = m_caps.candidate(bus, st.mode, settings.csMask, settings.csInput);
            settings.owned = owned;
            s.mode = st.mode;
            s.settings = settings;
            s.epochKnown = false;
            if (s.owned != owned) {
                s.owned = owned;
                ownership = true;
            }
            m_model->addNote(bus, QStringLiteral("SESSION"), tr("Adopted the active %1 session reported by the device.")
                                                                 .arg(modeName(st.mode)), 1);
        } else {
            settings.owned = s.owned;
            s.settings = settings;
        }
        QMap<quint8, Task> tasks;
        for (const TaskStatus &ts : st.tasks) {
            Task task = s.tasks.value(ts.key);
            if (task.revision != ts.revision)
                task = Task();
            task.key = ts.key;
            task.revision = ts.revision;
            task.periodMs = ts.periodMs;
            task.regSize = ts.regSize;
            task.reg = ts.reg;
            task.length = ts.length;
            task.runs = ts.runs;
            task.missed = ts.missed;
            tasks.insert(ts.key, task);
        }
        s.tasks = tasks;
        s.state = st.state;
        observeEpoch(s, st.epoch, st.fifoDropped, st.missedDeadlines, st.captureOverruns, st.cleared);
        s.fifoCount = st.fifoCount;
        s.fifoCapacity = st.fifoCapacity;
        s.lastError = st.lastError ? errorName(st.lastError) : QString();
        if (st.state == 5 && previousState != 5)
            m_model->addNote(bus, QStringLiteral("FAULT"),
                             tr("Session fault: %1").arg(errorDescription(st.lastError)), 2);
    }
    s.hasStatus = st.mode != modeOff;
    s.status = st;
    if (ownership)
        emit ownershipChanged();
    finish(op, sessionJson(bus));
}

void BusController::observeEpoch(Session &s, quint32 epoch, quint32 dropped, quint32 missed, quint32 overruns,
                                 quint32 cleared)
{
    const bool known = s.epochKnown;
    if (known && epoch != s.epoch)
        m_model->addNote(s.bus, QStringLiteral("EPOCH"),
                         tr("The device restarted the session (epoch %1 -> %2); counters restarted.")
                             .arg(s.epoch).arg(epoch),
                         1);
    if (!known || epoch != s.epoch) {
        s.fifoDropped = 0;
        s.captureOverruns = 0;
        s.missedDeadlines = 0;
        s.cleared = 0;
    }
    if (dropped > s.fifoDropped)
        m_model->addNote(s.bus, QStringLiteral("DROPPED"),
                         tr("%1 record(s) were dropped by the full device buffer.").arg(dropped - s.fifoDropped), 2);
    if (overruns > s.captureOverruns)
        m_model->addNote(s.bus, QStringLiteral("OVERRUN"),
                         tr("%1 capture overrun(s): the bus was faster than the sniffer.").arg(overruns - s.captureOverruns), 2);
    if (missed > s.missedDeadlines)
        m_model->addNote(s.bus, QStringLiteral("MISSED"),
                         tr("%1 periodic deadline(s) missed.").arg(missed - s.missedDeadlines), 1);
    if (cleared > s.cleared)
        m_model->addNote(s.bus, QStringLiteral("CLEARED"),
                         tr("%1 record(s) were cleared from the device buffer.").arg(cleared - s.cleared), 1);
    s.epochKnown = true;
    s.epoch = epoch;
    s.fifoDropped = dropped;
    s.missedDeadlines = missed;
    s.captureOverruns = overruns;
    s.cleared = cleared;
}

void BusController::applyData(quint8 bus, const DataBatch &batch)
{
    Session &s = sessionRef(bus);
    observeEpoch(s, batch.epoch, batch.fifoDropped, batch.missedDeadlines, batch.captureOverruns, batch.cleared);
    if (!batch.records.isEmpty())
        m_model->addRecords(bus, batch.records);
    s.records += batch.count;
    s.fifoCount = batch.remaining;
    s.fifoCapacity = batch.capacity;
    if (batch.remaining == 0) {
        s.drain = false;
        s.pressure = false;
    }
    emit sessionChanged(bus);
}

void BusController::sessionOff(Session &s)
{
    s.mode = modeOff;
    s.state = 0;
    s.settings = Ack();
    s.owned = Owned();
    s.tasks.clear();
    s.epochKnown = false;
    s.hasStatus = false;
    s.fifoCount = 0;
    s.records = 0;
    s.drain = false;
    s.pressure = false;
    s.lastError.clear();
}

// ---------------------------------------------------------------------------------------------
// Pull coordinator

bool BusController::pullEligible(const Session &s) const
{
    if (s.mode == modeOff)
        return false;
    if (s.drain || s.pressure || s.fifoCount > 0)
        return true;
    if (s.mode == modeListener)
        return s.state == 3;
    return !s.tasks.isEmpty();
}

void BusController::schedulePull()
{
    if (m_access != Access::Ready || m_pullOperation || m_recoveryTimer.isActive())
        return;
    const bool eligible = pullEligible(m_sessions[0]) || pullEligible(m_sessions[1]);
    if (!m_manualPull && (!m_live || !eligible)) {
        m_pullTimer.stop();
        return;
    }
    bool pressure = false;
    for (const Session &s : m_sessions)
        if (pullEligible(s) && (s.pressure || s.fifoCount > 0))
            pressure = true;
    int interval = pressure ? pressurePullMs : normalPullMs;
    if (m_manualPull)
        interval = pressurePullMs;
    if (m_backoffMs > 0)
        interval = qMax(interval, m_backoffMs);
    const qint64 now = m_clock.elapsed();
    const qint64 due = m_lastPullMs < 0 ? now : m_lastPullMs + interval;
    const int delay = int(qMax<qint64>(0, due - now));
    if (m_pullTimer.isActive() && m_pullTimer.remainingTime() <= delay)
        return;
    m_pullTimer.start(delay);
}

void BusController::onPullTimer()
{
    if (m_access != Access::Ready || m_pullOperation)
        return;
    quint8 bus = 0;
    if (m_manualPull) {
        if (m_manualBus && session(m_manualBus).mode != modeOff) {
            bus = m_manualBus;
        } else if (!m_manualBus) {
            const quint8 first = m_lastPulledBus == busI2c ? busSpi : busI2c;
            const quint8 second = first == busI2c ? busSpi : busI2c;
            if (session(first).mode != modeOff)
                bus = first;
            else if (session(second).mode != modeOff)
                bus = second;
        }
        m_manualPull = false;
        m_manualBus = 0;
    } else if (m_live) {
        if (m_priorityBus && pullEligible(session(m_priorityBus))) {
            bus = m_priorityBus;
        } else {
            const quint8 first = m_lastPulledBus == busI2c ? busSpi : busI2c;
            const quint8 second = first == busI2c ? busSpi : busI2c;
            if (pullEligible(session(first)))
                bus = first;
            else if (pullEligible(session(second)))
                bus = second;
        }
    }
    if (bus == m_priorityBus)
        m_priorityBus = 0;
    if (!bus) {
        emit pullStateChanged();
        return;
    }
    sendNext(bus);
}

void BusController::sendNext(quint8 bus)
{
    const quint16 maxRecords = quint16(qBound(1, int(m_caps.nextMax ? m_caps.nextMax : 16), 16));
    const Submit result = begin(bus, "NEXT", nextArgs(maxRecords), controlTimeoutMs,
                                QJsonObject{{"bus", bus == busI2c ? "i2c" : "spi"}}, true);
    if (!result.ok())
        return;
    m_pullOperation = result.operationId;
    m_lastPullMs = m_clock.elapsed();
    m_lastPulledBus = bus;
    emit pullStateChanged();
}

bool BusController::requestPull(quint8 bus, QString *error)
{
    const QString notReady = readiness();
    if (!notReady.isEmpty()) {
        if (error)
            *error = notReady;
        return false;
    }
    if (bus != 0 && bus != busI2c && bus != busSpi) {
        if (error)
            *error = tr("Unknown bus.");
        return false;
    }
    const bool any = bus ? session(bus).mode != modeOff
                         : (m_sessions[0].mode != modeOff || m_sessions[1].mode != modeOff);
    if (!any) {
        if (error)
            *error = tr("No active session to pull from.");
        return false;
    }
    m_manualPull = true;
    m_manualBus = bus;
    schedulePull();
    emit pullStateChanged();
    return true;
}

void BusController::setLive(bool live)
{
    if (m_live == live)
        return;
    m_live = live;
    if (live)
        schedulePull();
    else if (!m_manualPull)
        m_pullTimer.stop();
    emit pullStateChanged();
}

// ---------------------------------------------------------------------------------------------
// JSON views

QString BusController::accessName(Access access)
{
    switch (access) {
    case Access::Probing: return QStringLiteral("probing");
    case Access::Ready: return QStringLiteral("ready");
    case Access::Denied: return QStringLiteral("denied");
    case Access::Unsupported: return QStringLiteral("unsupported");
    default: return QStringLiteral("unknown");
    }
}

QJsonObject BusController::ownedJson(const Owned &owned)
{
    QJsonArray gpio;
    for (quint32 mask : owned.gpio)
        gpio.append(QStringLiteral("0x%1").arg(mask, 8, 16, QLatin1Char('0')));
    return QJsonObject{{"resources", QStringLiteral("0x%1").arg(owned.resources, 8, 16, QLatin1Char('0'))},
                       {"gpio", gpio}};
}

QJsonArray BusController::pinsJson(quint8 bus, const Owned &owned) const
{
    QJsonArray pins;
    for (const Pin &pin : m_caps.ownedPins(bus, owned))
        pins.append(QJsonObject{{"role", pin.role}, {"label", pin.label}, {"gpio", pin.gpio}});
    return pins;
}

QJsonObject BusController::capabilitiesJson() const
{
    QJsonObject json{{"access", accessName(m_access)}};
    if (!m_accessMessage.isEmpty())
        json.insert("message", m_accessMessage);
    if (m_access != Access::Ready)
        return json;
    auto modes = [this](quint8 bus) {
        QJsonArray list;
        if (m_caps.modeAvailable(bus, modeController))
            list.append("controller");
        if (m_caps.modeAvailable(bus, modeListener))
            list.append("listener");
        return list;
    };
    auto pinList = [this](quint8 bus) {
        QJsonArray list;
        for (const Pin &pin : m_caps.pins(bus))
            list.append(QJsonObject{{"role", pin.role}, {"label", pin.label}, {"gpio", pin.gpio}});
        return list;
    };
    QJsonArray speeds;
    for (quint32 speed : m_caps.i2c.speeds)
        speeds.append(qint64(speed));
    QJsonObject i2c{{"modes", modes(busI2c)},
                    {"speeds_hz", speeds},
                    {"timeout_ms", QJsonObject{{"min", m_caps.i2c.timeoutMin}, {"max", m_caps.i2c.timeoutMax},
                                               {"default", m_caps.i2c.timeoutDefault}}},
                    {"addr_min", m_caps.i2c.addrMin},
                    {"addr_max", m_caps.i2c.addrMax},
                    {"read_max", m_caps.i2c.readMax},
                    {"write_max", m_caps.i2c.writeMax},
                    {"periodic_max", m_caps.i2c.periodicMax},
                    {"pins", pinList(busI2c)}};
    QJsonArray spiModes, orders, cs, sniffCs, sck;
    for (int m = 0; m < 4; ++m)
        if (m_caps.spi.modeMask & (1u << m))
            spiModes.append(m);
    if (m_caps.spi.orderMask & 1u)
        orders.append("msb");
    if (m_caps.spi.orderMask & 2u)
        orders.append("lsb");
    for (const QString &label : m_caps.spi.csLabels)
        cs.append(label);
    for (quint8 index : m_caps.spi.sniffCs)
        sniffCs.append(index);
    for (quint32 rate : m_caps.spi.sck)
        sck.append(qint64(rate));
    QJsonObject spi{{"modes", modes(busSpi)},
                    {"spi_modes", spiModes},
                    {"bit_orders", orders},
                    {"cs", cs},
                    {"listener_cs", sniffCs},
                    {"word_bits", QJsonObject{{"min", m_caps.spi.wordMin}, {"max", m_caps.spi.wordMax},
                                              {"default", m_caps.spi.wordDefault}}},
                    {"sck_hz", sck},
                    {"xfer_max", m_caps.spi.xferMax},
                    {"periodic_max", m_caps.spi.periodicMax},
                    {"gap_us", QJsonObject{{"min", qint64(m_caps.spi.gapMin)}, {"max", qint64(m_caps.spi.gapMax)},
                                           {"default", qint64(m_caps.spi.gapDefault)}}},
                    {"pins", pinList(busSpi)}};
    QJsonArray pairs;
    const char *names[] = {"off", "controller", "listener"};
    for (quint8 a = modeController; a <= modeListener; ++a)
        for (quint8 b = modeController; b <= modeListener; ++b)
            if (m_caps.modeAvailable(busI2c, a) && m_caps.modeAvailable(busSpi, b) && m_caps.pairAllowed(a, b))
                pairs.append(QJsonObject{{"i2c", names[a]}, {"spi", names[b]}});
    json.insert("schema", m_caps.schema);
    json.insert("i2c", i2c);
    json.insert("spi", spi);
    json.insert("allowed_pairs", pairs);
    json.insert("period_ms", QJsonObject{{"min", qint64(m_caps.periodMinMs)}, {"max", qint64(m_caps.periodMaxMs)}});
    json.insert("device_fifo_capacity", m_caps.fifoCapacity);
    json.insert("timebase_hz", qint64(m_caps.timebaseHz));
    return json;
}

QJsonObject BusController::sessionJson(quint8 bus) const
{
    const Session &s = session(bus);
    QJsonObject json{{"bus", bus == busI2c ? "i2c" : "spi"},
                     {"mode", modeName(s.mode)},
                     {"state", stateName(s.state)}};
    if (s.mode != modeOff) {
        QJsonObject settings;
        if (bus == busI2c && s.mode == modeController) {
            settings.insert("speed_hz", qint64(s.settings.speedHz));
            settings.insert("timeout_ms", s.settings.timeoutMs);
        } else if (bus == busSpi) {
            settings.insert("spi_mode", s.settings.spiMode);
            settings.insert("bit_order", s.settings.bitOrder ? "lsb" : "msb");
            if (s.mode == modeController) {
                settings.insert("sck_hz", qint64(s.settings.sckHz));
                settings.insert("cs_mask", s.settings.csMask);
            } else {
                settings.insert("cs_input", s.settings.csInput == noChipSelect ? QJsonValue()
                                                                               : QJsonValue(s.settings.csInput));
                settings.insert("gap_us", qint64(s.settings.gapUs));
                settings.insert("word_bits", s.settings.wordBits);
            }
        }
        json.insert("settings", settings);
    }
    json.insert("owned_pins", pinsJson(bus, s.owned));
    if (!s.reserved.isEmpty())
        json.insert("reserved_pins", pinsJson(bus, s.reserved));
    QJsonArray tasks;
    for (const Task &task : s.tasks) {
        QJsonObject t{{"key", task.key}, {"revision", task.revision}, {"period_ms", qint64(task.periodMs)},
                      {"runs", qint64(task.runs)}, {"missed", qint64(task.missed)}};
        if (bus == busI2c) {
            t.insert("addr", task.key);
            t.insert("reg_size", task.regSize);
            t.insert("reg", task.reg);
            t.insert("length", task.length);
        } else {
            t.insert("cs", task.key);
            t.insert("length", task.length);
            if (!task.tx.isEmpty())
                t.insert("tx_hex", QString::fromLatin1(task.tx.toHex()));
        }
        tasks.append(t);
    }
    json.insert("tasks", tasks);
    json.insert("device_fifo", QJsonObject{{"count", s.fifoCount}, {"capacity", s.fifoCapacity},
                                           {"pressure", s.pressure}});
    if (s.epochKnown)
        json.insert("counters", QJsonObject{{"epoch", qint64(s.epoch)},
                                            {"fifo_dropped", qint64(s.fifoDropped)},
                                            {"missed_deadlines", qint64(s.missedDeadlines)},
                                            {"capture_overruns", qint64(s.captureOverruns)},
                                            {"cleared", qint64(s.cleared)}});
    if (s.hasStatus) {
        json.insert("timeouts", qint64(s.status.timeouts));
        json.insert("errors", qint64(s.status.errors));
    }
    if (!s.lastError.isEmpty())
        json.insert("last_error", s.lastError);
    json.insert("records_received", qint64(s.records));
    QJsonObject pending;
    if (s.initOperation)
        pending.insert("configure", qint64(s.initOperation));
    if (s.manualOperation)
        pending.insert("manual", qint64(s.manualOperation));
    if (s.releaseOperation)
        pending.insert("release", qint64(s.releaseOperation));
    if (!pending.isEmpty())
        json.insert("pending_operations", pending);
    return json;
}

QJsonObject BusController::statusJson() const
{
    QJsonObject history{{"stored_rows", m_model->storedRows()},
                        {"stored_bytes", qint64(m_model->storedBytes())},
                        {"evicted_rows", qint64(m_model->evictedRows())},
                        {"cleared_rows", qint64(m_model->clearedRows())},
                        {"oldest_cursor", qint64(m_model->oldestCursor())},
                        {"latest_cursor", qint64(m_model->latestCursor())},
                        {"host_epoch", qint64(m_model->hostEpoch())}};
    QJsonObject json{{"access", accessName(m_access)},
                     {"live", m_live},
                     {"pull_outstanding", m_pullOperation != 0},
                     {"history", history},
                     {"i2c", sessionJson(busI2c)},
                     {"spi", sessionJson(busSpi)}};
    if (!m_accessMessage.isEmpty())
        json.insert("message", m_accessMessage);
    return json;
}

const BusController::Operation *BusController::operation(quint64 id) const
{
    auto it = m_operations.constFind(id);
    return it == m_operations.cend() ? nullptr : &it.value();
}

QJsonObject BusController::operationJson(quint64 id) const
{
    const Operation *op = operation(id);
    if (!op)
        return QJsonObject{{"operation_id", qint64(id)}, {"state", "unknown"}};
    static const char *states[] = {"pending", "succeeded", "failed"};
    QJsonObject json{{"operation_id", qint64(op->id)},
                     {"bus", op->bus == busI2c ? "i2c" : "spi"},
                     {"command", QString::fromLatin1(op->command)},
                     {"state", states[int(op->state)]},
                     {"request", op->request}};
    if (op->state == OpState::Succeeded)
        json.insert("result", op->result);
    if (op->state == OpState::Failed) {
        QJsonObject error{{"name", op->errorName}, {"message", op->errorMessage}};
        if (op->errorCode) {
            error.insert("code", QStringLiteral("0x%1").arg(op->errorCode, 4, 16, QLatin1Char('0')));
            error.insert("detail", op->errorDetail);
        }
        json.insert("error", error);
    }
    return json;
}
