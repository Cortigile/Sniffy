#include "buswindow.h"

#include "buscontroller.h"
#include "busrecordmodel.h"
#include "graphics/graphics.h"
#include "gui/widgetbuttons.h"
#include "gui/widgetselection.h"
#include "gui/widgetseparator.h"
#include "gui/widgettab.h"
#include "gui/widgettextinput.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

using namespace BusWire;

namespace {

struct HistoryLimit {
    int rows;
    qint64 bytes;
};

const HistoryLimit historyLimits[] = {{10000, 4 * 1024 * 1024},
                                      {50000, 16 * 1024 * 1024},
                                      {200000, 64 * 1024 * 1024}};
constexpr int defaultHistoryLimit = 1;

QLabel *plainLabel(QWidget *parent, const QString &name, const QString &text = {})
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

WidgetTextInput *textInput(QWidget *parent, const char *name, const QString &title, const QString &value)
{
    auto *input = new WidgetTextInput(parent, title, value, InputTextType::STRING);
    input->setObjectName(QString::fromLatin1(name));
    return input;
}

WidgetButtons *actionButtons(QWidget *parent, const char *name, const QStringList &texts)
{
    auto *buttons = new WidgetButtons(parent, int(texts.size()), ButtonTypes::NORMAL);
    buttons->setObjectName(QString::fromLatin1(name));
    for (int i = 0; i < texts.size(); ++i)
        buttons->setText(texts.at(i), i);
    return buttons;
}

bool parseInteger(QString text, quint32 &value)
{
    text = text.trimmed();
    bool ok = false;
    const quint64 parsed = text.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)
                               ? text.mid(2).toULongLong(&ok, 16)
                               : text.toULongLong(&ok, 10);
    if (!ok || parsed > 0xFFFFFFFFull)
        return false;
    value = quint32(parsed);
    return true;
}

QString frequencyText(quint32 hz)
{
    if (hz >= 1000000)
        return QStringLiteral("%1 MHz").arg(hz / 1e6, 0, 'g', 6);
    if (hz >= 1000)
        return QStringLiteral("%1 kHz").arg(hz / 1e3, 0, 'g', 6);
    return QStringLiteral("%1 Hz").arg(hz);
}

QString hex(quint32 value, int width = 2)
{
    return QStringLiteral("0x%1").arg(value, width, 16, QLatin1Char('0'));
}

QString pinText(const Pin &pin)
{
    return pin.label.isEmpty() ? QStringLiteral("%1 %2").arg(pin.role, pin.gpio)
                               : QStringLiteral("%1 %2 (%3)").arg(pin.role, pin.label, pin.gpio);
}

QString pinsText(const QList<Pin> &pins)
{
    QStringList parts;
    for (const Pin &pin : pins)
        parts.append(pinText(pin));
    return parts.join(QStringLiteral(", "));
}

} // namespace

BusWindow::BusWindow(BusController *controller, QWidget *parent)
    : QWidget(parent), m_controller(controller), m_model(controller->model())
{
    setObjectName(QStringLiteral("busWindow"));
    setWindowTitle(tr("Bus"));
    const auto &palette = Graphics::palette();
    setStyleSheet(QStringLiteral(
        "QWidget#busWindow { background: %1; color: %2; }"
        "QTableView { background: %3; alternate-background-color: %1; color: %2; gridline-color: %4; }"
        "QPlainTextEdit { background: %3; color: %2; }"
        "QHeaderView::section { background: %1; color: %2; padding: 3px; }")
        .arg(palette.windowWidget, palette.textAll, palette.dataInputArea, palette.chartGridlegLowContrast));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 5, 5, 5);
    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("busSplitter"));
    layout->addWidget(splitter);

    auto *controls = new QWidget(splitter);
    controls->setObjectName(QStringLiteral("busControls"));
    controls->setMinimumWidth(320);
    auto *controlsLayout = new QVBoxLayout(controls);
    controlsLayout->setContentsMargins(0, 0, 0, 0);
    m_tabs = new widgetTab(controls, 4);
    m_tabs->setObjectName(QStringLiteral("busTabs"));
    m_tabs->setText(tr("I2C"), 0);
    m_tabs->setText(tr("SPI"), 1);
    m_tabs->setText(tr("View"), 2);
    m_tabs->setText(tr("Help"), 3);
    controlsLayout->addWidget(m_tabs, 1);
    buildI2c();
    buildSpi();
    buildView();
    buildHelp();

    auto *results = new QWidget(splitter);
    results->setObjectName(QStringLiteral("busResults"));
    auto *resultsLayout = new QVBoxLayout(results);
    resultsLayout->setContentsMargins(0, 0, 0, 0);
    resultsLayout->setSpacing(3);
    m_global = actionButtons(results, "busGlobalActions",
                             {tr("Stop both"), tr("Pause live"), tr("Next"), tr("Clear view"),
                              tr("Clear MCU buffer")});
    m_global->setColor(palette.error, 0);
    m_global->setToolTip(tr(
        "Stop both: end production on both sessions and keep unread records.\n"
        "Pause live: stop automatic pulls only; measurement and transmissions continue.\n"
        "Next: fetch one bounded batch (fair rotation when All is shown).\n"
        "Clear view: forget local history only.\n"
        "Clear MCU buffer: discard unread records on the board (filtered bus, or both)."));
    resultsLayout->addWidget(m_global);
    m_filter = new WidgetButtons(results, 3, ButtonTypes::RADIO, tr("Show"), 0);
    m_filter->setObjectName(QStringLiteral("busFilter"));
    m_filter->setText(tr("All"), 0);
    m_filter->setText(tr("I2C"), 1);
    m_filter->setText(tr("SPI"), 2);
    resultsLayout->addWidget(m_filter);
    m_counters = plainLabel(results, QStringLiteral("busCounters"));
    resultsLayout->addWidget(m_counters);

    auto *tableSplitter = new QSplitter(Qt::Vertical, results);
    tableSplitter->setObjectName(QStringLiteral("busTableSplitter"));
    m_table = new QTableView(tableSplitter);
    m_table->setObjectName(QStringLiteral("busHistory"));
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 6);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(BusRecordModel::ColData, QHeaderView::Stretch);
    m_table->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_details = new QPlainTextEdit(tableSplitter);
    m_details->setObjectName(QStringLiteral("busDetails"));
    m_details->setReadOnly(true);
    m_details->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_details->setPlaceholderText(tr("Select a row for ACK bits, repeated STARTs, partial bytes and exact hex."));
    tableSplitter->setStretchFactor(0, 4);
    tableSplitter->setStretchFactor(1, 1);
    resultsLayout->addWidget(tableSplitter, 1);
    m_status = plainLabel(results, QStringLiteral("busStatus"));
    resultsLayout->addWidget(m_status);
    splitter->setStretchFactor(1, 1);

    connect(m_global, &WidgetButtons::clicked, this, [this](int index) { globalAction(index); });
    connect(m_filter, &WidgetButtons::clicked, this, [this](int index) {
        m_model->setFilter(index == 1 ? BusRecordModel::Filter::I2c
                           : index == 2 ? BusRecordModel::Filter::Spi
                                        : BusRecordModel::Filter::All);
        m_details->clear();
        if (m_follow)
            m_table->scrollToBottom();
    });
    connect(m_table->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        m_follow = value >= m_table->verticalScrollBar()->maximum();
    });
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this]() {
        if (m_follow)
            QTimer::singleShot(0, m_table, &QTableView::scrollToBottom);
    });
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this]() { showDetails(); });
    connect(m_model, &BusRecordModel::historyChanged, this, &BusWindow::refreshCounters);
    connect(m_controller, &BusController::sessionChanged, this, [this](quint8 bus) {
        refreshSession(bus);
        refreshCounters();
    });
    connect(m_controller, &BusController::operationFinished, this, &BusWindow::onOperationFinished);
    connect(m_controller, &BusController::pullStateChanged, this, &BusWindow::refreshGlobal);
    connect(m_controller, &BusController::accessChanged, this, [this]() {
        refreshSession(busI2c);
        refreshSession(busSpi);
        refreshGlobal();
        if (m_controller->access() != BusController::Access::Ready
            && !m_controller->accessMessage().isEmpty())
            setStatus(m_controller->accessMessage(), 1);
    });
    connect(m_controller, &BusController::fifoWarning, this,
            [this](quint8 bus, quint16 occupancy, quint16 capacity) {
                setStatus(tr("%1 MCU buffer is filling (%2/%3).%4")
                              .arg(busName(bus)).arg(occupancy).arg(capacity)
                              .arg(m_controller->isLive() ? QString()
                                                          : tr(" Live view is paused; press Next or resume.")),
                          1);
            });

    refreshSession(busI2c);
    refreshSession(busSpi);
    refreshCounters();
    refreshGlobal();
}

