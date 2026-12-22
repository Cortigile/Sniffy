#include "buswire.h"

#include <QCoreApplication>
#include <QtEndian>

namespace BusWire {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("BusWire", text);
}

class Reader
{
public:
    explicit Reader(const QByteArray &data) : m_data(data) {}

    bool ok() const { return m_ok; }
    bool atEnd() const { return m_ok && m_pos == m_data.size(); }
    int remaining() const { return m_data.size() - m_pos; }

    quint8 u8()
    {
        if (!need(1))
            return 0;
        return static_cast<quint8>(m_data.at(m_pos++));
    }
    quint16 u16()
    {
        if (!need(2))
            return 0;
        const quint16 value = qFromBigEndian<quint16>(m_data.constData() + m_pos);
        m_pos += 2;
        return value;
    }
    quint32 u32()
    {
        if (!need(4))
            return 0;
        const quint32 value = qFromBigEndian<quint32>(m_data.constData() + m_pos);
        m_pos += 4;
        return value;
    }
    quint64 u64()
    {
        if (!need(8))
            return 0;
        const quint64 value = qFromBigEndian<quint64>(m_data.constData() + m_pos);
        m_pos += 8;
        return value;
    }
    QByteArray bytes(int count)
    {
        if (count < 0 || !need(count))
            return {};
        const QByteArray value = m_data.mid(m_pos, count);
        m_pos += count;
        return value;
    }

private:
    bool need(int count)
    {
        if (!m_ok || remaining() < count) {
            m_ok = false;
            return false;
        }
        return true;
    }

    const QByteArray &m_data;
    int m_pos = 0;
    bool m_ok = true;
};

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

bool finish(const Reader &reader, QString *error, const char *what)
{
    if (!reader.ok())
        return fail(error, tr("%1 is truncated.").arg(QLatin1String(what)));
    if (!reader.atEnd())
        return fail(error, tr("%1 has %2 unexpected trailing bytes.").arg(QLatin1String(what)).arg(reader.remaining()));
    return true;
}

Owned readOwned(Reader &reader)
{
    Owned owned;
    owned.resources = reader.u32();
    for (quint32 &mask : owned.gpio)
        mask = reader.u32();
    return owned;
}

QString trimmedTag(const QByteArray &tag)
{
    return QString::fromLatin1(tag).trimmed();
}

QList<Pin> readPins(Reader &reader)
{
    QList<Pin> pins;
    const int count = reader.u8();
    for (int i = 0; i < count && reader.ok(); ++i) {
        Pin pin;
        pin.role = trimmedTag(reader.bytes(4));
        pin.label = trimmedTag(reader.bytes(4));
        const char port = static_cast<char>(reader.u8());
        pin.pinNumber = reader.u8();
        pin.portIndex = port - 'A';
        pin.gpio = QStringLiteral("P%1%2").arg(QLatin1Char(port)).arg(pin.pinNumber);
        pins.append(pin);
    }
    return pins;
}

void appendLe16(QByteArray &out, quint16 value)
{
    char bytes[2];
    qToLittleEndian(value, bytes);
    out.append(bytes, 2);
}

void appendLe32(QByteArray &out, quint32 value)
{
    char bytes[4];
    qToLittleEndian(value, bytes);
    out.append(bytes, 4);
}

void appendU8(QByteArray &out, quint8 value)
{
    out.append(static_cast<char>(value));
}

bool pinOwned(const Pin &pin, const Owned &owned)
{
    if (pin.portIndex < 0 || pin.portIndex >= gpioPorts || pin.pinNumber > 31)
        return false;
    return owned.gpio[pin.portIndex] & (1u << pin.pinNumber);
}

void clearPin(Owned &owned, const Pin &pin)
{
    if (pin.portIndex >= 0 && pin.portIndex < gpioPorts && pin.pinNumber <= 31)
        owned.gpio[pin.portIndex] &= ~(1u << pin.pinNumber);
}

