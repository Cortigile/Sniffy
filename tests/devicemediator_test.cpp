#include <QtTest>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <memory>

#include "app/devicemediator.h"
#include "auth/authenticator.h"
#include "auth_test_network.h"

class HandshakeTransport final : public ITransport
{
public:
    HandshakeTransport()
    {
        connect(this, &ITransport::dataWrite, this, [this](const QByteArray &data) {
            writes.append(data);
            if (data == "SYST:CFG?;") {
                QTimer::singleShot(0, this, [this]() {
                    QByteArray spec = "TestBoard:NACK:STM32:";
                    spec += QByteArray::fromHex("0a000000") + ':' + uid + ':';
                    spec += "2026-01-01:unused:1.0.0:FreeRTOS:" + protocol + ":unused:";
                    spec += QByteArray::fromHex("00001000") + ':';
                    spec += QByteArray::fromHex("000e1000") + ":PA2:PA3";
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

    QByteArray uid = QByteArray::fromHex("0102030405060708090a0b0c");
    QByteArray protocol = QByteArray::number(SNIFFY_PROTOCOL_VERSION);
    QList<QByteArray> writes;
    int opens = 0;
    quint64 closes = 0;
    bool opened = false;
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

    void devicePanelFirmwareButtonStartsInstall()
    {
        // firmwareOperationReady is left unconnected so the test never reaches a real ST-Link.
        auto *dialog = new SettingsDialog(auth, window.get());
        connect(dialog, &SettingsDialog::firmwareOperationRequested, mediator, &DeviceMediator::prepareFirmwareOperation);
        connect(mediator->getDevice(), &Device::firmwareInstallRequested, dialog, &SettingsDialog::openFirmwareInstall);

        auto *button = mediator->getDevice()->getWidget()->findChild<WidgetButtons *>("firmwarebutton");
        QVERIFY(button);
        QVERIFY(!dialog->isVisible());
        button->clickedInternal(0);

        QVERIFY(dialog->isVisible());
        auto *pages = dialog->findChild<QStackedWidget *>();
        QVERIFY(pages);
        QVERIFY(pages->currentWidget()->findChild<WidgetButtons *>("STM32 Firmware"));
        QVERIFY(mediator->firmwareOperationPending);
    }
};

QTEST_MAIN(DeviceMediatorTest)
#include "devicemediator_test.moc"