void BusWindow::buildI2c()
{
    auto *tab = m_tabs->getLayout(0);
    tab->parentWidget()->setObjectName(QStringLiteral("busI2cTab"));
    m_i2cMode = new WidgetButtons(m_tabs, 2, ButtonTypes::RADIO, tr("I2C mode"), 0);
    m_i2cMode->setObjectName(QStringLiteral("busI2cMode"));
    m_i2cMode->setText(tr("Controller"), 0);
    m_i2cMode->setText(tr("Listener"), 1);
    tab->addWidget(m_i2cMode);
    m_i2cSpeed = new WidgetSelection(m_tabs, tr("Speed"));
    m_i2cSpeed->setObjectName(QStringLiteral("busI2cSpeed"));
    tab->addWidget(m_i2cSpeed);
    m_i2cTimeout = textInput(m_tabs, "busI2cTimeout", tr("Timeout [ms]"), QStringLiteral("25"));
    tab->addWidget(m_i2cTimeout);
    m_i2cSession = actionButtons(m_tabs, "busI2cSession", {tr("Initialize"), tr("Stop"), tr("Release")});
    m_i2cSession->setColor(Graphics::palette().running, 0);
    m_i2cSession->setToolTip(tr("Stop ends production and keeps unread records. "
                                "Release deinitializes the session and discards its unread MCU records."));
    tab->addWidget(m_i2cSession);
    m_i2cState = plainLabel(m_tabs, QStringLiteral("busI2cState"));
    tab->addWidget(m_i2cState);
    m_i2cWiring = plainLabel(m_tabs, QStringLiteral("busI2cWiring"));
    m_i2cWiring->setStyleSheet(QStringLiteral("color: %1;").arg(Graphics::palette().warning));
    tab->addWidget(m_i2cWiring);

    tab->addWidget(new WidgetSeparator(m_tabs, tr("Requests")));
    m_i2cAddress = textInput(m_tabs, "busI2cAddress", tr("Address (7-bit)"), QStringLiteral("0x50"));
    tab->addWidget(m_i2cAddress);
    m_i2cRegWidth = new WidgetSelection(m_tabs, tr("Register width"));
    m_i2cRegWidth->setObjectName(QStringLiteral("busI2cRegisterWidth"));
    m_i2cRegWidth->addOption(tr("None (raw)"), 0);
    m_i2cRegWidth->addOption(tr("8-bit"), 1);
    m_i2cRegWidth->addOption(tr("16-bit (MSB first)"), 2);
    m_i2cRegWidth->setSelected(1, true);
    tab->addWidget(m_i2cRegWidth);
    m_i2cRegister = textInput(m_tabs, "busI2cRegister", tr("Register"), QStringLiteral("0x00"));
    tab->addWidget(m_i2cRegister);
    m_i2cLength = textInput(m_tabs, "busI2cLength", tr("Read length [bytes]"), QStringLiteral("1"));
    tab->addWidget(m_i2cLength);
    m_i2cData = textInput(m_tabs, "busI2cWriteData", tr("Write data (hex)"), QString());
    tab->addWidget(m_i2cData);
    m_i2cPeriod = textInput(m_tabs, "busI2cPeriod", tr("Period [ms]"), QStringLiteral("100"));
    tab->addWidget(m_i2cPeriod);
    m_i2cActions = actionButtons(m_tabs, "busI2cActions",
                                 {tr("Scan"), tr("Read"), tr("Write"), tr("Periodic"), tr("Stop addr")});
    m_i2cActions->setToolTip(tr(
        "Scan probes each address with an address-only transfer; it can affect devices.\n"
        "Periodic replaces the read task for this address. Stop addr stops only that task."));
    tab->addWidget(m_i2cActions);
    tab->addStretch();

    connect(m_i2cMode, &WidgetButtons::clicked, this, [this](int index) {
        m_i2cSession->setText(index == 1 ? tr("Start listening") : tr("Initialize"), 0);
    });
    connect(m_i2cSession, &WidgetButtons::clicked, this, [this](int index) {
        if (index == 0) {
            i2cInitialize();
        } else if (index == 1) {
            const auto result = m_controller->stop(busI2c);
            submitted(tr("I2C stop"), result.operationId, result.errorName, result.error);
        } else {
            const auto result = m_controller->release(busI2c);
            submitted(tr("I2C release"), result.operationId, result.errorName, result.error);
        }
    });
    connect(m_i2cActions, &WidgetButtons::clicked, this, [this](int index) { i2cAction(index); });
}

