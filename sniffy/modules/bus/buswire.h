#ifndef BUSWIRE_H
#define BUSWIRE_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Binary Bus instrument payloads (LEO_cube Plans/Bus protocol contract.md, schema 2).
// Requests are little-endian, replies big-endian. Qt Core only: shared by native, Wasm and tests.
namespace BusWire {

constexpr quint8 busI2c = 1;
constexpr quint8 busSpi = 2;
constexpr quint8 modeOff = 0;
constexpr quint8 modeController = 1;
constexpr quint8 modeListener = 2;
constexpr quint8 schemaVersion = 2;
constexpr quint8 minWordBits = 4, maxWordBits = 16;
constexpr quint8 wholeSession = 0xFF;
constexpr quint8 noChipSelect = 0xFF;
constexpr int recordHeaderSize = 18;
constexpr int gpioPorts = 4;

enum class Kind : quint8 { I2cPeriodic = 1, SpiPeriodic = 2, I2cSniff = 3, SpiSniff = 4, Marker = 5 };

enum RecordFlag : quint16 {
    FlagStart = 0x0001,
    FlagRestart = 0x0002,
    FlagEnd = 0x0004,
    FlagCont = 0x0008,
    FlagPartial = 0x0010,
    FlagError = 0x0020,
    FlagGap = 0x0040,
    FlagHasAddr = 0x0080,
    FlagUncertainAlign = 0x0100,
    FlagResync = 0x0200,
    FlagCsMode = 0x0400,
};

enum ErrorCode : quint16 {
    ErrMalformed = 0x6001,
    ErrUnknownCmd = 0x6002,
    ErrInvalidBus = 0x6003,
    ErrInvalidParam = 0x6004,
    ErrState = 0x6005,
    ErrBusy = 0x6006,
    ErrResource = 0x6007,
    ErrPeriod = 0x6008,
    ErrTaskLimit = 0x6009,
    ErrNoTask = 0x600A,
    ErrTimeout = 0x600B,
    ErrNackAddr = 0x600C,
    ErrNackData = 0x600D,
    ErrArbLost = 0x600E,
    ErrBusError = 0x600F,
    ErrStuck = 0x6010,
    ErrFraming = 0x6011,
    ErrRxOverflow = 0x6012,
    ErrAborted = 0x6013,
    ErrUnsupported = 0x6014,
};

struct Owned {
    quint32 resources = 0;
    quint32 gpio[gpioPorts] = {0, 0, 0, 0};

    bool isEmpty() const;
    bool overlaps(const Owned &other) const;
    Owned united(const Owned &other) const;
    bool operator==(const Owned &other) const;
    bool operator!=(const Owned &other) const { return !(*this == other); }
};

struct Pin {
    QString role;   // "SCL", "MISO", "CS0", ...
    QString label;  // board connector label, e.g. "D15"
    QString gpio;   // "PB8"
    int portIndex = 0;
    int pinNumber = 0;
};

struct I2cCapabilities {
    QList<quint32> speeds;
    quint16 timeoutMin = 0, timeoutMax = 0, timeoutDefault = 0;
    quint8 addrMin = 0, addrMax = 0;
    quint16 readMax = 0, writeMax = 0;
    quint8 periodicMax = 0;
    quint16 sniffFragMax = 0;
    QList<Pin> pins;
    Owned controller, listener;
};

struct SpiCapabilities {
    quint8 modeMask = 0, orderMask = 0;
    QStringList csLabels;
    QList<quint8> sniffCs;
    QList<quint32> sck; // descending
    quint16 xferMax = 0;
    quint8 periodicMax = 0;
    quint32 gapMin = 0, gapMax = 0, gapDefault = 0;
    quint8 wordMin = 0, wordMax = 0, wordDefault = 0;
    quint16 sniffFragMax = 0;
    QList<Pin> pins;
    Owned controller, listener; // controller includes every CS, listener none
};

struct Capabilities {
    bool valid = false;
    quint8 schema = 0, minTier = 0, avail = 0, pairMask = 0;
    quint16 reqBodyMax = 0, respMax = 0, fifoCapacity = 0, nextMax = 0;
    quint32 timebaseHz = 0, cpuHz = 0;
    quint8 firqHigh = 0, firqLow = 0;
    quint16 firqMinMs = 0;
    quint32 periodMinMs = 0, periodMaxMs = 0;
    I2cCapabilities i2c;
    SpiCapabilities spi;

