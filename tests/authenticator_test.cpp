#include <QtTest>
#include <QTemporaryDir>
#include <QSysInfo>
#include <QUrlQuery>

#include "auth/authenticator.h"
#include "app/customsettings.h"
#include "auth_test_network.h"
#include "firmware/firmwarecompatibility.h"

class AuthenticatorTest : public QObject
{
    Q_OBJECT
    using Tier = CustomSettings::LicenseTier;
    QTemporaryDir settings;

    static AuthTestNetwork *network(Authenticator &auth)
    {
        delete auth.networkManager;
        auto *manager = new AuthTestNetwork(&auth);
        auth.networkManager = manager;
        connect(manager, &QNetworkAccessManager::finished, &auth, &Authenticator::onFinished);
        return manager;
    }

    static void cache(Tier tier, const QString &email = QStringLiteral("user@example.test"))
    {
        CustomSettings::setLoginCredential(email, QByteArray(384, 'b'),
                                          QDateTime::currentDateTime().addDays(2), tier);
    }

private slots:
    void init()
    {
        QVERIFY(settings.isValid());
        CustomSettings::loadSettings(settings.filePath("auth.ini"));
        CustomSettings::setUserEmail("");
        CustomSettings::setLoginToken("none");
        CustomSettings::setTokenValidity(QDateTime());
        CustomSettings::saveSettings();
    }

    void requestVersions()
    {
        cache(Tier::Demo);
        Authenticator auth;
        auto *manager = network(auth);
        auth.setConnectedDevice("Nucleo-G474RE", "board-1", 1, "1.2.3", "7");
        QVERIFY(auth.tokenRefresh("Nucleo-G474RE", "board-1"));

        const QUrlQuery query(QString::fromUtf8(manager->posts.last()));
        QCOMPARE(query.queryItemValue("app_version"), FirmwareCompatibility::applicationVersionText());
#ifdef Q_OS_WIN
        QCOMPARE(query.queryItemValue("app_platform"), QString("windows"));
#elif defined(Q_OS_MACOS)
        QCOMPARE(query.queryItemValue("app_platform"), QString("macos"));
#elif defined(Q_OS_LINUX)
        QCOMPARE(query.queryItemValue("app_platform"), QString("linux"));
#endif
        QCOMPARE(query.queryItemValue("fw_version"), QString("1.2.3"));
        QCOMPARE(query.queryItemValue("protocol"), QString("7"));
        const QString userAgent = QString("sniffy/1.0 (%1; %2; %3; %4)")
            .arg(QSysInfo::machineHostName(), QSysInfo::productType(),
                 QSysInfo::productVersion(), QSysInfo::currentCpuArchitecture());
        QCOMPARE(manager->replies.last()->request().header(QNetworkRequest::UserAgentHeader).toString(), userAgent);
        manager->replies.last()->complete(authTestGrant("DE"));

        QVERIFY(auth.tokenRefresh("Other board", "board-2"));
        const QUrlQuery otherBoard(QString::fromUtf8(manager->posts.last()));
        QVERIFY(!otherBoard.hasQueryItem("fw_version"));
        QVERIFY(!otherBoard.hasQueryItem("protocol"));

        auth.setConnectedDevice({}, {}, 2);
        QVERIFY(auth.tokenRefresh());
        const QUrlQuery disconnected(QString::fromUtf8(manager->posts.last()));
        QVERIFY(!disconnected.hasQueryItem("MCU_ID"));
        QVERIFY(!disconnected.hasQueryItem("fw_version"));
        QVERIFY(!disconnected.hasQueryItem("protocol"));
        QCOMPARE(manager->replies.last()->request().header(QNetworkRequest::UserAgentHeader).toString(), userAgent);

        auth.setConnectedDevice("Legacy board", "board-3", 3);
        QVERIFY(auth.tokenRefresh("Legacy board", "board-3"));
        const QUrlQuery legacyBoard(QString::fromUtf8(manager->posts.last()));
        QVERIFY(!legacyBoard.hasQueryItem("fw_version"));
        QVERIFY(!legacyBoard.hasQueryItem("protocol"));
    }