void BusWindow::buildSpi()
{
    auto *tab = m_tabs->getLayout(1);
    tab->parentWidget()->setObjectName(QStringLiteral("busSpiTab"));
    m_spiMode = new WidgetButtons(m_tabs, 2, ButtonTypes::RADIO, tr("SPI mode"), 0);
    m_spiMode->setObjectName(QStringLiteral("busSpiMode"));
    m_spiMode->setText(tr("Controller"), 0);
    m_spiMode->setText(tr("Listener"), 1);
    tab->addWidget(m_spiMode);
    m_spiClockMode = new WidgetSelection(m_tabs, tr("Clock mode"));
    m_spiClockMode->setObjectName(QStringLiteral("busSpiClockMode"));
    tab->addWidget(m_spiClockMode);
    m_spiOrder = new WidgetButtons(m_tabs, 2, ButtonTypes::RADIO, tr("Bit order"), 0);
    m_spiOrder->setObjectName(QStringLiteral("busSpiBitOrder"));
    m_spiOrder->setText(tr("MSB first"), 0);
    m_spiOrder->setText(tr("LSB first"), 1);
    tab->addWidget(m_spiOrder);
    m_spiSck = new WidgetSelection(m_tabs, tr("SCK (controller)"));
    m_spiSck->setObjectName(QStringLiteral("busSpiSck"));
    tab->addWidget(m_spiSck);
    m_spiCsEnable = new WidgetButtons(m_tabs, 3, ButtonTypes::CHECKABLE, tr("Chip selects to drive (controller)"));
    m_spiCsEnable->setObjectName(QStringLiteral("busSpiCsEnable"));
    for (int i = 0; i < 3; ++i)
        m_spiCsEnable->setText(QStringLiteral("CS%1").arg(i), i);
    m_spiCsEnable->setChecked(true, 0);
    tab->addWidget(m_spiCsEnable);
    m_spiCsInput = new WidgetSelection(m_tabs, tr("Observed CS (listener)"));
    m_spiCsInput->setObjectName(QStringLiteral("busSpiCsInput"));
    tab->addWidget(m_spiCsInput);
    m_spiWordBits = new WidgetSelection(m_tabs, tr("Word width (listener)"));
    m_spiWordBits->setObjectName(QStringLiteral("busSpiWordBits"));
    tab->addWidget(m_spiWordBits);
    m_spiGap = textInput(m_tabs, "busSpiGap", tr("Burst gap without CS [us]"), QStringLiteral("100"));
    tab->addWidget(m_spiGap);
    m_spiSession = actionButtons(m_tabs, "busSpiSession",
                                 {tr("Initialize"), tr("Stop"), tr("Release"), tr("Resync")});
    m_spiSession->setColor(Graphics::palette().running, 0);
    m_spiSession->setToolTip(tr("Stop ends production and keeps unread records. "
                                "Release deinitializes the session and discards its unread MCU records. "
                                "Resync realigns a listener without chip select."));
    tab->addWidget(m_spiSession);
    m_spiState = plainLabel(m_tabs, QStringLiteral("busSpiState"));
    tab->addWidget(m_spiState);
    m_spiWiring = plainLabel(m_tabs, QStringLiteral("busSpiWiring"));
    m_spiWiring->setStyleSheet(QStringLiteral("color: %1;").arg(Graphics::palette().warning));
    tab->addWidget(m_spiWiring);

    tab->addWidget(new WidgetSeparator(m_tabs, tr("Exchanges")));
    m_spiCs = new WidgetSelection(m_tabs, tr("Chip select"));
    m_spiCs->setObjectName(QStringLiteral("busSpiCs"));
    tab->addWidget(m_spiCs);
    m_spiTx = textInput(m_tabs, "busSpiTx", tr("TX bytes (hex)"), QStringLiteral("9F 00 00 00"));
    tab->addWidget(m_spiTx);
    m_spiPeriod = textInput(m_tabs, "busSpiPeriod", tr("Period [ms]"), QStringLiteral("100"));
    tab->addWidget(m_spiPeriod);
    m_spiPreview = plainLabel(m_tabs, QStringLiteral("busSpiPeriodicPreview"));
    tab->addWidget(m_spiPreview);
    auto *warning = plainLabel(m_tabs, QStringLiteral("busSpiPeriodicWarning"), tr(
        "Periodic SPI keeps transmitting on a powered board if this application closes "
        "unexpectedly or the PC connection is lost. Stop it explicitly."));
    warning->setStyleSheet(QStringLiteral("color: %1;").arg(Graphics::palette().warning));
    tab->addWidget(warning);
    m_spiAcknowledge = new WidgetButtons(m_tabs, 1, ButtonTypes::CHECKABLE);
    m_spiAcknowledge->setObjectName(QStringLiteral("busSpiPeriodicAcknowledge"));
    m_spiAcknowledge->setText(tr("I understand periodic SPI runs unattended"));
    tab->addWidget(m_spiAcknowledge);
    m_spiActions = actionButtons(m_tabs, "busSpiActions", {tr("Transfer"), tr("Periodic"), tr("Stop CS")});
    tab->addWidget(m_spiActions);
    tab->addStretch();

    const auto showSpiMode = [this](int index) {
        m_spiSession->setText(index == 1 ? tr("Start listening") : tr("Initialize"), 0);
        m_spiSck->setVisible(index == 0);
        m_spiCsEnable->setVisible(index == 0);
        m_spiCsInput->setVisible(index == 1);
        m_spiGap->setVisible(index == 1);
        m_spiWordBits->setVisible(index == 1);
        m_spiSession->setButtonHidden(index == 0, 3);
    };
    connect(m_spiMode, &WidgetButtons::clicked, this, showSpiMode);
    showSpiMode(0);
    connect(m_spiSession, &WidgetButtons::clicked, this, [this](int index) { spiSessionAction(index); });
    connect(m_spiActions, &WidgetButtons::clicked, this, [this](int index) { spiAction(index); });
    connect(m_spiTx, &WidgetTextInput::textChanged, this, &BusWindow::refreshPreview);
    connect(m_spiPeriod, &WidgetTextInput::textChanged, this, &BusWindow::refreshPreview);
    connect(m_spiCs, &WidgetSelection::selectedIndexChanged, this, &BusWindow::refreshPreview);
}