void setPin(Owned &owned, const Pin &pin)
{
    if (pin.portIndex >= 0 && pin.portIndex < gpioPorts && pin.pinNumber <= 31)
        owned.gpio[pin.portIndex] |= 1u << pin.pinNumber;
}

} // namespace

bool Owned::isEmpty() const
{
    return resources == 0 && gpio[0] == 0 && gpio[1] == 0 && gpio[2] == 0 && gpio[3] == 0;
}

bool Owned::overlaps(const Owned &other) const
{
    if (resources & other.resources)
        return true;
    for (int i = 0; i < gpioPorts; ++i)
        if (gpio[i] & other.gpio[i])
            return true;
    return false;
}

Owned Owned::united(const Owned &other) const
{
    Owned result;
    result.resources = resources | other.resources;
    for (int i = 0; i < gpioPorts; ++i)
        result.gpio[i] = gpio[i] | other.gpio[i];
    return result;
}

bool Owned::operator==(const Owned &other) const
{
    if (resources != other.resources)
        return false;
    for (int i = 0; i < gpioPorts; ++i)
        if (gpio[i] != other.gpio[i])
            return false;
    return true;
}

bool Capabilities::modeAvailable(quint8 bus, quint8 mode) const
{
    if (!valid || (mode != modeController && mode != modeListener))
        return false;
    const int bit = (bus == busI2c ? 0 : 2) + (mode == modeListener ? 1 : 0);
    return (bus == busI2c || bus == busSpi) && (avail & (1u << bit));
}

bool Capabilities::pairAllowed(quint8 i2cMode, quint8 spiMode) const
{
    if (i2cMode == modeOff || spiMode == modeOff)
        return true;
    int bit = 0;
    if (i2cMode == modeController && spiMode == modeController)
        bit = 0;
    else if (i2cMode == modeController && spiMode == modeListener)
        bit = 1;
    else if (i2cMode == modeListener && spiMode == modeController)
        bit = 2;
    else
        bit = 3;
    return pairMask & (1u << bit);
}

QList<Pin> Capabilities::pins(quint8 bus) const
{
    return bus == busI2c ? i2c.pins : spi.pins;
}

const Pin *Capabilities::pinByRole(quint8 bus, const QString &role) const
{
    const QList<Pin> &list = bus == busI2c ? i2c.pins : spi.pins;
    for (const Pin &pin : list)
        if (pin.role.compare(role, Qt::CaseInsensitive) == 0)
            return &pin;
    return nullptr;
}

Owned Capabilities::candidate(quint8 bus, quint8 mode, quint8 csMask, quint8 csInput) const
{
    if (bus == busI2c)
        return mode == modeListener ? i2c.listener : i2c.controller;
    if (mode == modeController) {
        Owned owned = spi.controller;
        for (int cs = 0; cs < spi.csLabels.size(); ++cs) {
            if (csMask & (1u << cs))
                continue;
            if (const Pin *pin = pinByRole(busSpi, spi.csLabels.at(cs)))
                clearPin(owned, *pin);
        }
        return owned;
    }
    Owned owned = spi.listener;
    if (csInput != noChipSelect && csInput < spi.csLabels.size())
        if (const Pin *pin = pinByRole(busSpi, spi.csLabels.at(csInput)))
            setPin(owned, *pin);
    return owned;
}

QList<Pin> Capabilities::ownedPins(quint8 bus, const Owned &owned) const
{
    QList<Pin> result;
    for (const Pin &pin : pins(bus))
        if (pinOwned(pin, owned))
            result.append(pin);
    return result;
}

