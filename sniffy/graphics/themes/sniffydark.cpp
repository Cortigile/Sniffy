#include "sniffydark.h"
#include "../graphics.h" // ThemePalette definition

SniffyDark::SniffyDark(QObject *parent){ Q_UNUSED(parent); }

QString SniffyDark::getAppGlobalStyle(){
    if(SNIFFY_DARK_STYLE_USE_TRANSPARENCY){
        QString color = QString(SNIFFY_DARK_CONTROLS).remove("#");
        return QString(SNIFFY_DARK_STYLE_GLOBAL).arg(color);
    }
    return QString(SNIFFY_DARK_STYLE_GLOBAL).arg(SNIFFY_DARK_CONTROLS);
}

QString SniffyDark::getGraphicsPath(){
    return SNIFFY_DARK_GRAPHICS_PATH;
}

QString SniffyDark::getChannelColor(int channelIndex){
    return chanColor.at(channelIndex).name();
}

ThemePalette SniffyDark::buildPalette(){
    ThemePalette p;
    p.windowApp = SNIFFY_DARK_WINDOW_APP;
    p.windowWidget = SNIFFY_DARK_WINDOW_WIDGET;
    p.backgroundFocusIn = SNIFFY_DARK_BACKGROUND_FOCUS_IN;
    p.componentDisabled = SNIFFY_DARK_COMPONENT_DISABLED;
    p.backgroundButton = SNIFFY_DARK_BACKGROUND_BUTTON;
    p.dataInputArea = SNIFFY_DARK_DATA_INPUT_AREA;
    p.controls = SNIFFY_DARK_CONTROLS;
    p.display = SNIFFY_DARK_DISPLAY;
    p.chart = SNIFFY_DARK_CHART;
    p.chartGridlegDefault = SNIFFY_DARK_CHART_GRIDLEG_DEFAULT;
    p.chartGridlegLowContrast = SNIFFY_DARK_CHART_GRIDLEG_LOW_CONTRAST;
    p.textAll = SNIFFY_DARK_TEXT_ALL;
    p.textLabel = SNIFFY_DARK_TEXT_LABEL;
    p.textComponent = SNIFFY_DARK_TEXT_COMPONENT;
    p.windowControlHover = SNIFFY_DARK_WINDOW_CONTROL_HOVER;
    p.windowExitHover = SNIFFY_DARK_WINDOW_EXIT_HOVER;
    p.warning = SNIFFY_DARK_WARNING;
    p.error = SNIFFY_DARK_ERROR;
    p.running = SNIFFY_DARK_RUNNING;
    p.unused = SNIFFY_DARK_UNUSED;
    p.moduleActiveText = SNIFFY_DARK_ACCENT;
    p.moduleHoverText = SNIFFY_DARK_INK;
    p.accent = SNIFFY_DARK_ACCENT;
    p.border = SNIFFY_DARK_LINE;

    p.stylePushButton = SNIFFY_DARK_STYLE_PUSH_BUTTON;
    p.styleCheckButton = SNIFFY_DARK_STYLE_CHECK_BUTTON;
    p.styleProgressBar = SNIFFY_DARK_STYLE_PROGRESS_BAR;
    p.styleComboBox = SNIFFY_DARK_STYLE_COMBO_BOX;
    p.styleControlButton = SNIFFY_DARK_STYLE_CONTROL_BUTTON;
    p.styleModuleButton = SNIFFY_DARK_STYLE_MODULE_BUTTON;
    p.styleHoldButton = SNIFFY_DARK_STYLE_HOLD_BUTTON;
    p.styleDial = SNIFFY_DARK_STYLE_DIAL;
    p.styleTextInput = SNIFFY_DARK_STYLE_TEXTINPUT;
    p.styleDockWidget = SNIFFY_DARK_STYLE_MODULE_DOCK_WIDGET;
    p.styleDockWindow = SNIFFY_DARK_STYLE_OBJECT;
    p.styleCustomDialsUsed = SNIFFY_DARK_STYLE_USE_CUSTOM_DIALS;
    p.styleTransparencyUsed = SNIFFY_DARK_STYLE_USE_TRANSPARENCY;
    p.styleGlobal = getAppGlobalStyle();
    return p;
}
