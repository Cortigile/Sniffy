#ifndef SNIFFYDARK_H
#define SNIFFYDARK_H

#include <QObject>
#include <QColor>

#include "../abstracttheme.h"

// Dark theme aligned with the sniffylab.com website (dark mode). Default theme of the web app.

#define SNIFFY_DARK_GRAPHICS_PATH  ":/graphics/graphics/themes/sniffydark/"
#define SNIFFY_DARK_FONT           "'MS Shell Dlg 2'"

/***************** COLORS *****************/

/* WEBSITE PALETTE */
#define SNIFFY_DARK_BASE "#0d1419"          // page background
#define SNIFFY_DARK_BASE_2 "#111b21"        // secondary background
#define SNIFFY_DARK_CARD "#15212a"          // cards / panels
#define SNIFFY_DARK_SCOPE "#0b1217"         // oscilloscope and log panels
#define SNIFFY_DARK_INK "#eef3f6"           // headings
#define SNIFFY_DARK_INK_2 "#c7d3da"         // body text
#define SNIFFY_DARK_MUTED "#8da1ad"         // secondary text
#define SNIFFY_DARK_ACCENT "#6ba8e5"        // controls, selections and active markers 7fb2e5 97cc03
#define SNIFFY_DARK_ACCENT_RGB "127,178,229" // SNIFFY_DARK_ACCENT for rgba() tints
#define SNIFFY_DARK_ON_ACCENT "#06222a"     // text on accent-filled buttons
#define SNIFFY_DARK_YELLOW "#f2b632"
#define SNIFFY_DARK_BLUE "#2f8fe6"
#define SNIFFY_DARK_TEAL "#22a58b"
#define SNIFFY_DARK_RED "#e4505a"
#define SNIFFY_DARK_MINT "#96cb02"

/* DERIVED SHADES */
#define SNIFFY_DARK_RAISED "#1b2a34"        // card + ~5 % white (website ghost button)
#define SNIFFY_DARK_HOVER "#233541"         // hover background
#define SNIFFY_DARK_LINE "#2b3944"          // hairlines and borders
#define SNIFFY_DARK_LINE_STRONG "#3b4d59"   // scrollbar handles, stronger borders

/* WINDOWS */
#define SNIFFY_DARK_WINDOW_APP SNIFFY_DARK_BASE             // left panel and dock widget title bars
#define SNIFFY_DARK_WINDOW_DOCK_WIDGET SNIFFY_DARK_LINE     // border of undocked windows
#define SNIFFY_DARK_WINDOW_WIDGET SNIFFY_DARK_CARD          // background of all widgets

/* COMPONENTS */
#define SNIFFY_DARK_CONTROLS SNIFFY_DARK_ACCENT             // default color of controls
#define SNIFFY_DARK_BACKGROUND_BUTTON SNIFFY_DARK_RAISED    // background of clickable buttons, tabs and combo boxes
#define SNIFFY_DARK_BACKGROUND_BUTTON_DISABLED "#17232c"    // background of disabled controls

/* TEXT */
#define SNIFFY_DARK_TEXT_ALL SNIFFY_DARK_INK_2
#define SNIFFY_DARK_TEXT_LABEL SNIFFY_DARK_MUTED
#define SNIFFY_DARK_TEXT_COMPONENT SNIFFY_DARK_INK

/* SPECIAL PURPOSE */
#define SNIFFY_DARK_COMPONENT_DISABLED "#4f616c"            // text of disabled components
#define SNIFFY_DARK_WINDOW_CONTROL_HOVER SNIFFY_DARK_HOVER  // dock/undock/scroll controls when hovered
#define SNIFFY_DARK_WINDOW_EXIT_HOVER "#b8404a"             // window exit hover color
#define SNIFFY_DARK_ERROR SNIFFY_DARK_RED
#define SNIFFY_DARK_WARNING SNIFFY_DARK_YELLOW              // warning or working button color
#define SNIFFY_DARK_RUNNING SNIFFY_DARK_MINT                // button color when running
#define SNIFFY_DARK_UNUSED "#3a4954"                        // button color when its function is none or disabled
#define SNIFFY_DARK_BACKGROUND_FOCUS_IN "#101c24"           // data inputs when focused
#define SNIFFY_DARK_DATA_INPUT_AREA SNIFFY_DARK_SCOPE       // user text / number inputs, dial track