bool splitReply(const QByteArray &frame, Reply &out, QString *error)
{
    out = Reply();
    if (frame == QByteArrayLiteral("IACT")) {
        out.type = frame;
        return true;
    }
    if (frame.size() < 8)
        return fail(error, tr("Bus reply is shorter than its header."));
    out.type = frame.left(4);
    const quint32 length = qFromBigEndian<quint32>(frame.constData() + 4);
    if (length != static_cast<quint32>(frame.size() - 8))
        return fail(error, tr("Bus reply length %1 does not match %2 received bytes.").arg(length).arg(frame.size() - 8));
    if (length < 3)
        return fail(error, tr("Bus reply payload is missing the bus/request prefix."));
    out.bus = static_cast<quint8>(frame.at(8));
    out.requestId = qFromBigEndian<quint16>(frame.constData() + 9);
    out.body = frame.mid(11);
    return true;
}

bool parseCapabilities(const QByteArray &body, Capabilities &out, QString *error)
{
    out = Capabilities();
    Reader reader(body);
    out.schema = reader.u8();
    if (reader.ok() && out.schema != schemaVersion)
        return fail(error, tr("Unsupported Bus schema %1 (this application supports %2).").arg(out.schema).arg(schemaVersion));
    out.minTier = reader.u8();
    out.avail = reader.u8();
    out.pairMask = reader.u8();
    out.reqBodyMax = reader.u16();
    out.respMax = reader.u16();
    out.fifoCapacity = reader.u16();
    out.nextMax = reader.u16();
    out.timebaseHz = reader.u32();
    out.cpuHz = reader.u32();
    out.firqHigh = reader.u8();
    out.firqLow = reader.u8();
    out.firqMinMs = reader.u16();
    out.periodMinMs = reader.u32();
    out.periodMaxMs = reader.u32();

    I2cCapabilities &i2c = out.i2c;
    const int speedCount = reader.u8();
    for (int i = 0; i < speedCount && reader.ok(); ++i)
        i2c.speeds.append(reader.u32());
    i2c.timeoutMin = reader.u16();
    i2c.timeoutMax = reader.u16();
    i2c.timeoutDefault = reader.u16();
    i2c.addrMin = reader.u8();
    i2c.addrMax = reader.u8();
    i2c.readMax = reader.u16();
    i2c.writeMax = reader.u16();
    i2c.periodicMax = reader.u8();
    i2c.sniffFragMax = reader.u16();
    i2c.pins = readPins(reader);
    i2c.controller = readOwned(reader);
    i2c.listener = readOwned(reader);

    SpiCapabilities &spi = out.spi;
    spi.modeMask = reader.u8();
    spi.orderMask = reader.u8();
    const int csCount = reader.u8();
    for (int i = 0; i < csCount && reader.ok(); ++i)
        spi.csLabels.append(trimmedTag(reader.bytes(4)));
    const int sniffCount = reader.u8();
    for (int i = 0; i < sniffCount && reader.ok(); ++i)
        spi.sniffCs.append(reader.u8());
    const int sckCount = reader.u8();
    for (int i = 0; i < sckCount && reader.ok(); ++i)
        spi.sck.append(reader.u32());
    spi.xferMax = reader.u16();
    spi.periodicMax = reader.u8();
    spi.gapMin = reader.u32();
    spi.gapMax = reader.u32();
    spi.gapDefault = reader.u32();
    spi.sniffFragMax = reader.u16();
    spi.wordMin = reader.u8();
    spi.wordMax = reader.u8();
    spi.wordDefault = reader.u8();
    spi.pins = readPins(reader);
    spi.controller = readOwned(reader);
    spi.listener = readOwned(reader);

    if (!finish(reader, error, "CFG_"))
        return false;
    if (out.fifoCapacity == 0 || out.nextMax == 0 || out.nextMax > out.fifoCapacity)
        return fail(error, tr("Bus capabilities advertise an invalid FIFO (%1 slots, %2 per pull).")
                               .arg(out.fifoCapacity).arg(out.nextMax));
    if (out.periodMinMs == 0 || out.periodMinMs > out.periodMaxMs)
        return fail(error, tr("Bus capabilities advertise an invalid period range."));
    if ((out.avail & 0x01) && (i2c.speeds.isEmpty() || i2c.timeoutMin == 0 || i2c.timeoutMin > i2c.timeoutMax
                               || i2c.addrMin > i2c.addrMax || i2c.readMax == 0))
        return fail(error, tr("Bus capabilities advertise an invalid I2C controller."));
    if ((out.avail & 0x04) && (spi.sck.isEmpty() || spi.csLabels.isEmpty() || spi.xferMax == 0 || spi.modeMask == 0
                               || spi.orderMask == 0))
        return fail(error, tr("Bus capabilities advertise an invalid SPI controller."));
    if ((out.avail & 0x08) && (spi.wordMin < minWordBits || spi.wordMax > maxWordBits
                               || spi.wordDefault < spi.wordMin || spi.wordDefault > spi.wordMax
                               || spi.gapMin == 0 || spi.gapDefault < spi.gapMin || spi.gapDefault > spi.gapMax
                               || !spi.modeMask || !spi.orderMask || !spi.sniffFragMax || spi.sniffFragMax > 128))
        return fail(error, tr("Bus capabilities advertise invalid SPI listener settings."));
    for (quint8 index : spi.sniffCs)
        if (index >= spi.csLabels.size())
            return fail(error, tr("Bus capabilities advertise an unknown sniffer CS %1.").arg(index));
    out.valid = true;
    return true;
}

