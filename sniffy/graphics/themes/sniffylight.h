#ifndef SNIFFYLIGHT_H
#define SNIFFYLIGHT_H

#include <QObject>
#include <QColor>

#include "../abstracttheme.h"

// Light theme aligned with the sniffylab.com website (light mode).

#define SNIFFY_LIGHT_GRAPHICS_PATH  ":/graphics/graphics/themes/sniffylight/"
#define SNIFFY_LIGHT_FONT           "'MS Shell Dlg 2'"

/***************** COLORS *****************/

/* WEBSITE PALETTE */
#define SNIFFY_LIGHT_BASE "#ebebef"         // page background
#define SNIFFY_LIGHT_BASE_2 "#dce0e6"       // secondary background
#define SNIFFY_LIGHT_CARD "#ffffff"         // cards / panels
#define SNIFFY_LIGHT_PREVIEW "#f1f3f7"      // preview panels
#define SNIFFY_LIGHT_INK "#1c2930"          // headings
#define SNIFFY_LIGHT_INK_2 "#37505d"        // body text
#define SNIFFY_LIGHT_MUTED "#4d626e"        // secondary text
#define SNIFFY_LIGHT_SLATE "#96a5b2"        // tertiary contrast
#define SNIFFY_LIGHT_ACCENT "#2b65b0"       // controls, selections and active markers
#define SNIFFY_LIGHT_ACCENT_RGB "43,101,176" // SNIFFY_LIGHT_ACCENT for rgba() tints
#define SNIFFY_LIGHT_ON_ACCENT "#ffffff"    // text on accent-filled buttons

/* DERIVED SHADES */
#define SNIFFY_LIGHT_HOVER "#e4e9ef"        // hover background on white
#define SNIFFY_LIGHT_LINE "#d5dbe1"         // hairlines and borders
#define SNIFFY_LIGHT_LINE_STRONG "#bdc7d0"  // scrollbar handles, stronger borders

/* WINDOWS */
#define SNIFFY_LIGHT_WINDOW_APP SNIFFY_LIGHT_BASE               // left panel and dock widget title bars
#define SNIFFY_LIGHT_WINDOW_DOCK_WIDGET SNIFFY_LIGHT_LINE_STRONG // border of undocked windows
#define SNIFFY_LIGHT_WINDOW_WIDGET SNIFFY_LIGHT_CARD            // background of all widgets

/* COMPONENTS */
#define SNIFFY_LIGHT_CONTROLS SNIFFY_LIGHT_ACCENT               // default color of controls
#define SNIFFY_LIGHT_BACKGROUND_BUTTON SNIFFY_LIGHT_PREVIEW     // background of clickable buttons, tabs and combo boxes
#define SNIFFY_LIGHT_BACKGROUND_BUTTON_DISABLED "#eceef2"       // background of disabled controls

/* TEXT */
#define SNIFFY_LIGHT_TEXT_ALL SNIFFY_LIGHT_INK_2
#define SNIFFY_LIGHT_TEXT_LABEL SNIFFY_LIGHT_MUTED
#define SNIFFY_LIGHT_TEXT_COMPONENT SNIFFY_LIGHT_INK

/* SPECIAL PURPOSE */
#define SNIFFY_LIGHT_COMPONENT_DISABLED "#a7b3bd"               // text of disabled components
#define SNIFFY_LIGHT_WINDOW_CONTROL_HOVER SNIFFY_LIGHT_BASE_2   // dock/undock/scroll controls when hovered
#define SNIFFY_LIGHT_WINDOW_EXIT_HOVER "#e0525c"                // window exit hover color
#define SNIFFY_LIGHT_ERROR "#d1343f"
#define SNIFFY_LIGHT_WARNING "#c27c00"                          // warning or working button color
#define SNIFFY_LIGHT_RUNNING "#1f9d55"                          // button color when running
#define SNIFFY_LIGHT_UNUSED "#a9b4bd"                           // button color when its function is none or disabled
#define SNIFFY_LIGHT_BACKGROUND_FOCUS_IN "#e6ecf3"              // data inputs when focused
#define SNIFFY_LIGHT_DATA_INPUT_AREA "#f3f5f8"                  // user text / number inputs, dial track, chart frame

/* DISPLAY & CHART & GRID & LEGEND */
#define SNIFFY_LIGHT_CHART "#ffffff"
#define SNIFFY_LIGHT_CHART_GRIDLEG_DEFAULT SNIFFY_LIGHT_MUTED
#define SNIFFY_LIGHT_CHART_GRIDLEG_LOW_CONTRAST "#dde3e9"
#define SNIFFY_LIGHT_DISPLAY SNIFFY_LIGHT_CHART

