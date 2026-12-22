// AgentBridge methods for the Bus instrument (I2C/SPI controller and passive listener).
//
// Every method goes through the same BusController the Bus window uses, so pin ownership,
// license checks, request correlation and the shared FIFO pull limiter stay in one place.
// Commands that talk to the board return a tracked operation (state "pending") instead of a
// premature success; poll bus_get_operation until the state is "succeeded" or "failed".

#include "agentbridge.h"

#include "app/devicemediator.h"
#include "modules/bus/buscontroller.h"
#include "modules/bus/busmodule.h"
#include "modules/bus/busrecordmodel.h"

#include <cctype>
#include <cmath>
#include <optional>

// Named (not anonymous) and with the BusWire using-directive scoped inside it, so the
// unity build can batch this file with others without leaking or colliding names.
namespace AgentBridgeBus {

using namespace BusWire;

constexpr int kInvalidParams = -32602;
constexpr int kUnavailable = -32001;
constexpr int kNotConnected = -32002;
constexpr int kResourceConflict = -32004;
constexpr int kRejected = -32005;
constexpr qint64 kMaxCursor = 9007199254740991ll; // 2^53 - 1, exact in a JSON number

QJsonObject rpcError(int code, const QString &message, const QString &name)
{
    return QJsonObject{{QStringLiteral("error"), message},
                       {QStringLiteral("code"), code},
                       {QStringLiteral("data"), QJsonObject{{QStringLiteral("name"), name}}}};
}

int codeFor(const QString &name)
{
    if (name == QLatin1String("INVALID_PARAM"))
        return kInvalidParams;
    if (name == QLatin1String("NOT_READY") || name == QLatin1String("UNSUPPORTED"))
        return kUnavailable;
    if (name == QLatin1String("RESOURCE"))
        return kResourceConflict;
    return kRejected;
}

// Strict reader: unknown keys, fractional or out-of-range numbers and malformed hex are
// rejected instead of being coerced, so a typo never turns into a different bus transaction.
class Params
{
public:
    explicit Params(const QJsonObject &params) : m_params(params) {}

    bool ok() const { return m_error.isEmpty(); }
    QJsonObject error() const { return rpcError(kInvalidParams, m_error, m_errorName); }
    void fail(const QString &message, const QString &name = QStringLiteral("INVALID_PARAM"))
    {
        if (m_error.isEmpty()) {
            m_error = message;
            m_errorName = name;
        }
    }

    bool has(const QString &key) const { return m_params.contains(key); }
    bool isNull(const QString &key) const { return m_params.value(key).isNull(); }

    void allow(const QStringList &keys)
    {
        for (const QString &key : m_params.keys())
            if (!keys.contains(key))
                fail(keys.isEmpty() ? QStringLiteral("Unknown parameter '%1'; this method takes none.").arg(key)
                                    : QStringLiteral("Unknown parameter '%1'. Accepted: %2.")
                                          .arg(key, keys.join(QStringLiteral(", "))));
    }

    qint64 integer(const QString &key, qint64 min, qint64 max, std::optional<qint64> fallback = std::nullopt)
    {
        if (!m_params.contains(key)) {
            if (!fallback)
                fail(QStringLiteral("Missing integer parameter '%1'.").arg(key));
            return fallback.value_or(0);
        }
        const QJsonValue value = m_params.value(key);
        const double number = value.toDouble();
        if (!value.isDouble() || !std::isfinite(number) || std::floor(number) != number) {
            fail(QStringLiteral("'%1' must be an integer.").arg(key));
            return 0;
        }
        if (number < double(min) || number > double(max)) {
            fail(QStringLiteral("'%1' must be between %2 and %3.").arg(key).arg(min).arg(max));
            return 0;
        }
        return qint64(number);
    }