bool parseAck(quint8 bus, const QByteArray &body, Ack &out, QString *error)
{
    out = Ack();
    Reader reader(body);
    out.command = reader.bytes(4);
    if (out.command == "INIT") {
        out.mode = reader.u8();
        if (bus == busI2c) {
            if (out.mode == modeController) {
                out.speedHz = reader.u32();
                out.timeoutMs = reader.u16();
            }
        } else if (out.mode == modeController) {
            out.spiMode = reader.u8();
            out.bitOrder = reader.u8();
            out.sckHz = reader.u32();
            out.csMask = reader.u8();
        } else {
            out.spiMode = reader.u8();
            out.bitOrder = reader.u8();
            out.csInput = reader.u8();
            out.gapUs = reader.u32();
            out.wordBits = reader.u8();
            if (out.wordBits < minWordBits || out.wordBits > maxWordBits)
                return fail(error, tr("ACK_ INIT reports an invalid SPI word width."));
        }
        out.owned = readOwned(reader);
        if (reader.ok() && out.mode != modeController && out.mode != modeListener)
            return fail(error, tr("ACK_ INIT reports unknown mode %1.").arg(out.mode));
    } else if (out.command == "WRIT") {
        out.addr = reader.u8();
        out.regSize = reader.u8();
        out.reg = reader.u16();
        out.length = reader.u16();
    } else if (out.command == "RD_P" || out.command == "XF_P") {
        out.key = reader.u8();
        out.revision = reader.u16();
        out.periodMs = reader.u32();
    } else if (out.command == "STOP") {
        out.key = reader.u8();
    } else if (out.command == "CLER") {
        out.cleared = reader.u16();
    } else if (out.command != "SYNC" && out.command != "DEIN" && reader.ok()) {
        return fail(error, tr("ACK_ for unexpected command %1.").arg(QString::fromLatin1(out.command)));
    }
    return finish(reader, error, "ACK_");
}

bool parseFail(const QByteArray &body, Fail &out, QString *error)
{
    out = Fail();
    Reader reader(body);
    out.command = reader.bytes(4);
    out.code = reader.u16();
    out.detail = reader.u16();
    return finish(reader, error, "FAIL");
}

bool parseScan(const QByteArray &body, QList<quint8> &out, QString *error)
{
    out.clear();
    Reader reader(body);
    const int count = reader.u8();
    for (int i = 0; i < count && reader.ok(); ++i)
        out.append(reader.u8());
    return finish(reader, error, "SCAN");
}

