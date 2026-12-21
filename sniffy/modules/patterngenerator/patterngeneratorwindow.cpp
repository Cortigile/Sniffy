#include "patterngeneratorwindow.h"
#include "gui/filedialogs.h"
#include "ui_patterngeneratorwindow.h"

PatternGeneratorWindow::PatternGeneratorWindow(PatternGeneratorConfig *config, QWidget *parent) : QWidget(parent),
                                                                                                  ui(new Ui::PatternGeneratorWindow),
                                                                                                  config(config)
{
    ui->setupUi(this);

    QWidget *widget_settings = new QWidget(this, Qt::Window);
    QWidget *widget_chart = new QWidget(this, Qt::Window);
    QVBoxLayout *verticalLayout_chart = new QVBoxLayout();
    QVBoxLayout *verticalLayout_settings = new QVBoxLayout();
    widget_settings->setLayout(verticalLayout_settings);
    widget_chart->setLayout(verticalLayout_chart);

    verticalLayout_settings->setContentsMargins(5, 5, 5, 5);
    verticalLayout_settings->setSpacing(0);
    verticalLayout_chart->setContentsMargins(4, 4, 4, 4);
    verticalLayout_chart->setSpacing(0);

    painter = new PatternGeneratorPainter(config, this);

    if (PATTERNS_USE_QCUSTOM_PLOT)
        verticalLayout_chart->addWidget(painter->plot);
    else
        verticalLayout_chart->addWidget(painter->chart);

    ui->widget_settings->setLayout(verticalLayout_settings);
    ui->widget_module->setLayout(verticalLayout_chart);

    patternData = new QList<patttype>;

    liveUpdateTimer = new QTimer(this);
    liveUpdateTimer->setSingleShot(true);
    liveUpdateTimer->setInterval(PATT_LIVE_UPDATE_INTERVAL_MS);
    connect(liveUpdateTimer, &QTimer::timeout, this, &PatternGeneratorWindow::applyPendingLiveUpdate);

    settings = new PatternGeneratorSettings(verticalLayout_settings, config, this);
    patterns = new PatternGeneratorPatterns(this);
    // fileLoader = new PatternGeneratorFileLoader();

    connect(settings->comboPatternSelection, &WidgetSelection::selectedIndexChanged, this, &PatternGeneratorWindow::patternSelectionChangedCallback);
    connect(settings->buttonStart, &WidgetButtons::clicked, this, &PatternGeneratorWindow::runGeneratorCallback);
    connect(settings->switchLiveUpdate, &WidgetSwitch::clicked, this, &PatternGeneratorWindow::liveUpdateSwitchCallback);
    connect(settings->buttonSetDefault, &WidgetButtons::clicked, this, &PatternGeneratorWindow::resetPatternCallback);

    connect(settings->buttonUserDefLoadPattern, &WidgetButtons::clicked, this, &PatternGeneratorWindow::openFileCallback);
    connect(settings->dialUserDefFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    connect(settings->dialCounterFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    connect(settings->dialBinaryCodeFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    connect(settings->dialGrayCodeFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    connect(settings->dialQuadratureFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    // I2C combo wiring will be connected below after widgets exist

    // New patterns wiring
    if (settings->dialPrbsFreq)
        connect(settings->dialPrbsFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    if (settings->comboPrbsOrder)
        connect(settings->comboPrbsOrder, &WidgetSelection::selectedIndexChanged, this, [this](int idx, float real)
                { Q_UNUSED(real); Q_UNUSED(idx); patternData = patterns->setPrbsOrder(settings->comboPrbsOrder->getSelectedValue()); refreshPattern(); });
    if (settings->dialPwmFreq)
        connect(settings->dialPwmFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    if (settings->dialPwmDuty)
        connect(settings->dialPwmDuty, &WidgetDialRange::valueChanged, this, [this](float val)
                { patternData = patterns->setPwmDuty((int)val); refreshPattern(); });
    if (settings->dialLineCodeFreq)
        connect(settings->dialLineCodeFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    if (settings->comboLineCodeType)
        connect(settings->comboLineCodeType, &WidgetSelection::selectedIndexChanged, this, [this](int idx, float real)
                { Q_UNUSED(real); patternData = patterns->setLineCodeType(static_cast<LineCodeType>(settings->comboLineCodeType->getSelectedValue())); refreshPattern(); });
    if (settings->dial4b5bFreq)
        connect(settings->dial4b5bFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    if (settings->dial4b5bGroups)
        connect(settings->dial4b5bGroups, &WidgetDialRange::valueChanged, this, [this](float val)
                { patternData = patterns->setFourBFiveBGroups((int)val); refreshPattern(); });
    if (settings->dialJohnsonFreq)
        connect(settings->dialJohnsonFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    if (settings->dialJohnsonPhases)
        connect(settings->dialJohnsonPhases, &WidgetDialRange::valueChanged, this, [this](float val)
                { patternData = patterns->setJohnsonPhases((int)val); refreshPattern(); });
    if (settings->dialPdmFreq)
        connect(settings->dialPdmFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    if (settings->dialPdmLevel)
        connect(settings->dialPdmLevel, &WidgetDialRange::valueChanged, this, [this](float val)
                { patternData = patterns->setPdmLevel((int)val); refreshPattern(); });
    if (settings->dialParBusFreq)
        connect(settings->dialParBusFreq, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::freqChangedDialsCallback);
    if (settings->dialParBusWidth)
        connect(settings->dialParBusWidth, &WidgetDialRange::valueChanged, this, [this](float val)
                { patternData = patterns->setParBusWidth((int)val); refreshPattern(); });

    // UART wiring
    if (settings->comboUartBaud)
        connect(settings->comboUartBaud, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { this->config->freq[this->config->pattIndex] = real; patternData = patterns->setUartBaud((int)real); refreshPattern(); });
    if (settings->dialUartDataBits)
        connect(settings->dialUartDataBits, &WidgetDialRange::valueChanged, this, [this](float v)
                { patternData = patterns->setUartDataBits((int)v); refreshPattern(); });
    if (settings->comboUartParity)
        connect(settings->comboUartParity, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setUartParity(static_cast<UartParity>((int)real)); refreshPattern(); });
    if (settings->comboUartStopBits)
        connect(settings->comboUartStopBits, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setUartStopBits((int)real); refreshPattern(); });
    if (settings->comboUartBitOrder)
        connect(settings->comboUartBitOrder, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setUartBitOrder(static_cast<BitOrder>((int)real)); refreshPattern(); });
    if (settings->comboUartIdle)
        connect(settings->comboUartIdle, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setUartIdle(static_cast<UartIdleLevel>((int)real)); refreshPattern(); });
    if (settings->comboUartFramingErr)
        connect(settings->comboUartFramingErr, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setUartFramingError(((int)real) != 0); refreshPattern(); });
    if (settings->comboUartBreak)
        connect(settings->comboUartBreak, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setUartBreak(((int)real) != 0); refreshPattern(); });

    // SPI wiring
    if (settings->dialSpiClockFreq)
        connect(settings->dialSpiClockFreq, &WidgetDialRange::valueChanged, this, [this](float real)
                { this->config->freq[this->config->pattIndex] = real; patternData = patterns->setSpiClockHz((int)real); refreshPattern(); });
    if (settings->comboSpiMode)
        connect(settings->comboSpiMode, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setSpiMode(static_cast<SpiMode>((int)real)); refreshPattern(); });
    if (settings->dialSpiWordSize)
        connect(settings->dialSpiWordSize, &WidgetDialRange::valueChanged, this, [this](float v)
                { patternData = patterns->setSpiWordSize((int)v); refreshPattern(); });
    if (settings->comboSpiBitOrder)
        connect(settings->comboSpiBitOrder, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setSpiBitOrder(static_cast<BitOrder>((int)real)); refreshPattern(); });
    if (settings->comboSpiCsGating)
        connect(settings->comboSpiCsGating, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setSpiCsGating(((int)real) != 0); refreshPattern(); });
    if (settings->dialSpiPauseTicks)
        connect(settings->dialSpiPauseTicks, &WidgetDialRange::valueChanged, this, [this](float v)
                { patternData = patterns->setSpiPauseTicks((int)v); refreshPattern(); });

    // I2C wiring
    if (settings->comboI2cClockFreq)
        connect(settings->comboI2cClockFreq, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { this->config->freq[this->config->pattIndex] = real; patternData = patterns->setI2cSpeed((int)real); refreshPattern(); });
    if (settings->comboI2cCommType)
        connect(settings->comboI2cCommType, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setI2cReadWrite((ModeRW)((int)real)); refreshPattern(); });
    if (settings->comboI2cAddrMode)
        connect(settings->comboI2cAddrMode, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setI2cAddrMode(static_cast<I2cAddrMode>((int)real)); refreshPattern(); });
    if (settings->dialI2cAddress)
        connect(settings->dialI2cAddress, &WidgetDialRange::valueChanged, this, [this](float v)
                { patternData = patterns->setI2cAddress((int)v); refreshPattern(); });
    if (settings->comboI2cAck)
        connect(settings->comboI2cAck, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setI2cAck(((int)real) != 0); refreshPattern(); });
    if (settings->comboI2cStretch)
        connect(settings->comboI2cStretch, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setI2cStretch(((int)real) != 0); refreshPattern(); });
    if (settings->comboI2cRepStart)
        connect(settings->comboI2cRepStart, &WidgetSelection::selectedIndexChanged, this, [this](int, float real)
                { patternData = patterns->setI2cRepeatedStart(((int)real) != 0); refreshPattern(); });

    connect(settings->dialUserDefLength, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::dataLenChangedDialsCallback);
    connect(settings->dialCounterLength, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::dataLenChangedDialsCallback);
    connect(settings->dialBinaryChanNum, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::dataLenChangedDialsCallback);
    connect(settings->dialGrayCodeChanNum, &WidgetDialRange::valueChanged, this, &PatternGeneratorWindow::dataLenChangedDialsCallback);

    connect(settings->comboQuadratureSeqAbba, &WidgetSelection::selectedIndexChanged, this, &PatternGeneratorWindow::quadratureSequenceChangedCallback);

    if (!PATTERNS_USE_QCUSTOM_PLOT)
        connect(painter->chart, &widgetChart::mouseLeftClickEvent, this, &PatternGeneratorWindow::chartEditDataOnLeftClickCallback);

    // Disable style selection (spline/line/points) in pattern generator charts
    if (!PATTERNS_USE_QCUSTOM_PLOT && painter->chart)
        painter->chart->setAllowStyleSelection(false);
}