/* CHANNELS - website scope trace hues, deepened just enough for white text on filled buttons */
#define SNIFFY_LIGHT_CHANNEL_1 "#c48800"
#define SNIFFY_LIGHT_CHANNEL_2 "#3a87dc"
#define SNIFFY_LIGHT_CHANNEL_3 "#199c80"
#define SNIFFY_LIGHT_CHANNEL_4 "#de4c57"
#define SNIFFY_LIGHT_CHANNEL_5 "#9170e4"
#define SNIFFY_LIGHT_CHANNEL_6 "#e2742a"
#define SNIFFY_LIGHT_CHANNEL_7 "#d95896"
#define SNIFFY_LIGHT_CHANNEL_8 "#1a9dbd"


/***************** GENERAL GLOBAL QT STYLE SHEETS *****************/

#define SNIFFY_LIGHT_STYLE_USE_TRANSPARENCY true // arguments must define transparency ('#' removed in code)
#define SNIFFY_LIGHT_STYLE_USE_CUSTOM_DIALS true

#define SNIFFY_LIGHT_STYLE_GLOBAL   SNIFFY_LIGHT_STYLE_OBJECT \
                                    SNIFFY_LIGHT_STYLE_SPLITTER SNIFFY_LIGHT_STYLE_SCROLLAREA SNIFFY_LIGHT_STYLE_PUSH_BUTTON \
                                    SNIFFY_LIGHT_STYLE_SCROLLBAR SNIFFY_LIGHT_STYLE_MENU SNIFFY_LIGHT_STYLE_TAB \
                                    SNIFFY_LIGHT_STYLE_TOOLTIP SNIFFY_LIGHT_STYLE_COMBO_BOX SNIFFY_LIGHT_STYLE_LINEEDIT \
                                    SNIFFY_LIGHT_STYLE_LIST_VIEW SNIFFY_LIGHT_STYLE_PROGRESS_BAR SNIFFY_LIGHT_STYLE_LABEL

#define SNIFFY_LIGHT_STYLE_OBJECT \
"QObject{background-color:" SNIFFY_LIGHT_WINDOW_APP ";font: 9pt" SNIFFY_LIGHT_FONT ";color:" SNIFFY_LIGHT_TEXT_ALL ";border:none;}"

#define SNIFFY_LIGHT_STYLE_DOCK_WIDGET \
"QDockWidget{border: 1px solid; background-color:" SNIFFY_LIGHT_WINDOW_DOCK_WIDGET ";}"

#define SNIFFY_LIGHT_STYLE_WIDGET \
"QWidget{background-color:" SNIFFY_LIGHT_WINDOW_WIDGET ";}"

#define SNIFFY_LIGHT_STYLE_SPLITTER \
"QSplitter::handle{background-color:" SNIFFY_LIGHT_BASE_2 ";}"

#define SNIFFY_LIGHT_STYLE_SCROLLAREA \
"QScrollArea{border:none;}"

#define SNIFFY_LIGHT_STYLE_SCROLLBAR \
"QScrollBar:vertical{border:none;width:10px;margin:0px;background:transparent;}\
QScrollBar:horizontal{border:none;height:10px;margin:0px;background:transparent;}\
QScrollBar::handle:vertical{border:none;border-radius:3px;margin:2px;background-color:" SNIFFY_LIGHT_LINE_STRONG ";min-height:38px;}\
QScrollBar::handle:horizontal{border:none;border-radius:3px;margin:2px;background-color:" SNIFFY_LIGHT_LINE_STRONG ";min-width:38px;}\
QScrollBar::handle:hover{background-color:" SNIFFY_LIGHT_SLATE ";}\
QScrollBar::add-line,QScrollBar::sub-line{width:0px;height:0px;border:none;}\
QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}"

#define SNIFFY_LIGHT_STYLE_LINEEDIT \
"QLineEdit{border:none;border-radius:3px;background-color:" SNIFFY_LIGHT_DATA_INPUT_AREA ";font:11pt " SNIFFY_LIGHT_FONT ";padding:0px;margin:0px;color:" SNIFFY_LIGHT_INK ";\
selection-background-color:" SNIFFY_LIGHT_ACCENT ";selection-color:" SNIFFY_LIGHT_ON_ACCENT ";}\
QLineEdit::focus{border:none;background-color:" SNIFFY_LIGHT_BACKGROUND_FOCUS_IN ";}"