bool parseRead(const QByteArray &body, ReadResult &out, QString *error)
{
    out = ReadResult();
    Reader reader(body);
    out.addr = reader.u8();
    out.regSize = reader.u8();
    out.reg = reader.u16();
    out.length = reader.u16();
    out.data = reader.bytes(out.length);
    return finish(reader, error, "READ");
}

bool parseXfer(const QByteArray &body, XferResult &out, QString *error)
{
    out = XferResult();
    Reader reader(body);
    out.cs = reader.u8();
    const quint16 length = reader.u16();
    out.rx = reader.bytes(length);
    return finish(reader, error, "XFER");
}

bool parseStatus(const QByteArray &body, Status &out, QString *error)
{
    out = Status();
    Reader reader(body);
    out.state = reader.u8();
    out.mode = reader.u8();
    for (quint8 &setting : out.settings)
        setting = reader.u8();
    out.value0 = reader.u32();
    out.value1 = reader.u32();
    out.fifoCount = reader.u16();
    out.fifoCapacity = reader.u16();
    out.epoch = reader.u32();
    out.nextSeq = reader.u32();
    out.fifoDropped = reader.u32();
    out.missedDeadlines = reader.u32();
    out.captureOverruns = reader.u32();
    out.cleared = reader.u32();
    out.timeouts = reader.u32();
    out.errors = reader.u32();
    out.lastError = reader.u16();
    const int tasks = reader.u8();
    for (int i = 0; i < tasks && reader.ok(); ++i) {
        TaskStatus task;
        task.key = reader.u8();
        task.revision = reader.u16();
        task.periodMs = reader.u32();
        task.runs = reader.u32();
        task.missed = reader.u32();
        task.regSize = reader.u8();
        task.reg = reader.u16();
        task.length = reader.u16();
        out.tasks.append(task);
    }
    out.nowUs = reader.u64();
    return finish(reader, error, "STAT");
}

namespace {

bool parseRecord(quint8 bus, quint32 epoch, const QByteArray &bytes, Record &out, QString *error)
{
    out = Record();
    out.bus = bus;
    out.epoch = epoch;
    Reader reader(bytes);
    reader.u16();
    const quint8 kind = reader.u8();
    out.status = reader.u8();
    out.flags = reader.u16();
    out.seq = reader.u32();
    out.timeUs = reader.u64();
    switch (kind) {
    case 1:
        out.kind = Kind::I2cPeriodic;
        out.scheduledUs = reader.u64();
        out.addr = reader.u8();
        out.regSize = reader.u8();
        out.reg = reader.u16();
        out.length = reader.u16();
        out.revision = reader.u16();
        out.rx = reader.bytes(reader.u16());
        break;
    case 2:
        out.kind = Kind::SpiPeriodic;
        out.scheduledUs = reader.u64();
        out.cs = reader.u8();
        out.revision = reader.u16();
        out.tx = reader.bytes(reader.u16());
        out.rx = reader.bytes(reader.u16());
        out.length = static_cast<quint16>(out.tx.size());
        break;
    case 3: {
        out.kind = Kind::I2cSniff;
        out.sequenceId = reader.u32();
        out.partialBits = reader.u8();
        out.partialMosi = reader.u8();
        const int count = reader.u16();
        out.rx = reader.bytes(count);
        out.ack = reader.bytes((count + 7) / 8);
        out.durationUs = reader.u32();
        break;
    }
    case 4: {
        out.kind = Kind::SpiSniff;
        out.sequenceId = reader.u32();
        out.cs = reader.u8();
        out.partialBits = reader.u8();
        out.partialMosi = reader.u16();
        out.partialMiso = reader.u16();
        out.wordBits = reader.u8();
        const int count = reader.u16();
        if (bus != busSpi || out.wordBits < minWordBits || out.wordBits > maxWordBits || count > 128
            || out.partialBits >= out.wordBits || bool(out.flags & FlagPartial) != (out.partialBits != 0)
            || (out.partialMosi >> out.partialBits) || (out.partialMiso >> out.partialBits))
            return fail(error, tr("Invalid SPI listener word or partial length."));
        const int size = count * (out.wordBits > 8 ? 2 : 1);
        out.tx = reader.bytes(size);
        out.rx = reader.bytes(size);
        out.durationUs = reader.u32();
        break;
    }
    case 5:
        out.kind = Kind::Marker;
        out.markerReason = reader.u8();
        out.markerCount = reader.u32();
        break;
    default:
        return fail(error, tr("Unknown Bus record kind %1.").arg(kind));
    }
    if (reader.ok() && out.status > 7)
        return fail(error, tr("Unknown Bus record status %1.").arg(out.status));
    return finish(reader, error, "Bus record");
}

} // namespace

