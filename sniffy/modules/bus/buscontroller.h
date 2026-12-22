#ifndef BUSCONTROLLER_H
#define BUSCONTROLLER_H

#include <QBitArray>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <functional>

#include "buswire.h"

class BusRecordModel;

// Session controller shared by the Bus window and AgentBridge: request correlation, local
// validation, resource reservations and the single shared pull coordinator. Qt Core only.
class BusController : public QObject
{
    Q_OBJECT
public:
    enum class Access { Unknown, Probing, Ready, Denied, Unsupported };
    enum class OpState { Pending, Succeeded, Failed };

    using Sender = std::function<void(const QByteArray &frame)>;
    // Returns an empty string when `candidate` may be claimed for `bus`, else the reason.
    using ResourceGate = std::function<QString(quint8 bus, const BusWire::Owned &candidate)>;

    struct Task {
        quint8 key = 0;
        quint16 revision = 0;
        quint32 periodMs = 0;
        quint8 regSize = 0;
        quint16 reg = 0;
        quint16 length = 0;
        QByteArray tx;
        quint32 runs = 0;
        quint32 missed = 0;
    };

    struct Session {
        quint8 bus = 0;
        quint8 mode = BusWire::modeOff;
        quint8 state = 0;
        BusWire::Ack settings;
        BusWire::Owned owned;
        BusWire::Owned reserved;
        QMap<quint8, Task> tasks;
        bool hasStatus = false;
        BusWire::Status status;
        bool epochKnown = false;
        quint32 epoch = 0;
        quint32 fifoDropped = 0;
        quint32 missedDeadlines = 0;
        quint32 captureOverruns = 0;
        quint32 cleared = 0;
        quint16 fifoCount = 0;
        quint16 fifoCapacity = 0;
        bool drain = false;
        bool pressure = false;
        quint64 records = 0;
        quint64 initOperation = 0;
        quint8 pendingMode = BusWire::modeOff;
        quint64 manualOperation = 0;
        quint64 releaseOperation = 0;
        QString lastError;
    };

    struct Operation {
        quint64 id = 0;
        quint16 requestId = 0;
        quint8 bus = 0;
        QByteArray command;
        QByteArray args;
        OpState state = OpState::Pending;
        bool internal = false;
        qint64 deadlineMs = 0;
        int timeoutMs = 0;
        QJsonObject request;
        QJsonObject result;
        QString errorName;
        quint16 errorCode = 0;
        quint16 errorDetail = 0;
        QString errorMessage;
        BusWire::Owned candidate;
        Task task;
        QString manualTitle;   // non-empty for SCAN/READ/WRITE/XFER history rows
        QString manualTarget;
        QByteArray manualTx;
    };

    struct Submit {
        quint64 operationId = 0;
        QString errorName;   // NOT_READY, STATE, BUSY, INVALID_PARAM, UNSUPPORTED, RESOURCE, PERIOD
        QString error;
        bool ok() const { return operationId != 0; }
    };

    static constexpr int probeTimeoutMs = 1000;
    static constexpr int controlTimeoutMs = 1500;
    static constexpr int normalPullMs = 200;
    static constexpr int pressurePullMs = 50;
    static constexpr int firstBackoffMs = 400;
    static constexpr int maxBackoffMs = 2000;
    static constexpr int framingRecoveryMs = 150;
    static constexpr int keptOperations = 256;

    explicit BusController(QObject *parent = nullptr);

    void setSender(Sender sender);
    void setResourceGate(ResourceGate gate);
    BusRecordModel *model() const { return m_model; }

    // New transport or disconnect: forget sessions, fail pending work, start a new history epoch.
    void reset(const QString &reason);
    void setUnavailable(const QString &reason);
    void probe();
    // Frame after the "BUS_" header with the delimiter removed.
    void handleFrame(const QByteArray &frame);

    Access access() const { return m_access; }
    QString accessMessage() const { return m_accessMessage; }
    const BusWire::Capabilities &capabilities() const { return m_caps; }
    const Session &session(quint8 bus) const;
    BusWire::Owned published() const;
    bool hasActiveSession() const;