void BusWindow::buildView()
{
    auto *tab = m_tabs->getLayout(2);
    tab->parentWidget()->setObjectName(QStringLiteral("busViewTab"));
    m_historyLimit = new WidgetSelection(m_tabs, tr("Host history limit"));
    m_historyLimit->setObjectName(QStringLiteral("busHistoryLimit"));
    for (const HistoryLimit &limit : historyLimits)
        m_historyLimit->addOption(tr("%1 rows / %2 MB").arg(limit.rows).arg(limit.bytes / (1024 * 1024)),
                                  float(limit.rows));
    m_historyLimit->setSelected(defaultHistoryLimit, true);
    tab->addWidget(m_historyLimit);
    tab->addWidget(plainLabel(m_tabs, QStringLiteral("busViewNotes"), tr(
        "History is local to this application and is not saved with the session. "
        "The oldest rows are evicted first; the counters report how many. "
        "Filtering the table never changes capture or stops draining a hidden bus.")));
    tab->addStretch();
    connect(m_historyLimit, &WidgetSelection::selectedIndexChanged, this, [this](int index) {
        if (index >= 0 && index < int(std::size(historyLimits)))
            m_model->setLimits(historyLimits[index].rows, historyLimits[index].bytes);
    });
}

void BusWindow::buildHelp()
{
    auto *help = new QPlainTextEdit(m_tabs);
    help->setObjectName(QStringLiteral("busHelp"));
    help->setReadOnly(true);
    help->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    help->setPlainText(tr(
        "NUCLEO-G474RE | Bus (EX)\n\n"
        "Use 3.3 V logic only. Join grounds first. Never connect two controllers to the same bus. "
        "Arrows show signal direction at the Nucleo. Listeners are inputs only.\n\n"
        "I2C controller -> target\n"
        "PB8 D15 <--+--> SCL\n"
        "           R to 3.3 V\n"
        "PB9 D14 <--+--> SDA\n"
        "           R to 3.3 V\n"
        "GND ----------- GND\n\n"
        "Use one external pull-up per line. PB8 is BOOT0: attach SCL after reset if boot selection uses PB8. "
        "Scan probes addresses and can affect a device. Use unshifted addresses 0x08-0x77. "
        "For raw access choose None and register 0. Register reads use a repeated START. "
        "For a stuck line, Release, correct the wiring and initialize again.\n\n"
        "I2C listener <- existing bus\n"
        "PB8 D15 <------ SCL\n"
        "PB9 D14 <------ SDA\n"
        "GND ----------- GND\n\n"
        "Tap the controller and target in parallel. Keep their 3.3 V pull-ups. "
        "Select a row for address, ACK (A), NACK (N) and repeated START. A final read NACK is normal.\n\n"
        "SPI controller -> peripheral\n"
        "PB13 CN10-30 --> SCK\n"
        "PB15 CN10-26 --> MOSI\n"
        "PA10 D2      <-- MISO\n"
        "PB5  D4      --> CS0\n"
        "PA8  D7      --> CS1\n"
        "PD2  CN7-4   --> CS2\n"
        "GND ------------ GND\n\n"
        "Enable only the active-low CS outputs you need, one per device. Select mode and bit order from "
        "the device datasheet. TX 9F 00 00 00 clocks four 8-bit words, including the first RX byte. "
        "Periodic TX continues after host loss until stopped or reset.\n\n"
        "SPI listener <- existing bus\n"
        "PB13 CN10-30 <-- SCK\n"
        "PB15 CN10-26 <-- MOSI\n"
        "PA10 D2      <-- MISO\n"
        "PB5  D4      <-- CS (optional)\n"
        "GND ------------ GND\n\n"
        "Match clock mode, bit order and word width. CS0 waits for the next falling edge. "
        "Without CS, leave PB5 open. Idle gaps group bursts; device identity and alignment are unknown. "
        "Resync starts a new group, not a guaranteed word boundary. Fast edges can be missed even without an overrun.\n\n"
        "Pause live stops automatic pulls only. Next fetches one batch. Watch FIFO drops, capture overruns "
        "and missed deadlines. Clear view affects only local rows. Stop keeps unread data; drain it before "
        "Release, which frees pins and discards the remaining MCU data. Changing tabs does not stop either bus."));
    m_tabs->getLayout(3)->addWidget(help);
}

