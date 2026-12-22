#ifndef BUS_TEST_FRAMES_H
#define BUS_TEST_FRAMES_H

// Hand-built Bus replies (contract schema 2) shared by the Bus and mediator tests.
// Frames are what follows "BUS_" once the CA FE FA DE delimiter is removed.

#include <QByteArray>
#include <QList>
#include <QtEndian>

namespace BusTestFrames {

struct Writer {
    QByteArray bytes;
    Writer &u8(quint32 v) { bytes.append(char(v & 0xFF)); return *this; }
    Writer &u16(quint32 v) { return u8(v >> 8).u8(v); }
    Writer &u32(quint32 v) { return u16(v >> 16).u16(v); }
    Writer &u64(quint64 v) { return u32(quint32(v >> 32)).u32(quint32(v)); }
    Writer &raw(const QByteArray &v) { bytes.append(v); return *this; }
    Writer &owned(quint32 resources, quint32 a, quint32 b, quint32 c, quint32 d)
    {
        return u32(resources).u32(a).u32(b).u32(c).u32(d);
    }
    Writer &pin(const char *role, const char *label, char port, quint8 number)
    {
        return raw(QByteArray(role).leftJustified(4, ' ', true))
            .raw(QByteArray(label).leftJustified(4, ' ', true))
            .u8(quint8(port))
            .u8(number);
    }
};

inline QByteArray reply(const QByteArray &type, quint8 bus, quint16 requestId, const QByteArray &body)
{
    Writer w;
    w.raw(type).u32(quint32(3 + body.size())).u8(bus).u16(requestId).raw(body);
    return w.bytes;
}

constexpr quint32 i2cResource = 0x04000000;
constexpr quint32 spiResource = 0x08000000;

// The capability report of the NUCLEO-G474RE firmware (contract section 8).
inline QByteArray g474Capabilities()
{
    Writer w;
    w.u8(2).u8(2).u8(0x0F).u8(0x0F);
    w.u16(512).u16(1024).u16(16).u16(16);
    w.u32(1000000).u32(1000000).u8(8).u8(3).u16(200);
    w.u32(1).u32(3600000);
    // I2C
    w.u8(2).u32(100000).u32(400000);
    w.u16(1).u16(1000).u16(25);
    w.u8(0x08).u8(0x77).u16(256).u16(256).u8(4).u16(64);
    w.u8(2).pin("SCL", "D15", 'B', 8).pin("SDA", "D14", 'B', 9);
    w.owned(i2cResource, 0, 0x300, 0, 0).owned(0, 0, 0x300, 0, 0);
    // SPI
    w.u8(0x0F).u8(0x03);
    w.u8(3).raw("CS0 CS1 CS2 ");
    w.u8(1).u8(0);
    w.u8(5).u32(10500000).u32(5250000).u32(2625000).u32(1312500).u32(656250);
    w.u16(256).u8(3);
    w.u32(10).u32(1000000).u32(1000).u16(128).u8(4).u8(16).u8(8);
    w.u8(6)
        .pin("SCK", "30", 'B', 13)
        .pin("MISO", "D2", 'A', 10)
        .pin("MOSI", "26", 'B', 15)
        .pin("CS0", "D4", 'B', 5)
        .pin("CS1", "D7", 'A', 8)
        .pin("CS2", "PD2", 'D', 2);
    w.owned(spiResource, 0x500, 0xA020, 0, 0x4).owned(0, 0x400, 0xA000, 0, 0);
    return reply("CFG_", 0, 0, w.bytes);
}

inline QByteArray ackI2cController(quint16 id, quint32 speedHz = 100000, quint16 timeoutMs = 25)
{
    Writer w;
    w.raw("INIT").u8(1).u32(speedHz).u16(timeoutMs).owned(i2cResource, 0, 0x300, 0, 0);
    return reply("ACK_", 1, id, w.bytes);
}

inline QByteArray ackI2cListener(quint16 id)
{
    Writer w;
    w.raw("INIT").u8(2).owned(0, 0, 0x300, 0, 0);
    return reply("ACK_", 1, id, w.bytes);
}

inline QByteArray ackSpiController(quint16 id, quint8 csMask = 1, quint32 sckHz = 1312500)
{
    Writer w;
    w.raw("INIT").u8(1).u8(0).u8(0).u32(sckHz).u8(csMask).owned(spiResource, 0x400, 0xA020, 0, 0);
    return reply("ACK_", 2, id, w.bytes);
}

inline QByteArray ackSpiListener(quint16 id, quint32 gapUs = 1000, quint8 wordBits = 8)
{
    Writer w;
    w.raw("INIT").u8(2).u8(0).u8(0).u8(0xFF).u32(gapUs).u8(wordBits).owned(0, 0x400, 0xA000, 0, 0);
    return reply("ACK_", 2, id, w.bytes);
}

inline QByteArray ack(quint8 bus, quint16 id, const QByteArray &command, const QByteArray &data = QByteArray())
{
    return reply("ACK_", bus, id, command + data);
}

inline QByteArray failure(quint8 bus, quint16 id, const QByteArray &command, quint16 code, quint16 detail = 0)
{
    Writer w;
    w.raw(command).u16(code).u16(detail);
    return reply("FAIL", bus, id, w.bytes);
}

// STAT for a session that is off (or for the given mode/state with no tasks).
inline QByteArray status(quint8 bus, quint16 id, quint8 mode = 0, quint8 state = 0, quint16 fifoCount = 0)
{
    Writer w;
    w.u8(state).u8(mode).u8(0).u8(0).u8(0).u8(0).u32(0).u32(0);
    w.u16(fifoCount).u16(16).u32(1).u32(0);
    w.u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u16(0).u8(0).u64(123456);
    return reply("STAT", bus, id, w.bytes);
}

inline QByteArray emptyData(quint8 bus, quint16 id, quint16 remaining = 0, quint32 epoch = 1)
{
    Writer w;
    w.u32(epoch).u16(0).u16(remaining).u16(16).u32(0).u32(0).u32(0).u32(0);
    return reply("DATA", bus, id, w.bytes);
}

inline QByteArray firq(quint8 bus, quint16 occupancy, quint16 capacity = 16)
{
    Writer w;
    w.u8(1).u8(bus).u16(occupancy).u16(capacity).u32(0);
    return reply("FIRQ", 0, 0, w.bytes);
}

struct Request {
    QByteArray command;
    quint8 bus = 0;
    quint16 id = 0;
    QByteArray args;
    bool valid = false;
};

// Decodes "BUS_:" len:u32LE ":" body ";" as written by the application.
inline Request parseRequest(const QByteArray &frame)
{
    Request r;
    if (!frame.startsWith("BUS_:") || frame.size() < 11)
        return r;
    const quint32 length = qFromLittleEndian<quint32>(frame.constData() + 5);
    if (frame.size() != int(11 + length) || frame.at(9) != ':' || !frame.endsWith(';'))
        return r;
    const QByteArray body = frame.mid(10, int(length));
    if (body == "CFG?") {
        r.command = body;
        r.valid = true;
        return r;
    }
    if (body.size() < 8 || body.at(4) != ':')
        return r;
    r.command = body.left(4);
    r.bus = quint8(body.at(5));
    r.id = qFromLittleEndian<quint16>(body.constData() + 6);
    r.args = body.mid(8);
    r.valid = true;
    return r;
}

} // namespace BusTestFrames

#endif // BUS_TEST_FRAMES_H
