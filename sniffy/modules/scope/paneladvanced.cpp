#include "paneladvanced.h"
#include "scopedefs.h"
#include "channelbuttons.h"
#include "gui/statehelper.h"
#include <cmath>

PanelAdvanced::PanelAdvanced(QVBoxLayout *destination, QWidget *parent)
    : QObject(parent)
{
    destination->addWidget(new WidgetSeparator(parent,"Resolution"));

    resolutionButtons = new WidgetButtons(parent,2,ButtonTypes::RADIO,"",1);
    resolutionButtons->setObjectName("scoperesolution");
    destination->addWidget(resolutionButtons);
    resolutionButtons->setText("8 bit",0);
    resolutionButtons->setText("12 bit",1);

    extraChannels = new WidgetSwitch(parent, "Off", "On", "Extra channels");
    StateHelper::markSessionOnly(extraChannels);
    extraChannels->setAccessibleName("Extra channels");
    extraChannels->hide();
    destination->addWidget(extraChannels);
    pinLayout = new QVBoxLayout;
    destination->addLayout(pinLayout);
    scanInfo = new WidgetLabel(parent);
    scanInfo->setWordWrap(true);
    scanInfo->hide();
    destination->addWidget(scanInfo);

    destination->addWidget(new WidgetSeparator(parent,"Mode"));
    modeButtons = new WidgetButtons(parent, 2, ButtonTypes::RADIO, "", 0);
    // Layout restore only checks the button; it would not switch the chart to XY.
    StateHelper::markSessionOnly(modeButtons);
    modeButtons->setText("Normal", 0);
    modeButtons->setText("XY", 1);
    destination->addWidget(modeButtons);

    channelXButtons = scopeChannelButtons(parent, "Ch X");
    destination->addWidget(channelXButtons);

    channelYButtons = scopeChannelButtons(parent, "Ch Y");
    channelYButtons->setChecked(true, 1);
    destination->addWidget(channelYButtons);

    destination->addWidget(new WidgetSeparator(parent,"Sampling"));

    samplingFrequencyInput = new WidgetTextInput(parent,"Sampling","100k",InputTextType::NUMBER);
    samplingFrequencyInput->setObjectName(QStringLiteral("scopeSamplingFreq"));
    destination->addWidget(samplingFrequencyInput);

    samplingFrequencyReal = new WidgetLabel(parent,"Real Sampling","--");
    destination->addWidget(samplingFrequencyReal);

    dataLengthInput = new WidgetTextInput(parent,"Length","1000",InputTextType::NUMBER);
    dataLengthInput->setObjectName(QStringLiteral("scopeDataLength"));
    destination->addWidget(dataLengthInput);

    destination->addWidget(new WidgetSeparator(parent, "Voltage range"));
    auto *vmin = new WidgetTextInput(parent, "Vmin (V)", "0");
    vmin->setObjectName("scopeVoltageMin");
    destination->addWidget(vmin);
    auto *vmax = new WidgetTextInput(parent, "Vmax (V)", "3.3");
    vmax->setObjectName("scopeVoltageMax");
    destination->addWidget(vmax);

    // Session-only so restoring a layout cannot activate the override.
    auto *rangeMode = new WidgetSwitch(parent, "Firmware", "Custom");
    StateHelper::markSessionOnly(rangeMode);
    rangeMode->setAccessibleName("Voltage range");
    rangeMode->setColor(Graphics::palette().controls);
    destination->addWidget(rangeMode);

    auto *rangeError = new WidgetLabel(parent);
    rangeError->setObjectName("scopeVoltageRangeError");
    rangeError->setWordWrap(true);
    rangeError->hide();
    destination->addWidget(rangeError);
    const auto applyRange = [this, vmin, vmax, rangeMode, rangeError]() {
        const auto reject = [this, rangeMode, rangeError](const QString &message) {
            if (!customVoltageRange)
                rangeMode->setLeft(true);
            rangeError->setValue(message);
            rangeError->show();
        };
        bool minOk = false, maxOk = false;
        const qreal minVolts = NumberParser::parse(vmin->getText().trimmed(), minOk);
        const qreal maxVolts = NumberParser::parse(vmax->getText().trimmed(), maxOk);
        if (!minOk || !maxOk || !std::isfinite(minVolts) || !std::isfinite(maxVolts) ||
            qAbs(minVolts) > 1000 || qAbs(maxVolts) > 1000) {
            reject("Enter voltages from -1000 to 1000 V. Range unchanged.");
            return;
        }
        const ScopeVoltageRange range{qRound(minVolts * 1000), qRound(maxVolts * 1000)};
        if (range.minimumMv >= range.maximumMv) {
            reject("Vmin must be less than Vmax at 1 mV resolution. Range unchanged.");
            return;
        }
        customVoltageRange = range;
        rangeError->hide();
    };
    connect(rangeMode, &WidgetSwitch::clicked, this, [this, rangeError, applyRange](int mode) {
        if (mode == 0) {
            customVoltageRange.reset();
            rangeError->hide();
        } else {
            applyRange();
        }
    });
    const auto updateCustomRange = [this, applyRange]() {
        if (customVoltageRange)
            applyRange();
    };
    connect(vmin, &WidgetTextInput::textChanged, this, updateCustomRange);
    connect(vmax, &WidgetTextInput::textChanged, this, updateCustomRange);

    destination->addWidget(new WidgetSeparator(parent,"Acquisition history"));
    historyPosition = new WidgetLabel(parent, "Capture", "Live (0/128)");
    destination->addWidget(historyPosition);
    historySlider = new QSlider(Qt::Horizontal, parent);
    historySlider->setObjectName("scopeHistorySlider");
    historySlider->setRange(0, 0);
    historySlider->setEnabled(false);
    historySlider->setToolTip("Oldest to newest raw capture. Selecting a capture pauses acquisition.");
    destination->addWidget(historySlider);
    historyButtons = new WidgetButtons(parent, 3, ButtonTypes::NORMAL);
    historyButtons->setObjectName("scopeHistoryButtons");
    historyButtons->setText("Previous", 0);
    historyButtons->setText("Next", 1);
    historyButtons->setText("Live", 2);
    destination->addWidget(historyButtons);
    historyButtons->setDisabledButton(true, 0);
    historyButtons->setDisabledButton(true, 1);

    destination->addWidget(new WidgetSeparator(parent,"Signal averaging"));
    averagingMode = new WidgetSwitch(parent, "Off", "On", "Averaging");
    // Session-only: restoring widget geometry must not silently enable averaging.
    StateHelper::markSessionOnly(averagingMode);
    averagingMode->setAccessibleName("Averaging");
    destination->addWidget(averagingMode);
    averageWindowLabel = new WidgetLabel(parent, "Window", "16 captures");
    destination->addWidget(averageWindowLabel);
    averageWindow = new QSlider(Qt::Horizontal, parent);
    averageWindow->setObjectName("scopeAverageWindow");
    averageWindow->setRange(2, 128);
    averageWindow->setValue(16);
    averageWindow->setEnabled(false);
    averageWindow->setToolTip("Average corresponding samples of the latest compatible captures. Use a stable trigger.");
    destination->addWidget(averageWindow);
    averageStatus = new WidgetLabel(parent, "Average", "Off");
    destination->addWidget(averageStatus);

    QSpacerItem *verticalSpacer;
    verticalSpacer = new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Expanding);
    destination->addItem(verticalSpacer);

}
