#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

#include <QWidget>
#include <QDialog>
#include <QSettings>
#include <QFile>
#include <QDebug>
#include <QMessageBox>
#include <QCryptographicHash>
#include <QTimer>

#include "gui/widgetbuttons.h"
#include "gui/widgetselection.h"
#include "gui/widgetseparator.h"
#include "gui/widgettextinput.h"
#include "gui/widgetlabel.h"
#include "app/customsettings.h"
#include "gui/clickablelabel.h"

// Forward declaration at namespace scope
class Authenticator;

namespace Ui {
class LoginDialog;
}

class LoginDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LoginDialog(Authenticator *authenticator, QWidget *parent = nullptr);
    ~LoginDialog();
    void open();
    void reject() override;

private:
    Ui::LoginDialog *ui;
    WidgetTextInput  *userEmail;
    WidgetLabel *info;

    WidgetButtons *buttonsDone;
    ClickableLabel *logoutLabel{nullptr};
    
    // Shared authenticator for login
    Authenticator *auth {nullptr};
    
    // Flag to track if we are currently polling (to distinguish from initial check)
    bool isPolling = false;
    QTimer loginExpiryTimer;

    // Helper methods to reduce duplication
    void reportFailure(const QString &uiMessage, const QString &failureCode, bool clearToken, const QString &color = Graphics::palette().error);
    void checkLoginStatus(const QString &email);
    void openBrowserForAuth(const QString &email);
    void finalizeSuccess();
    void refreshLoginState();

    void performLogout();

signals:
    void loginInfoChanged(bool loggedIn);
    void loggedOut();
    void loginFailed(const QString &message);

private slots:
    void buttonAction(int isCanceled);

public slots:
    // No direct network reply handling; moved to Authenticator

};

#endif // LOGINDIALOG_H
