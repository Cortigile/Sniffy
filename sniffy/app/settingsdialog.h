#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QSettings>
#include <QFile>
#include <QDebug>
#include <QMessageBox>

#include "gui/widgetbuttons.h"
#include "gui/widgetselection.h"
#include "gui/widgetseparator.h"
#include "gui/widgetlabel.h"
#include "gui/simplehprogressbar.h"
#include <QPlainTextEdit>
#include "customsettings.h"
#include "firmware/firmwaremanager.h"

namespace Ui {
class SettingsDialog;
}

class QPushButton;
class QStackedWidget;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(Authenticator *auth, QWidget *parent = nullptr);
    ~SettingsDialog();
    void open();

private:
    Ui::SettingsDialog *ui;

    QStackedWidget *pages;
    QPushButton *firmwareNavButton;
    QWidget *firmwarePage;

    WidgetButtons *buttonsRestoreSession;
    WidgetButtons *buttonsSmartSessionGeometry;
    WidgetButtons *buttonsSession;
    WidgetSelection * selTheme;
    WidgetSelection * selFlashSource; // Local vs Remote firmware source

    // Flasher widgets
    WidgetButtons *buttonsFlash;
    WidgetButtons *buttonsFlashDemo;
    WidgetButtons *buttonsErase;
    WidgetButtons *buttonsLicenses;
    WidgetButtons *buttonsCheckUpdates;
    SimpleHProgressBar *flashProgressBar;
    QPlainTextEdit *flashLogWindow;
    
    FirmwareManager *m_firmwareManager;

    WidgetLabel *infoLabel;
    WidgetLabel *labelUpdateStatus;
    WidgetButtons *buttonsDone;

    bool restartNeededWarning = false;

public slots:
    void closeDialog(int isCanceled);
    // Device shortcut: install the licensed firmware when signed in, otherwise flash the demo.
    void openFirmwareInstall();
    void onUserLoginChanged();
    void setUpdateStatusText(const QString &text);
    void onFirmwareOperationReady();

private:
    friend class DeviceMediatorTest;

    enum class FirmwareUiOperation {
        None,
        Flash,
        FlashDemo,
        Erase
    };

    int m_lastStatusType = 0;
    FirmwareUiOperation m_lastFirmwareOperation = FirmwareUiOperation::None;
    bool m_waitingForFirmwareReady = false;
    bool firmwareOperationInProgress() const;
    bool requireFirmwareLogin();

private slots:
    void restartWarning();
    void sessionButtonClicked(int index, int optionalEmitParam = 0);
    void onFlashButtonClicked(int index, int optionalEmitParam = 0);
    void onFlashDemoButtonClicked(int index, int optionalEmitParam = 0);
    void startFirmwareFlash(FirmwareUiOperation operation);
    void onEraseButtonClicked(int index, int optionalEmitParam = 0);
    void showThirdPartyLicenses();
    
    // Firmware Manager slots
    void onFirmwareProgress(int value, int total);
    void onFirmwareStatusMessage(const QString &msg, const QColor &color, int msgType);
    void onFirmwareLogMessage(const QString &message);
    void onFirmwareOperationStarted();
    void onFirmwareOperationFinished(bool success);

signals:
    void saveSessionRequested();
    void loadSessionRequested();
    void checkForUpdatesRequested();
    void firmwareOperationRequested();
    void firmwareOperationFinished(bool success, bool flashed);
};

#endif // SETTINGSDIALOG_H
