#include <QtTest>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <memory>

#include "app/devicemediator.h"
#include "auth/authenticator.h"
#include "auth/logindialog.h"
#include "auth_test_network.h"
#include "bus_test_frames.h"
#include "firmware/firmwaremanager.h"
#include "modules/bus/buscontroller.h"
#include "gui/widgetselection.h"
#include "agentbridge/agentbridge.h"

#include <QLocalSocket>
#include <QtEndian>

class HandshakeTransport final : public ITransport
{
public:
    HandshakeTransport()
    {
        connect(this, &ITransport::dataWrite, this, [this](const QByteArray &data) {
            writes.append(data);
            if (data == "SYST:CFG?;") {
                QTimer::singleShot(0, this, [this]() {
                    QByteArray spec = "TestBoard:NACK:" + mcu + ":";
                    spec += QByteArray::fromHex("0a000000") + ':' + uid + ':';
                    spec += "2026-01-01:unused:1.0.0:FreeRTOS:" + protocol + ":unused:";
                    spec += QByteArray::fromHex("00001000") + ':';
                    spec += QByteArray::fromHex("000e1000") + ":PA2:PA3";
                    if (busFeature) spec += ":FEAT:BUS2:";
                    if (demoFirmware) spec += ":FLAV:DEMO:";
                    emit newData("SYSTCFG_" + spec);
                });
            }
        });
    }

    void open(DeviceDescriptor) override
    {
        ++opens;
        opened = true;
        QTimer::singleShot(0, this, [this]() { emit connectionOpened(true); });
    }
    quint64 close(bool = true) override
    {
        opened = false;
        const quint64 request = ++closes;
        QTimer::singleShot(0, this, [this, request]() { emit connectionClosed(request); });
        return request;
    }
    bool getIsOpen() const override { return opened; }
    void scanForDevices() override {}
    QList<QByteArray> tokens() const
    {
        QList<QByteArray> result;
        for (const auto &write : writes)
            if (write.startsWith("TKN_:DATA:")) result.append(write.mid(10, write.size() - 11));
        return result;
    }
    void ack(bool demo) { emit newData(demo ? "TKN_ACK_DEMO" : "TKN_ACK_FULL"); }
    void error(const QByteArray &code) { emit newData("ERR_" + code); }
    void receive(const QByteArray &frame) { emit newData(frame); }

    QByteArray mcu = "STM32";
    QByteArray uid = QByteArray::fromHex("0102030405060708090a0b0c");
    QByteArray protocol = QByteArray::number(SNIFFY_PROTOCOL_VERSION);
    QList<QByteArray> writes;
    int opens = 0;
    quint64 closes = 0;
    bool opened = false;
    bool demoFirmware = false;
    bool busFeature = false;
};

class DeviceMediatorTest : public QObject
{
    Q_OBJECT
    using Tier = CustomSettings::LicenseTier;
    QTemporaryDir settings;
    std::unique_ptr<QWidget> window;
    Authenticator *auth = nullptr;
    AuthTestNetwork *network = nullptr;
    DeviceMediator *mediator = nullptr;
    HandshakeTransport *transport = nullptr;

    void cache(Tier tier, bool expired = false)
    {
        CustomSettings::setLoginCredential("user@example.test", QByteArray(384, 'b'),
            QDateTime::currentDateTime().addDays(expired ? -1 : 2), tier);
    }

    void open()
    {
        const qsizetype specifications = transport->writes.count("SYST:CFG?;");
        mediator->openDevice(0);
        QTRY_COMPARE(transport->writes.count("SYST:CFG?;"), specifications + 1);
        QTRY_VERIFY(!mediator->waitingForDeviceSpecification);
    }

    void deadline()
    {
        mediator->renewalWaitTimer->stop();
        mediator->onRenewalDeadline();
    }

    // A FirmwareManager that is already mid-flash, talking to a fake network instead of a real ST-Link/server.
    std::unique_ptr<FirmwareManager> demoFlashRig(AuthTestNetwork **net)
    {
        auto manager = std::make_unique<FirmwareManager>(auth);
        delete manager->m_networkManager;
        *net = new AuthTestNetwork(manager.get());
        manager->m_networkManager = *net;
        connect(*net, &QNetworkAccessManager::finished, manager.get(), &FirmwareManager::onFirmwareDownloadFinished);
        manager->m_currentOperation = FirmwareManager::OpFlash;
        manager->m_demoFlash = true;
        manager->m_flashInProgress = true;
        return manager;
    }

    static QJsonObject demoManifest(const QString &flavor = QStringLiteral("demo"))
    {
        return {{"target_mcu", "G474RE"}, {"firmware_version", "1.2.3"}, {"release_id", "fw-demo-1"},
                {"protocol_version", QString::number(FirmwareCompatibility::supportedProtocolVersion())},
                {"min_desktop_version", "0.0.0"}, {"published_at", "2025-01-01T00:00:00Z"},
                {"channel", "stable"}, {"binary_name", "G474RE.demo.bin"}, {"flavor", flavor}};
    }

    static QMap<QByteArray, QByteArray> demoBinaryHeaders(const QByteArray &flavor)
    {
        return {{"Content-Disposition", "attachment; filename=\"G474RE.demo.bin\""},
                {"X-Sniffy-Target-MCU", "G474RE"}, {"X-Sniffy-Firmware-Version", "1.2.3"},
                {"X-Sniffy-Protocol-Version", QByteArray::number(FirmwareCompatibility::supportedProtocolVersion())},
                {"X-Sniffy-Min-Desktop-Version", "0.0.0"}, {"X-Sniffy-Release-Id", "fw-demo-1"},
                {"X-Sniffy-Firmware-Flavor", flavor}};
    }