/* DISPLAY & CHART & GRID & LEGEND */
#define SNIFFY_DARK_CHART SNIFFY_DARK_SCOPE
#define SNIFFY_DARK_CHART_GRIDLEG_DEFAULT "#9db0bb"
#define SNIFFY_DARK_CHART_GRIDLEG_LOW_CONTRAST "#2d3d48"
#define SNIFFY_DARK_DISPLAY SNIFFY_DARK_CHART

/* CHANNELS - the first four are the trace colors of the website scope animation */
#define SNIFFY_DARK_CHANNEL_1 SNIFFY_DARK_YELLOW
#define SNIFFY_DARK_CHANNEL_2 SNIFFY_DARK_BLUE
#define SNIFFY_DARK_CHANNEL_3 SNIFFY_DARK_TEAL
#define SNIFFY_DARK_CHANNEL_4 SNIFFY_DARK_RED
#define SNIFFY_DARK_CHANNEL_5 "#a77bf3"
#define SNIFFY_DARK_CHANNEL_6 "#ff8f3f"
#define SNIFFY_DARK_CHANNEL_7 "#ee5fa7"
#define SNIFFY_DARK_CHANNEL_8 "#4fd1e0"


/***************** GENERAL GLOBAL QT STYLE SHEETS *****************/

#define SNIFFY_DARK_STYLE_USE_TRANSPARENCY true // arguments must define transparency ('#' removed in code)
#define SNIFFY_DARK_STYLE_USE_CUSTOM_DIALS true

#define SNIFFY_DARK_STYLE_GLOBAL    SNIFFY_DARK_STYLE_OBJECT \
                                    SNIFFY_DARK_STYLE_SPLITTER SNIFFY_DARK_STYLE_SCROLLAREA SNIFFY_DARK_STYLE_PUSH_BUTTON \
                                    SNIFFY_DARK_STYLE_SCROLLBAR SNIFFY_DARK_STYLE_MENU SNIFFY_DARK_STYLE_TAB \
                                    SNIFFY_DARK_STYLE_TOOLTIP SNIFFY_DARK_STYLE_COMBO_BOX SNIFFY_DARK_STYLE_LINEEDIT \
                                    SNIFFY_DARK_STYLE_LIST_VIEW SNIFFY_DARK_STYLE_PROGRESS_BAR SNIFFY_DARK_STYLE_LABEL

#define SNIFFY_DARK_STYLE_OBJECT \
"QObject{background-color:" SNIFFY_DARK_WINDOW_APP ";font: 9pt" SNIFFY_DARK_FONT ";color:" SNIFFY_DARK_TEXT_ALL ";border:none;}"

#define SNIFFY_DARK_STYLE_DOCK_WIDGET \
"QDockWidget{border: 1px solid; background-color:" SNIFFY_DARK_WINDOW_DOCK_WIDGET ";}"

#define SNIFFY_DARK_STYLE_WIDGET \
"QWidget{background-color:" SNIFFY_DARK_WINDOW_WIDGET ";}"

#define SNIFFY_DARK_STYLE_SPLITTER \
"QSplitter::handle{background-color:" SNIFFY_DARK_BASE ";}"

#define SNIFFY_DARK_STYLE_SCROLLAREA \
"QScrollArea{border:none;}"

#define SNIFFY_DARK_STYLE_SCROLLBAR \
"QScrollBar:vertical{border:none;width:10px;margin:0px;background:transparent;}\
QScrollBar:horizontal{border:none;height:10px;margin:0px;background:transparent;}\
QScrollBar::handle:vertical{border:none;border-radius:3px;margin:2px;background-color:" SNIFFY_DARK_LINE_STRONG ";min-height:38px;}\
QScrollBar::handle:horizontal{border:none;border-radius:3px;margin:2px;background-color:" SNIFFY_DARK_LINE_STRONG ";min-width:38px;}\
QScrollBar::handle:hover{background-color:" SNIFFY_DARK_MUTED ";}\
QScrollBar::add-line,QScrollBar::sub-line{width:0px;height:0px;border:none;}\
QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}"

#define SNIFFY_DARK_STYLE_LINEEDIT \
"QLineEdit{border:none;border-radius:3px;background-color:" SNIFFY_DARK_DATA_INPUT_AREA ";font:11pt " SNIFFY_DARK_FONT ";padding:0px;margin:0px;\
selection-background-color:" SNIFFY_DARK_ACCENT ";selection-color:" SNIFFY_DARK_ON_ACCENT ";}\
QLineEdit::focus{border:none;background-color:" SNIFFY_DARK_BACKGROUND_FOCUS_IN ";}"