    bool boolean(const QString &key, std::optional<bool> fallback = std::nullopt)
    {
        if (!m_params.contains(key)) {
            if (!fallback)
                fail(QStringLiteral("Missing boolean parameter '%1'.").arg(key));
            return fallback.value_or(false);
        }
        const QJsonValue value = m_params.value(key);
        if (!value.isBool()) {
            fail(QStringLiteral("'%1' must be true or false.").arg(key));
            return false;
        }
        return value.toBool();
    }

    QString choice(const QString &key, const QStringList &allowed, const QString &fallback = QString())
    {
        if (!m_params.contains(key)) {
            if (fallback.isEmpty())
                fail(QStringLiteral("Missing parameter '%1' (%2).").arg(key, allowed.join(QStringLiteral(" | "))));
            return fallback;
        }
        const QString value = m_params.value(key).toString().toLower();
        if (!allowed.contains(value)) {
            fail(QStringLiteral("'%1' must be one of: %2.").arg(key, allowed.join(QStringLiteral(", "))));
            return fallback;
        }
        return value;
    }

    quint8 bus() { return busFrom(choice(QStringLiteral("bus"), {QStringLiteral("i2c"), QStringLiteral("spi")})); }
    static quint8 busFrom(const QString &name) { return name == QLatin1String("spi") ? busSpi : busI2c; }