void BusWindow::applyCapabilities()
{
    const Capabilities &caps = m_controller->capabilities();
    if (!caps.valid)
        return;
    const auto rebuild = [](WidgetSelection *selection, const QStringList &texts, int preferred) {
        const int previous = selection->getSelectedIndex();
        QSignalBlocker blocker(selection);
        selection->clear();
        for (int i = 0; i < texts.size(); ++i)
            selection->addOption(texts.at(i), float(i));
        const int index = previous >= 0 && previous < texts.size() ? previous : preferred;
        if (index >= 0 && index < texts.size())
            selection->setSelected(index, true);
    };

    m_speeds = caps.i2c.speeds;
    QStringList texts;
    int preferred = 0;
    for (int i = 0; i < m_speeds.size(); ++i) {
        texts.append(frequencyText(m_speeds.at(i)));
        if (m_speeds.at(i) == 100000)
            preferred = i;
    }
    rebuild(m_i2cSpeed, texts, preferred);
    if (caps.i2c.timeoutDefault)
        m_i2cTimeout->setText(QString::number(caps.i2c.timeoutDefault));
    m_i2cMode->setEnabledButton(caps.modeAvailable(busI2c, modeController), 0);
    m_i2cMode->setEnabledButton(caps.modeAvailable(busI2c, modeListener), 1);

    m_clockModes.clear();
    texts.clear();
    for (quint8 mode = 0; mode < 4; ++mode) {
        if (caps.spi.modeMask & (1u << mode)) {
            m_clockModes.append(mode);
            texts.append(tr("Mode %1 (CPOL %2, CPHA %3)").arg(mode).arg(mode >> 1).arg(mode & 1));
        }
    }
    rebuild(m_spiClockMode, texts, 0);
    m_spiOrder->setEnabledButton(caps.spi.orderMask & 0x01, 0);
    m_spiOrder->setEnabledButton(caps.spi.orderMask & 0x02, 1);
    m_sck = caps.spi.sck;
    texts.clear();
    preferred = 0;
    for (int i = 0; i < m_sck.size(); ++i) {
        texts.append(frequencyText(m_sck.at(i)));
        if (m_sck.at(i) <= 1000000 && preferred == 0)
            preferred = i;
    }
    rebuild(m_spiSck, texts, preferred);
    texts.clear();
    for (int i = 0; i < 3; ++i) {
        const bool available = i < caps.spi.csLabels.size();
        m_spiCsEnable->setButtonHidden(!available, i);
        if (available) {
            m_spiCsEnable->setText(caps.spi.csLabels.at(i), i);
            texts.append(caps.spi.csLabels.at(i));
        }
    }
    rebuild(m_spiCs, texts, 0);
    m_csInputs = {noChipSelect};
    texts = QStringList{tr("None (gap framing)")};
    for (quint8 cs : caps.spi.sniffCs) {
        m_csInputs.append(cs);
        texts.append(cs < caps.spi.csLabels.size() ? caps.spi.csLabels.at(cs) : QStringLiteral("CS%1").arg(cs));
    }
    rebuild(m_spiCsInput, texts, 0);
    texts.clear();
    for (int width = caps.spi.wordMin; width <= caps.spi.wordMax; ++width)
        texts.append(tr("%1 bits").arg(width));
    rebuild(m_spiWordBits, texts, caps.spi.wordDefault - caps.spi.wordMin);
    if (caps.spi.gapDefault)
        m_spiGap->setText(QString::number(caps.spi.gapDefault));
    m_spiMode->setEnabledButton(caps.modeAvailable(busSpi, modeController), 0);
    m_spiMode->setEnabledButton(caps.modeAvailable(busSpi, modeListener), 1);

    m_i2cWiring->setText(tr("Wiring: %1. 3.3 V logic, common GND, external pull-ups to 3.3 V on SCL and SDA. "
                            "SCL is the BOOT0 pin on this board: connect the target after reset.")
                             .arg(pinsText(caps.pins(busI2c))));
    m_spiWiring->setText(tr("Wiring: %1. 3.3 V logic, common GND. A listener drives no pins; "
                            "a controller drives SCK, MOSI and the enabled chip selects.")
                             .arg(pinsText(caps.pins(busSpi))));
    refreshSession(busI2c);
    refreshSession(busSpi);
    refreshPreview();
}

void BusWindow::setStatus(const QString &text, int severity)
{
    const auto &palette = Graphics::palette();
    m_status->setText(text);
    m_status->setStyleSheet(QStringLiteral("color: %1;")
                                .arg(severity >= 2 ? palette.error : severity == 1 ? palette.warning
                                                                                    : palette.textAll));
}