    Submit configureI2cController(quint32 speedHz, quint16 timeoutMs);
    Submit configureI2cListener();
    Submit configureSpiController(quint8 spiMode, quint8 bitOrder, quint32 sckHz, quint8 csMask);
    Submit configureSpiListener(quint8 spiMode, quint8 bitOrder, quint8 csInput, quint32 gapUs, quint8 wordBits);
    Submit i2cScan();
    Submit i2cRead(quint8 addr, quint8 regSize, quint16 reg, quint16 length);
    Submit i2cWrite(quint8 addr, quint8 regSize, quint16 reg, const QByteArray &data);
    Submit i2cPeriodic(quint8 addr, quint8 regSize, quint16 reg, quint16 length, quint32 periodMs);
    Submit spiTransfer(quint8 cs, const QByteArray &tx);
    Submit spiPeriodic(quint8 cs, quint32 periodMs, const QByteArray &tx);
    Submit spiResync();
    Submit stop(quint8 bus, int key = -1);
    Submit release(quint8 bus);
    Submit clearMcu(quint8 bus);
    Submit requestStatus(quint8 bus);
    // Instrument close / orderly disconnect: release every held session.
    void releaseAll();

    // Manual Next through the shared limiter; bus 0 = fair rotation. False when nothing to pull.
    bool requestPull(quint8 bus = 0, QString *error = nullptr);
    void setLive(bool live);
    bool isLive() const { return m_live; }
    bool pullOutstanding() const { return m_pullOperation != 0; }

    const Operation *operation(quint64 id) const;
    QJsonObject operationJson(quint64 id) const;
    QJsonObject capabilitiesJson() const;
    QJsonObject sessionJson(quint8 bus) const;
    QJsonObject statusJson() const;

    static QString accessName(Access access);
    static QJsonObject ownedJson(const BusWire::Owned &owned);
    QJsonArray pinsJson(quint8 bus, const BusWire::Owned &owned) const;

signals:
    void accessChanged();
    void sessionChanged(quint8 bus);
    void ownershipChanged();
    void operationFinished(quint64 id);
    void notice(quint8 bus, const QString &text, int severity);
    void pullStateChanged();
    void fifoWarning(quint8 bus, quint16 occupancy, quint16 capacity);

private:
    BusRecordModel *m_model;
    Sender m_sender;
    ResourceGate m_gate;
    Access m_access = Access::Unknown;
    QString m_accessMessage;
    BusWire::Capabilities m_caps;
    Session m_sessions[2];
    QMap<quint64, Operation> m_operations;
    QHash<quint16, quint64> m_pending;
    QBitArray m_retiredIds = QBitArray(65536);
    quint64 m_nextOperation = 1;
    quint16 m_nextRequestId = 1;
    QElapsedTimer m_clock;
    QTimer m_deadlineTimer;
    QTimer m_probeTimer;
    QTimer m_pullTimer;
    QTimer m_statusTimer;
    QTimer m_recoveryTimer;
    bool m_cleanupPending[2] = {false, false};
    bool m_live = true;
    quint64 m_pullOperation = 0;
    qint64 m_lastPullMs = -1;
    int m_backoffMs = 0;
    quint8 m_lastPulledBus = BusWire::busSpi;
    quint8 m_priorityBus = 0;
    quint8 m_manualBus = 0;
    bool m_manualPull = false;

    Session &sessionRef(quint8 bus);
    static int sessionIndex(quint8 bus);
    Submit reject(const QString &name, const QString &message) const;
    QString readiness() const;
    quint16 allocateRequestId();
    Submit begin(quint8 bus, const QByteArray &command, const QByteArray &args, int timeoutMs,
                 const QJsonObject &request, bool internal = false);
    Submit beginInit(quint8 bus, quint8 mode, const QByteArray &args, const BusWire::Owned &candidate,
                     const QJsonObject &request);
    Submit checkPeriod(quint8 bus, quint32 periodMs) const;
    void send(const QByteArray &frame);
    void finish(Operation &op, const QJsonObject &result);
    void fail(Operation &op, const QString &name, quint16 code, quint16 detail, const QString &message);
    void completed(Operation &op);
    bool statPending(quint8 bus) const;
    void reconcile(quint8 bus);
    void prune();
    void armDeadlines();
    void onDeadline();
    void failAllPending(const QString &name, const QString &message);
    void afterFailure(Operation &op);

    void handleCapabilities(const QByteArray &body);
    void handleDenied();
    void handleFirq(const QByteArray &body);
    void handleUncorrelated(const BusWire::Reply &reply);
    void handleReply(Operation &op, const BusWire::Reply &reply);
    void applyAck(Operation &op, const BusWire::Ack &ack);
    void applyStatus(Operation &op, const BusWire::Status &status);
    void applyData(quint8 bus, const BusWire::DataBatch &batch);
    void observeEpoch(Session &s, quint32 epoch, quint32 dropped, quint32 missed, quint32 overruns,
                      quint32 cleared);
    void sessionOff(Session &s);

    bool pullEligible(const Session &s) const;
    void schedulePull();
    void onPullTimer();
    void sendNext(quint8 bus);
};

#endif // BUSCONTROLLER_H
