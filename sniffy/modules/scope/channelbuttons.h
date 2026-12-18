#pragma once

#include "scopedefs.h"
#include "gui/widgetbuttons.h"

inline WidgetButtons *scopeChannelButtons(QWidget *parent, const QString &label = {},
                                         const QString &math = {}, ButtonTypes type = ButtonTypes::RADIO)
{
    auto *buttons = new WidgetButtons(parent, math.isEmpty() ? MAX_SCOPE_CHANNELS : TOTAL_SCOPE_TRACES,
                                      type, label);
    buttons->arrangeRows(4);
    for (int i = 0; i < MAX_SCOPE_CHANNELS; ++i) {
        buttons->setText(QStringLiteral("CH%1").arg(i + 1), i);
        buttons->setColor(Graphics::getChannelColor(i), i);
        buttons->setButtonHidden(i >= 4, i);
    }
    if (!math.isEmpty()) {
        buttons->setText(math, MATH_CHANNEL_INDEX);
        buttons->setColor(Graphics::getChannelColor(MATH_CHANNEL_INDEX), MATH_CHANNEL_INDEX);
    }
    return buttons;
}