PatternGeneratorWindow::~PatternGeneratorWindow()
{
    delete ui;
}

void PatternGeneratorWindow::restoreGUIAfterStartup()
{
    settings->restoreSettingsAfterStartup();
    patternData = patterns->createPatternOrJustGetData(config->pattIndex, config->dataLen[config->pattIndex]);

    painter->repaint(patternData);
}

void PatternGeneratorWindow::setSpecification(PatternGeneratorSpec *spec)
{
    this->spec = spec;
    settings->setSpecification(spec);
    if (!PATTERNS_USE_QCUSTOM_PLOT && painter) {
        painter->setSpecification(spec);
    }
}

void PatternGeneratorWindow::setProgress(int percent)
{
    setGenerateButton("Uploading " + QString::number(percent) + "%", Graphics::palette().warning);
}

void PatternGeneratorWindow::setGenerateButton(QString text, QString color)
{
    settings->buttonStart->setText(text);
    settings->buttonStart->setColor(color, 0);
}

void PatternGeneratorWindow::setGeneratorState(bool onClick)
{
    if (!onClick)
    {
        if (config->state != PatternGeneratorConfig::State::UPLOADING)
            return;
        config->state = PatternGeneratorConfig::State::RUNNING;
        setGenerateButton("Stop", Graphics::palette().running);
        applyPendingLiveUpdate();
    }
    else if (config->state == PatternGeneratorConfig::State::STOPPED)
    {
        setUploadingState();
        emit runGenerator();
    }
    else
    {
        setStoppedState();
        emit stopGenerator();
    }
}