    static bool hasStatus(const QSignalSpy &spy, const QString &text, int type)
    {
        for (const auto &arguments : spy)
            if (arguments.at(0).toString().contains(text) && arguments.at(2).toInt() == type)
                return true;
        return false;
    }

    QList<BusTestFrames::Request> busRequests(const QByteArray &command) const
    {
        QList<BusTestFrames::Request> found;
        for (const QByteArray &write : transport->writes) {
            const BusTestFrames::Request request = BusTestFrames::parseRequest(write);
            if (request.valid && request.command == command)
                found.append(request);
        }
        return found;
    }

    BusModule *connectBusBoard(const QByteArray &mcu, bool feature = true)
    {
        transport->mcu = mcu;
        transport->busFeature = feature;
        cache(Tier::Full);
        open();
        transport->ack(false);
        network->replies.last()->complete(authTestGrant("FU"));
        QCoreApplication::processEvents();
        return mediator->getBusModule();
    }

    // Capability report plus "nothing left over" answers to the start-up STATs.
    void reportBusCapabilities()
    {
        transport->receive("BUS_" + BusTestFrames::g474Capabilities());
        for (const BusTestFrames::Request &stat : busRequests("STAT"))
            transport->receive("BUS_" + BusTestFrames::status(stat.bus, stat.id));
    }