QByteArray BusWindow::serialize() const
{
    QJsonObject object;
    object[QStringLiteral("version")] = 1;
    object[QStringLiteral("filter")] = m_filter->getSelectedIndex();
    object[QStringLiteral("history_limit")] = m_historyLimit->getSelectedIndex();
    if (m_spiWordBits->getSelectedIndex() >= 0)
        object[QStringLiteral("word_bits")] = m_controller->capabilities().spi.wordMin + m_spiWordBits->getSelectedIndex();
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

bool BusWindow::restore(const QByteArray &data, QString &error)
{
    if (data.isEmpty())
        return true;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = tr("Bus preferences are not valid JSON.");
        return false;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("version")).toInt() != 1) {
        error = tr("Unsupported Bus preferences version.");
        return false;
    }
    const int filter = object.value(QStringLiteral("filter")).toInt();
    const auto &spi = m_controller->capabilities().spi;
    const int bits = object.value(QStringLiteral("word_bits")).toInt(spi.wordDefault);
    if (spi.wordMin && bits >= spi.wordMin && bits <= spi.wordMax)
        m_spiWordBits->setSelected(bits - spi.wordMin, true);
    if (filter >= 0 && filter < 3) {
        m_filter->setChecked(true, filter);
        m_model->setFilter(filter == 1 ? BusRecordModel::Filter::I2c
                           : filter == 2 ? BusRecordModel::Filter::Spi
                                         : BusRecordModel::Filter::All);
    }
    const int limit = object.value(QStringLiteral("history_limit")).toInt(defaultHistoryLimit);
    if (limit >= 0 && limit < int(std::size(historyLimits))) {
        m_historyLimit->setSelected(limit, true);
        m_model->setLimits(historyLimits[limit].rows, historyLimits[limit].bytes);
    }
    return true;
}

bool BusWindow::readNumber(WidgetTextInput *input, const QString &name, quint32 minimum, quint32 maximum,
                           quint32 &value)
{
    if (!parseInteger(input->getText(), value) || value < minimum || value > maximum) {
        setStatus(tr("%1 must be an integer between %2 and %3 (decimal or 0x hex).")
                      .arg(name).arg(minimum).arg(maximum), 2);
        return false;
    }
    return true;
}

bool BusWindow::readHex(WidgetTextInput *input, const QString &name, QByteArray &data)
{
    QString error;
    if (!parseHex(input->getText(), data, &error)) {
        setStatus(tr("%1: %2").arg(name, error), 2);
        return false;
    }
    return true;
}

quint8 BusWindow::filterBus() const
{
    const int index = m_filter->getSelectedIndex();
    return index == 1 ? busI2c : index == 2 ? busSpi : 0;
}

void BusWindow::submitted(const QString &what, quint64 operationId, const QString &errorName,
                          const QString &error)
{
    if (!operationId) {
        setStatus(tr("%1 rejected (%2): %3").arg(what, errorName, error), 2);
        return;
    }
    m_tracked.insert(operationId);
    setStatus(tr("%1 sent; waiting for the board.").arg(what));
}

void BusWindow::onOperationFinished(quint64 id)
{
    if (!m_tracked.remove(id))
        return;
    const BusController::Operation *op = m_controller->operation(id);
    if (!op)
        return;
    const QString what = QStringLiteral("%1 %2").arg(busName(op->bus), QString::fromLatin1(op->command));
    if (op->state == BusController::OpState::Succeeded) {
        QString detail;
        if (op->command == "SCAN") {
            const QJsonArray found = op->result.value(QStringLiteral("addresses")).toArray();
            QStringList addresses;
            for (const auto &value : found)
                addresses.append(hex(quint32(value.toInt())));
            detail = addresses.isEmpty() ? tr(" No device acknowledged.")
                                         : tr(" Responding: %1.").arg(addresses.join(QStringLiteral(", ")));
        }
        setStatus(tr("%1 done.%2").arg(what, detail));
    } else {
        setStatus(tr("%1 failed (%2): %3").arg(what, op->errorName, op->errorMessage),
                  op->errorName == QLatin1String("NACK_ADDR") || op->errorName == QLatin1String("NACK_DATA") ? 1 : 2);
    }
}

void BusWindow::i2cInitialize()
{
    if (m_i2cMode->getSelectedIndex() == 1) {
        const auto result = m_controller->configureI2cListener();
        submitted(tr("I2C listener start"), result.operationId, result.errorName, result.error);
        return;
    }
    const int speedIndex = m_i2cSpeed->getSelectedIndex();
    if (speedIndex < 0 || speedIndex >= m_speeds.size()) {
        setStatus(tr("Select an I2C speed."), 2);
        return;
    }
    quint32 timeout = 0;
    const auto &caps = m_controller->capabilities().i2c;
    if (!readNumber(m_i2cTimeout, tr("Timeout"), caps.timeoutMin ? caps.timeoutMin : 1,
                    caps.timeoutMax ? caps.timeoutMax : 1000, timeout))
        return;
    const auto result = m_controller->configureI2cController(m_speeds.at(speedIndex), quint16(timeout));
    submitted(tr("I2C controller initialization"), result.operationId, result.errorName, result.error);
}

void BusWindow::i2cAction(int index)
{
    if (index == 0) {
        const auto result = m_controller->i2cScan();
        submitted(tr("I2C scan"), result.operationId, result.errorName, result.error);
        return;
    }
    quint32 addr = 0;
    if (!readNumber(m_i2cAddress, tr("Address"), 0, 0x7F, addr))
        return;
    if (index == 4) {
        const auto result = m_controller->stop(busI2c, int(addr));
        submitted(tr("I2C stop task %1").arg(hex(addr)), result.operationId, result.errorName, result.error);
        return;
    }
    const int regSize = qMax(0, m_i2cRegWidth->getSelectedIndex());
    quint32 reg = 0;
    if (regSize > 0 && !readNumber(m_i2cRegister, tr("Register"), 0, regSize == 1 ? 0xFF : 0xFFFF, reg))
        return;
    if (index == 2) {
        QByteArray data;
        if (!readHex(m_i2cData, tr("Write data"), data))
            return;
        const auto result = m_controller->i2cWrite(quint8(addr), quint8(regSize), quint16(reg), data);
        submitted(tr("I2C write"), result.operationId, result.errorName, result.error);
        return;
    }
    quint32 length = 0;
    if (!readNumber(m_i2cLength, tr("Read length"), 1, 0xFFFF, length))
        return;
    if (index == 1) {
        const auto result = m_controller->i2cRead(quint8(addr), quint8(regSize), quint16(reg), quint16(length));
        submitted(tr("I2C read"), result.operationId, result.errorName, result.error);
        return;
    }
    quint32 period = 0;
    if (!readNumber(m_i2cPeriod, tr("Period"), 1, 3600000, period))
        return;
    const auto result = m_controller->i2cPeriodic(quint8(addr), quint8(regSize), quint16(reg),
                                                  quint16(length), period);
    submitted(tr("I2C periodic read"), result.operationId, result.errorName, result.error);
}

