#include "sniffylight.h"
#include "../graphics.h" // ThemePalette definition

SniffyLight::SniffyLight(QObject *parent){ Q_UNUSED(parent); }

QString SniffyLight::getAppGlobalStyle(){
    if(SNIFFY_LIGHT_STYLE_USE_TRANSPARENCY){
        QString color = QString(SNIFFY_LIGHT_CONTROLS).remove("#");
        return QString(SNIFFY_LIGHT_STYLE_GLOBAL).arg(color);
    }
    return QString(SNIFFY_LIGHT_STYLE_GLOBAL).arg(SNIFFY_LIGHT_CONTROLS);
}

QString SniffyLight::getGraphicsPath(){
    return SNIFFY_LIGHT_GRAPHICS_PATH;
}

QString SniffyLight::getChannelColor(int channelIndex){
    return chanColor.at(channelIndex).name();
}

ThemePalette SniffyLight::buildPalette(){
    ThemePalette p;
    p.windowApp = SNIFFY_LIGHT_WINDOW_APP;
    p.windowWidget = SNIFFY_LIGHT_WINDOW_WIDGET;
    p.backgroundFocusIn = SNIFFY_LIGHT_BACKGROUND_FOCUS_IN;
    p.componentDisabled = SNIFFY_LIGHT_COMPONENT_DISABLED;
    p.backgroundButton = SNIFFY_LIGHT_BACKGROUND_BUTTON;
    p.dataInputArea = SNIFFY_LIGHT_DATA_INPUT_AREA;
    p.controls = SNIFFY_LIGHT_CONTROLS;
    p.display = SNIFFY_LIGHT_DISPLAY;
    p.chart = SNIFFY_LIGHT_CHART;
    p.chartGridlegDefault = SNIFFY_LIGHT_CHART_GRIDLEG_DEFAULT;
    p.chartGridlegLowContrast = SNIFFY_LIGHT_CHART_GRIDLEG_LOW_CONTRAST;
    p.textAll = SNIFFY_LIGHT_TEXT_ALL;
    p.textLabel = SNIFFY_LIGHT_TEXT_LABEL;
    p.textComponent = SNIFFY_LIGHT_TEXT_COMPONENT;
    p.windowControlHover = SNIFFY_LIGHT_WINDOW_CONTROL_HOVER;
    p.windowExitHover = SNIFFY_LIGHT_WINDOW_EXIT_HOVER;
    p.warning = SNIFFY_LIGHT_WARNING;
    p.error = SNIFFY_LIGHT_ERROR;
    p.running = SNIFFY_LIGHT_RUNNING;
    p.unused = SNIFFY_LIGHT_UNUSED;
    p.moduleActiveText = SNIFFY_LIGHT_ACCENT;
    p.moduleHoverText = SNIFFY_LIGHT_INK;
    p.accent = SNIFFY_LIGHT_ACCENT;
    p.border = SNIFFY_LIGHT_LINE;

    p.stylePushButton = SNIFFY_LIGHT_STYLE_PUSH_BUTTON;
    p.styleCheckButton = SNIFFY_LIGHT_STYLE_CHECK_BUTTON;
    p.styleProgressBar = SNIFFY_LIGHT_STYLE_PROGRESS_BAR;
    p.styleComboBox = SNIFFY_LIGHT_STYLE_COMBO_BOX;
    p.styleControlButton = SNIFFY_LIGHT_STYLE_CONTROL_BUTTON;
    p.styleModuleButton = SNIFFY_LIGHT_STYLE_MODULE_BUTTON;
    p.styleHoldButton = SNIFFY_LIGHT_STYLE_HOLD_BUTTON;
    p.styleDial = SNIFFY_LIGHT_STYLE_DIAL;
    p.styleTextInput = SNIFFY_LIGHT_STYLE_TEXTINPUT;
    p.styleDockWidget = SNIFFY_LIGHT_STYLE_MODULE_DOCK_WIDGET;
    p.styleDockWindow = SNIFFY_LIGHT_STYLE_OBJECT;
    p.styleCustomDialsUsed = SNIFFY_LIGHT_STYLE_USE_CUSTOM_DIALS;
    p.styleTransparencyUsed = SNIFFY_LIGHT_STYLE_USE_TRANSPARENCY;
    p.styleGlobal = getAppGlobalStyle();
    return p;
}