    void metadataUpdateKeepsRequestContext()
    {
        cache(Tier::Demo);
        Authenticator auth;
        auto *manager = network(auth);
        auth.setConnectedDevice("board", "A", 1, "1.2.3", "7");
        QVERIFY(auth.tokenRefresh("board", "A"));
        const auto reply = manager->replies.last();
        auth.setConnectedDevice("board", "A", 1, "1.2.4", "8");
        QCOMPARE(auth.currentReply.data(), reply.data());
        QVERIFY(!reply->isFinished());
        reply->complete(authTestGrant("FU"));

        QVERIFY(auth.tokenRefresh("board", "A"));
        const QUrlQuery updated(QString::fromUtf8(manager->posts.last()));
        QCOMPARE(updated.queryItemValue("fw_version"), QString("1.2.4"));
        QCOMPARE(updated.queryItemValue("protocol"), QString("8"));
        const auto obsolete = manager->replies.last();
        auth.setConnectedDevice("board", "A", 2);
        QVERIFY(auth.tokenRefresh("board", "A"));
        QCOMPARE(auth.currentRequest.generation, quint64(2));
        const QUrlQuery reconnected(QString::fromUtf8(manager->posts.last()));
        QVERIFY(!reconnected.hasQueryItem("fw_version"));
        QVERIFY(!reconnected.hasQueryItem("protocol"));
        obsolete->complete(authTestGrant("EX"));
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Full);
        QVERIFY(auth.currentReply);
    }

    void responseTier_data()
    {
        QTest::addColumn<QString>("license");
        QTest::addColumn<Tier>("tier");
        QTest::newRow("demo") << QString("DE") << Tier::Demo;
        QTest::newRow("full") << QString("FU") << Tier::Full;
        QTest::newRow("extended") << QString("EX") << Tier::Extended;
        QTest::newRow("missing") << QString() << Tier::Unknown;
        QTest::newRow("unrecognized") << QString("other") << Tier::Unknown;
    }

    void responseTier()
    {
        QFETCH(QString, license);
        QFETCH(Tier, tier);
        cache(Tier::Demo);
        Authenticator auth;
        auto *manager = network(auth);
        auth.setConnectedDevice("board", "A", 1);
        QSignalSpy success(&auth, &Authenticator::authenticationSucceeded);
        auth.tokenRefresh("board", "A");
        manager->replies.last()->complete(authTestGrant(license));
        QCOMPARE(success.size(), 1);
        QVERIFY(!success.first().at(2).toBool());
        QCOMPARE(CustomSettings::getTokenTier(), tier);
        QCOMPARE(CustomSettings::getLoginToken(), QByteArray(384, 'a'));
        CustomSettings::loadSettings(settings.filePath("auth.ini"));
        QCOMPARE(CustomSettings::getTokenTier(), tier);
    }

    void boardlessLoginPreservesPaidGrant_data()
    {
        QTest::addColumn<Tier>("cached");
        QTest::addColumn<QString>("response");
        QTest::newRow("full-demo") << Tier::Full << QString("DE");
        QTest::newRow("extended-demo") << Tier::Extended << QString("DE");
        QTest::newRow("paid-no-extension") << Tier::Full << QString("FU");
    }

    void boardlessLoginPreservesPaidGrant()
    {
        QFETCH(Tier, cached);
        QFETCH(QString, response);
        cache(cached);
        const auto expiry = CustomSettings::getTokenValidity();
        Authenticator auth;
        auto *manager = network(auth);
        QSignalSpy success(&auth, &Authenticator::authenticationSucceeded);
        QSignalSpy popups(&auth, &Authenticator::popupMessageRequested);
        auth.setDemoMode(false);
        auth.checkLogin("user@example.test");
        auth.startPolling(false);
        manager->replies.last()->complete(authTestGrant(response));
        QCOMPARE(success.size(), 1);
        QVERIFY(success.first().at(2).toBool());
        QCOMPARE(CustomSettings::getTokenTier(), cached);
        QCOMPARE(CustomSettings::getLoginToken(), QByteArray(384, 'b'));
        QCOMPARE(CustomSettings::getTokenValidity(), expiry);
        QCOMPARE(popups.size(), 0);
        QVERIFY(!auth.isManualAuth());
        QVERIFY(!auth.pollTimer->isActive());
    }

    void newAccountDoesNotInheritPaidGrant()
    {
        cache(Tier::Extended);
        Authenticator auth;
        auto *manager = network(auth);
        auth.checkLogin("other@example.test");
        manager->replies.last()->complete(authTestGrant("DE"));
        QCOMPARE(CustomSettings::getUserEmail(), QString("other@example.test"));
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Demo);
        CustomSettings::setUserEmail("third@example.test");
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Unknown);
        QVERIFY(!CustomSettings::hasValidLogin());
    }

    void legacyAndClearedSettings()
    {
        cache(Tier::Full);
        {
            QSettings ini(settings.filePath("auth.ini"), QSettings::IniFormat);
            ini.remove("tokenTier");
        }
        CustomSettings::loadSettings(settings.filePath("auth.ini"));
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Unknown);
        QVERIFY(CustomSettings::hasValidLogin());
        cache(Tier::Full);
        CustomSettings::setLoginToken({});
        CustomSettings::saveSettings();
        CustomSettings::loadSettings(settings.filePath("auth.ini"));
        QVERIFY(!CustomSettings::hasValidLogin());
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Unknown);
    }

    void failurePreservesOriginalCredential_data()
    {
        QTest::addColumn<QString>("failure");
        QTest::newRow("offline") << QString("network");
        QTest::newRow("device-limit") << QString("ERR-08");
        QTest::newRow("expired-response") << QString("expired");
    }

    void failurePreservesOriginalCredential()
    {
        QFETCH(QString, failure);
        cache(Tier::Full);
        const auto expiry = CustomSettings::getTokenValidity();
        Authenticator auth;
        auto *manager = network(auth);
        QSignalSpy failed(&auth, &Authenticator::authenticationFailed);
        QSignalSpy success(&auth, &Authenticator::authenticationSucceeded);
        auth.tokenRefresh();
        if (failure == "network") {
            manager->replies.last()->fail();
        } else if (failure == "ERR-08") {
            manager->replies.last()->complete({{"error", "AB-ERR-08-CD"}});
        } else {
            auto response = authTestGrant("DE");
            response["valid_till"] = QDateTime::currentDateTime().addDays(-1).toString(Qt::ISODate);
            manager->replies.last()->complete(response);
        }
        QCOMPARE(failed.size(), 1);
        QCOMPARE(success.size(), 0);
        if (failure == "ERR-08") QCOMPARE(failed.first().first().toString(), failure);
        QCOMPARE(CustomSettings::getLoginToken(), QByteArray(384, 'b'));
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Full);
        QCOMPARE(CustomSettings::getTokenValidity(), expiry);
    }

    void obsoleteRepliesAndDuplicateRequests()
    {
        cache(Tier::Demo);
        Authenticator auth;
        auto *manager = network(auth);
        auth.setConnectedDevice("board", "A", 1);
        auth.tokenRefresh("board", "A");
        auth.tokenRefresh("board", "A");
        QCOMPARE(manager->posts.size(), 1);
        const auto old = manager->replies.first();
        auth.setConnectedDevice("board", "B", 2);
        auth.tokenRefresh("board", "B");
        QCOMPARE(manager->posts.size(), 2);
        old->complete(authTestGrant("EX"));
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Demo);
        QVERIFY(auth.timeoutTimer->isActive());
        CustomSettings::setUserEmail("other@example.test");
        manager->replies.last()->complete(authTestGrant("FU"));
        QVERIFY(!CustomSettings::hasValidLogin());
        QCOMPARE(CustomSettings::getUserEmail(), QString("other@example.test"));
    }

    void boardCheckDuringManualLogin()
    {
        cache(Tier::Demo);
        Authenticator auth;
        auto *manager = network(auth);
        auth.checkLogin("user@example.test");
        const QString session = auth.getSessionId();
        auth.setConnectedDevice("board", "B", 2);
        auth.tokenRefresh("board", "B");
        QCOMPARE(manager->posts.size(), 2);
        QVERIFY(manager->posts.last().contains("MCU_ID=B"));
        QCOMPARE(auth.getSessionId(), session);
        manager->replies.last()->complete(authTestGrant("FU"));
        QCoreApplication::processEvents();
        QCOMPARE(manager->posts.size(), 2);
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Full);
    }

    void queuedBoardCheckSurvivesManualCancellation()
    {
        cache(Tier::Demo);
        Authenticator auth;
        auto *manager = network(auth);
        auth.setConnectedDevice("board", "B", 2);
        auth.checkLogin("user@example.test");
        auth.tokenRefresh("board", "B");
        QCOMPARE(manager->posts.size(), 1);
        auth.stopPolling();
        QTRY_COMPARE(manager->posts.size(), 2);
        QVERIFY(manager->posts.last().contains("MCU_ID=B"));
        manager->replies.last()->complete(authTestGrant("FU"));
        QCOMPARE(CustomSettings::getTokenTier(), Tier::Full);
    }
};

QTEST_GUILESS_MAIN(AuthenticatorTest)
#include "authenticator_test.moc"