    // One length-prefixed JSON-RPC round trip; the bridge lives on this thread, so pump events.
    static QJsonObject rpc(QLocalSocket &socket, const QString &method, const QJsonObject &params = {})
    {
        static int nextId = 1;
        const QByteArray json = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", nextId++},
                                                          {"method", method}, {"params", params}})
                                    .toJson(QJsonDocument::Compact);
        QByteArray frame(4, '\0');
        qToBigEndian(quint32(json.size()), reinterpret_cast<uchar *>(frame.data()));
        socket.write(frame + json);
        socket.flush();
        QByteArray buffer;
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 5000) {
            QTest::qWait(2);
            buffer += socket.readAll();
            if (buffer.size() >= 4) {
                const quint32 length = qFromBigEndian<quint32>(buffer.constData());
                if (buffer.size() >= qsizetype(4 + length))
                    return QJsonDocument::fromJson(buffer.mid(4, length)).object();
            }
        }
        return {};
    }

    static QJsonObject rpcError(QLocalSocket &socket, const QString &method, const QJsonObject &params)
    {
        return rpc(socket, method, params).value("error").toObject();
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        qRegisterMetaType<QList<DeviceDescriptor>>("QList<DeviceDescriptor>");
        CustomSettings::setThemesList(Graphics::initThemesList());
        Graphics::setTheme(0);
    }

    void init()
    {
        QVERIFY(settings.isValid());
        CustomSettings::loadSettings(settings.filePath("device.ini"));
        CustomSettings::setRestoreSession(0);
        cache(Tier::Demo);
        window = std::make_unique<QWidget>();
        auth = new Authenticator(window.get());
        delete auth->networkManager;
        network = new AuthTestNetwork(auth);
        auth->networkManager = network;
        connect(network, &QNetworkAccessManager::finished, auth, &Authenticator::onFinished);
        transport = new HandshakeTransport;
        mediator = new DeviceMediator(auth, window.get(), transport);
        for (const auto &module : mediator->getModulesList()) {
            auto *control = new WidgetControlModule(window.get(), module->getModuleName());
            control->setStatus(ModuleStatus::STOP);
            auto *dock = new ModuleDockWidget(window.get(), module->getModuleName());
            module->setDockWidgetWindow(dock);
            module->setModuleControlWidget(control);
            dock->setWidget(module->getWidget());
        }
        mediator->setDeviceList({DeviceDescriptor("TestBoard", "fake", 921600, Connection::SERIAL, 0)});
    }

    void cleanup()
    {
        mediator->close();
        delete mediator;
        mediator = nullptr;
        window.reset();
    }

    void deviceMenuReflectsStartupDock()
    {
        auto *device = mediator->getDevice();
        auto *button = device->getModuleControlWidget()->findChild<QPushButton *>("pushButton_name");
        auto *dock = window->findChild<ModuleDockWidget *>("Device");
        QVERIFY(button && dock);

        mediator->ShowDeviceModule();
        QVERIFY(!dock->isHidden());
        QVERIFY(button->isChecked());

        button->click();
        QVERIFY(dock->isHidden());
        button->click();
        QVERIFY(!dock->isHidden());
        device->closeModule();
        QVERIFY(!button->isChecked());
    }

    void fastPaidRenewal_data()
    {
        QTest::addColumn<QString>("tier");
        QTest::newRow("full") << QString("FU");
        QTest::newRow("extended") << QString("EX");
    }

    void fastPaidRenewal()
    {
        QFETCH(QString, tier);
        QSignalSpy popups(mediator, &DeviceMediator::popupMessageRequested);
        CustomSettings::setUserEmail("");
        auth->checkLogin("user@example.test");
        network->replies.last()->complete(authTestGrant("DE", QByteArray(384, 'b')));
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Demo);
        QCOMPARE(transport->opens, 0);
        QCOMPARE(network->posts.size(), 1);
        open();
        QVERIFY(mediator->waitingForRenewal);
        QVERIFY(transport->tokens().isEmpty());
        QVERIFY(!mediator->remainingModulesWired);
        QCOMPARE(network->posts.size(), 2);
        QVERIFY(network->posts.last().contains("MCU_ID=" + transport->uid.toHex().toUpper()));
        const QUrlQuery boardRequest(QString::fromUtf8(network->posts.last()));
        QCOMPARE(boardRequest.queryItemValue("fw_version"), QString("v1.0.0"));
        QCOMPARE(boardRequest.queryItemValue("protocol"), QString::fromLatin1(transport->protocol));
        network->replies.last()->complete(authTestGrant(tier));
        QCOMPARE(transport->tokens(), QList<QByteArray>{QByteArray(192, char(0xaa))});
        QVERIFY(!mediator->remainingModulesWired);
        transport->ack(false);
        QVERIFY(mediator->remainingModulesWired);
        QCOMPARE(popups.size(), 0);
        QCoreApplication::processEvents();
        QCOMPARE(transport->opens, 1);
        QCOMPARE(transport->closes, quint64(0));
        QCOMPARE(network->posts.size(), 2);
    }

    void lateRenewal_data()
    {
        QTest::addColumn<QString>("tier");
        QTest::addColumn<bool>("duringAck");
        QTest::newRow("full-during-ack") << QString("FU") << true;
        QTest::newRow("extended-after-ack") << QString("EX") << false;
        QTest::newRow("demo-during-ack") << QString("DE") << true;
        QTest::newRow("demo-after-ack") << QString("DE") << false;
    }

    void deadlineDoesNotWaitForNetworkTimeout()
    {
        open();
        QElapsedTimer elapsed;
        elapsed.start();
        QTest::qWait(1700);
        QVERIFY(transport->tokens().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(transport->tokens().size(), 1, 800);
        QVERIFY(elapsed.elapsed() >= 1850);
        QVERIFY(elapsed.elapsed() < 2600);
        QVERIFY(auth->currentReply);
        QVERIFY(auth->timeoutTimer->isActive());
        QCOMPARE(network->posts.size(), 1);
        transport->ack(true);
    }

    void lateRenewal()
    {
        QFETCH(QString, tier);
        QFETCH(bool, duringAck);
        open();
        QCOMPARE(mediator->renewalWaitTimer->interval(), 2000);
        deadline();
        QCOMPARE(transport->tokens(), QList<QByteArray>{QByteArray(192, char(0xbb))});
        QCOMPARE(network->posts.size(), 1);
        QVERIFY(auth->currentReply);
        if (!duringAck) transport->ack(true);
        network->replies.last()->complete(authTestGrant(tier));
        if (duringAck) {
            QCOMPARE(transport->closes, quint64(0));
            transport->ack(true);
        }
        if (tier == "DE") {
            QCoreApplication::processEvents();
            QCOMPARE(transport->opens, 1);
            QCOMPARE(transport->closes, quint64(0));
            QCOMPARE(transport->tokens().size(), 1);
        } else {
            QTRY_COMPARE(transport->tokens().size(), 2);
            QCOMPARE(transport->tokens().last(), QByteArray(192, char(0xaa)));
            transport->ack(false);
            QVERIFY(mediator->remainingModulesWired);
            QCOMPARE(transport->opens, 2);
            QCOMPARE(transport->closes, quint64(1));
        }
        QCOMPARE(network->posts.size(), 1);
    }

    void paidAndLegacyImmediate_data()
    {
        QTest::addColumn<Tier>("tier");
        QTest::addColumn<QString>("response");
        QTest::newRow("paid-offline") << Tier::Full << QString("offline");
        QTest::newRow("paid-unchanged") << Tier::Full << QString("FU");
        QTest::newRow("extended-unchanged") << Tier::Extended << QString("EX");
        QTest::newRow("legacy-offline") << Tier::Unknown << QString("offline");
        QTest::newRow("legacy-learns-tier") << Tier::Unknown << QString("FU");
    }

    void paidAndLegacyImmediate()
    {
        QFETCH(Tier, tier);
        QFETCH(QString, response);
        cache(tier);
        const auto expiry = CustomSettings::getTokenValidity();
        open();
        QCOMPARE(transport->tokens().size(), 1);
        QVERIFY(!mediator->renewalWaitTimer->isActive());
        QCOMPARE(network->posts.size(), 1);
        transport->ack(false);
        if (response == "offline") {
            network->replies.last()->fail();
            QCOMPARE(CustomSettings::getTokenValidity(), expiry);
        } else {
            network->replies.last()->complete(authTestGrant(response));
        }
        QCoreApplication::processEvents();
        QCOMPARE(transport->opens, 1);
        QCOMPARE(transport->closes, quint64(0));
        QCOMPARE(transport->tokens().size(), 1);
        QCOMPARE(network->posts.size(), 1);
    }

    void paidTierChange_data()
    {
        QTest::addColumn<Tier>("cached");
        QTest::addColumn<QString>("response");
        QTest::newRow("full-to-demo") << Tier::Full << QString("DE");
        QTest::newRow("extended-to-demo") << Tier::Extended << QString("DE");
        QTest::newRow("full-to-extended") << Tier::Full << QString("EX");
        QTest::newRow("extended-to-full") << Tier::Extended << QString("FU");
    }

    void paidTierChange()
    {
        QFETCH(Tier, cached);
        QFETCH(QString, response);
        cache(cached);
        open();
        network->replies.last()->complete(authTestGrant(response));
        QCOMPARE(transport->closes, quint64(0));
        transport->ack(false);
        QTRY_COMPARE(transport->tokens().size(), 2);
        transport->ack(response == "DE");
        QCOMPARE(transport->opens, 2);
        QCOMPARE(transport->closes, quint64(1));
        QCOMPARE(network->posts.size(), 1);
        QCOMPARE(CustomSettings::getTokenTier(), CustomSettings::parseLicenseTier(response));
    }

    void expiredAndSignedOut_data()
    {
        QTest::addColumn<bool>("signedOut");
        QTest::newRow("expired-paid") << false;
        QTest::newRow("signed-out") << true;
    }

    void expiredAndSignedOut()
    {
        QFETCH(bool, signedOut);
        cache(Tier::Full, true);
        if (signedOut) CustomSettings::setUserEmail("");
        open();
        if (!signedOut) {
            QVERIFY(mediator->waitingForRenewal);
            deadline();
        }
        QVERIFY(transport->tokens().isEmpty());
        QVERIFY(mediator->remainingModulesWired);
        QVERIFY(mediator->getIsDemoMode());
        QCOMPARE(network->posts.size(), signedOut ? 0 : 1);
        if (!signedOut) {
            network->replies.last()->complete(authTestGrant("FU"));
            QTRY_COMPARE(transport->tokens().size(), 1);
            transport->ack(false);
            QCOMPARE(transport->opens, 2);
            QCOMPARE(network->posts.size(), 1);
        }
    }

    void earlyFailure_data()
    {
        QTest::addColumn<bool>("denial");
        QTest::newRow("offline") << false;
        QTest::newRow("device-limit") << true;
    }

    void earlyFailure()
    {
        QFETCH(bool, denial);
        const auto expiry = CustomSettings::getTokenValidity();
        QSignalSpy popups(mediator, &DeviceMediator::popupMessageRequested);
        open();
        if (denial) network->replies.last()->complete({{"error", "AB-ERR-08-CD"}});
        else network->replies.last()->fail();
        QCOMPARE(transport->tokens().size(), 1);
        QVERIFY(!mediator->renewalWaitTimer->isActive());
        QCOMPARE(CustomSettings::getTokenValidity(), expiry);
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Demo);
        if (denial) {
            QCOMPARE(popups.size(), 1);
            QVERIFY(popups.first().first().toString().contains("Device limit exceeded"));
        }
        transport->ack(true);
        QCOMPARE(transport->closes, quint64(0));
    }

    void tokenRejectionExplainsDemoMode_data()
    {
        QTest::addColumn<QByteArray>("code");
        QTest::addColumn<QString>("expected");
        QTest::newRow("uid-mismatch") << QByteArray::fromHex("0000f012") << QString("licensed for a different board");
        QTest::newRow("unlisted-code") << QByteArray::fromHex("0000f002") << QString("firmware error 0xF002");
    }

    void tokenRejectionExplainsDemoMode()
    {
        QFETCH(QByteArray, code);
        QFETCH(QString, expected);
        cache(Tier::Full);
        QSignalSpy popups(mediator, &DeviceMediator::popupMessageRequested);
        open();
        QCOMPARE(transport->tokens().size(), 1);
        transport->error(code);
        QTRY_VERIFY(mediator->remainingModulesWired);
        QVERIFY(mediator->getIsDemoMode());
        QCOMPARE(popups.size(), 1);
        QVERIFY(popups.first().first().toString().contains(expected));
    }

    void disconnectInvalidatesWait_data()
    {
        QTest::addColumn<QString>("action");
        QTest::newRow("unplug") << QString("disconnect");
        QTest::newRow("flashing") << QString("flash");
        QTest::newRow("logout") << QString("logout");
    }

    void disconnectInvalidatesWait()
    {
        QFETCH(QString, action);
        open();
        const auto stale = network->replies.last();
        if (action == "flash") {
            mediator->prepareFirmwareOperation();
        } else if (action == "logout") {
            CustomSettings::setUserEmail("");
            mediator->reopenDeviceAfterLogin();
        } else {
            mediator->close();
        }
        QVERIFY(!mediator->renewalWaitTimer->isActive());
        stale->complete(authTestGrant("EX"));
        QVERIFY(transport->tokens().isEmpty());
        if (action == "logout") {
            QVERIFY(!CustomSettings::hasValidLogin());
            QTRY_VERIFY(mediator->remainingModulesWired);
            QCOMPARE(network->posts.size(), 1);
        } else {
            QCOMPARE(CustomSettings::getTokenTier(), Tier::Demo);
            QCoreApplication::processEvents();
            QCOMPARE(transport->opens, 1);
        }
    }

    void boardSwitchBypassesThrottle()
    {
        cache(Tier::Full);
        open();
        transport->ack(false);
        network->replies.last()->complete(authTestGrant("FU"));
        mediator->close();
        transport->uid = QByteArray::fromHex("0d0e0f101112131415161718");
        open();
        QCOMPARE(network->posts.size(), 2);
        QVERIFY(network->posts.last().contains("MCU_ID=" + transport->uid.toHex().toUpper()));
        transport->ack(false);
    }

    void accountChangeDuringWait()
    {
        open();
        const auto oldReply = network->replies.last();
        auth->checkLogin("other@example.test");
        QCOMPARE(network->posts.size(), 2);
        oldReply->complete(authTestGrant("EX"));
        QCOMPARE(CustomSettings::getUserEmail(), QString("user@example.test"));
        QVERIFY(transport->tokens().isEmpty());
        network->replies.last()->complete(authTestGrant("FU"));
        QCOMPARE(CustomSettings::getUserEmail(), QString("other@example.test"));
        QCOMPARE(transport->tokens(), QList<QByteArray>{QByteArray(192, char(0xaa))});
        transport->ack(false);
        QCOMPARE(transport->opens, 1);
        QCOMPARE(transport->closes, quint64(0));
        QCOMPARE(network->posts.size(), 2);
    }

    void manualLoginAfterHandshake_data()
    {
        QTest::addColumn<QString>("account");
        QTest::newRow("same-account-and-tier") << QString("user@example.test");
        QTest::newRow("different-account-same-tier") << QString("other@example.test");
    }

    void manualLoginAfterHandshake()
    {
        QFETCH(QString, account);
        cache(Tier::Full);
        open();
        transport->ack(false);
        network->replies.last()->complete(authTestGrant("FU"));
        auth->checkLogin(account);
        network->replies.last()->complete(authTestGrant("FU", QByteArray(384, 'c')));
        QCOMPARE(CustomSettings::getUserEmail(), account);
        QCOMPARE(CustomSettings::getLoginToken(), QByteArray(384, 'c'));
        if (account == "user@example.test") {
            QCOMPARE(transport->tokens().size(), 1);
            QCOMPARE(transport->closes, quint64(0));
        } else {
            QTRY_COMPARE(transport->tokens().size(), 2);
            QCOMPARE(transport->tokens().last(), QByteArray(192, char(0xcc)));
            transport->ack(false);
            QCOMPARE(transport->closes, quint64(1));
        }
        QCoreApplication::processEvents();
        QCOMPARE(network->posts.size(), 2);
    }

    void staleGenerationCannotApplyToReconnectedBoard()
    {
        open();
        const auto oldReply = network->replies.last();
        mediator->close();
        mediator->openDevice(0);
        oldReply->complete(authTestGrant("EX"));
        QVERIFY(transport->tokens().isEmpty());
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Demo);
        QTRY_COMPARE(network->posts.size(), 2);
        QVERIFY(auth->timeoutTimer->isActive());
        network->replies.last()->complete(authTestGrant("FU"));
        QCOMPARE(transport->tokens().size(), 1);
        transport->ack(false);
        QCOMPARE(transport->opens, 2);
    }

    void incompatibleBoardDoesNotAuthenticate()
    {
        transport->protocol = "9999";
        open();
        QVERIFY(transport->tokens().isEmpty());
        QCOMPARE(network->posts.size(), 0);
        QVERIFY(!mediator->remainingModulesWired);
    }

    void licensedFirmwareIsNotDemoFirmware()
    {
        open();
        QVERIFY(!mediator->getIsDemoFirmware());
    }

    void demoFirmwareNeverAuthenticates_data()
    {
        QTest::addColumn<bool>("loggedIn");
        QTest::newRow("signed-out") << false;
        QTest::newRow("full-licence-cached") << true;
    }

    void demoFirmwareNeverAuthenticates()
    {
        QFETCH(bool, loggedIn);
        transport->demoFirmware = true;
        cache(Tier::Full);
        if (!loggedIn) CustomSettings::setUserEmail("");
        QSignalSpy popups(mediator, &DeviceMediator::popupMessageRequested);
        open();

        QVERIFY(mediator->getIsDemoFirmware());
        QVERIFY(mediator->getIsDemoMode());
        QVERIFY(!mediator->waitingForRenewal);
        QVERIFY(transport->tokens().isEmpty());
        QCOMPARE(network->posts.size(), 0); // the board is never enrolled with the server
        QVERIFY(mediator->remainingModulesWired);
        QVERIFY(popups.size() >= 1);
        QCoreApplication::processEvents();
        QCOMPARE(transport->opens, 1);
        QCOMPARE(transport->closes, quint64(0));
    }

    void demoFirmwareIgnoresLaterLogin()
    {
        transport->demoFirmware = true;
        CustomSettings::setUserEmail("");
        open();
        auth->checkLogin("user@example.test");
        QTRY_COMPARE(network->posts.size(), 1);
        QVERIFY(!network->posts.last().contains("MCU_ID="));
        network->replies.last()->complete(authTestGrant("FU"));
        mediator->reopenDeviceAfterLogin();
        QCoreApplication::processEvents();

        QVERIFY(transport->tokens().isEmpty());
        QCOMPARE(transport->opens, 1);
        QCOMPARE(transport->closes, quint64(0));
        QVERIFY(mediator->getIsDemoFirmware());
    }

    void demoFlagClearsOnDisconnect()
    {
        auto *device = mediator->getDevice()->getWidget();
        const auto visibleValues = [device]() {
            QStringList values;
            for (auto *label : device->findChildren<QLabel *>("label_value")) {
                if (label->isVisibleTo(device)) values.append(label->text());
            }
            return values;
        };

        transport->demoFirmware = true;
        open();
        QVERIFY(mediator->getIsDemoFirmware());
        const auto values = visibleValues();
        const auto version = values.indexOf("v1.0.0 (2026-01-01)");
        QVERIFY(version >= 0);
        QVERIFY(values.value(version + 1).contains("Demo firmware"));

        mediator->close();
        QVERIFY(!mediator->getIsDemoFirmware());
        transport->demoFirmware = false;
        open();
        QVERIFY(!mediator->getIsDemoFirmware());
        QVERIFY(visibleValues().filter("Demo firmware").isEmpty());
    }

    void lateFrameForStoppedModuleIsQuiet()
    {
        static QStringList messages;
        messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(
            [](QtMsgType, const QMessageLogContext &, const QString &message) { messages.append(message); });
        mediator->parseData("OSCPOSC_late");
        mediator->parseData("ZZZZunknown");
        qInstallMessageHandler(previous);
        const QStringList unrouted = messages.filter("not passed to any module");
        QCOMPARE(unrouted.size(), 1);
        QVERIFY(unrouted.first().contains("ZZZZunknown"));
    }

    void busProbesOnlyBoardsWithABusPort_data()
    {
        QTest::addColumn<QByteArray>("mcu");
        QTest::addColumn<bool>("feature");
        QTest::addColumn<bool>("probes");
        QTest::newRow("g474") << QByteArray("STM32G474RE") << true << true;
        QTest::newRow("old-g474") << QByteArray("STM32G474RE") << false << false;
        QTest::newRow("other-board") << QByteArray("STM32L476RG") << true << false;
    }

    void busProbesOnlyBoardsWithABusPort()
    {
        QFETCH(QByteArray, mcu);
        QFETCH(bool, feature);
        QFETCH(bool, probes);
        BusModule *bus = connectBusBoard(mcu, feature);
        QVERIFY(mediator->remainingModulesWired);
        QCOMPARE(busRequests("CFG?").size(), probes ? 1 : 0);
        QCOMPARE(bus->controller()->access(),
                 probes ? BusController::Access::Probing : BusController::Access::Unsupported);
        QVERIFY(!bus->isAvailable());
    }

    void busRepliesReachOnlyTheBusModule()
    {
        BusModule *bus = connectBusBoard("STM32G474RE");
        transport->receive("BUS_" + BusTestFrames::g474Capabilities());
        QCOMPARE(bus->controller()->access(), BusController::Access::Ready);
        QVERIFY(bus->isAvailable());
        QCOMPARE(busRequests("STAT").size(), 2);

        // A Bus denial must not be mistaken for the generic inactive-license reply.
        transport->receive("BUS_IACT");
        QCOMPARE(bus->controller()->access(), BusController::Access::Denied);
        QVERIFY(!bus->isAvailable());
        QCOMPARE(transport->closes, quint64(0));
        QVERIFY(transport->opened);
    }

    void busSessionClaimsPinsUntilClosed()
    {
        BusModule *bus = connectBusBoard("STM32G474RE");
        reportBusCapabilities();
        BusController *controller = bus->controller();
        QCOMPARE(controller->configureI2cController(100000, 25).errorName, QStringLiteral("RESOURCE"));
        QVERIFY(busRequests("INIT").isEmpty());

        bus->widgetControlClicked(ModuleStatus::STOP);
        QVERIFY(bus->isActive());
        auto *widget = bus->getWidget();
        auto *tabs = widget->findChild<QTabWidget *>();
        auto *width = widget->findChild<WidgetSelection *>("busSpiWordBits");
        auto *help = widget->findChild<QPlainTextEdit *>("busHelp");
        QVERIFY(tabs && width && help);
        tabs->setCurrentIndex(3);
        QVERIFY(help->toPlainText().contains("CN10-30"));
        QVERIFY(help->toPlainText().contains("BOOT0"));
        tabs->setCurrentIndex(1);
        QCOMPARE(width->getSelectedIndex(), 4);
        width->setSelected(12, true);
        const auto prefs = bus->getConfiguration();
        width->setSelected(0, true);
        bus->parseConfiguration(prefs);
        QCOMPARE(width->getSelectedIndex(), 12);
        tabs->setCurrentIndex(0);
        QVERIFY(busRequests("INIT").isEmpty()); // opening the window drives nothing
        const BusController::Submit submit = controller->configureI2cController(100000, 25);
        QVERIFY2(submit.ok(), qPrintable(submit.error));
        QCOMPARE(mediator->resourceManager.reserved().gpioB & 0x300u, 0x300u);

        transport->receive("BUS_" + BusTestFrames::ackI2cController(busRequests("INIT").last().id));
        QStringList pins;
        for (const PinFunctionInfo &pin : bus->resourcePinFunctions())
            pins.append(pin.pin);
        pins.sort();
        QCOMPARE(pins, (QStringList{"PB8", "PB9"}));
        QCOMPARE(mediator->resourceManager.reserved().gpioB & 0x300u, 0x300u);

        bus->closeModule();
        QCOMPARE(busRequests("DEIN").size(), 1);
        QCOMPARE(busRequests("DEIN").first().bus, BusWire::busI2c);
        QCOMPARE(mediator->resourceManager.reserved().gpioB & 0x300u, 0u);
        QVERIFY(bus->resourcePinFunctions().isEmpty());
    }

    void busBridgeTracksOperationsAndRejectsBadInput()
    {
        BusModule *bus = connectBusBoard("STM32G474RE");
        reportBusCapabilities();
        AgentBridge bridge(mediator);
        const QString pipe = QStringLiteral("sniffy-agent-test-%1").arg(QCoreApplication::applicationPid());
        QVERIFY(bridge.start(pipe));
        QLocalSocket socket;
        socket.connectToServer(pipe);
        QVERIFY(socket.waitForConnected(2000));

        const QJsonObject caps = rpc(socket, "bus_get_capabilities").value("result").toObject();
        QCOMPARE(caps.value("access").toString(), QStringLiteral("ready"));
        QVERIFY(!caps.value("module").toObject().value("open").toBool());

        // Malformed input is rejected before the instrument opens or a frame is sent.
        QJsonObject error = rpcError(socket, "bus_configure", {{"bus", "i2c"}, {"mode", "controller"}, {"speed_hz", 100000.5}});
        QCOMPARE(error.value("code").toInt(), -32602);
        QCOMPARE(error.value("data").toObject().value("name").toString(), QStringLiteral("INVALID_PARAM"));
        error = rpcError(socket, "bus_configure", {{"bus", "i2c"}, {"mode", "controller"}, {"speed", 100000}});
        QVERIFY2(error.value("message").toString().contains("speed"), qPrintable(error.value("message").toString()));
        QCOMPARE(rpcError(socket, "bus_listen", {{"bus", "spi"}, {"word_bits", 17}}).value("code").toInt(), -32602);
        QVERIFY(!bus->isActive());
        QVERIFY(busRequests("INIT").isEmpty());

        const QJsonObject configured = rpc(socket, "bus_configure", {{"bus", "i2c"}, {"mode", "controller"}})
                                           .value("result").toObject();
        QCOMPARE(configured.value("state").toString(), QStringLiteral("pending"));
        QVERIFY(configured.value("opened_instrument").toBool());
        QVERIFY(bus->isActive());
        transport->receive("BUS_" + BusTestFrames::ackI2cController(busRequests("INIT").last().id));
        const QJsonObject init = rpc(socket, "bus_get_operation", {{"operation_id", configured.value("operation_id")}});
        QCOMPARE(init.value("result").toObject().value("state").toString(), QStringLiteral("succeeded"));

        QCOMPARE(rpcError(socket, "bus_i2c_write", {{"addr", 0x50}, {"data_hex", "abc"}}).value("code").toInt(), -32602);
        QCOMPARE(rpcError(socket, "bus_i2c_write", {{"addr", 0x50}, {"data_hex", "0x01"}}).value("code").toInt(), -32602);
        error = rpcError(socket, "bus_i2c_periodic", {{"addr", 0x48}, {"length", 2}, {"period_ms", 100}});
        QCOMPARE(error.value("data").toObject().value("name").toString(), QStringLiteral("UNATTENDED_NOT_ACKNOWLEDGED"));
        QVERIFY(busRequests("WRIT").isEmpty());
        QVERIFY(busRequests("RD_P").isEmpty());

        // A device-side failure is a successful RPC that carries a failed operation.
        const QJsonObject write = rpc(socket, "bus_i2c_write", {{"addr", 0x50}, {"data_hex", "aa 55"}})
                                      .value("result").toObject();
        QCOMPARE(write.value("state").toString(), QStringLiteral("pending"));
        QCOMPARE(busRequests("WRIT").size(), 1);
        transport->receive("BUS_" + BusTestFrames::failure(BusWire::busI2c, busRequests("WRIT").last().id, "WRIT",
                                                           BusWire::ErrNackAddr));
        const QJsonObject failed = rpc(socket, "bus_get_operation", {{"operation_id", write.value("operation_id")}});
        QVERIFY(!failed.contains("error"));
        const QJsonObject operation = failed.value("result").toObject();
        QCOMPARE(operation.value("state").toString(), QStringLiteral("failed"));
        QCOMPARE(operation.value("error").toObject().value("name").toString(), QStringLiteral("NACK_ADDR"));
        const auto listen = rpc(socket, "bus_listen", {{"bus", "spi"}, {"word_bits", 12}}).value("result").toObject();
        QCOMPARE(listen.value("state").toString(), QStringLiteral("pending"));
        const auto spi = busRequests("INIT").last();
        QCOMPARE(spi.args, QByteArray::fromHex("020000ffe80300000c"));
        transport->receive("BUS_" + BusTestFrames::ackSpiListener(spi.id, 1000, 12));
        QCOMPARE(bus->controller()->session(2).settings.wordBits, 12);

        // Raw writes cannot bypass the session controller.
        QCOMPARE(rpcError(socket, "write_command", {{"command", "BUS_:STAT"}}).value("code").toInt(), -32602);
        bridge.stop();
    }

    void demoFlashUsesPublicEndpointWithoutUid()
    {
        AuthTestNetwork *net = nullptr;
        auto manager = demoFlashRig(&net);
        manager->onDeviceUIDAvailable(QStringLiteral("0123456789ABCDEF01234567"), QStringLiteral("g474re"));

        QCOMPARE(net->replies.size(), 1);
        const QUrl url = net->replies.at(0)->url();
        QCOMPARE(url.fileName(), QStringLiteral("sniffy_fw_demo.php"));
        const QUrlQuery query(url);
        QCOMPARE(query.queryItemValue("mcu"), QStringLiteral("G474RE"));
        QCOMPARE(query.queryItemValue("manifest"), QStringLiteral("1"));
        QVERIFY(!url.toString().contains("0123456789ABCDEF", Qt::CaseInsensitive));
        QVERIFY(net->posts.constFirst().isEmpty());
    }

    void demoFlashRejectsLicensedManifest()
    {
        AuthTestNetwork *net = nullptr;
        auto manager = demoFlashRig(&net);
        QSignalSpy status(manager.get(), &FirmwareManager::statusMessage);
        manager->onDeviceUIDAvailable(QStringLiteral("0123456789ABCDEF01234567"), QStringLiteral("G474RE"));

        net->replies.at(0)->complete(demoManifest(QStringLiteral("licensed")));

        QTRY_VERIFY(hasStatus(status, QStringLiteral("Demo firmware metadata is invalid"), FirmwareManager::MsgError));
        QCOMPARE(net->replies.size(), 1);
    }

    void demoFlashDownloadsAndCachesDemoBinary()
    {
        AuthTestNetwork *net = nullptr;
        auto manager = demoFlashRig(&net);
        QSignalSpy status(manager.get(), &FirmwareManager::statusMessage);
        const QString cached = manager->cachedFirmwarePath(QStringLiteral("demo_G474RE"));
        QFile::remove(cached);
        manager->onDeviceUIDAvailable(QStringLiteral("0123456789ABCDEF01234567"), QStringLiteral("G474RE"));

        net->replies.at(0)->complete(demoManifest());
        QTRY_COMPARE(net->replies.size(), 2);
        QVERIFY(!QUrlQuery(net->replies.at(1)->url()).hasQueryItem("manifest"));

        const QByteArray image("\x00\x01\x02\x03 demo image", 16);
        net->replies.at(1)->completeRaw(image, demoBinaryHeaders("demo"));

        QTRY_VERIFY(hasStatus(status, QStringLiteral("Flashing demo firmware"), FirmwareManager::MsgInfo));
        QFile file(cached);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), image);
        file.close();
        QFile::remove(cached);
        QFile::remove(manager->cachedFirmwareMetadataPath(QStringLiteral("demo_G474RE")));
    }

    void demoFlashRejectsBinaryWithoutDemoFlavorHeader()
    {
        AuthTestNetwork *net = nullptr;
        auto manager = demoFlashRig(&net);
        QSignalSpy status(manager.get(), &FirmwareManager::statusMessage);
        const QString cached = manager->cachedFirmwarePath(QStringLiteral("demo_G474RE"));
        QFile::remove(cached);
        manager->onDeviceUIDAvailable(QStringLiteral("0123456789ABCDEF01234567"), QStringLiteral("G474RE"));
        net->replies.at(0)->complete(demoManifest());
        QTRY_COMPARE(net->replies.size(), 2);

        net->replies.at(1)->completeRaw(QByteArray(16, 'x'), demoBinaryHeaders("licensed"));

        QTRY_VERIFY(hasStatus(status, QStringLiteral("did not return the demo firmware"), FirmwareManager::MsgError));
        QVERIFY(!QFile::exists(cached));
    }

    void devicePanelFirmwareButtonStartsInstall_data()
    {
        QTest::addColumn<bool>("loggedIn");
        QTest::newRow("signed-out") << false;
        QTest::newRow("signed-in-with-demo-tier") << true;
    }

    void devicePanelFirmwareButtonStartsInstall()
    {
        QFETCH(bool, loggedIn);
        if (!loggedIn) CustomSettings::setUserEmail("");

        // firmwareOperationReady is left unconnected so the test never reaches a real ST-Link.
        auto *dialog = new SettingsDialog(auth, window.get());
        connect(dialog, &SettingsDialog::firmwareOperationRequested, mediator, &DeviceMediator::prepareFirmwareOperation);
        connect(mediator->getDevice(), &Device::firmwareInstallRequested, dialog, &SettingsDialog::openFirmwareInstall);

        QCOMPARE(dialog->buttonsFlash->isEnabled(), loggedIn);
        QVERIFY(dialog->buttonsFlashDemo->isEnabled());
        if (!loggedIn) {
            dialog->buttonsFlash->clickedInternal(0);
            QVERIFY(!mediator->firmwareOperationPending);
        }

        auto *button = mediator->getDevice()->getWidget()->findChild<WidgetButtons *>("firmwarebutton");
        QVERIFY(button);
        QVERIFY(!dialog->isVisible());
        button->clickedInternal(0);

        QVERIFY(dialog->isVisible());
        auto *pages = dialog->findChild<QStackedWidget *>();
        QVERIFY(pages);
        QVERIFY(pages->currentWidget()->findChild<WidgetButtons *>("STM32 Firmware"));
        QVERIFY(mediator->firmwareOperationPending);
        QCOMPARE(dialog->m_lastFirmwareOperation, loggedIn ? SettingsDialog::FirmwareUiOperation::Flash
                                                         : SettingsDialog::FirmwareUiOperation::FlashDemo);
        dialog->onUserLoginChanged();
        QVERIFY(!dialog->buttonsFlash->isEnabled());
        QVERIFY(!dialog->buttonsFlashDemo->isEnabled());
        dialog->onFirmwareOperationFinished(true);
        QCOMPARE(dialog->buttonsFlash->isEnabled(), loggedIn);
        QVERIFY(dialog->buttonsFlashDemo->isEnabled());
    }

    void firmwareActionsFollowLoginExpiryRenewalAndLogout()
    {
        CustomSettings::setUserEmail("");
        LoginDialog login(auth, window.get());
        SettingsDialog dialog(auth, window.get());
        connect(&login, &LoginDialog::loginInfoChanged, &dialog, &SettingsDialog::onUserLoginChanged);
        connect(&login, &LoginDialog::loginInfoChanged, mediator->getDevice(), &Device::setFirmwareLoginState);
        auto *shortcut = mediator->getDevice()->getWidget()->findChild<WidgetButtons *>("firmwarebutton");
        QVERIFY(shortcut);
        dialog.open();
        QVERIFY(!dialog.buttonsFlash->isEnabled());

        auth->checkLogin("user@example.test");
        auto grant = authTestGrant("DE");
        grant["valid_till"] = QDateTime::currentDateTime().addSecs(1).toString(Qt::ISODateWithMs);
        network->replies.last()->complete(grant);
        QVERIFY(dialog.buttonsFlash->isEnabled());
        QCOMPARE(shortcut->getText(0), QString("Find device and flash / update firmware"));

        QTRY_VERIFY(!dialog.buttonsFlash->isEnabled());
        QVERIFY(dialog.buttonsFlashDemo->isEnabled());
        QVERIFY(shortcut->getText(0).contains("demo firmware"));

        QVERIFY(auth->tokenRefresh());
        network->replies.last()->complete(authTestGrant("FU"));
        QVERIFY(dialog.buttonsFlash->isEnabled());
        QVERIFY(!shortcut->getText(0).contains("demo firmware"));
        dialog.buttonsFlashDemo->clickedInternal(0);
        QCOMPARE(dialog.m_lastFirmwareOperation, SettingsDialog::FirmwareUiOperation::FlashDemo);

        auto *logout = login.findChild<ClickableLabel *>();
        QVERIFY(logout);
        logout->clicked();
        QVERIFY(!dialog.buttonsFlashDemo->isEnabled());
        dialog.onFirmwareOperationFinished(false);
        QVERIFY(!dialog.buttonsFlash->isEnabled());
        QVERIFY(dialog.buttonsFlashDemo->isEnabled());
        QVERIFY(shortcut->getText(0).contains("demo firmware"));
    }
};

QTEST_MAIN(DeviceMediatorTest)
#include "devicemediator_test.moc"