#define SNIFFY_LIGHT_STYLE_MENU \
"QMenu{background-color:" SNIFFY_LIGHT_CARD ";border:1px solid " SNIFFY_LIGHT_LINE_STRONG ";padding:4px 0px;}\
QMenu::item{background-color:transparent;padding:5px 22px 5px 14px;}\
QMenu::item:selected{background-color:" SNIFFY_LIGHT_HOVER ";color:" SNIFFY_LIGHT_INK ";}\
QMenu::item:disabled{color:" SNIFFY_LIGHT_COMPONENT_DISABLED ";}\
QMenu::separator{height:1px;background:" SNIFFY_LIGHT_LINE ";margin:4px 8px;}"

#define SNIFFY_LIGHT_STYLE_TAB \
"QTabWidget::pane{border-top:3px solid " SNIFFY_LIGHT_BACKGROUND_BUTTON ";top:-3px;}\
QTabBar::tab{background-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON ";border:none;border-bottom:3px solid " SNIFFY_LIGHT_LINE ";padding:7px;color:" SNIFFY_LIGHT_MUTED ";}\
QTabBar::tab:hover{background-color:" SNIFFY_LIGHT_HOVER ";color:" SNIFFY_LIGHT_INK ";}\
QTabBar::tab:selected{background-color:" SNIFFY_LIGHT_CARD ";border-bottom-color:" SNIFFY_LIGHT_ACCENT ";color:" SNIFFY_LIGHT_INK ";}"

#define SNIFFY_LIGHT_STYLE_TOOLTIP \
"QToolTip{border:none;color:#eef3f6;background-color:" SNIFFY_LIGHT_INK ";padding:3px 6px;}"

#define SNIFFY_LIGHT_STYLE_LIST_VIEW \
"QListView{alternate-background-color:" SNIFFY_LIGHT_PREVIEW ";selection-background-color:" SNIFFY_LIGHT_HOVER ";selection-color:" SNIFFY_LIGHT_INK ";}"

#define SNIFFY_LIGHT_STYLE_COMBO_BOX \
"QComboBox{background-color:" SNIFFY_LIGHT_DATA_INPUT_AREA ";border:1px solid " SNIFFY_LIGHT_LINE ";border-radius:3px;padding:0px 4px;color:" SNIFFY_LIGHT_INK ";}\
QComboBox:hover{border:1px solid " SNIFFY_LIGHT_ACCENT ";}\
QComboBox QAbstractItemView{background-color:" SNIFFY_LIGHT_CARD ";border:1px solid " SNIFFY_LIGHT_LINE_STRONG ";selection-background-color:" SNIFFY_LIGHT_HOVER ";selection-color:" SNIFFY_LIGHT_INK ";outline:none;}\
QComboBox:disabled{background-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON_DISABLED ";color:" SNIFFY_LIGHT_COMPONENT_DISABLED ";border-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON_DISABLED ";}"