bool parseData(quint8 bus, const QByteArray &body, DataBatch &out, QString *error)
{
    out = DataBatch();
    out.bus = bus;
    Reader reader(body);
    out.epoch = reader.u32();
    out.count = reader.u16();
    out.remaining = reader.u16();
    out.capacity = reader.u16();
    out.fifoDropped = reader.u32();
    out.missedDeadlines = reader.u32();
    out.captureOverruns = reader.u32();
    out.cleared = reader.u32();
    if (!reader.ok())
        return fail(error, tr("DATA header is truncated."));
    for (int i = 0; i < out.count; ++i) {
        if (reader.remaining() < 2)
            return fail(error, tr("DATA record %1 of %2 is missing.").arg(i + 1).arg(out.count));
        const int offset = body.size() - reader.remaining();
        const int length = qFromBigEndian<quint16>(body.constData() + offset);
        if (length < recordHeaderSize || length > reader.remaining())
            return fail(error, tr("DATA record %1 has invalid length %2.").arg(i + 1).arg(length));
        Record record;
        if (!parseRecord(bus, out.epoch, reader.bytes(length), record, error))
            return false;
        out.records.append(record);
    }
    return finish(reader, error, "DATA");
}

bool parseFirq(const QByteArray &body, QList<FirqEntry> &out, QString *error)
{
    out.clear();
    Reader reader(body);
    const int count = reader.u8();
    for (int i = 0; i < count && reader.ok(); ++i) {
        FirqEntry entry;
        entry.bus = reader.u8();
        entry.occupancy = reader.u16();
        entry.capacity = reader.u16();
        entry.dropped = reader.u32();
        out.append(entry);
    }
    return finish(reader, error, "FIRQ");
}

QByteArray initI2cControllerArgs(quint32 speedHz, quint16 timeoutMs)
{
    QByteArray out;
    appendU8(out, modeController);
    appendLe32(out, speedHz);
    appendLe16(out, timeoutMs);
    return out;
}

QByteArray initListenerArgs()
{
    QByteArray out;
    appendU8(out, modeListener);
    return out;
}

QByteArray initSpiControllerArgs(quint8 spiMode, quint8 bitOrder, quint32 sckHz, quint8 csMask)
{
    QByteArray out;
    appendU8(out, modeController);
    appendU8(out, spiMode);
    appendU8(out, bitOrder);
    appendLe32(out, sckHz);
    appendU8(out, csMask);
    return out;
}

QByteArray initSpiListenerArgs(quint8 spiMode, quint8 bitOrder, quint8 csInput, quint32 gapUs, quint8 wordBits)
{
    QByteArray out;
    appendU8(out, modeListener);
    appendU8(out, spiMode);
    appendU8(out, bitOrder);
    appendU8(out, csInput);
    appendLe32(out, gapUs);
    appendU8(out, wordBits);
    return out;
}

QByteArray readArgs(quint8 addr, quint8 regSize, quint16 reg, quint16 length)
{
    QByteArray out;
    appendU8(out, addr);
    appendU8(out, regSize);
    appendLe16(out, reg);
    appendLe16(out, length);
    return out;
}

QByteArray writeArgs(quint8 addr, quint8 regSize, quint16 reg, const QByteArray &data)
{
    QByteArray out = readArgs(addr, regSize, reg, static_cast<quint16>(data.size()));
    out.append(data);
    return out;
}