    // Even-length hex; whitespace between bytes is ignored, nothing is ever truncated or padded.
    QByteArray hex(const QString &key)
    {
        const QJsonValue value = m_params.value(key);
        if (!value.isString()) {
            fail(QStringLiteral("Missing hex string parameter '%1' (for example \"0a1b\").").arg(key));
            return QByteArray();
        }
        QByteArray digits;
        for (const QChar ch : value.toString()) {
            if (ch.isSpace())
                continue;
            if (ch.unicode() > 0x7F || !std::isxdigit(static_cast<unsigned char>(ch.toLatin1()))) {
                fail(QStringLiteral("'%1' may contain only hex digits 0-9, a-f (no 0x prefix).").arg(key));
                return QByteArray();
            }
            digits.append(ch.toLatin1());
        }
        if (digits.size() % 2) {
            fail(QStringLiteral("'%1' must have an even number of hex digits.").arg(key));
            return QByteArray();
        }
        return QByteArray::fromHex(digits);
    }

private:
    const QJsonObject &m_params;
    QString m_error;
    QString m_errorName;
};

BusModule *requireBus(DeviceMediator *mediator, QJsonObject &error)
{
    if (!mediator->getIsConnected()) {
        error = rpcError(kNotConnected, QStringLiteral("Not connected"), QStringLiteral("NOT_CONNECTED"));
        return nullptr;
    }
    BusModule *module = mediator->getBusModule();
    if (!module) {
        error = rpcError(kUnavailable,
                         QStringLiteral("The Bus instrument is not loaded yet (the board is still authenticating)."),
                         QStringLiteral("NOT_READY"));
        return nullptr;
    }
    return module;
}

QJsonObject moduleJson(BusModule *module)
{
    return QJsonObject{{QStringLiteral("available"), module->isAvailable()},
                       {QStringLiteral("open"), module->isActive()}};
}

// Opening the instrument is the same as clicking its control; it claims no pins by itself.
QJsonObject ensureOpen(BusModule *module, bool &opened)
{
    opened = false;
    if (module->isActive())
        return QJsonObject();
    if (!module->isAvailable()) {
        const BusController *controller = module->controller();
        QString message = controller->accessMessage();
        if (message.isEmpty())
            message = QStringLiteral("The Bus instrument is not available (access: %1).")
                          .arg(BusController::accessName(controller->access()));
        return rpcError(kUnavailable, message, QStringLiteral("NOT_READY"));
    }
    module->widgetControlClicked(ModuleStatus::STOP);
    if (!module->isActive())
        return rpcError(kUnavailable, QStringLiteral("The Bus instrument could not be opened."),
                        QStringLiteral("NOT_READY"));
    opened = true;
    return QJsonObject();
}

QJsonObject submitted(BusController *controller, const BusController::Submit &submit,
                      const QJsonObject &extra = QJsonObject())
{
    if (!submit.ok())
        return rpcError(codeFor(submit.errorName), submit.error, submit.errorName);
    QJsonObject result = controller->operationJson(submit.operationId);
    for (auto it = extra.begin(); it != extra.end(); ++it)
        result.insert(it.key(), it.value());
    return result;
}

using Action = std::function<BusController::Submit(BusController *)>;

// Parses configure/listen parameters into a deferred action so invalid input never opens the window.
Action configureAction(const Capabilities &caps, Params &in, const QString &forcedMode)
{
    const quint8 bus = in.bus();
    const QString mode = forcedMode.isEmpty()
                             ? in.choice(QStringLiteral("mode"), {QStringLiteral("controller"), QStringLiteral("listener")})
                             : forcedMode;
    const QStringList common = forcedMode.isEmpty() ? QStringList{QStringLiteral("bus"), QStringLiteral("mode")}
                                                    : QStringList{QStringLiteral("bus")};
    if (!in.ok())
        return Action();

    if (bus == busI2c && mode == QLatin1String("listener")) {
        in.allow(common);
        return [](BusController *c) { return c->configureI2cListener(); };
    }
    if (bus == busI2c) {
        in.allow(common + QStringList{QStringLiteral("speed_hz"), QStringLiteral("timeout_ms")});
        const qint64 speed = in.integer(QStringLiteral("speed_hz"), 1, 0xFFFFFFFFll, 100000);
        const qint64 timeout = in.integer(QStringLiteral("timeout_ms"), 0, 0xFFFF, caps.i2c.timeoutDefault);
        return [speed, timeout](BusController *c) {
            return c->configureI2cController(quint32(speed), quint16(timeout));
        };
    }

    const qint64 spiMode = in.integer(QStringLiteral("spi_mode"), 0, 3, 0);
    const quint8 order = in.choice(QStringLiteral("bit_order"), {QStringLiteral("msb"), QStringLiteral("lsb")},
                                   QStringLiteral("msb")) == QLatin1String("lsb") ? 1 : 0;
    if (mode == QLatin1String("listener")) {
        in.allow(common + QStringList{QStringLiteral("spi_mode"), QStringLiteral("bit_order"),
                                      QStringLiteral("cs_input"), QStringLiteral("gap_us"), QStringLiteral("word_bits")});
        quint8 csInput = noChipSelect;
        if (in.has(QStringLiteral("cs_input")) && !in.isNull(QStringLiteral("cs_input")))
            csInput = quint8(in.integer(QStringLiteral("cs_input"), 0, 7));
        const qint64 gap = in.integer(QStringLiteral("gap_us"), 0, 0xFFFFFFFFll, caps.spi.gapDefault);
        const qint64 width = in.integer(QStringLiteral("word_bits"), caps.spi.wordMin, caps.spi.wordMax,
                                        caps.spi.wordDefault);
        return [spiMode, order, csInput, gap, width](BusController *c) {
            return c->configureSpiListener(quint8(spiMode), order, csInput, quint32(gap), quint8(width));
        };
    }
    in.allow(common + QStringList{QStringLiteral("spi_mode"), QStringLiteral("bit_order"), QStringLiteral("sck_hz"),
                                  QStringLiteral("cs_mask")});
    const qint64 sck = in.integer(QStringLiteral("sck_hz"), 1, 0xFFFFFFFFll);
    const qint64 csMask = in.integer(QStringLiteral("cs_mask"), 1, 0xFF, 1);
    return [spiMode, order, sck, csMask](BusController *c) {
        return c->configureSpiController(quint8(spiMode), order, quint32(sck), quint8(csMask));
    };
}

// Periodic tasks run on the board's own scheduler and keep running if this client goes away.
bool acknowledgedUnattended(Params &in)
{
    if (!in.ok())
        return false;
    if (!in.boolean(QStringLiteral("acknowledge_unattended"), false)) {
        if (in.ok())
            in.fail(QStringLiteral("Periodic tasks keep running on the board after this client disconnects. "
                                   "Pass acknowledge_unattended: true and stop them with bus_stop."),
                    QStringLiteral("UNATTENDED_NOT_ACKNOWLEDGED"));
        return false;
    }
    return true;
}

const QJsonObject kUnattended{{QStringLiteral("continues_without_client"), true}};

} // namespace AgentBridgeBus