#define SNIFFY_LIGHT_STYLE_PUSH_BUTTON \
"QPushButton{font-weight:bold;border-radius:4px;padding:0px 3px;border:1px solid #50%1;background-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON ";color:#FF%1;}\
QPushButton:hover{background-color:#1C%1;border-color:#FF%1;}\
QPushButton:pressed{background-color:#40%1;border-color:#FF%1;}\
QPushButton:disabled{border-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON_DISABLED ";background-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON_DISABLED ";color:" SNIFFY_LIGHT_COMPONENT_DISABLED ";}"

#define SNIFFY_LIGHT_STYLE_CHECK_BUTTON \
"QPushButton{font-weight:bold;border-radius:4px;padding:0px 3px;border:1px solid #50%1;background-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON ";color:#FF%1;}\
QPushButton:hover{background-color:#1C%1;border-color:#FF%1;}\
QPushButton:checked{border-color:#FF%1;background-color:qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #E6%1, stop:1 #FF%1);color:" SNIFFY_LIGHT_ON_ACCENT ";}\
QPushButton:checked:hover{background-color:#FF%1;}\
QPushButton:disabled{border-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON_DISABLED ";background-color:" SNIFFY_LIGHT_BACKGROUND_BUTTON_DISABLED ";color:" SNIFFY_LIGHT_COMPONENT_DISABLED ";}\
QPushButton:checked:disabled{border-color:" SNIFFY_LIGHT_LINE_STRONG ";background-color:" SNIFFY_LIGHT_BASE_2 ";color:" SNIFFY_LIGHT_MUTED ";}"

#define SNIFFY_LIGHT_STYLE_PROGRESS_BAR \
"QProgressBar{border:1px solid " SNIFFY_LIGHT_LINE ";border-radius:3px;background-color:" SNIFFY_LIGHT_DATA_INPUT_AREA ";text-align:center;color:" SNIFFY_LIGHT_INK ";}\
QProgressBar::chunk{border-radius:2px;background-color:#FF%1;}"

#define SNIFFY_LIGHT_STYLE_LABEL "QLabel{border-radius:3px;}"

/***************** CONCRETE STYLE SHEETS *****************/

#define SNIFFY_LIGHT_STYLE_CONTROL_BUTTON \
"QPushButton{background-color:" SNIFFY_LIGHT_WINDOW_APP ";qproperty-iconSize:12px;padding:5px;border:none;border-radius:3px;}"

#define SNIFFY_LIGHT_STYLE_MODULE_BUTTON \
"QPushButton{text-align:left;border:none;border-left:3px solid transparent;border-radius:0px;padding-left:4px;qproperty-iconSize:32px;color:" SNIFFY_LIGHT_TEXT_ALL ";background-color:transparent;}\
QPushButton:hover{background-color:" SNIFFY_LIGHT_HOVER ";color:" SNIFFY_LIGHT_INK ";}\
QPushButton:checked{background-color:rgba(" SNIFFY_LIGHT_ACCENT_RGB ",0.10);border-left-color:" SNIFFY_LIGHT_ACCENT ";color:" SNIFFY_LIGHT_INK ";}\
QPushButton:checked:hover{background-color:rgba(" SNIFFY_LIGHT_ACCENT_RGB ",0.17);}\
QPushButton:disabled{color:" SNIFFY_LIGHT_COMPONENT_DISABLED ";}"

#define SNIFFY_LIGHT_STYLE_HOLD_BUTTON \
"QPushButton{font-weight:bold;padding:0px 0px 1px 0px;font-size:10px;border:1px solid " SNIFFY_LIGHT_LINE_STRONG ";border-radius:3px;background-color:" SNIFFY_LIGHT_CARD ";color:" SNIFFY_LIGHT_TEXT_LABEL ";}\
QPushButton:hover{background-color:#24c27c00;border-color:" SNIFFY_LIGHT_WARNING ";color:" SNIFFY_LIGHT_WARNING ";}\
QPushButton:checked{border-color:" SNIFFY_LIGHT_WARNING ";background-color:" SNIFFY_LIGHT_WARNING ";color:" SNIFFY_LIGHT_ON_ACCENT ";}\
QPushButton:checked:hover{background-color:#d58a0a;color:" SNIFFY_LIGHT_ON_ACCENT ";}"

#define SNIFFY_LIGHT_STYLE_DIAL SNIFFY_LIGHT_STYLE_LINEEDIT \
"QWidget:disabled{color:" SNIFFY_LIGHT_COMPONENT_DISABLED ";}\
QWidget{color:" SNIFFY_LIGHT_TEXT_COMPONENT ";}\
QPushButton{font: 11pt" SNIFFY_LIGHT_FONT ";}"

#define SNIFFY_LIGHT_STYLE_TEXTINPUT \
"QWidget:disabled{color:" SNIFFY_LIGHT_COMPONENT_DISABLED ";}\
QWidget{font: 9pt" SNIFFY_LIGHT_FONT ";color:" SNIFFY_LIGHT_TEXT_COMPONENT ";}"

#define SNIFFY_LIGHT_STYLE_MODULE_DOCK_WIDGET SNIFFY_LIGHT_STYLE_WIDGET SNIFFY_LIGHT_STYLE_DOCK_WIDGET

class SniffyLight : public AbstractTheme
{
public:
    explicit SniffyLight(QObject *parent = nullptr);

    QString getAppGlobalStyle();
    QString getGraphicsPath();

    QString getChannelColor(int channelIndex);
    ThemePalette buildPalette() override;

private:
    QList<QColor> chanColor =
    {
        SNIFFY_LIGHT_CHANNEL_1, SNIFFY_LIGHT_CHANNEL_2,
        SNIFFY_LIGHT_CHANNEL_3, SNIFFY_LIGHT_CHANNEL_4,
        SNIFFY_LIGHT_CHANNEL_5, SNIFFY_LIGHT_CHANNEL_6,
        SNIFFY_LIGHT_CHANNEL_7, SNIFFY_LIGHT_CHANNEL_8
    };
};

#endif // SNIFFYLIGHT_H