    bool modeAvailable(quint8 bus, quint8 mode) const;
    bool pairAllowed(quint8 i2cMode, quint8 spiMode) const;
    QList<Pin> pins(quint8 bus) const;
    const Pin *pinByRole(quint8 bus, const QString &role) const;
    // Resources a session would own: SPI controller only its enabled CS lines,
    // SPI listener plus the observed CS input.
    Owned candidate(quint8 bus, quint8 mode, quint8 csMask = 0, quint8 csInput = noChipSelect) const;
    // Pins of `bus` that `owned` covers.
    QList<Pin> ownedPins(quint8 bus, const Owned &owned) const;
};

struct Reply {
    QByteArray type;    // "ACK_", "FAIL", ... or "IACT"
    quint8 bus = 0;
    quint16 requestId = 0;
    QByteArray body;    // payload after the bus/req_id prefix
};

struct Ack {
    QByteArray command;
    quint8 mode = 0;
    quint32 speedHz = 0;
    quint16 timeoutMs = 0;
    quint8 spiMode = 0, bitOrder = 0, csMask = 0, csInput = noChipSelect;
    quint8 wordBits = 0;
    quint32 sckHz = 0, gapUs = 0;
    Owned owned;
    quint8 addr = 0, regSize = 0;
    quint16 reg = 0, length = 0;
    quint8 key = 0;
    quint16 revision = 0;
    quint32 periodMs = 0;
    quint16 cleared = 0;
};

struct Fail {
    QByteArray command;
    quint16 code = 0;
    quint16 detail = 0;
};

struct ReadResult {
    quint8 addr = 0, regSize = 0;
    quint16 reg = 0, length = 0;
    QByteArray data;
};

struct XferResult {
    quint8 cs = 0;
    QByteArray rx;
};

struct TaskStatus {
    quint8 key = 0;
    quint16 revision = 0;
    quint32 periodMs = 0, runs = 0, missed = 0;
    quint8 regSize = 0;
    quint16 reg = 0, length = 0;
};

struct Status {
    quint8 state = 0, mode = 0;
    quint8 settings[4] = {0, 0, 0, 0};
    quint32 value0 = 0, value1 = 0;
    quint16 fifoCount = 0, fifoCapacity = 0;
    quint32 epoch = 0, nextSeq = 0;
    quint32 fifoDropped = 0, missedDeadlines = 0, captureOverruns = 0, cleared = 0;
    quint32 timeouts = 0, errors = 0;
    quint16 lastError = 0;
    QList<TaskStatus> tasks;
    quint64 nowUs = 0;
};

struct Record {
    quint8 bus = 0;
    quint32 epoch = 0;
    Kind kind = Kind::Marker;
    quint8 status = 0;
    quint16 flags = 0;
    quint32 seq = 0;
    quint64 timeUs = 0;
    quint64 scheduledUs = 0;        // periodic records
    quint16 revision = 0;           // periodic records
    quint8 addr = 0, regSize = 0;   // I2C periodic
    quint16 reg = 0, length = 0;    // I2C periodic
    quint8 cs = noChipSelect;       // SPI periodic CS, SPI sniff observed CS
    QByteArray tx;                  // SPI periodic TX, SPI sniff MOSI
    QByteArray rx;                  // I2C data, SPI periodic RX, I2C sniff bytes, SPI sniff MISO
    QByteArray ack;                 // I2C sniff ACK bits (LSB first)
    quint32 sequenceId = 0;         // I2C sniff txn_id, SPI sniff burst_id
    quint8 partialBits = 0;
    quint8 wordBits = 0;
    quint16 partialMosi = 0;        // I2C sniff partial_val, SPI sniff partial_mosi
    quint16 partialMiso = 0;
    quint32 durationUs = 0;
    quint8 markerReason = 0;
    quint32 markerCount = 0;
};

struct DataBatch {
    quint8 bus = 0;
    quint32 epoch = 0;
    quint16 count = 0, remaining = 0, capacity = 0;
    quint32 fifoDropped = 0, missedDeadlines = 0, captureOverruns = 0, cleared = 0;
    QList<Record> records;
};

struct FirqEntry {
    quint8 bus = 0;
    quint16 occupancy = 0, capacity = 0;
    quint32 dropped = 0;
};

// `frame` is what follows "BUS_" after delimiter removal: type[4] len:u32BE payload, or "IACT".
bool splitReply(const QByteArray &frame, Reply &out, QString *error = nullptr);
bool parseCapabilities(const QByteArray &body, Capabilities &out, QString *error = nullptr);
bool parseAck(quint8 bus, const QByteArray &body, Ack &out, QString *error = nullptr);
bool parseFail(const QByteArray &body, Fail &out, QString *error = nullptr);
bool parseScan(const QByteArray &body, QList<quint8> &out, QString *error = nullptr);
bool parseRead(const QByteArray &body, ReadResult &out, QString *error = nullptr);
bool parseXfer(const QByteArray &body, XferResult &out, QString *error = nullptr);
bool parseStatus(const QByteArray &body, Status &out, QString *error = nullptr);
bool parseData(quint8 bus, const QByteArray &body, DataBatch &out, QString *error = nullptr);
bool parseFirq(const QByteArray &body, QList<FirqEntry> &out, QString *error = nullptr);

QByteArray initI2cControllerArgs(quint32 speedHz, quint16 timeoutMs);
QByteArray initListenerArgs();
QByteArray initSpiControllerArgs(quint8 spiMode, quint8 bitOrder, quint32 sckHz, quint8 csMask);
QByteArray initSpiListenerArgs(quint8 spiMode, quint8 bitOrder, quint8 csInput, quint32 gapUs, quint8 wordBits);
QByteArray readArgs(quint8 addr, quint8 regSize, quint16 reg, quint16 length);
QByteArray writeArgs(quint8 addr, quint8 regSize, quint16 reg, const QByteArray &data);
QByteArray readPeriodicArgs(quint8 addr, quint8 regSize, quint16 reg, quint16 length, quint32 periodMs);
QByteArray transferArgs(quint8 cs, const QByteArray &tx);
QByteArray transferPeriodicArgs(quint8 cs, quint32 periodMs, const QByteArray &tx);
QByteArray stopArgs(int key = -1);
QByteArray nextArgs(quint16 maxRecords);

QString busName(quint8 bus);
QString modeName(quint8 mode);
QString stateName(quint8 state);
QString errorName(quint16 code);
QString errorDescription(quint16 code, quint16 detail = 0);
QString recordStatusName(quint8 status);
QStringList flagNames(quint16 flags);
QString kindName(Kind kind);
QString markerReasonName(quint8 reason);

// Wire time estimates from contract section 2 (microseconds).
quint32 i2cWireTimeUs(quint32 speedHz, quint8 regSize, quint16 length, bool read);
quint32 spiWireTimeUs(quint32 sckHz, quint16 length);

// Strict even-length hex ("0A ff", "0aff", "0x0a,0xff"); empty string -> empty array.
bool parseHex(const QString &text, QByteArray &out, QString *error = nullptr);
QString toHex(const QByteArray &data);

} // namespace BusWire

#endif // BUSWIRE_H