#define SNIFFY_DARK_STYLE_MENU \
"QMenu{background-color:" SNIFFY_DARK_CARD ";border:1px solid " SNIFFY_DARK_LINE ";padding:4px 0px;}\
QMenu::item{background-color:transparent;padding:5px 22px 5px 14px;}\
QMenu::item:selected{background-color:" SNIFFY_DARK_HOVER ";color:" SNIFFY_DARK_INK ";}\
QMenu::item:disabled{color:" SNIFFY_DARK_COMPONENT_DISABLED ";}\
QMenu::separator{height:1px;background:" SNIFFY_DARK_LINE ";margin:4px 8px;}"

#define SNIFFY_DARK_STYLE_TAB \
"QTabWidget::pane{border-top:3px solid " SNIFFY_DARK_BACKGROUND_BUTTON ";top:-3px;}\
QTabBar::tab{background-color:" SNIFFY_DARK_BACKGROUND_BUTTON ";border:none;border-bottom:3px solid " SNIFFY_DARK_LINE ";padding:7px;color:" SNIFFY_DARK_MUTED ";}\
QTabBar::tab:hover{background-color:" SNIFFY_DARK_HOVER ";color:" SNIFFY_DARK_INK ";}\
QTabBar::tab:selected{background-color:" SNIFFY_DARK_HOVER ";border-bottom-color:" SNIFFY_DARK_ACCENT ";color:" SNIFFY_DARK_INK ";}"

#define SNIFFY_DARK_STYLE_TOOLTIP \
"QToolTip{border:1px solid " SNIFFY_DARK_LINE_STRONG ";color:" SNIFFY_DARK_INK ";background-color:" SNIFFY_DARK_CARD ";padding:3px 6px;}"

#define SNIFFY_DARK_STYLE_LIST_VIEW \
"QListView{alternate-background-color:" SNIFFY_DARK_BASE_2 ";selection-background-color:" SNIFFY_DARK_HOVER ";selection-color:" SNIFFY_DARK_INK ";}"

#define SNIFFY_DARK_STYLE_COMBO_BOX \
"QComboBox{background-color:" SNIFFY_DARK_DATA_INPUT_AREA ";border:1px solid " SNIFFY_DARK_LINE ";border-radius:3px;padding:0px 4px;}\
QComboBox:hover{border:1px solid " SNIFFY_DARK_ACCENT ";}\
QComboBox QAbstractItemView{background-color:" SNIFFY_DARK_CARD ";border:1px solid " SNIFFY_DARK_LINE ";selection-background-color:" SNIFFY_DARK_HOVER ";selection-color:" SNIFFY_DARK_INK ";outline:none;}\
QComboBox:disabled{background-color:" SNIFFY_DARK_BACKGROUND_BUTTON_DISABLED ";color:" SNIFFY_DARK_COMPONENT_DISABLED ";border-color:" SNIFFY_DARK_BACKGROUND_BUTTON_DISABLED ";}"

#define SNIFFY_DARK_STYLE_PUSH_BUTTON \
"QPushButton{font-weight:bold;border-radius:4px;padding:0px 3px;border:1px solid #40%1;background-color:" SNIFFY_DARK_BACKGROUND_BUTTON ";color:#FF%1;}\
QPushButton:hover{background-color:#26%1;border-color:#A0%1;}\
QPushButton:pressed{background-color:#50%1;border-color:#FF%1;}\
QPushButton:disabled{border-color:" SNIFFY_DARK_BACKGROUND_BUTTON_DISABLED ";background-color:" SNIFFY_DARK_BACKGROUND_BUTTON_DISABLED ";color:" SNIFFY_DARK_COMPONENT_DISABLED ";}"

#define SNIFFY_DARK_STYLE_CHECK_BUTTON \
"QPushButton{font-weight:bold;border-radius:4px;padding:0px 3px;border:1px solid #40%1;background-color:" SNIFFY_DARK_BACKGROUND_BUTTON ";color:#FF%1;}\
QPushButton:hover{background-color:#26%1;border-color:#A0%1;}\
QPushButton:checked{border-color:#FF%1;background-color:qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #FF%1, stop:1 #D0%1);color:" SNIFFY_DARK_ON_ACCENT ";}\
QPushButton:checked:hover{background-color:#FF%1;}\
QPushButton:disabled{border-color:" SNIFFY_DARK_BACKGROUND_BUTTON_DISABLED ";background-color:" SNIFFY_DARK_BACKGROUND_BUTTON_DISABLED ";color:" SNIFFY_DARK_COMPONENT_DISABLED ";}\
QPushButton:checked:disabled{border-color:" SNIFFY_DARK_LINE_STRONG ";background-color:" SNIFFY_DARK_LINE ";color:" SNIFFY_DARK_MUTED ";}"