void PatternGeneratorWindow::setUploadingState()
{
    config->state = PatternGeneratorConfig::State::UPLOADING;
    setGenerateButton("Uploading", Graphics::palette().warning);
    settings->enableGuiComponents(isEditingAllowed());
    updateI2cPins();
}

void PatternGeneratorWindow::setStoppedState()
{
    cancelLiveUpdate();
    config->state = PatternGeneratorConfig::State::STOPPED;
    setGenerateButton("Start", Graphics::palette().controls);
    settings->enableGuiComponents(true);
}

QList<patttype> *PatternGeneratorWindow::getPatternData()
{
    return patternData;
}

void PatternGeneratorWindow::refreshPattern()
{
    painter->repaint(patternData);
    requestLiveUpdate();
}

void PatternGeneratorWindow::requestLiveUpdate()
{
    if (liveUpdatePending || config->state == PatternGeneratorConfig::State::STOPPED || !settings->isLiveUpdateEnabled())
        return;
    liveUpdatePending = true;
    liveUpdateTimer->start();
}

void PatternGeneratorWindow::applyPendingLiveUpdate()
{
    // The throttle interval and the current upload can finish in either order.
    if (!liveUpdatePending || liveUpdateTimer->isActive() || config->state != PatternGeneratorConfig::State::RUNNING)
        return;

    liveUpdatePending = false;
    if (settings->isLiveUpdateEnabled())
        emit updateGenerator();
}