QByteArray readPeriodicArgs(quint8 addr, quint8 regSize, quint16 reg, quint16 length, quint32 periodMs)
{
    QByteArray out = readArgs(addr, regSize, reg, length);
    appendLe32(out, periodMs);
    return out;
}

QByteArray transferArgs(quint8 cs, const QByteArray &tx)
{
    QByteArray out;
    appendU8(out, cs);
    appendLe16(out, static_cast<quint16>(tx.size()));
    out.append(tx);
    return out;
}

QByteArray transferPeriodicArgs(quint8 cs, quint32 periodMs, const QByteArray &tx)
{
    QByteArray out;
    appendU8(out, cs);
    appendLe16(out, static_cast<quint16>(tx.size()));
    appendLe32(out, periodMs);
    out.append(tx);
    return out;
}

QByteArray stopArgs(int key)
{
    QByteArray out;
    if (key >= 0)
        appendU8(out, static_cast<quint8>(key));
    return out;
}

QByteArray nextArgs(quint16 maxRecords)
{
    QByteArray out;
    appendLe16(out, maxRecords);
    return out;
}

QString busName(quint8 bus)
{
    switch (bus) {
    case busI2c: return QStringLiteral("I2C");
    case busSpi: return QStringLiteral("SPI");
    default: return QStringLiteral("bus %1").arg(bus);
    }
}

QString modeName(quint8 mode)
{
    switch (mode) {
    case modeController: return QStringLiteral("controller");
    case modeListener: return QStringLiteral("listener");
    default: return QStringLiteral("off");
    }
}

QString stateName(quint8 state)
{
    static const char *names[] = {"off", "ready", "busy", "listening", "stopped", "fault"};
    return state < 6 ? QString::fromLatin1(names[state]) : QStringLiteral("unknown");
}

QString errorName(quint16 code)
{
    static const char *names[] = {"MALFORMED", "UNKNOWN_CMD", "INVALID_BUS", "INVALID_PARAM", "STATE",
                                  "BUSY", "RESOURCE", "PERIOD", "TASK_LIMIT", "NO_TASK", "TIMEOUT",
                                  "NACK_ADDR", "NACK_DATA", "ARB_LOST", "BUS_ERROR", "STUCK", "FRAMING",
                                  "RX_OVERFLOW", "ABORTED", "UNSUPPORTED"};
    if (code >= ErrMalformed && code <= ErrUnsupported)
        return QString::fromLatin1(names[code - ErrMalformed]);
    return QStringLiteral("0x%1").arg(code, 4, 16, QLatin1Char('0'));
}

QString errorDescription(quint16 code, quint16 detail)
{
    switch (code) {
    case ErrMalformed: return tr("The device rejected a malformed request.");
    case ErrUnknownCmd: return tr("The firmware does not know this Bus command.");
    case ErrInvalidBus: return tr("Invalid bus selection.");
    case ErrInvalidParam: return tr("A parameter is out of range for this board.");
    case ErrState: return tr("The session is not in a state that allows this operation.");
    case ErrBusy: return tr("The bus is busy with another request.");
    case ErrResource: return tr("The required pins or peripheral are in use by another instrument.");
    case ErrPeriod: return tr("Schedule too dense: utilisation would be %1.%2%.").arg(detail / 10).arg(detail % 10);
    case ErrTaskLimit: return tr("No free periodic task slot.");
    case ErrNoTask: return tr("No periodic task with that key.");
    case ErrTimeout: return tr("The transfer timed out.");
    case ErrNackAddr: return tr("No acknowledge for the address.");
    case ErrNackData: return tr("Byte %1 after the address was not acknowledged.").arg(detail);
    case ErrArbLost: return tr("Arbitration lost (another controller is active).");
    case ErrBusError: return tr("Bus error (misplaced START/STOP).");
    case ErrStuck: return tr("A bus line stays low; check wiring and pull-ups, then release and initialize again.");
    case ErrFraming: return tr("Request framing was lost; outstanding Bus requests were discarded.");
    case ErrRxOverflow: return tr("The device request queue was full; the request was not executed.");
    case ErrAborted: return tr("The request was aborted by Stop.");
    case ErrUnsupported: return tr("This operation or mode is not supported on this bus or board.");
    default: return tr("Device error %1.").arg(errorName(code));
    }
}