#define SNIFFY_DARK_STYLE_PROGRESS_BAR \
"QProgressBar{border:1px solid " SNIFFY_DARK_LINE ";border-radius:3px;background-color:" SNIFFY_DARK_DISPLAY ";text-align:center;color:" SNIFFY_DARK_INK ";}\
QProgressBar::chunk{border-radius:2px;background-color:#FF%1;}"

#define SNIFFY_DARK_STYLE_LABEL "QLabel{border-radius:3px;}"

/***************** CONCRETE STYLE SHEETS *****************/

#define SNIFFY_DARK_STYLE_CONTROL_BUTTON \
"QPushButton{background-color:" SNIFFY_DARK_WINDOW_APP ";qproperty-iconSize:12px;padding:5px;border:none;border-radius:3px;}"

#define SNIFFY_DARK_STYLE_MODULE_BUTTON \
"QPushButton{text-align:left;border:none;border-left:3px solid transparent;border-radius:0px;padding-left:4px;qproperty-iconSize:32px;color:" SNIFFY_DARK_TEXT_ALL ";background-color:transparent;}\
QPushButton:hover{background-color:" SNIFFY_DARK_RAISED ";color:" SNIFFY_DARK_INK ";}\
QPushButton:checked{background-color:rgba(" SNIFFY_DARK_ACCENT_RGB ",0.10);border-left-color:" SNIFFY_DARK_ACCENT ";color:" SNIFFY_DARK_INK ";}\
QPushButton:checked:hover{background-color:rgba(" SNIFFY_DARK_ACCENT_RGB ",0.17);}\
QPushButton:disabled{color:" SNIFFY_DARK_COMPONENT_DISABLED ";}"

#define SNIFFY_DARK_STYLE_HOLD_BUTTON \
"QPushButton{font-weight:bold;padding:0px 0px 1px 0px;font-size:10px;border:1px solid " SNIFFY_DARK_LINE_STRONG ";border-radius:3px;background-color:" SNIFFY_DARK_WINDOW_APP ";color:" SNIFFY_DARK_TEXT_LABEL ";}\
QPushButton:hover{background-color:#30f2b632;border-color:" SNIFFY_DARK_WARNING ";color:" SNIFFY_DARK_WARNING ";}\
QPushButton:checked{border-color:" SNIFFY_DARK_WARNING ";background-color:" SNIFFY_DARK_WARNING ";color:" SNIFFY_DARK_ON_ACCENT ";}\
QPushButton:checked:hover{background-color:#f6c85a;color:" SNIFFY_DARK_ON_ACCENT ";}"

#define SNIFFY_DARK_STYLE_DIAL SNIFFY_DARK_STYLE_LINEEDIT \
"QWidget:disabled{color:" SNIFFY_DARK_COMPONENT_DISABLED ";}\
QWidget{color:" SNIFFY_DARK_TEXT_COMPONENT ";}\
QPushButton{font: 11pt" SNIFFY_DARK_FONT ";}"

#define SNIFFY_DARK_STYLE_TEXTINPUT \
"QWidget:disabled{color:" SNIFFY_DARK_COMPONENT_DISABLED ";}\
QWidget{font: 9pt" SNIFFY_DARK_FONT ";color:" SNIFFY_DARK_TEXT_COMPONENT ";}"

#define SNIFFY_DARK_STYLE_MODULE_DOCK_WIDGET SNIFFY_DARK_STYLE_WIDGET SNIFFY_DARK_STYLE_DOCK_WIDGET

class SniffyDark : public AbstractTheme
{
public:
    explicit SniffyDark(QObject *parent = nullptr);

    QString getAppGlobalStyle();
    QString getGraphicsPath();

    QString getChannelColor(int channelIndex);
    ThemePalette buildPalette() override;

private:
    QList<QColor> chanColor =
    {
        SNIFFY_DARK_CHANNEL_1, SNIFFY_DARK_CHANNEL_2,
        SNIFFY_DARK_CHANNEL_3, SNIFFY_DARK_CHANNEL_4,
        SNIFFY_DARK_CHANNEL_5, SNIFFY_DARK_CHANNEL_6,
        SNIFFY_DARK_CHANNEL_7, SNIFFY_DARK_CHANNEL_8
    };
};

#endif // SNIFFYDARK_H