void PatternGeneratorWindow::cancelLiveUpdate()
{
    liveUpdateTimer->stop();
    liveUpdatePending = false;
}

bool PatternGeneratorWindow::isEditingAllowed() const
{
    return config->state == PatternGeneratorConfig::State::STOPPED || settings->isLiveUpdateEnabled();
}

void PatternGeneratorWindow::runGeneratorCallback()
{
    setGeneratorState(true);
}

void PatternGeneratorWindow::liveUpdateSwitchCallback(int index)
{
    settings->enableGuiComponents(isEditingAllowed());
    // Turning live update on while running syncs any edits made in the meantime (e.g. grid edits)
    if (index == 1)
        requestLiveUpdate();
    else
        cancelLiveUpdate();
}

void PatternGeneratorWindow::openFileCallback()
{
    QString fileName;
    fileName = FileDialogs::getOpenFileName(this, "Select input file", "", "Text files (*.csv *.txt)");
    /* TODO: creeate file loader */
}

void PatternGeneratorWindow::resetPatternCallback()
{
    patternData = patterns->setDefault(config->pattIndex);
    refreshPattern();
}

/******************************** Common Callbacks *********************************/

void PatternGeneratorWindow::patternSelectionChangedCallback(int index)
{
    patternData = patterns->createPatternOrJustGetData(index, config->dataLen[index]);

    settings->showComponents(config->pattIndex, false);
    settings->showComponents(index, true);

    config->pattIndex = index;
    refreshPattern();

    if (config->state == PatternGeneratorConfig::State::STOPPED)
        updateI2cPins();
}

void PatternGeneratorWindow::updateI2cPins()
{
    if (settings->isI2CPatternIndex(config->pattIndex))
        emit i2cSelected();
    else
        emit i2cDeselected();
}

void PatternGeneratorWindow::freqChangedDialsCallback(float val, int patternIndex)
{
    config->freq[patternIndex] = val;
    if (patternIndex == config->pattIndex)
        refreshPattern();
}

void PatternGeneratorWindow::freqChangedCombosCallback(int index, float realVal)
{
    Q_UNUSED(index);
    config->freq[config->pattIndex] = realVal;
    refreshPattern();
}

void PatternGeneratorWindow::dataLenChangedDialsCallback(float val)
{
    config->dataLen[config->pattIndex] = val;
    patternData = patterns->setDataLen(config->pattIndex, val);
    refreshPattern();
}

void PatternGeneratorWindow::quadratureSequenceChangedCallback(int index)
{
    patternData = patterns->setQuadratureSequence(index == 0);
    refreshPattern();
}

void PatternGeneratorWindow::chartEditDataOnLeftClickCallback(QGraphicsSceneMouseEvent *event)
{
    // Use actual rendered data length to align edit with visualization
    int dataNum = (patternData != nullptr) ? patternData->length() : 0;
    if (dataNum <= 0)
        return;

    qreal nx = 0.0, ny = 0.0;
    painter->chart->mapSceneToPlotNormalized(event->scenePos(), nx, ny);

    int position = static_cast<int>(nx * dataNum);
    if (position < 0)
        position = 0;
    if (position >= dataNum)
        position = dataNum - 1;

    int channel = static_cast<int>(ny * PATT_MAX_CHANNELS_NUM);
    if (channel < 0)
        channel = 0;
    if (channel >= PATT_MAX_CHANNELS_NUM)
        channel = PATT_MAX_CHANNELS_NUM - 1;

    // If this event is a fresh mouse press, reset last-edited so click toggles even if same cell
    if (event->type() == QEvent::GraphicsSceneMousePress) {
        lastEditedChannel = -1;
        lastEditedPosition = -1;
    }

    // Avoid toggling repeatedly when mouse is moved but still over the same cell
    if (channel != lastEditedChannel || position != lastEditedPosition) {
        patternData = patterns->modifyPattern(channel, position);
        refreshPattern();
        lastEditedChannel = channel;
        lastEditedPosition = position;
    }
}

// Reset tracking when mouse is released - add handler connected to stopGenerator signal or reuse existing