void BusWindow::spiInitialize()
{
    const int clockIndex = m_spiClockMode->getSelectedIndex();
    if (clockIndex < 0 || clockIndex >= m_clockModes.size()) {
        setStatus(tr("Select an SPI clock mode."), 2);
        return;
    }
    const quint8 clockMode = m_clockModes.at(clockIndex);
    const quint8 order = quint8(m_spiOrder->getSelectedIndex() == 1 ? 1 : 0);
    if (m_spiMode->getSelectedIndex() == 1) {
        const int csIndex = m_spiCsInput->getSelectedIndex();
        const quint8 csInput = csIndex >= 0 && csIndex < m_csInputs.size() ? m_csInputs.at(csIndex) : noChipSelect;
        quint32 gap = 0;
        const auto &caps = m_controller->capabilities().spi;
        if (csInput == noChipSelect
            && !readNumber(m_spiGap, tr("Burst gap"), caps.gapMin, caps.gapMax ? caps.gapMax : 0xFFFFFFFF, gap))
            return;
        if (csInput != noChipSelect)
            gap = caps.gapDefault;
        const int width = m_spiWordBits->getSelectedIndex();
        if (width < 0 || width >= m_spiWordBits->count()) {
            setStatus(tr("Select an SPI word width."), 2);
            return;
        }
        const auto result = m_controller->configureSpiListener(clockMode, order, csInput, gap,
                                                                quint8(caps.wordMin + width));
        submitted(tr("SPI listener start"), result.operationId, result.errorName, result.error);
        return;
    }
    const int sckIndex = m_spiSck->getSelectedIndex();
    if (sckIndex < 0 || sckIndex >= m_sck.size()) {
        setStatus(tr("Select an SPI clock."), 2);
        return;
    }
    quint8 csMask = 0;
    for (int i = 0; i < m_controller->capabilities().spi.csLabels.size() && i < 3; ++i)
        if (m_spiCsEnable->isChecked(i))
            csMask |= quint8(1u << i);
    if (!csMask) {
        setStatus(tr("Enable at least one chip select to drive."), 2);
        return;
    }
    const auto result = m_controller->configureSpiController(clockMode, order, m_sck.at(sckIndex), csMask);
    submitted(tr("SPI controller initialization"), result.operationId, result.errorName, result.error);
}

void BusWindow::spiSessionAction(int index)
{
    BusController::Submit result;
    QString what;
    switch (index) {
    case 0:
        spiInitialize();
        return;
    case 1:
        what = tr("SPI stop");
        result = m_controller->stop(busSpi);
        break;
    case 2:
        what = tr("SPI release");
        result = m_controller->release(busSpi);
        break;
    default:
        what = tr("SPI resync");
        result = m_controller->spiResync();
        break;
    }
    submitted(what, result.operationId, result.errorName, result.error);
}

void BusWindow::spiAction(int index)
{
    const int cs = m_spiCs->getSelectedIndex();
    if (cs < 0) {
        setStatus(tr("Select a chip select."), 2);
        return;
    }
    if (index == 2) {
        const auto result = m_controller->stop(busSpi, cs);
        submitted(tr("SPI stop CS%1 task").arg(cs), result.operationId, result.errorName, result.error);
        return;
    }
    QByteArray tx;
    if (!readHex(m_spiTx, tr("TX bytes"), tx))
        return;
    if (tx.isEmpty()) {
        setStatus(tr("Enter at least one TX byte; RX has exactly one byte per TX byte."), 2);
        return;
    }
    if (index == 0) {
        const auto result = m_controller->spiTransfer(quint8(cs), tx);
        submitted(tr("SPI transfer"), result.operationId, result.errorName, result.error);
        return;
    }
    quint32 period = 0;
    if (!readNumber(m_spiPeriod, tr("Period"), 1, 3600000, period))
        return;
    refreshPreview();
    if (!m_spiAcknowledge->isChecked(0)) {
        setStatus(tr("Confirm that periodic SPI runs unattended before starting it."), 2);
        return;
    }
    const auto result = m_controller->spiPeriodic(quint8(cs), period, tx);
    submitted(tr("SPI periodic transfer"), result.operationId, result.errorName, result.error);
}

void BusWindow::globalAction(int index)
{
    switch (index) {
    case 0: {
        bool any = false;
        for (const quint8 bus : {busI2c, busSpi}) {
            if (m_controller->session(bus).mode == modeOff)
                continue;
            any = true;
            const auto result = m_controller->stop(bus);
            submitted(tr("%1 stop").arg(busName(bus)), result.operationId, result.errorName, result.error);
        }
        if (!any)
            setStatus(tr("No Bus session is active."));
        break;
    }
    case 1:
        m_controller->setLive(!m_controller->isLive());
        refreshGlobal();
        break;
    case 2: {
        QString error;
        if (!m_controller->requestPull(filterBus(), &error))
            setStatus(error.isEmpty() ? tr("Nothing to fetch.") : error, 1);
        break;
    }
    case 3:
        m_model->clearView();
        m_details->clear();
        setStatus(tr("Local view cleared. Unread MCU records were not touched."));
        break;
    default: {
        bool any = false;
        for (const quint8 bus : {busI2c, busSpi}) {
            if ((filterBus() && filterBus() != bus) || m_controller->session(bus).mode == modeOff)
                continue;
            any = true;
            const auto result = m_controller->clearMcu(bus);
            submitted(tr("%1 MCU buffer clear").arg(busName(bus)), result.operationId, result.errorName,
                      result.error);
        }
        if (!any)
            setStatus(tr("No active session on the selected bus."));
        break;
    }
    }
}

