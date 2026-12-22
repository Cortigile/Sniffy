// A standalone Wasm test page: no login, real device access or native AgentBridge.
#include "../bus_test_frames.h"
#include "communication/protocolcodec.h"
#include "graphics/graphics.h"
#include "gui/widgetbuttons.h"
#include "gui/widgetselection.h"
#include "modules/bus/buscontroller.h"
#include "modules/bus/busrecordmodel.h"
#include "modules/bus/buswindow.h"
#include "platform/web/webtransport.h"
#include <QApplication>
#include <QJsonArray>
#include <QTabWidget>
#include <QTimer>
#include <emscripten.h>

using namespace BusTestFrames;

static void check(bool ok, const char *message)
{
    if (!ok) {
        EM_ASM({ document.title = 'FAIL: ' + UTF8ToString($0); }, message);
        qFatal("%s", message);
    }
}

static QByteArray answer(const Request &r, int pulls, bool listening)
{
    if (r.command == "CFG?")
        return g474Capabilities();
    if (r.command == "STAT") {
        if (!listening)
            return status(r.bus, r.id);
        Writer w;
        w.u8(3).u8(2).u8(0).u8(0).u8(0xff).u8(12).u32(1000).u32(0);
        w.u16(0).u16(16).u32(1).u32(pulls + 1);
        w.u32(pulls >= 2 ? 2 : 0).u32(0).u32(0).u32(0).u32(0).u32(0).u16(0).u8(0).u64(0xcafefade);
        return reply("STAT", 2, r.id, w.bytes);
    }
    if (r.command == "INIT") {
        check(r.bus == 2 && r.args == QByteArray::fromHex("020000ffe80300000c"), "listener INIT");
        return ackSpiListener(r.id, 1000, 12);
    }
    check(r.command == "NEXT" && r.bus == 2, "unexpected write");
    Writer w;
    w.u32(1).u16(1).u16(0).u16(16).u32(pulls == 1 ? 0 : 2).u32(0).u32(0).u32(0);
    // A delimiter inside a record is data, even if Web Serial splits right after it.
    w.u16(39).u8(4).u8(0).u16(0x105).u32(pulls).u64(0xcafefade)
        .u32(1).u8(0xff).u8(0).u16(0).u16(0).u8(12).u16(1).u16(0xabc).u16(0x345).u32(42);
    return reply("DATA", 2, r.id, w.bytes);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Graphics::initThemesList();
    Graphics::setTheme(6);
    WebTransport transport;
    BusController controller;
    BusWindow window(&controller);
    window.show();
    int pulls = 0;
    int received = 0;
    bool armed = false;
    EM_ASM({
        const port = window.__fakePort;
        port.deviceName = 'Nucleo-G474RE';
        window.busTest = ({pulls: [], received: 0, replies: []});
        const log = port._onHostWrite.bind(port);
        port._onHostWrite = chunk => {
            log(chunk);
            if (chunk[0] != 66)
                return;
            const reply = window.busTest.replies.shift();
            if (!reply || chunk.length != reply.request.length ||
                !chunk.every((b, i) => b == reply.request[i])) {
                document.title = 'FAIL: unexpected serial write';
                return;
            }
            const data = reply.data;
            port.emit(data.slice(0, 7));
            return new Promise(resolve => {
                setTimeout(() => port.emit(data.slice(7, -25)), 5);
                setTimeout(() => {
                    port.emit(data.slice(-25));
                    resolve();
                }, 12);
            });
        };
    });
    QObject::connect(&transport, &ITransport::devicesScaned, &app, [&](const QList<DeviceDescriptor> &ports) {
        check(ports.size() == 1 && ports.first().deviceName == "Nucleo-G474RE", "fragmented identification");
        transport.open(ports.first());
    });
    QObject::connect(&transport, &ITransport::connectionOpened, &app, [&](bool ok) {
        check(ok, "Web Serial open");
        controller.probe();
    });
    controller.setSender([&](const QByteArray &frame) {
        const Request request = parseRequest(frame);
        check(request.valid, "malformed write");
        if (request.command == "INIT")
            check(armed, "implicit pin drive");
        if (request.command == "NEXT") {
            check(received == pulls, "overlapping pulls");
            ++pulls;
            EM_ASM({ window.busTest.pulls.push(performance.now()); });
        }
        QByteArray bytes = "BUS_" + answer(request, pulls, controller.session(2).mode == 2)
                           + ProtocolCodec::frameDelimiter();
        if (request.command == "INIT")
            bytes += "BUS_" + firq(2, 8) + ProtocolCodec::frameDelimiter();
        EM_ASM({
            window.busTest.replies.push({
                data: HEAPU8.slice($0, $0 + $1),
                request: HEAPU8.slice($2, $2 + $3)
            });
        }, bytes.constData(), bytes.size(), frame.constData(), frame.size());
        transport.write(frame);
    });
    QObject::connect(&transport, &ITransport::newData, &app, [&](QByteArray frame) {
        check(frame.startsWith("BUS_"), "unexpected frame boundary");
        if (frame.startsWith("BUS_DATA"))
            ++received;
        controller.handleFrame(frame.mid(4));
        if (frame.startsWith("BUS_CFG_")) {
            check(controller.access() == BusController::Access::Ready, "schema");
            window.applyCapabilities();
            auto *tabs = window.findChild<QTabWidget *>();
            tabs->setCurrentIndex(3);
            tabs->setCurrentIndex(1);
            window.findChild<WidgetButtons *>("busSpiMode")->clickedInternal(1);
            window.findChild<WidgetSelection *>("busSpiWordBits")->setSelected(8, true);
            controller.setLive(false);
            armed = true;
            window.findChild<WidgetButtons *>("busSpiSession")->clickedInternal(0);
        } else if (frame.startsWith("BUS_ACK_")) {
            QTimer::singleShot(300, &app, [&] {
                check(!pulls && controller.session(2).settings.wordBits == 12
                          && controller.session(2).pressure, "pause, FIFO warning or listener settings");
                check(controller.requestPull(2), "manual Next");
            });
        } else if (frame.startsWith("BUS_DATA")) {
            const auto rows = controller.model()->page(0, 1000, 2).value("rows").toArray();
            const auto last = rows.last().toObject();
            check(last.value("word_bits").toInt() == 12 && last.value("mosi_hex") == "0abc"
                      && last.value("t_us").toString().toULongLong() == 0xcafefade, "fragmented record");
            if (received == 1)
                controller.setLive(true);
            if (received == 2) {
                check(controller.session(2).fifoDropped == 2, "missing loss counter");
                EM_ASM({ document.title = 'PASS: Bus Web Serial'; });
            }
            EM_ASM({ window.busTest.received = $0; }, received);
            if (received == 100)
                controller.setLive(false);
        }
    });
    return app.exec();
}
