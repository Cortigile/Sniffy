#ifndef AUTHENTICATOR_H
#define AUTHENTICATOR_H

#include <QObject>
#include <QDateTime>
#include <QString>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QPointer>
#include <optional>

class Authenticator : public QObject {
    Q_OBJECT
public:
    explicit Authenticator(QObject *parent = nullptr);

    void setDemoMode(bool demo);
public slots:
    // Check login status once (no polling) - used for initial check
    void checkLogin(const QString &email);
    // Start polling for authentication status. If immediate is true, checks immediately.
    void startPolling(bool immediate = true);
    // Stop polling
    void stopPolling();
    // Starts or queues one renewal for the current account and connection.
    bool tokenRefresh(const QString &deviceName = QString(), const QString &mcuId = QString());
    
    // Set the currently connected device info to be used in all requests
    void setConnectedDevice(const QString &name, const QString &id, quint64 generation = 0,
                            const QString &fwVersion = QString(), const QString &protocolVersion = QString());

    // Get the persistent session ID
    QString getSessionId() const { return currentSessionId; }

    // Pending email used during manual browser-auth attempts
    QString getPendingEmail() const { return pendingManualEmail; }
    
    // Check if authentication was initiated manually by user
    bool isManualAuth() const { return authenticationSentManual; }

signals:
    void requestStarted();
    void requestFinished();
    void authenticationSucceeded(const QDateTime &validity, const QByteArray &token, bool manualLogin);
    void authenticationFailed(const QString &code, const QString &uiMessage);
    void sessionStarted(const QString &sessionId); // Emitted when browser auth session is created
    // Generic UI notification request; MainWindow can show a small popup/toast
    void popupMessageRequested(const QString &message);

private slots:
    void onFinished(QNetworkReply *reply);
    void onTimeout();
    void checkAuthStatus(); // Polling slot for checking auth status

private:
    friend class AuthenticatorTest;
    friend class DeviceMediatorTest;

    struct RequestContext {
        QString account;
        QString email;
        QString device;
        QString mcu;
        quint64 generation = 0;
        bool manual = false;
    };
    bool isCurrentContext(const RequestContext &context) const;
    void cancelRequest();
    void startPendingRefresh();
    void startRequest(const QString &email, const QString &deviceName, const QString &mcuId);
    void postAuthRequest(const QString &email, const QString &deviceName, const QString &mcuId);
#ifdef Q_OS_WASM
    void requestWebSession(const QString &deviceName, const QString &mcuId);
    void handleWebSessionReply(QNetworkReply *reply);
    QString webNonce; // issued by sniffy_web_session.php, bound to the WordPress session
#endif
    void beginManualAttempt(const QString &email);

    QNetworkAccessManager *networkManager {nullptr};
    QPointer<QNetworkReply> currentReply;
    bool authenticationSentManual {false};
    bool connectedInDemoMode {true}; // Track if currently in demo mode based on last request
    QTimer *timeoutTimer {nullptr};
    QTimer *pollTimer {nullptr}; // Timer for polling auth status
    QString currentSessionId; // Session ID for polling
    QString pendingManualEmail;
    QString currentDeviceName;
    QString currentMcuId;
    quint64 connectionGeneration = 0;
    RequestContext currentRequest;
    std::optional<RequestContext> pendingRefresh;
    QString currentFwVersion;
    QString currentProtocolVersion;
};

#endif // AUTHENTICATOR_H