void BusWindow::refreshSession(quint8 bus)
{
    const BusController::Session &s = m_controller->session(bus);
    const Capabilities &caps = m_controller->capabilities();
    QStringList lines;
    QString state = s.mode == modeOff ? tr("released") : stateName(s.state);
    if (s.initOperation)
        state = tr("configuring");
    if (s.releaseOperation)
        state = tr("releasing");
    lines.append(tr("Mode: %1, state: %2").arg(modeName(s.mode), state));
    const Ack &a = s.settings;
    if (s.mode == modeController && bus == busI2c) {
        lines.append(tr("Settings: %1, timeout %2 ms").arg(frequencyText(a.speedHz)).arg(a.timeoutMs));
    } else if (s.mode == modeController) {
        QStringList cs;
        for (int i = 0; i < 8; ++i)
            if (a.csMask & (1u << i))
                cs.append(i < caps.spi.csLabels.size() ? caps.spi.csLabels.at(i) : QStringLiteral("CS%1").arg(i));
        lines.append(tr("Settings: mode %1, %2 first, actual SCK %3, CS %4")
                         .arg(a.spiMode).arg(a.bitOrder ? tr("LSB") : tr("MSB"))
                         .arg(frequencyText(a.sckHz), cs.join(QStringLiteral("/"))));
    } else if (s.mode == modeListener && bus == busSpi) {
        lines.append(tr("Settings: mode %1, %2 first, %3-bit words, %4")
                         .arg(a.spiMode).arg(a.bitOrder ? tr("LSB") : tr("MSB")).arg(a.wordBits)
                         .arg(a.csInput == noChipSelect ? tr("no CS, gap %1 us").arg(a.gapUs)
                                                        : tr("CS input CS%1").arg(a.csInput)));
    } else if (s.mode == modeListener) {
        lines.append(tr("Settings: passive inputs, no pulls, no ACK"));
    }
    const QList<Pin> owned = caps.ownedPins(bus, s.owned.united(s.reserved));
    lines.append(tr("Owned pins: %1").arg(owned.isEmpty() ? tr("none") : pinsText(owned)));
    for (const BusController::Task &task : s.tasks) {
        if (bus == busI2c) {
            lines.append(tr("Task %1%2: %3 B every %4 ms, runs %5, missed %6")
                             .arg(hex(task.key))
                             .arg(task.regSize ? tr(" reg %1").arg(hex(task.reg, task.regSize * 2)) : QString())
                             .arg(task.length).arg(task.periodMs).arg(task.runs).arg(task.missed));
        } else {
            lines.append(tr("Task CS%1: TX %2 every %3 ms, runs %4, missed %5")
                             .arg(task.key)
                             .arg(task.tx.isEmpty() ? tr("(unknown)") : toHex(task.tx))
                             .arg(task.periodMs).arg(task.runs).arg(task.missed));
        }
    }
    if (!s.lastError.isEmpty())
        lines.append(tr("Last error: %1").arg(s.lastError));
    QLabel *label = bus == busI2c ? m_i2cState : m_spiState;
    label->setText(lines.join(QLatin1Char('\n')));
    label->setStyleSheet(QStringLiteral("color: %1;").arg(
        s.state == 5 ? Graphics::palette().error : Graphics::palette().textAll));
}

void BusWindow::refreshCounters()
{
    QStringList parts;
    for (const quint8 bus : {busI2c, busSpi}) {
        const BusController::Session &s = m_controller->session(bus);
        QString text = tr("%1: FIFO %2/%3, dropped %4, overruns %5, missed %6")
                           .arg(busName(bus)).arg(s.fifoCount).arg(s.fifoCapacity)
                           .arg(s.fifoDropped).arg(s.captureOverruns).arg(s.missedDeadlines);
        if (s.hasStatus)
            text += tr(", timeouts %1, errors %2").arg(s.status.timeouts).arg(s.status.errors);
        parts.append(text);
    }
    parts.append(tr("History: %1 rows, %2 kB, evicted %3, cleared %4")
                     .arg(m_model->storedRows()).arg(m_model->storedBytes() / 1024)
                     .arg(m_model->evictedRows()).arg(m_model->clearedRows()));
    m_counters->setText(parts.join(QLatin1Char('\n')));
}

void BusWindow::refreshGlobal()
{
    const bool live = m_controller->isLive();
    m_global->setText(live ? tr("Pause live") : tr("Resume live"), 1);
    m_global->setColor(live ? Graphics::palette().controls : Graphics::palette().warning, 1);
    if (!live)
        setStatus(tr("Live view paused: no automatic pulls. Capture and transmissions continue; "
                     "MCU buffers can overflow. Use Next or resume."), 1);
}

void BusWindow::refreshPreview()
{
    QByteArray tx;
    const bool valid = parseHex(m_spiTx->getText(), tx);
    quint32 period = 0;
    const bool periodValid = parseInteger(m_spiPeriod->getText(), period) && period > 0;
    const int cs = m_spiCs->getSelectedIndex();
    const QStringList labels = m_controller->capabilities().spi.csLabels;
    const QString csText = cs >= 0 && cs < labels.size() ? labels.at(cs) : tr("(no CS)");
    if (!valid || tx.isEmpty() || !periodValid) {
        m_spiPreview->setText(tr("Periodic: enter TX bytes and a period to preview the repeated exchange."));
        return;
    }
    m_spiPreview->setText(tr("Periodic will repeat TX %1 (%2 B) on %3 every %4 ms.")
                              .arg(toHex(tx)).arg(tx.size()).arg(csText).arg(period));
}

void BusWindow::showDetails()
{
    const QModelIndex index = m_table->currentIndex();
    const BusRecordModel::Row *row = index.isValid() ? m_model->visibleRow(index.row()) : nullptr;
    m_details->setPlainText(row ? m_model->details(*row) : QString());
}