QString recordStatusName(quint8 status)
{
    static const char *names[] = {"OK", "NACK_ADDR", "NACK_DATA", "ARB_LOST", "BUS_ERROR", "TIMEOUT", "STUCK", "ABORTED"};
    return status < 8 ? QString::fromLatin1(names[status]) : QStringLiteral("STATUS_%1").arg(status);
}

QStringList flagNames(quint16 flags)
{
    static const char *names[] = {"START", "RESTART", "END", "CONT", "PARTIAL", "ERROR",
                                  "GAP", "HAS_ADDR", "UNCERTAIN_ALIGN", "RESYNC", "CS_MODE"};
    QStringList result;
    for (int bit = 0; bit < 11; ++bit)
        if (flags & (1u << bit))
            result.append(QString::fromLatin1(names[bit]));
    if (flags & 0xF800)
        result.append(QStringLiteral("0x%1").arg(flags & 0xF800, 4, 16, QLatin1Char('0')));
    return result;
}

QString kindName(Kind kind)
{
    switch (kind) {
    case Kind::I2cPeriodic: return QStringLiteral("i2c_periodic");
    case Kind::SpiPeriodic: return QStringLiteral("spi_periodic");
    case Kind::I2cSniff: return QStringLiteral("i2c_sniff");
    case Kind::SpiSniff: return QStringLiteral("spi_sniff");
    case Kind::Marker: return QStringLiteral("marker");
    }
    return QStringLiteral("unknown");
}

QString markerReasonName(quint8 reason)
{
    switch (reason) {
    case 1: return QStringLiteral("capture_overrun");
    case 2: return QStringLiteral("manual_sync");
    default: return QStringLiteral("reason_%1").arg(reason);
    }
}

quint32 i2cWireTimeUs(quint32 speedHz, quint8 regSize, quint16 length, bool read)
{
    if (speedHz == 0)
        return 0;
    const quint64 bits = 11u + 9u * regSize + ((read && regSize) ? 10u : 0u) + 9u * length;
    return static_cast<quint32>((bits * 1000000u + speedHz - 1) / speedHz);
}

quint32 spiWireTimeUs(quint32 sckHz, quint16 length)
{
    if (sckHz == 0)
        return 0;
    const quint64 bits = 8u * length;
    return static_cast<quint32>((bits * 1000000u + sckHz - 1) / sckHz) + 20u;
}

bool parseHex(const QString &text, QByteArray &out, QString *error)
{
    out.clear();
    QString normalized = text.toLower();
    for (QChar &c : normalized)
        if (c == QLatin1Char(',') || c == QLatin1Char(':') || c == QLatin1Char('-'))
            c = QLatin1Char(' ');
    QByteArray digits;
    for (QString token : normalized.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        token = token.trimmed();
        if (token.startsWith(QLatin1String("0x")))
            token.remove(0, 2);
        if (token.isEmpty() || token.size() % 2)
            return fail(error, tr("Hex token '%1' needs an even number of digits.").arg(token));
        for (const QChar c : token)
            if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9')) || (c >= QLatin1Char('a') && c <= QLatin1Char('f'))))
                return fail(error, tr("'%1' is not a hexadecimal digit.").arg(c));
        digits.append(token.toLatin1());
    }
    out = QByteArray::fromHex(digits);
    return true;
}

QString toHex(const QByteArray &data)
{
    return QString::fromLatin1(data.toHex(' ')).toUpper();
}

} // namespace BusWire
