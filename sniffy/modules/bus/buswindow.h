#ifndef BUSWINDOW_H
#define BUSWINDOW_H

#include <QSet>
#include <QWidget>

#include "buswire.h"

class BusController;
class BusRecordModel;
class QLabel;
class QPlainTextEdit;
class QTableView;
class WidgetButtons;
class WidgetSelection;
class WidgetTextInput;
class widgetTab;

// Bus instrument view. Every action goes through BusController; nothing here touches the
// transport, and opening, restoring or switching tabs never sends a request.
class BusWindow : public QWidget
{
    Q_OBJECT
public:
    explicit BusWindow(BusController *controller, QWidget *parent = nullptr);

    // Rebuild option lists from the validated capabilities (before the layout is restored).
    void applyCapabilities();
    void setStatus(const QString &text, int severity = 0);

    QByteArray serialize() const;
    bool restore(const QByteArray &data, QString &error);

private:
    BusController *m_controller;
    BusRecordModel *m_model;
    QSet<quint64> m_tracked;
    bool m_follow = true;

    widgetTab *m_tabs = nullptr;

    WidgetButtons *m_i2cMode = nullptr;
    WidgetSelection *m_i2cSpeed = nullptr;
    WidgetTextInput *m_i2cTimeout = nullptr;
    WidgetButtons *m_i2cSession = nullptr;
    QLabel *m_i2cState = nullptr;
    QLabel *m_i2cWiring = nullptr;
    WidgetTextInput *m_i2cAddress = nullptr;
    WidgetSelection *m_i2cRegWidth = nullptr;
    WidgetTextInput *m_i2cRegister = nullptr;
    WidgetTextInput *m_i2cLength = nullptr;
    WidgetTextInput *m_i2cData = nullptr;
    WidgetTextInput *m_i2cPeriod = nullptr;
    WidgetButtons *m_i2cActions = nullptr;

    WidgetButtons *m_spiMode = nullptr;
    WidgetSelection *m_spiClockMode = nullptr;
    WidgetButtons *m_spiOrder = nullptr;
    WidgetSelection *m_spiSck = nullptr;
    WidgetButtons *m_spiCsEnable = nullptr;
    WidgetSelection *m_spiCsInput = nullptr;
    WidgetSelection *m_spiWordBits = nullptr;
    WidgetTextInput *m_spiGap = nullptr;
    WidgetButtons *m_spiSession = nullptr;
    QLabel *m_spiState = nullptr;
    QLabel *m_spiWiring = nullptr;
    WidgetSelection *m_spiCs = nullptr;
    WidgetTextInput *m_spiTx = nullptr;
    WidgetTextInput *m_spiPeriod = nullptr;
    WidgetButtons *m_spiAcknowledge = nullptr;
    QLabel *m_spiPreview = nullptr;
    WidgetButtons *m_spiActions = nullptr;

    WidgetSelection *m_historyLimit = nullptr;

    WidgetButtons *m_global = nullptr;
    WidgetButtons *m_filter = nullptr;
    QLabel *m_counters = nullptr;
    QTableView *m_table = nullptr;
    QPlainTextEdit *m_details = nullptr;
    QLabel *m_status = nullptr;

    QList<quint8> m_clockModes;
    QList<quint32> m_speeds;
    QList<quint32> m_sck;
    QList<quint8> m_csInputs;

    void buildI2c();
    void buildSpi();
    void buildView();
    void buildHelp();
    void submitted(const QString &what, quint64 operationId, const QString &errorName,
                   const QString &error);
    void onOperationFinished(quint64 id);
    void refreshSession(quint8 bus);
    void refreshCounters();
    void refreshGlobal();
    void refreshPreview();
    void showDetails();
    quint8 filterBus() const;

    void i2cInitialize();
    void i2cAction(int index);
    void spiInitialize();
    void spiSessionAction(int index);
    void spiAction(int index);
    void globalAction(int index);

    bool readNumber(WidgetTextInput *input, const QString &name, quint32 minimum, quint32 maximum,
                    quint32 &value);
    bool readHex(WidgetTextInput *input, const QString &name, QByteArray &data);
};

#endif // BUSWINDOW_H