void AgentBridge::registerBusHandlers()
{
    using namespace AgentBridgeBus;
    using Body = std::function<QJsonObject(BusModule *, Params &)>;
    auto withBus = [this](Body body) {
        return [this, body](const QJsonObject &p) -> QJsonObject {
            QJsonObject error;
            BusModule *module = requireBus(m_mediator, error);
            if (!module)
                return error;
            Params in(p);
            return body(module, in);
        };
    };

    // ── Discovery and lifecycle ──
    m_handlers[QStringLiteral("bus_get_capabilities")] = withBus([](BusModule *m, Params &in) {
        in.allow({});
        if (!in.ok())
            return in.error();
        QJsonObject result = m->controller()->capabilitiesJson();
        result.insert(QStringLiteral("module"), moduleJson(m));
        return result;
    });

    m_handlers[QStringLiteral("bus_get_status")] = withBus([](BusModule *m, Params &in) {
        in.allow({});
        if (!in.ok())
            return in.error();
        QJsonObject result = m->controller()->statusJson();
        result.insert(QStringLiteral("module"), moduleJson(m));
        return result;
    });

    auto configure = [](const QString &forcedMode) {
        return [forcedMode](BusModule *m, Params &in) -> QJsonObject {
            const Action action = configureAction(m->controller()->capabilities(), in, forcedMode);
            if (!in.ok())
                return in.error();
            bool opened = false;
            const QJsonObject error = ensureOpen(m, opened);
            if (!error.isEmpty())
                return error;
            return submitted(m->controller(), action(m->controller()),
                             QJsonObject{{QStringLiteral("opened_instrument"), opened}});
        };
    };
    m_handlers[QStringLiteral("bus_configure")] = withBus(configure(QString()));
    m_handlers[QStringLiteral("bus_listen")] = withBus(configure(QStringLiteral("listener")));

    m_handlers[QStringLiteral("bus_stop")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("bus"), QStringLiteral("key")});
        const quint8 bus = in.bus();
        const qint64 key = in.has(QStringLiteral("key")) ? in.integer(QStringLiteral("key"), 0, 0xFE) : -1;
        if (!in.ok())
            return in.error();
        return submitted(m->controller(), m->controller()->stop(bus, int(key)));
    });

    m_handlers[QStringLiteral("bus_release")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("bus")});
        const quint8 bus = in.bus();
        if (!in.ok())
            return in.error();
        return submitted(m->controller(), m->controller()->release(bus));
    });

    // ── I2C controller ──
    m_handlers[QStringLiteral("bus_i2c_scan")] = withBus([](BusModule *m, Params &in) {
        in.allow({});
        if (!in.ok())
            return in.error();
        return submitted(m->controller(), m->controller()->i2cScan());
    });

    m_handlers[QStringLiteral("bus_i2c_read")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("addr"), QStringLiteral("reg_size"), QStringLiteral("reg"), QStringLiteral("length")});
        const qint64 addr = in.integer(QStringLiteral("addr"), 0, 0x7F);
        const qint64 regSize = in.integer(QStringLiteral("reg_size"), 0, 2, 0);
        const qint64 reg = in.integer(QStringLiteral("reg"), 0, 0xFFFF, 0);
        const qint64 length = in.integer(QStringLiteral("length"), 1, 0xFFFF);
        if (!in.ok())
            return in.error();
        return submitted(m->controller(), m->controller()->i2cRead(quint8(addr), quint8(regSize), quint16(reg),
                                                                   quint16(length)));
    });

    m_handlers[QStringLiteral("bus_i2c_write")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("addr"), QStringLiteral("reg_size"), QStringLiteral("reg"), QStringLiteral("data_hex")});
        const qint64 addr = in.integer(QStringLiteral("addr"), 0, 0x7F);
        const qint64 regSize = in.integer(QStringLiteral("reg_size"), 0, 2, 0);
        const qint64 reg = in.integer(QStringLiteral("reg"), 0, 0xFFFF, 0);
        const QByteArray data = in.hex(QStringLiteral("data_hex"));
        if (!in.ok())
            return in.error();
        return submitted(m->controller(), m->controller()->i2cWrite(quint8(addr), quint8(regSize), quint16(reg), data));
    });

    m_handlers[QStringLiteral("bus_i2c_periodic")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("addr"), QStringLiteral("reg_size"), QStringLiteral("reg"), QStringLiteral("length"),
                  QStringLiteral("period_ms"), QStringLiteral("acknowledge_unattended")});
        const qint64 addr = in.integer(QStringLiteral("addr"), 0, 0x7F);
        const qint64 regSize = in.integer(QStringLiteral("reg_size"), 0, 2, 0);
        const qint64 reg = in.integer(QStringLiteral("reg"), 0, 0xFFFF, 0);
        const qint64 length = in.integer(QStringLiteral("length"), 1, 0xFFFF);
        const qint64 period = in.integer(QStringLiteral("period_ms"), 1, 0xFFFFFFFFll);
        if (!acknowledgedUnattended(in))
            return in.error();
        return submitted(m->controller(),
                         m->controller()->i2cPeriodic(quint8(addr), quint8(regSize), quint16(reg), quint16(length),
                                                      quint32(period)),
                         kUnattended);
    });

    // ── SPI controller ──
    m_handlers[QStringLiteral("bus_spi_transfer")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("cs"), QStringLiteral("tx_hex")});
        const qint64 cs = in.integer(QStringLiteral("cs"), 0, 7);
        const QByteArray tx = in.hex(QStringLiteral("tx_hex"));
        if (!in.ok())
            return in.error();
        return submitted(m->controller(), m->controller()->spiTransfer(quint8(cs), tx));
    });

    m_handlers[QStringLiteral("bus_spi_periodic")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("cs"), QStringLiteral("period_ms"), QStringLiteral("tx_hex"),
                  QStringLiteral("acknowledge_unattended")});
        const qint64 cs = in.integer(QStringLiteral("cs"), 0, 7);
        const qint64 period = in.integer(QStringLiteral("period_ms"), 1, 0xFFFFFFFFll);
        const QByteArray tx = in.hex(QStringLiteral("tx_hex"));
        if (!acknowledgedUnattended(in))
            return in.error();
        return submitted(m->controller(), m->controller()->spiPeriodic(quint8(cs), quint32(period), tx), kUnattended);
    });

    // ── Capture and log ──
    m_handlers[QStringLiteral("bus_spi_resync")] = withBus([](BusModule *m, Params &in) {
        in.allow({});
        if (!in.ok())
            return in.error();
        return submitted(m->controller(), m->controller()->spiResync());
    });

    // Shared with the window's Pause/Live control: there is a single pull coordinator.
    m_handlers[QStringLiteral("bus_set_live")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("live")});
        const bool live = in.boolean(QStringLiteral("live"));
        if (!in.ok())
            return in.error();
        m->controller()->setLive(live);
        return QJsonObject{{QStringLiteral("live"), m->controller()->isLive()},
                           {QStringLiteral("pull_outstanding"), m->controller()->pullOutstanding()}};
    });

    m_handlers[QStringLiteral("bus_next")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("bus")});
        const quint8 bus = in.has(QStringLiteral("bus")) ? in.bus() : 0;
        if (!in.ok())
            return in.error();
        BusController *c = m->controller();
        QString why;
        if (!c->requestPull(bus, &why)) {
            const bool ready = c->access() == BusController::Access::Ready;
            return rpcError(ready ? kRejected : kUnavailable, why,
                            ready ? QStringLiteral("STATE") : QStringLiteral("NOT_READY"));
        }
        return QJsonObject{{QStringLiteral("requested"), true},
                           {QStringLiteral("live"), c->isLive()},
                           {QStringLiteral("pull_outstanding"), c->pullOutstanding()},
                           {QStringLiteral("latest_cursor"), qint64(c->model()->latestCursor())},
                           {QStringLiteral("host_epoch"), qint64(c->model()->hostEpoch())}};
    });

    // Reads a page of the shared host history without consuming it or moving anyone's cursor.
    m_handlers[QStringLiteral("bus_get_records")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("after_cursor"), QStringLiteral("limit"), QStringLiteral("bus"),
                  QStringLiteral("host_epoch")});
        const qint64 after = in.integer(QStringLiteral("after_cursor"), 0, kMaxCursor, 0);
        const qint64 limit = in.integer(QStringLiteral("limit"), 1, 1000, 100);
        const quint8 bus = in.has(QStringLiteral("bus")) ? in.bus() : 0;
        const qint64 epoch = in.has(QStringLiteral("host_epoch"))
                                 ? in.integer(QStringLiteral("host_epoch"), 0, 0xFFFFFFFFll)
                                 : -1;
        if (!in.ok())
            return in.error();
        auto *controller = m->controller();
        QJsonObject page = controller->model()->page(quint64(after), int(limit), bus, epoch);
        QJsonObject counters;
        for (const auto id : {BusWire::busI2c, BusWire::busSpi}) {
            if (bus && id != bus)
                continue;
            const auto session = controller->sessionJson(id);
            if (session.contains("counters"))
                counters.insert(session.value("bus").toString(), session.value("counters"));
        }
        page.insert("device_counters", counters);
        return page;
    });

    // "view" empties the shared host history (GUI table included); "device" discards the
    // records still queued on the board for one bus and is tracked like any other command.
    m_handlers[QStringLiteral("bus_clear")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("target"), QStringLiteral("bus")});
        const QString target = in.choice(QStringLiteral("target"), {QStringLiteral("view"), QStringLiteral("device")});
        if (in.ok() && target == QLatin1String("view") && in.has(QStringLiteral("bus")))
            in.fail(QStringLiteral("target 'view' clears the shared history of both buses; omit 'bus'."));
        const quint8 bus = in.ok() && target == QLatin1String("device") ? in.bus() : 0;
        if (!in.ok())
            return in.error();
        BusController *c = m->controller();
        if (target == QLatin1String("device"))
            return submitted(c, c->clearMcu(bus));
        BusRecordModel *model = c->model();
        model->clearView();
        return QJsonObject{{QStringLiteral("cleared"), QStringLiteral("view")},
                           {QStringLiteral("cleared_rows"), qint64(model->clearedRows())},
                           {QStringLiteral("oldest_cursor"), qint64(model->oldestCursor())},
                           {QStringLiteral("latest_cursor"), qint64(model->latestCursor())},
                           {QStringLiteral("host_epoch"), qint64(model->hostEpoch())},
                           {QStringLiteral("device_records_kept"), true}};
    });

    m_handlers[QStringLiteral("bus_get_operation")] = withBus([](BusModule *m, Params &in) {
        in.allow({QStringLiteral("operation_id")});
        const qint64 id = in.integer(QStringLiteral("operation_id"), 1, kMaxCursor);
        if (!in.ok())
            return in.error();
        if (!m->controller()->operation(quint64(id)))
            return rpcError(kInvalidParams,
                            QStringLiteral("Unknown operation %1. Only the latest %2 finished operations are kept.")
                                .arg(id)
                                .arg(BusController::keptOperations),
                            QStringLiteral("UNKNOWN_OPERATION"));
        return m->controller()->operationJson(quint64(id));
    });
}
