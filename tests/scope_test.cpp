#include <QtTest>
#include "gui/widgettextinput.h"
#include "gui/widgetlabel.h"
#include "gui/widgetbuttons.h"
#include "gui/widgetselection.h"
#include "gui/widgetswitch.h"
#include <QContextMenuEvent>
#include <QIODevice>
#include <QSlider>
#include <QSplitter>
#include <QWindow>
#include <QStyleOptionSlider>
#include <QGraphicsScene>
#include "gui/widgetdialrange.h"
#include "gui/widgetlabelarea.h"
#include <QLabel>
#include <cmath>
#include "modules/scope/scope.h"
#include "communication/comms.h"
#include "communication/protocolcodec.h"

class ScopeTest : public QObject
{
    Q_OBJECT

    static ScopeCapture capture(qreal value, int rate = 1000, int channels = 2, int samples = 4)
    {
        ScopeCapture result;
        result.samplingRate = rate;
        result.resolution = 12;
        result.rangeMax = 3300;
        result.timeBase = 0.001f;
        for (int ch = 0; ch < channels; ++ch) {
            QVector<QPointF> points;
            for (int i = 0; i < samples; ++i)
                points.append(QPointF(qreal(i - samples / 2) / rate, value + ch + i));
            result.channels.append(points);
        }
        return result;
    }

    static QByteArray frame(int value, int rate = 1000, int resolution = 12, int channels = 2)
    {
        QByteArray data;
        QDataStream out(&data, QIODevice::WriteOnly);
        for (int ch = 1; ch <= channels; ++ch) {
            out << quint32(0x4f53435f) << qint32(rate) << quint8(resolution)
                << qint32(resolution > 8 ? 8 : 4) << qint16(0) << qint16(3300)
                << quint8(0) << quint8(ch) << quint8(channels);
            for (int i = 0; i < 4; ++i) {
                out << quint8(value & 255);
                if (resolution > 8)
                    out << quint8(value >> 8);
            }
        }
        data.append("S_OK");
        return data;
    }

    static QByteArray specification(bool expanded)
    {
        QByteArray data;
        QDataStream out(&data, QIODevice::WriteOnly);
        out << 1 << 5400000 << 9000000 << 60000 << 4 << 3300 << 1200;
        out.writeRawData("PC0_PC1_PB0_PB14", 16);
        out << 0 << 0x4001 << 3 << 0;
        if (expanded) {
            out << quint32(0x58434831) << quint8(21) << quint8(4) << 2700000 << 3400000;
            data.append(QByteArray::fromHex("0222 1522 1623 2011 311f 3a06"));
        }
        return data;
    }

    static void sceneMouse(widgetChart &chart, QEvent::Type type, QPointF position,
                           Qt::MouseButton button, Qt::MouseButtons buttons)
    {
        QGraphicsSceneMouseEvent event(type);
        event.setScenePos(chart.getChart()->mapToScene(position));
        event.setButton(button);
        event.setButtons(buttons);
        QApplication::sendEvent(chart.getChart()->scene(), &event);
    }

private slots:
    void initTestCase()
    {
        Graphics::setTheme(0);
    }

    void boundedRawHistory()
    {
        CaptureHistory history;
        for (int i = 0; i < 140; ++i)
            history.append(capture(i));
        QCOMPARE(history.size(), 128);
        QCOMPARE(history.at(0).channels[0][0].y(), 12.0);
        QCOMPARE(history.at(127).channels[0][0].y(), 139.0);
        QCOMPARE(history.liveData(), history.at(127).channels);
    }

    void dockTitleBarDoesNotOpenModuleMenu()
    {
        class PopupTrackingWindow : public QMainWindow
        {
        public:
            QMenu *createPopupMenu() override
            {
                ++popupRequests;
                return nullptr;
            }
            int popupRequests = 0;
        } window;

        ModuleDockWidget dock(&window, "Scope");
        window.addDockWidget(Qt::RightDockWidgetArea, &dock);
        window.show();
        dock.show();
        QApplication::processEvents();

        auto *title = dock.titleBarWidget();
        auto *label = title->findChild<QLabel *>();
        QVERIFY(label);
        for (auto *target : {title, static_cast<QWidget *>(label)}) {
            const QPoint position = target->rect().center();
            QContextMenuEvent event(QContextMenuEvent::Mouse, position, target->mapToGlobal(position));
            QApplication::sendEvent(target, &event);
        }
        QCOMPARE(window.popupRequests, 0);
    }

    void signalSliderBackgroundFits()
    {
        ScopeConfig config;
        ScopeWindow window(&config);
        window.resize(900, 600);
        window.setDataMinMaxTimeAndZoom(-0.1, 0.1, 4);
        window.show();
        QApplication::processEvents();
        auto *slider = window.findChild<QSlider *>("sliderSignal");
        QVERIFY(slider);
        const QImage background(Graphics::getCommonPath() + "signalBackground.png");
        QVERIFY(!background.isNull());
        QStyleOptionSlider option;
        option.initFrom(slider);
        option.state |= QStyle::State_Horizontal;
        option.orientation = Qt::Horizontal;
        option.minimum = slider->minimum();
        option.maximum = slider->maximum();
        option.sliderPosition = slider->value();
        option.sliderValue = slider->value();
        const QRect groove = slider->style()->subControlRect(
            QStyle::CC_Slider, &option, QStyle::SC_SliderGroove, slider);
        const QRect handle = slider->style()->subControlRect(
            QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, slider);
        QVERIFY2(groove.height() >= background.height() + 2,
                 qPrintable(QString("Groove height %1 clips the %2 px background; slider height %3, style: %4")
                                .arg(groove.height()).arg(background.height())
                                .arg(slider->height()).arg(slider->styleSheet())));
        QVERIFY(slider->rect().contains(groove));
        QVERIFY(slider->rect().contains(handle));
        QVERIFY(handle.width() < slider->width());
    }

    void draggingChartCursors()
    {
        widgetChart chart(nullptr, 1);
        chart.resize(800, 500);
        chart.enableLocalMouseEvents(EventSelection::ALL);
        chart.setCursorsDraggable(true);
        chart.setRange(0, 100, -1, 1);
        chart.setDataMinMax(0, 100);
        chart.show();
        QApplication::processEvents();
        chart.setHorizontalCursor(0, 25, Cursor::CURSOR_A);
        chart.setHorizontalCursor(0, 75, Cursor::CURSOR_B);
        QSignalSpy dragged(&chart, &widgetChart::cursorDragged);
        QSignalSpy zoomed(&chart, &widgetChart::localZoomChanged);
        const QRectF plot = chart.getChart()->plotArea();
        QVERIFY(plot.width() > 0);
        const QPointF start(plot.left() + plot.width() * 0.25 + 3, plot.center().y());
        const QPointF end(plot.left() + plot.width() * 0.4, plot.center().y());
        sceneMouse(chart, QEvent::GraphicsSceneMousePress, start, Qt::LeftButton, Qt::LeftButton);
        sceneMouse(chart, QEvent::GraphicsSceneMouseMove, end, Qt::NoButton, Qt::LeftButton);
        sceneMouse(chart, QEvent::GraphicsSceneMouseRelease, end, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(dragged.size(), 2);
        QVERIFY(dragged.last()[0].toBool());
        QCOMPARE(qvariant_cast<Cursor>(dragged.last()[1]), Cursor::CURSOR_A);
        QVERIFY(qAbs(dragged.last()[2].toDouble() - 40) < 0.001);
        QCOMPARE(zoomed.size(), 0);

        dragged.clear();
        chart.clearAllCursors();
        chart.setVerticalCursor(0, 0.5, Cursor::CURSOR_B);
        const QPointF amplitudeStart(plot.center().x(), plot.top() + plot.height() * 0.25);
        const QPointF amplitudeEnd(plot.center().x(), plot.top() + plot.height() * 0.75);
        sceneMouse(chart, QEvent::GraphicsSceneMousePress, amplitudeStart, Qt::LeftButton, Qt::LeftButton);
        sceneMouse(chart, QEvent::GraphicsSceneMouseMove, amplitudeEnd, Qt::NoButton, Qt::LeftButton);
        sceneMouse(chart, QEvent::GraphicsSceneMouseRelease, amplitudeEnd, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(dragged.size(), 2);
        QVERIFY(!dragged.last()[0].toBool());
        QCOMPARE(qvariant_cast<Cursor>(dragged.last()[1]), Cursor::CURSOR_B);
        QVERIFY(qAbs(dragged.last()[2].toDouble() + 0.5) < 0.001);
        QCOMPARE(zoomed.size(), 0);

        dragged.clear();
        sceneMouse(chart, QEvent::GraphicsSceneMousePress, amplitudeStart, Qt::LeftButton, Qt::LeftButton);
        const QPointF outside(plot.center().x(), plot.bottom() + 100);
        sceneMouse(chart, QEvent::GraphicsSceneMouseRelease, outside, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(dragged.last()[2].toDouble(), -1.0);
        chart.clearAllCursors();
        dragged.clear();
        sceneMouse(chart, QEvent::GraphicsSceneMousePress, start, Qt::LeftButton, Qt::LeftButton);
        sceneMouse(chart, QEvent::GraphicsSceneMouseMove, end, Qt::NoButton, Qt::LeftButton);
        sceneMouse(chart, QEvent::GraphicsSceneMouseRelease, end, Qt::LeftButton, Qt::NoButton);
        QVERIFY(dragged.isEmpty());
        QVERIFY(!zoomed.isEmpty());
    }

    void cursorReadoutPrecision()
    {
        WidgetLabelArea readings;
        auto *difference = readings.findChild<QLabel *>("label_Hcursor2");
        auto *frequency = readings.findChild<QLabel *>("label_Hcursor3");
        auto *amplitude = readings.findChild<QLabel *>("label_Vcursor3");
        QVERIFY(difference && frequency && amplitude);
        readings.setCursorTimeReadings(0.001234, 0);
        QCOMPARE(difference->text(), QString("Diff: 1.234 ms"));
        QCOMPARE(frequency->text(), QString("Freq: 810.4 Hz"));
        readings.setCursorTimeReadings(0, 0);
        QCOMPARE(difference->text(), QString("Diff: 0.000 s"));
        QCOMPARE(frequency->text(), QString("Freq: N/A Hz"));
        readings.setCursorVoltageReadings(12.345, 0);
        QCOMPARE(amplitude->text(), QString("Diff: 12.35 V"));
        readings.setCursorVoltageReadingsX(-0.12345, 0);
        QCOMPARE(difference->text(), QString("Diff: -123.5 mV"));
        readings.setCursorFFTFreqReadings(12345, 0);
        QCOMPARE(difference->text(), QString("Diff: 12.35 kHz"));
        readings.setCursorFFTAmplitudeReadings(1.234, 0, "Vrms");
        QCOMPARE(amplitude->text(), QString("Diff: 1.234 Vrms"));
    }

    void draggingUpdatesScopeControls()
    {
        ScopeConfig config;
        ScopeWindow window(&config);
        auto *chart = window.findChild<widgetChart *>("scopeChart");
        auto *fft = window.findChild<widgetChart *>("scopeFFTChart");
        auto *types = window.findChild<WidgetButtons *>("cursortypeSel");
        auto *timeA = window.findChild<WidgetDialRange *>("horCurA");
        auto *voltageB = window.findChild<WidgetDialRange *>("verCurB");
        QVERIFY(chart && fft && types && timeA && voltageB);
        timeA->updateRange(-1, 1);
        types->clicked(1);
        chart->cursorDragged(true, Cursor::CURSOR_A, 0.25);
        QCOMPARE(timeA->getRealValue(), 0.25f);
        config.channelScale[0] = 2;
        config.channelOffset[0] = 0.5;
        voltageB->updateRange(-10, 10);
        types->clicked(2);
        chart->cursorDragged(false, Cursor::CURSOR_B, 1.5);
        QCOMPARE(voltageB->getRealValue(), 2.5f);
        chart->cursorDragged(false, Cursor::CURSOR_B, 100);
        QCOMPARE(voltageB->getRealValue(), 10.0f);
        fft->cursorDragged(false, Cursor::CURSOR_B, 0);
        QCOMPARE(voltageB->getRealValue(), 10.0f);
        types->clicked(0);
        chart->cursorDragged(false, Cursor::CURSOR_B, 0);
        QCOMPARE(voltageB->getRealValue(), 10.0f);
    }

    void cursorDragThroughViewport()
    {
        widgetChart chart(nullptr, 1);
        chart.resize(800, 500);
        chart.enableLocalMouseEvents(EventSelection::ALL);
        chart.setCursorsDraggable(true);
        chart.setRange(0, 100, -1, 1);
        chart.setDataMinMax(0, 100);
        if (QGuiApplication::platformName() == "offscreen")
            chart.setOpenGLAllowed(false);
        chart.show();
        QApplication::processEvents();
        chart.setRangeX(20, 60);
        chart.setHorizontalCursor(0, 30, Cursor::CURSOR_A);
        chart.setHorizontalCursor(0, 50, Cursor::CURSOR_B);
        connect(&chart, &widgetChart::cursorDragged, &chart,
                [&chart](bool horizontal, Cursor cursor, qreal value) {
            if (horizontal)
                chart.setHorizontalCursor(0, value, cursor);
        });
        auto *view = chart.findChild<QChartView *>();
        QVERIFY(view);
        const QRectF plot = chart.getChart()->plotArea();
        const QPoint start = view->mapFromScene(chart.getChart()->mapToScene(
            QPointF(plot.left() + plot.width() * 0.75, plot.center().y())));
        const QPoint end = view->mapFromScene(chart.getChart()->mapToScene(
            QPointF(plot.left() + plot.width() * 0.9, plot.center().y())));
        QSignalSpy dragged(&chart, &widgetChart::cursorDragged);
        QSignalSpy zoomed(&chart, &widgetChart::localZoomChanged);
        QTest::mousePress(view->viewport(), Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(view->viewport(), end);
        QTest::mouseRelease(view->viewport(), Qt::LeftButton, Qt::NoModifier, end);
        QVERIFY(!dragged.isEmpty());
        QCOMPARE(qvariant_cast<Cursor>(dragged.last()[1]), Cursor::CURSOR_B);
        QVERIFY(qAbs(dragged.last()[2].toDouble() - 56) < 0.2);
        QCOMPARE(zoomed.size(), 0);

        dragged.clear();
        chart.setCursorsDraggable(false);
        QTest::mousePress(view->viewport(), Qt::LeftButton, Qt::NoModifier, end);
        QTest::mouseMove(view->viewport(), start);
        QTest::mouseRelease(view->viewport(), Qt::LeftButton, Qt::NoModifier, start);
        QVERIFY(dragged.isEmpty());
        QVERIFY(!zoomed.isEmpty());
    }

    void openGLWaitsForVisiblePlotArea()
    {
        // A chart in a collapsed splitter pane is shown but its GLWidget never gets a context,
        // and QtCharts warns when deleting a GLWidget that has none.
        QTest::failOnWarning(QRegularExpression("Unexpected nullptr parameter"));
        QSplitter splitter;
        auto *chart = new widgetChart(&splitter, 1);
        splitter.addWidget(chart);
        splitter.addWidget(new QWidget);
        splitter.resize(600, 400);
        splitter.setSizes({0, 600});
        splitter.show();
        QVERIFY(QTest::qWaitForWindowExposed(&splitter));
        QApplication::processEvents();
        QVERIFY(chart->isVisible());
        QVERIFY(!chart->getChart()->series().first()->useOpenGL());
        if (QGuiApplication::platformName() == "offscreen")
            return;
        splitter.setSizes({300, 300});
        QTRY_VERIFY(chart->getChart()->series().first()->useOpenGL());
    }

    void firstChartKeepsNativeWindow()
    {
        const QString platform = QGuiApplication::platformName();
        if (platform != "windows" && platform != "xcb" && !platform.startsWith("wayland")
            && platform != "cocoa")
            QSKIP("Requires a Windows, X11, Wayland or macOS desktop");

        QMainWindow window;
        widgetChart::prepareWindowForCharts(&window);
        ModuleDockWidget dock(&window, "Scope");
        auto *chart = new widgetChart(&dock, 1);
        dock.setWidget(chart);
        window.addDockWidget(Qt::RightDockWidgetArea, &dock);
        window.resize(800, 500);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.windowHandle()->surfaceType(), QSurface::OpenGLSurface);
        const WId original = window.winId();
        QVERIFY(!chart->getChart()->series().first()->useOpenGL());
        dock.show();
        QTRY_VERIFY(chart->getChart()->series().first()->useOpenGL());
        QApplication::processEvents();
        QCOMPARE(window.winId(), original);
    }

    void draggingFFTAndXYControls()
    {
        ScopeConfig config;
        ScopeWindow window(&config);
        auto *chart = window.findChild<widgetChart *>("scopeChart");
        auto *fft = window.findChild<widgetChart *>("scopeFFTChart");
        auto *types = window.findChild<WidgetButtons *>("cursortypeSel");
        auto *channels = window.findChild<WidgetButtons *>("cursorChannSelection");
        auto *math = window.findChild<WidgetButtons *>("MathTypeBtnSelection");
        auto *timeA = window.findChild<WidgetDialRange *>("horCurA");
        auto *freqB = window.findChild<WidgetDialRange *>("FFThorCurB");
        auto *ampA = window.findChild<WidgetDialRange *>("FFTverCurA");
        QVERIFY(chart && fft && types && channels && math && timeA && freqB && ampA);
        QVERIFY(QMetaObject::invokeMethod(&window, "modeChangedCallback", Q_ARG(int, 1)));
        config.channelScale[0] = 2;
        config.channelOffset[0] = 0.5;
        timeA->updateRange(-10, 10);
        types->setChecked(true, 1);
        types->clicked(1);
        chart->cursorDragged(true, Cursor::CURSOR_A, 1.5);
        QCOMPARE(timeA->getRealValue(), 2.5f);

        QVERIFY(QMetaObject::invokeMethod(&window, "modeChangedCallback", Q_ARG(int, 0)));
        math->setChecked(true, 3);
        math->clicked(3);
        QVERIFY(config.FFTenabled);
        channels->setChecked(true, MATH_CHANNEL_INDEX);
        channels->clicked(MATH_CHANNEL_INDEX);
        freqB->updateRange(0, 50000);
        fft->cursorDragged(true, Cursor::CURSOR_B, 12000);
        QCOMPARE(freqB->getRealValue(), 12000.0f);
        types->clicked(2);
        ampA->updateRange(-100, 10);
        config.FFTisLog = true;
        fft->cursorDragged(false, Cursor::CURSOR_A, -40);
        QCOMPARE(ampA->getRealValue(), -40.0f);
        chart->cursorDragged(false, Cursor::CURSOR_A, 0);
        QCOMPARE(ampA->getRealValue(), -40.0f);
    }

    void averagingControls()
    {
        ScopeConfig config;
        ScopeWindow window(&config);
        WidgetSwitch *toggle = nullptr;
        for (auto *candidate : window.findChildren<WidgetSwitch *>()) {
            if (candidate->accessibleName() == "Averaging") {
                toggle = candidate;
                break;
            }
        }
        auto *slider = window.findChild<QSlider *>("scopeAverageWindow");
        QVERIFY(toggle);
        QVERIFY(slider);
        QVERIFY(toggle->isCheckedLeft());
        QCOMPARE(slider->orientation(), Qt::Horizontal);
        QCOMPARE(slider->minimum(), 2);
        QCOMPARE(slider->maximum(), 128);
        QCOMPARE(slider->value(), 16);
        QVERIFY(!slider->isEnabled());
        QSignalSpy changes(&window, &ScopeWindow::averageWindowChanged);
        auto *on = toggle->findChild<QPushButton *>("pushButton_right");
        auto *off = toggle->findChild<QPushButton *>("pushButton_left");
        QVERIFY(on);
        QVERIFY(off);
        on->click();
        QVERIFY(slider->isEnabled());
        QCOMPARE(changes.last().first().toInt(), 16);
        slider->setValue(128);
        QCOMPARE(changes.last().first().toInt(), 128);
        slider->setValue(2);
        QCOMPARE(changes.last().first().toInt(), 2);
        off->click();
        QVERIFY(!slider->isEnabled());
        QCOMPARE(changes.last().first().toInt(), 1);
        on->click();
        QCOMPARE(changes.last().first().toInt(), 2);
    }

    void rollingAverage()
    {
        CaptureHistory history;
        history.setAverageWindow(3);
        history.append(capture(1));
        QCOMPARE(history.averageCount(), 1);
        history.append(capture(3));
        QCOMPARE(history.liveData()[0][0].y(), 2.0);
        history.append(capture(5));
        history.append(capture(7));
        QCOMPARE(history.averageCount(), 3);
        QCOMPARE(history.liveData()[0][0].y(), 5.0);
        QCOMPARE(history.liveData()[1][3].y(), 9.0);
        QCOMPARE(history.at(0).channels[0][0].y(), 1.0);
        QCOMPARE(history.liveData()[0][0].x(), history.at(3).channels[0][0].x());
        history.setAverageWindow(2);
        QCOMPARE(history.liveData()[0][0].y(), 6.0);
        history.setAverageWindow(1);
        QCOMPARE(history.liveData(), history.at(3).channels);
    }

    void maximumWindowEviction()
    {
        CaptureHistory history;
        history.setAverageWindow(128);
        for (int i = 0; i < 256; ++i)
            history.append(capture(i));
        QCOMPARE(history.size(), 128);
        QCOMPARE(history.averageCount(), 128);
        QCOMPARE(history.liveData()[0][0].y(), 191.5);
        QCOMPARE(history.at(0).channels[0][0].y(), 128.0);
    }

    void averagingReducesNoise()
    {
        CaptureHistory history;
        history.setAverageWindow(128);
        const auto clean = capture(1, 1000, 2, 100);
        qreal rawSquaredError = 0;
        for (int acquisition = 0; acquisition < 128; ++acquisition) {
            auto noisy = clean;
            for (auto &channel : noisy.channels) {
                for (int i = 0; i < channel.size(); ++i) {
                    const qreal noise = 0.1 * std::sin(acquisition * 1.7 + i * 0.3);
                    channel[i].ry() += noise;
                    rawSquaredError += noise * noise;
                }
            }
            history.append(noisy);
        }
        qreal averagedSquaredError = 0;
        const auto averaged = history.liveData();
        for (int ch = 0; ch < averaged.size(); ++ch)
            for (int i = 0; i < averaged[ch].size(); ++i)
                averagedSquaredError += std::pow(averaged[ch][i].y() - clean.channels[ch][i].y(), 2);
        const qreal rawRms = std::sqrt(rawSquaredError / (128 * 2 * 100));
        const qreal averagedRms = std::sqrt(averagedSquaredError / (2 * 100));
        QVERIFY(averagedRms < rawRms * 0.1);
    }

    void resetPreservesHistory()
    {
        CaptureHistory history;
        history.setAverageWindow(16);
        history.append(capture(1));
        history.append(capture(3));
        history.resetAverage();
        QCOMPARE(history.averageCount(), 0);
        history.setAverageWindow(128);
        QCOMPARE(history.averageCount(), 0);
        history.append(capture(10));
        QCOMPARE(history.size(), 3);
        QCOMPARE(history.averageCount(), 1);
        QCOMPARE(history.liveData()[0][0].y(), 10.0);
    }

    void incompatibleGeometry_data()
    {
        QTest::addColumn<int>("change");
        for (int i = 0; i < 6; ++i)
            QTest::newRow(qPrintable(QString::number(i))) << i;
    }

    void incompatibleGeometry()
    {
        QFETCH(int, change);
        CaptureHistory history;
        history.setAverageWindow(16);
        history.append(capture(1));
        auto next = capture(9);
        switch (change) {
        case 0: next = capture(9, 2000); break;
        case 1: next.resolution = 8; break;
        case 2: next.rangeMax = 2500; break;
        case 3: next = capture(9, 1000, 1); break;
        case 4: next = capture(9, 1000, 2, 8); break;
        case 5:
            for (auto &channel : next.channels)
                for (auto &point : channel)
                    point.rx() += 0.001;
            break;
        }
        history.append(next);
        QCOMPARE(history.averageCount(), 1);
        QCOMPARE(history.liveData(), next.channels);
    }

    void decodeFrames()
    {
        QString error;
        const auto decoded = ScopeCapture::decode(frame(2048), 50, error);
        QVERIFY2(decoded.has_value(), qPrintable(error));
        QCOMPARE(decoded->channels.size(), 2);
        QCOMPARE(decoded->channels[0].size(), 4);
        QCOMPARE(decoded->channels[0][0].x(), -0.002);
        QVERIFY(qAbs(decoded->channels[0][0].y() - 2048.0 / 4095 * 3.3) < 1e-12);
        const auto eightBit = ScopeCapture::decode(frame(255, 2000, 8, 1), 25, error);
        QVERIFY(eightBit);
        QCOMPARE(eightBit->channels[0][0].y(), 3.3);
        QCOMPARE(eightBit->channels[0][0].x(), -0.0005);
    }

    void pairedFrames()
    {
        struct Calculator : MathCalculations { using MathCalculations::calcSymbolic; } calculator;
        QString error;
        for (int bits : {8, 12}) {
            const auto full = ScopeCapture::decode(frame(123, 1000, bits, 8), 50, error, {}, 0xff);
            QVERIFY2(full, qPrintable(error));
            QCOMPARE(full->channels.size(), 8);
            auto sparse = frame(123, 1000, bits, 5);
            const int recordLength = bits == 8 ? 24 : 28;
            sparse[4 * recordLength + 18] = 8;
            const auto decoded = ScopeCapture::decode(sparse, 50, error, {}, 0x8f);
            QVERIFY2(decoded, qPrintable(error));
            QCOMPARE(decoded->channels[7], full->channels[7]);
            QVERIFY(decoded->channels[4].isEmpty());
            QVector<QPointF> math;
            QCOMPARE(calculator.calcSymbolic(decoded->channels, math, "ch8-a"), 0);
            QCOMPARE(math[0].y(), 0.);
            QVERIFY(calculator.calcSymbolic(decoded->channels, math, "ch5-a") != 0);
            QVERIFY(!ScopeCapture::decode(sparse, 50, error, {}, 0x1f));
            QVERIFY(!ScopeCapture::decode(sparse, 50, error, {}, 0xff));
            QVERIFY(!ScopeCapture::decode(sparse, 50, error));
        }
    }

    void groupedAndLegacyInputs()
    {
        ScopeSpec spec;
        spec.parseSpecification(specification(true));
        QCOMPARE(spec.extraInputs.size(), 4);
        QCOMPARE(spec.extraInputs[1][1].name(), QString("PC3"));
        spec.parseSpecification(specification(true).chopped(1));
        QVERIFY(spec.extraInputs.isEmpty());
        spec.parseSpecification(specification(false) + QByteArrayLiteral("GRP1\x02"));
        QVERIFY(spec.extraInputs.isEmpty());
        QCOMPARE(spec.scanGroups, 2);
        ScopeConfig config;
        TimeBaseAndMemory memory(&config);
        memory.setMaxParams(64000, spec.maxADCChannels, spec.scanGroups);
        memory.setMemoryPolicy(MemoryPolicy::LONG);
        memory.setNumOfChannels(3);
        QCOMPARE(config.dataLength, 8000);
        memory.setNumOfChannels(2);
        QCOMPARE(config.dataLength, 16000);
        memory.overWriteMemoryLength(12000);
        memory.setNumOfChannels(3);
        QCOMPARE(config.dataLength, 8000);
        memory.setNumOfChannels(2);
        QCOMPARE(config.dataLength, 12000);
        spec.parseSpecification(specification(false));
        QCOMPARE(spec.scanGroups, 0);
        QVERIFY(spec.extraInputs.isEmpty());
    }

    void migrateMathTrace()
    {
        QByteArray legacy;
        QDataStream out(&legacy, QIODevice::WriteOnly);
        out << 100000 << 12 << 1200 << 0 << 3300 << 4 << 32767 << 32767
            << 50.f << 50.f << MemoryPolicy::NORMAL << 100000
            << ScopeTriggerMode::TRIG_AUTO << 0 << ScopeTriggerEdge::EDGE_RISING
            << 0.001f << 4;
        for (int i = 0; i < 16; ++i) out << float(i + 1);
        out << 4 << 2 << false << -0.01f << 0.01f << 0;
        ScopeConfig config;
        config.parse(legacy);
        QCOMPARE(config.selectedChannelIndexVertical, MATH_CHANNEL_INDEX);
        QCOMPARE(config.cursorChannelIndex, MATH_CHANNEL_INDEX);
        QCOMPARE(config.channelOffset[3], 8.f);
        QCOMPARE(config.channelScale[4], 1.f);
        config.channelScale[7] = 2.5f;
        config.channelOffset[MATH_CHANNEL_INDEX] = -1.5f;
        config.cursorChannelIndex = 4;
        ScopeConfig restored;
        restored.parse(config.serialize());
        QCOMPARE(restored.cursorChannelIndex, 4);
        QCOMPARE(restored.channelScale[7], 2.5f);
        QCOMPARE(restored.channelOffset[MATH_CHANNEL_INDEX], -1.5f);
    }

    void extraChannelTransition()
    {
        Comms communication;
        QObject::disconnect(&communication, &Comms::dataWrite, nullptr, nullptr);
        QSignalSpy writes(&communication, &Comms::dataWrite);
        WidgetControlModule control;
        control.setStatus(ModuleStatus::STOP);
        ModuleDockWidget dock;
        Commands commands;
        Scope module;
        module.cmd = &commands;
        module.setComms(&communication);
        module.setModuleControlWidget(&control);
        module.setDockWidgetWindow(&dock);
        module.parseData("CFG_" + specification(true));
        module.writeConfiguration();
        module.startModule();
        module.timeAndMemoryHandle->setMemoryPolicy(MemoryPolicy::LONG);
        auto *window = module.scpWindow;
        auto *channels = window->findChild<WidgetButtons *>("ChannelEnable");
        auto *trigger = window->findChild<WidgetButtons *>("TriggerChannel");
        WidgetSwitch *toggle = nullptr;
        for (auto *widget : window->findChildren<WidgetSwitch *>())
            if (widget->accessibleName() == "Extra channels") toggle = widget;
        QVERIFY(channels && trigger && toggle && !toggle->isHidden() && toggle->isCheckedLeft());
        QVERIFY(!channels->isButtonAvailable(7));
        writes.clear();
        toggle->setRight();
        QCOMPARE(window->selectedExtraInputs().size(), 4);
        QCOMPARE(window->enabledChannelMask(), 1);
        QVERIFY(channels->isButtonAvailable(7));
        auto *measChannel = window->findChild<WidgetButtons *>("measChannSelection");
        QVERIFY(measChannel);
        const QString ch8Color = QString(Graphics::getChannelColor(7)).remove('#');
        const auto measColored = [&] {
            int colored = 0;
            for (auto *buttons : window->findChildren<WidgetButtons *>())
                if (buttons->getText(0) == "  Add  " &&
                    buttons->findChild<QPushButton *>()->styleSheet().contains(ch8Color))
                    ++colored;
            return colored;
        };
        QCOMPARE(measColored(), 0);
        measChannel->clickedInternal(7);
        QCOMPARE(measColored(), 11);
        WidgetSelection *lastPin = nullptr;
        for (auto *selector : window->findChildren<WidgetSelection *>())
            if (selector->accessibleName().startsWith("CH8")) lastPin = selector;
        QVERIFY(lastPin);
        lastPin->setSelected(1);
        QCOMPARE(window->selectedExtraInputs().last().selector, 10);
        lastPin->setSelected(0);
        QCOMPARE(writes.size(), 0);
        channels->setChecked(true, 7);
        channels->clickedInternal(7);
        QVERIFY(!module.samplingActive);
        QCOMPARE(writes.size(), 3);
        QCOMPARE(writes.first().at(0).toByteArray(), QByteArray("OSCP:STOP;"));
        QCOMPARE(writes[1][0].toByteArray(), ProtocolCodec::encode("OSCP", "LENG", 3750));
        QCOMPARE(writes.last().at(0).toByteArray(), QByteArray("OSCP:XCHN:---1;"));
        QCOMPARE(module.config->dataLength, 3750);
        module.parseData(frame(1));
        QCOMPARE(module.history.size(), 0);
        module.parseData("X_OK");
        QVERIFY(module.samplingActive);
        QCOMPARE(writes.last().at(0).toByteArray(), QByteArray("OSCP:STRT;"));
        trigger->clickedInternal(7);
        QCOMPARE(writes.last().at(0).toByteArray(), QByteArray("OSCP:TRCH:8CH_;"));
        auto sparse = frame(123, 1000, 12, 5);
        sparse[4 * 28 + 18] = 8;
        module.parseData(sparse);
        QCOMPARE(module.history.size(), 1);
        QCOMPARE(module.scopeData.size(), 8);
        module.updateCustomSamplingFreq(5000000);
        QCOMPARE(writes.last().at(0).toByteArray(), ProtocolCodec::encode("OSCP", "FREQ", 2700000));
        auto *historyStatus = window->findChild<QLabel *>("scopeTopHistoryStatus");
        QVERIFY(historyStatus);
        lastPin->setSelected(1);
        QCOMPARE(writes.last().at(0).toByteArray(), QByteArray("OSCP:XCHN:---A;"));
        // A remap keeps the last capture on screen and the acquisition shown as running.
        QCOMPARE(module.history.size(), 1);
        QCOMPARE(module.scopeData.size(), 8);
        QVERIFY(!module.scopeData[7].isEmpty());
        QCOMPARE(historyStatus->text(), QString("History: 1/1"));
        module.parseData("X_OK");
        QVERIFY(module.samplingActive);
        QCOMPARE(module.getGpioMaskA(), 1u << 6);
        QCOMPARE(module.getGpioMaskB(), 0x4001u);
        lastPin->setSelected(0);
        QVERIFY(module.mappingTimeout.isActive());
        module.stopSampling();
        module.parseData("X_OK");
        QVERIFY(!module.samplingActive);
        toggle->setLeft();
        QCOMPARE(writes.last().at(0).toByteArray(), QByteArray("OSCP:XCHN:----;"));
        module.parseData("X_OK");
        QVERIFY(!module.samplingActive);
        QCOMPARE(module.history.size(), 1);
        QCOMPARE(historyStatus->text(), QString("1/1 (stopped)"));
        QCOMPARE(module.config->triggerChannelIndex, 0);
        QCOMPARE(module.config->dataLength, 30000);
        QCOMPARE(window->enabledChannelMask(), 1);
        QCOMPARE(module.getGpioMaskA(), 0u);
        toggle->setRight();
        channels->setChecked(true, 4);
        channels->clickedInternal(4);
        QVERIFY(module.mappingTimeout.isActive());
        module.parseData("X_OK");
        WidgetSelection *sixthPin = nullptr;
        for (auto *selector : window->findChildren<WidgetSelection *>())
            if (selector->accessibleName().startsWith("CH6")) sixthPin = selector;
        QVERIFY(sixthPin);
        sixthPin->setSelected(0); // PC2 already belongs to CH5.
        writes.clear();
        channels->setChecked(true, 5);
        channels->clickedInternal(5);
        QCOMPARE(window->enabledChannelMask(), 0x11);
        QVERIFY(writes.isEmpty());
        sixthPin->setSelected(1);
        channels->setChecked(true, 5);
        channels->clickedInternal(5);
        QCOMPARE(writes.last().at(0).toByteArray(), QByteArray("OSCP:XCHN:26--;"));
        module.mappingTimeout.setInterval(1);
        QTRY_VERIFY(!module.mappingTimeout.isActive());
        QVERIFY(!module.samplingActive);
        QVERIFY(toggle->isCheckedLeft());
        QCOMPARE(window->enabledChannelMask(), 1);
        module.parseData("X_OK");
        QVERIFY(!module.samplingActive);
        module.parseData("CFG_" + specification(false));
        QVERIFY(toggle->isHidden());
        QVERIFY(!channels->isButtonAvailable(7));
    }

    void extraChannelsSurviveReopen()
    {
        Comms communication;
        QObject::disconnect(&communication, &Comms::dataWrite, nullptr, nullptr);
        QSignalSpy writes(&communication, &Comms::dataWrite);
        const auto sent = [&] {
            QList<QByteArray> result;
            for (const auto &write : writes) result.append(write.at(0).toByteArray());
            return result;
        };
        WidgetControlModule control;
        control.setStatus(ModuleStatus::STOP);
        ModuleDockWidget dock;
        Commands commands;
        Scope module;
        module.cmd = &commands;
        module.setComms(&communication);
        module.setModuleControlWidget(&control);
        module.setDockWidgetWindow(&dock);
        module.parseData("CFG_" + specification(true));
        module.widgetControlClicked(ModuleStatus::STOP);
        module.timeAndMemoryHandle->setMemoryPolicy(MemoryPolicy::LONG);
        auto *window = module.scpWindow;
        auto *channels = window->findChild<WidgetButtons *>("ChannelEnable");
        auto *trigger = window->findChild<WidgetButtons *>("TriggerChannel");
        WidgetSwitch *toggle = nullptr;
        for (auto *widget : window->findChildren<WidgetSwitch *>())
            if (widget->accessibleName() == "Extra channels") toggle = widget;
        WidgetSelection *lastPin = nullptr;
        for (auto *selector : window->findChildren<WidgetSelection *>())
            if (selector->accessibleName().startsWith("CH8")) lastPin = selector;
        QVERIFY(channels && trigger && toggle && lastPin);
        toggle->setRight();
        lastPin->setSelected(1);
        channels->setChecked(true, 7);
        channels->clickedInternal(7);
        module.parseData("X_OK");
        trigger->clickedInternal(7);
        QCOMPARE(module.getGpioMaskA(), 1u << 6);

        writes.clear();
        module.closeModule();
        QVERIFY(!module.isActive());
        QVERIFY(sent().contains("OSCP:ADEF;"));
        QCOMPARE(module.getGpioMaskA(), 0u);
        QVERIFY(toggle->isCheckedRight());
        QCOMPARE(lastPin->getSelectedIndex(), 1);
        QCOMPARE(window->enabledChannelMask(), 0x81);

        writes.clear();
        module.widgetControlClicked(ModuleStatus::STOP);
        QVERIFY(module.mappingTimeout.isActive());
        QCOMPARE(window->enabledChannelMask(), 0x81);
        auto commandsSent = sent();
        const int depth = commandsSent.indexOf("OSCP:DATA:12B_;");
        const int length = commandsSent.indexOf(ProtocolCodec::encode("OSCP", "LENG", 3750));
        const int mapping = commandsSent.indexOf("OSCP:XCHN:---A;");
        QVERIFY(depth >= 0 && length > depth && mapping > length);
        QVERIFY(!commandsSent.contains("OSCP:STRT;"));
        module.parseData("X_OK");
        QVERIFY(module.samplingActive);
        commandsSent = sent().mid(mapping);
        QVERIFY(commandsSent.contains("OSCP:TRCH:8CH_;"));
        QCOMPARE(commandsSent.last(), QByteArray("OSCP:STRT;"));
        QCOMPARE(module.getGpioMaskA(), 1u << 6);

        // A pin taken by another module while the scope was closed is dropped on reopen.
        module.closeModule();
        window->pinConflict = [](const ScopeInput &input) {
            return input.gpio == 6 ? QString("PA6 is busy") : QString();
        };
        writes.clear();
        module.widgetControlClicked(ModuleStatus::STOP);
        QVERIFY(!module.mappingTimeout.isActive());
        QVERIFY(module.samplingActive);
        QVERIFY(!sent().contains("OSCP:XCHN:---A;"));
        QVERIFY(toggle->isCheckedRight());
        QCOMPARE(window->enabledChannelMask(), 1);
        QCOMPARE(module.getGpioMaskA(), 0u);
        bool reported = false;
        for (auto *label : window->findChildren<WidgetLabel *>())
            reported |= !label->isHidden() &&
                        label->findChild<QLabel *>("label_value")->text() == "PA6 is busy";
        QVERIFY(reported);
    }

    void rejectIncompleteFrames()
    {
        const QByteArray complete = frame(2048);
        QString error;
        for (int length = 0; length < complete.size() - 4; ++length) {
            QVERIFY(!ScopeCapture::decode(complete.left(length), 50, error));
            QVERIFY(!error.isEmpty());
        }
        QVERIFY(ScopeCapture::decode(complete.chopped(4), 50, error));
        for (int trailerLength = 1; trailerLength < 4; ++trailerLength)
            QVERIFY(!ScopeCapture::decode(complete.chopped(4 - trailerLength), 50, error));
        QVERIFY(!ScopeCapture::decode(complete + "extra", 50, error));
        QVERIFY(!ScopeCapture::decode(complete.chopped(4) + "FAIL", 50, error));
        QVERIFY(!ScopeCapture::decode(frame(1, 0), 50, error));
        QVERIFY(!ScopeCapture::decode(complete, -1, error));
        QVERIFY(!ScopeCapture::decode(frame(1, 1000, 12, 5), 50, error));
        auto invalid = complete;
        invalid[18] = 0;
        QVERIFY(!ScopeCapture::decode(invalid, 50, error));
        invalid = complete;
        invalid[12] = 7; // Odd 16-bit payload length.
        QVERIFY(!ScopeCapture::decode(invalid, 50, error));
    }

    void decodeCustomVoltageRange()
    {
        const ScopeVoltageRange range{-2500, 7500};
        QString error;
        for (const int resolution : {8, 12}) {
            const int fullScale = (1 << resolution) - 1;
            const auto low = ScopeCapture::decode(frame(0, 1000, resolution), 50, error, range);
            const auto high = ScopeCapture::decode(frame(fullScale, 1000, resolution), 50, error, range);
            QVERIFY2(low && high, qPrintable(error));
            QCOMPARE(low->rangeMin, -2500);
            QCOMPARE(high->rangeMax, 7500);
            QCOMPARE(low->channels[0][0], QPointF(-0.002, -2.5));
            QCOMPARE(high->channels[1][0], QPointF(-0.002, 7.5));
        }
        QByteArray mismatched = frame(2048);
        mismatched[28 + 16] = 0; // Change the second channel's firmware Vmax.
        QVERIFY(!ScopeCapture::decode(mismatched, 50, error, range));
        QVERIFY(!ScopeCapture::decode(frame(2048), 50, error, ScopeVoltageRange{1000, 1000}));
    }

    void measurementsWithCustomVoltageRange_data()
    {
        QTest::addColumn<int>("lowerCode");
        QTest::addColumn<int>("upperCode");
        QTest::addColumn<double>("minimum");
        QTest::addColumn<double>("maximum");
        QTest::newRow("negative") << 0 << 17 << -5.0 << -4.0;
        QTest::newRow("crossing-zero") << 0 << 255 << -5.0 << 10.0;
        QTest::newRow("positive") << 153 << 170 << 4.0 << 5.0;
        QTest::newRow("negative-dc") << 0 << 0 << -5.0 << -5.0;
    }

    void measurementsWithCustomVoltageRange()
    {
        QFETCH(int, lowerCode);
        QFETCH(int, upperCode);
        QFETCH(double, minimum);
        QFETCH(double, maximum);
        constexpr int rate = 1000;
        const ScopeVoltageRange range{-5000, 10000};
        QString error;
        const auto low = ScopeCapture::decode(frame(lowerCode, rate, 8, 1), 0, error, range);
        const auto high = ScopeCapture::decode(frame(upperCode, rate, 8, 1), 0, error, range);
        QVERIFY2(low && high, qPrintable(error));
        QVector<QPointF> samples;
        for (int i = 0; i < 1000; ++i)
            samples.append(QPointF(qreal(i) / rate, (i % 100 < 50 ? low : high)->channels[0][0].y()));

        Measurement min(MeasurementType::MIN, 0), max(MeasurementType::MAX, 0);
        Measurement pkpk(MeasurementType::PKPK, 0), mean(MeasurementType::MEAN, 0);
        Measurement rms(MeasurementType::RMS, 0), acRms(MeasurementType::RMS_AC, 0);
        Measurement frequency(MeasurementType::FREQUENCY, 0), period(MeasurementType::PERIOD, 0);
        Measurement duty(MeasurementType::DUTY, 0), lowDuty(MeasurementType::LOW, 0);
        Measurement highDuty(MeasurementType::HIGH, 0);
        MeasCalculations calculator;
        QSignalSpy result(&calculator, &MeasCalculations::measCalculated);
        calculator.calculate({samples}, {&min, &max, &pkpk, &mean, &rms, &acRms,
                                         &frequency, &period, &duty, &lowDuty, &highDuty}, rate);
        QTRY_COMPARE(result.size(), 1);
        QCOMPARE(min.getValue(), minimum);
        QCOMPARE(max.getValue(), maximum);
        QCOMPARE(pkpk.getValue(), maximum - minimum);
        QCOMPARE(pkpk.getValueString(), LabelFormator::formatOutout(maximum - minimum, "V"));
        QCOMPARE(mean.getValue(), (maximum + minimum) / 2);
        QCOMPARE(rms.getValue(), std::sqrt((maximum * maximum + minimum * minimum) / 2));
        QVERIFY(qAbs(acRms.getValue() - (maximum - minimum) / 2) < 1e-12);
        if (minimum == maximum) {
            for (const auto *measurement : {&frequency, &period, &duty, &lowDuty, &highDuty}) {
                QVERIFY(measurement->getValueString().startsWith("N/A"));
                QVERIFY(qIsInf(measurement->getValue()));
            }
        } else {
            QVERIFY(qAbs(frequency.getValue() - 10) < 0.1);
            QVERIFY(qAbs(period.getValue() - 0.1) < 0.001);
            QVERIFY(qAbs(duty.getValue() - 50) < 2);
            QCOMPARE(highDuty.getValue(), duty.getValue());
            QCOMPARE(lowDuty.getValue() + highDuty.getValue(), 100.0);
        }
    }

    void defaultLiveAcquisition()
    {
        Comms communication;
        QObject::disconnect(&communication, &Comms::dataWrite, nullptr, nullptr);
        QSignalSpy writes(&communication, &Comms::dataWrite);
        WidgetControlModule control;
        control.setStatus(ModuleStatus::STOP);
        ModuleDockWidget dock;
        Scope module;
        Commands commands;
        module.cmd = &commands;
        module.setComms(&communication);
        module.setModuleControlWidget(&control);
        module.setDockWidgetWindow(&dock);
        module.config->ADCresolution = 12;
        module.config->realSamplingRate = 100000;
        module.config->rangeMin = 0;
        module.config->rangeMax = 3300;
        auto *spec = static_cast<ScopeSpec *>(module.getSpecification());
        spec->memorySize = 40000;
        spec->maxADCChannels = 2;
        module.writeConfiguration();
        module.startModule();
        QCOMPARE(module.config->triggerMode, ScopeTriggerMode::TRIG_AUTO);
        QCOMPARE(module.history.averageWindow(), 1);
        QVERIFY(!module.browsingHistory);
        const QByteArray nextCommand = Commands::SCOPE + ":" + Commands::NEXT + ";";
        for (const int value : {1000, 3000, 2000}) {
            writes.clear();
            module.parseData(frame(value));
            QCOMPARE(module.scopeData.size(), 2);
            QCOMPARE(module.scopeData[0].size(), 4);
            QVERIFY(qAbs(module.scopeData[0][0].y() - value / 4095.0 * 3.3) < 1e-12);
            QVERIFY(module.samplingActive);
            QCOMPARE(module.getModuleStatus(), ModuleStatus::PLAY);
            QCOMPARE(writes.size(), 1);
            QCOMPARE(writes.at(0).at(0).toByteArray(), nextCommand);
        }
        QCOMPARE(module.history.size(), 3);
        auto *historyStatus = module.getWidget()->findChild<QLabel *>("scopeTopHistoryStatus");
        QVERIFY(historyStatus);
        QCOMPARE(historyStatus->text(), QString("History: 3/3"));

        auto *vmin = module.getWidget()->findChild<WidgetTextInput *>("scopeVoltageMin");
        auto *vmax = module.getWidget()->findChild<WidgetTextInput *>("scopeVoltageMax");
        WidgetSwitch *rangeMode = nullptr;
        for (auto *candidate : module.getWidget()->findChildren<WidgetSwitch *>()) {
            if (candidate->accessibleName() == "Voltage range") {
                rangeMode = candidate;
                break;
            }
        }
        auto *rangeError = module.getWidget()->findChild<WidgetLabel *>("scopeVoltageRangeError");
        QVERIFY(rangeMode && rangeError);
        auto *custom = rangeMode->findChild<QPushButton *>("pushButton_right");
        auto *firmware = rangeMode->findChild<QPushButton *>("pushButton_left");
        auto *level = module.getWidget()->findChild<WidgetDialRange *>("TriggerValue");
        auto *cursor = module.getWidget()->findChild<WidgetDialRange *>("verCurA");
        auto *shift = module.getWidget()->findChild<WidgetDialRange *>("VerticalShift");
        QVERIFY(vmin && vmax && custom && firmware && level && cursor && shift);
        QVERIFY(rangeMode->isCheckedLeft());
        QVERIFY(rangeError->isHidden());
        vmin->setText("invalid");
        custom->click();
        QVERIFY(rangeMode->isCheckedLeft());
        QVERIFY(!rangeError->isHidden());
        module.setAverageWindow(2);
        QCOMPARE(module.history.averageCount(), 2);
        vmin->setText("-2500m");
        vmax->setText("7.5");
        writes.clear();
        custom->click();
        QVERIFY(rangeMode->isCheckedRight());
        QVERIFY(rangeError->isHidden());
        module.parseData(frame(2048));
        QCOMPARE(writes.size(), 1);
        QCOMPARE(writes.first().first().toByteArray(), nextCommand);
        QCOMPARE(module.config->rangeMin, -2500);
        QCOMPARE(module.config->rangeMax, 7500);
        QCOMPARE(module.history.averageCount(), 1);
        QVERIFY(qAbs(module.scopeData[1][0].y() - (10 * 2048 / 4095.0 - 2.5)) < 1e-12);
        QCOMPARE(level->getRealValue(), 2.5f);
        QCOMPARE(cursor->getRangeMin(), -2.5f);
        QCOMPARE(cursor->getRangeMax(), 7.5f);
        QCOMPARE(shift->getRangeMin(), -10.0f);
        QCOMPARE(shift->getRangeMax(), 20.0f);
        shift->setRealValue(15, false);
        module.config->channelOffset[1] = -8;
        level->setRealValue(0, false);
        QCOMPARE(module.config->triggerLevelPercent, 25.0f);

        for (const QString &invalid : {QStringLiteral("7.5"), QStringLiteral("invalid"), QStringLiteral("-1001")}) {
            vmin->setText(invalid);
            vmin->processInput();
            QVERIFY(rangeMode->isCheckedRight());
            QVERIFY(!rangeError->isHidden());
        }
        module.parseData(frame(0));
        QCOMPARE(module.scopeData[0][0].y(), -2.5);
        vmin->setText("-3");
        vmin->processInput();
        QVERIFY(rangeError->isHidden());
        const auto editedRange = module.scpWindow->voltageRange();
        QVERIFY(editedRange);
        QCOMPARE(editedRange->minimumMv, -3000);
        firmware->click();
        QVERIFY(rangeMode->isCheckedLeft());
        module.parseData(frame(4095));
        QCOMPARE(module.config->rangeMax, 3300);
        QCOMPARE(module.scopeData[0][0].y(), 3.3);
        QCOMPARE(shift->getRangeMin(), -3.3f);
        QCOMPARE(shift->getRangeMax(), 6.6f);
        QCOMPARE(shift->getRealValue(), 6.6f);
        QCOMPARE(module.config->channelOffset[0], 6.6f);
        QCOMPARE(module.config->channelOffset[1], -3.3f);
        QCOMPARE(module.history.at(3).rangeMax, 7500);
        QCOMPARE(module.history.at(0).rangeMax, 3300);
        module.updateTriggerMode(ScopeTriggerMode::TRIG_STOP);
        QCOMPARE(historyStatus->text(), QString("6/6 (stopped)"));
        module.updateTriggerMode(ScopeTriggerMode::TRIG_AUTO);
        QCOMPARE(historyStatus->text(), QString("History: 6/6"));
        module.stopModule();
        QCOMPARE(historyStatus->text(), QString("6/6 (stopped)"));
        delete module.scpWindow;
        module.scpWindow = nullptr;
    }

    void browsingAndSamplingReset()
    {
        Comms communication;
        QObject::disconnect(&communication, &Comms::dataWrite, nullptr, nullptr);
        QSignalSpy writes(&communication, &Comms::dataWrite);
        WidgetControlModule control;
        control.setStatus(ModuleStatus::STOP);
        ModuleDockWidget dock;
        Scope module;
        Commands commands;
        module.cmd = &commands;
        module.setComms(&communication);
        module.setModuleControlWidget(&control);
        module.setDockWidgetWindow(&dock);
        module.config->ADCresolution = 12;
        module.config->rangeMin = 0;
        module.config->rangeMax = 3300;
        module.config->numberOfChannels = 2;
        auto *topNavigation = module.getWidget()->findChild<WidgetButtons *>("scopeTopHistoryButtons");
        QVERIFY(topNavigation);
        auto *historyStatus = module.getWidget()->findChild<QLabel *>("scopeTopHistoryStatus");
        QVERIFY(historyStatus);
        QCOMPARE(historyStatus->text(), QString("0/0 (stopped)"));
        auto *previous = topNavigation->findChild<QPushButton *>("pushButton_1");
        auto *next = topNavigation->findChild<QPushButton *>("pushButton_2");
        QVERIFY(previous);
        QVERIFY(next);
        QCOMPARE(previous->text(), QString("<"));
        QCOMPARE(next->text(), QString(">"));
        QVERIFY(!previous->isEnabled());
        QVERIFY(!next->isEnabled());
        module.getWidget()->resize(900, 600);
        module.getWidget()->show();
        QApplication::processEvents();
        auto *signalSlider = module.getWidget()->findChild<QSlider *>("sliderSignal");
        QVERIFY(signalSlider);
        QVERIFY(previous->isVisible());
        QVERIFY(next->isVisible());
        QVERIFY(historyStatus->isVisible());
        QVERIFY(historyStatus->geometry().left() > signalSlider->geometry().right());
        QVERIFY(topNavigation->geometry().left() > historyStatus->geometry().right());
        QVERIFY(topNavigation->geometry().center().y() >= signalSlider->geometry().top());
        QVERIFY(topNavigation->geometry().center().y() <= signalSlider->geometry().bottom());
        auto *spec = static_cast<ScopeSpec *>(module.getSpecification());
        spec->memorySize = 40000;
        spec->maxADCChannels = 2;
        module.timeAndMemoryHandle->setMaxParams(40000, 2);
        module.scpWindow->setNumChannels(2);
        module.setAverageWindow(2);
        module.startModule();
        QCOMPARE(historyStatus->text(), QString("History: 0/0"));
        module.parseData(frame(1000));
        QCOMPARE(historyStatus->text(), QString("History: 1/1"));
        QVERIFY(!previous->isEnabled());
        QVERIFY(!next->isEnabled());
        module.parseData(frame(3000));
        QCOMPARE(module.history.size(), 2);
        QCOMPARE(historyStatus->text(), QString("History: 2/2"));
        QVERIFY(previous->isEnabled());
        QVERIFY(!next->isEnabled());
        QVERIFY(qAbs(module.scopeData[0][0].y() - 2000.0 / 4095 * 3.3) < 1e-12);
        auto *slider = module.getWidget()->findChild<QSlider *>("scopeHistorySlider");
        QVERIFY(slider);
        QTest::mouseClick(previous, Qt::LeftButton);
        QCOMPARE(slider->value(), 0);
        QVERIFY(module.browsingHistory);
        QVERIFY(!module.samplingActive);
        QCOMPARE(historyStatus->text(), QString("1/2 (stopped)"));
        QVERIFY(!previous->isEnabled());
        QVERIFY(next->isEnabled());
        QCOMPARE(module.scopeData, module.history.at(0).channels);
        const int pausedWrites = writes.size();
        module.parseData(frame(4000));
        QCOMPARE(writes.size(), pausedWrites);
        QCOMPARE(module.history.size(), 2);
        QCOMPARE(historyStatus->text(), QString("1/2 (stopped)"));
        auto *navigation = module.getWidget()->findChild<WidgetButtons *>("scopeHistoryButtons");
        QVERIFY(navigation);
        QTest::mouseClick(next, Qt::LeftButton);
        QCOMPARE(module.historyIndex, 1);
        QCOMPARE(slider->value(), 1);
        QCOMPARE(historyStatus->text(), QString("2/2 (stopped)"));
        QCOMPARE(module.scopeData, module.history.at(1).channels);
        QVERIFY(module.browsingHistory);
        QVERIFY(!module.samplingActive);
        QVERIFY(previous->isEnabled());
        QVERIFY(!next->isEnabled());
        QTest::mouseClick(next, Qt::LeftButton);
        QCOMPARE(module.historyIndex, 1);
        navigation->clicked(0);
        QCOMPARE(module.historyIndex, 0);
        QCOMPARE(historyStatus->text(), QString("1/2 (stopped)"));
        QVERIFY(!previous->isEnabled());
        QVERIFY(next->isEnabled());
        QTest::mouseClick(previous, Qt::LeftButton);
        QCOMPARE(module.historyIndex, 0);
        slider->setValue(1);
        QCOMPARE(historyStatus->text(), QString("2/2 (stopped)"));
        QVERIFY(previous->isEnabled());
        QVERIFY(!next->isEnabled());
        navigation->clicked(0);
        navigation->clicked(1);
        QCOMPARE(module.historyIndex, 1);
        navigation->clicked(2);
        QVERIFY(module.samplingActive);
        QVERIFY(!module.browsingHistory);
        QCOMPARE(historyStatus->text(), QString("History: 2/2"));
        QVERIFY(previous->isEnabled());
        QVERIFY(!next->isEnabled());
        QCOMPARE(module.history.averageCount(), 2);
        module.updateCustomSamplingFreq(2000);
        QCOMPARE(module.history.averageCount(), 0);
        module.parseData(frame(4000, 2000));
        QCOMPARE(module.history.averageCount(), 1);
        module.selectHistoryCapture(0);
        QCOMPARE(module.displayedSamplingRate, 1000);
        QCOMPARE(module.config->requestedSamplingRate, 2000);
        QCOMPARE(module.config->realSamplingRate, 2000);
        module.resumeLive();
        QCOMPARE(module.displayedSamplingRate, 2000);
        module.updatePretrigger(25);
        QCOMPARE(module.history.averageCount(), 0);
        module.parseData(frame(1000, 2000));
        module.updateMemoryCustomLength(200);
        QCOMPARE(module.history.averageCount(), 0);
        module.parseData(frame(1000, 2000));
        module.updateResolution(8);
        QCOMPARE(module.history.averageCount(), 0);
        module.parseData(frame(100, 2000, 8));
        module.updateChannelsEnable(1);
        QCOMPARE(module.history.averageCount(), 0);
        module.parseData(frame(100, 2000, 8, 1));
        module.updateTimebase(0.002f);
        QCOMPARE(module.history.averageCount(), 0);
        module.updateTriggerMode(ScopeTriggerMode::TRIG_SINGLE);
        module.parseData(frame(100, 2000, 8, 1));
        QVERIFY(!module.samplingActive);
        const int singleCaptureCount = module.history.size();
        QCOMPARE(historyStatus->text(), QString("%1/%1 (stopped)").arg(singleCaptureCount));
        module.parseData(frame(200, 2000, 8, 1));
        QCOMPARE(module.history.size(), singleCaptureCount);
        module.resumeLive();
        QVERIFY(module.samplingActive);
        QCOMPARE(historyStatus->text(), QString("History: %1/%1").arg(singleCaptureCount));
        QCOMPARE(module.config->triggerMode, ScopeTriggerMode::TRIG_SINGLE);
        module.parseData(frame(200, 2000, 8, 1));
        QCOMPARE(module.history.size(), singleCaptureCount + 1);
        QVERIFY(!module.samplingActive);
        QCOMPARE(historyStatus->text(), QString("%1/%1 (stopped)").arg(singleCaptureCount + 1));
        module.selectHistoryCapture(0);
        module.startModule();
        QVERIFY(!module.browsingHistory);
        QVERIFY(module.samplingActive);
        module.stopModule();
        delete module.scpWindow;
        module.scpWindow = nullptr;
    }

    void sessionOnlyLayoutAndQuietShutdown()
    {
        // QtCharts warned on deleting a never-shown chart that already used OpenGL series.
        QTest::failOnWarning(QRegularExpression("Unexpected nullptr parameter"));
        Comms communication;
        QObject::disconnect(&communication, &Comms::dataWrite, nullptr, nullptr);
        QSignalSpy writes(&communication, &Comms::dataWrite);
        WidgetControlModule control;
        control.setStatus(ModuleStatus::STOP);
        ModuleDockWidget dock;
        Commands commands;
        QPointer<QWidget> window;
        {
            Scope module;
            module.cmd = &commands;
            module.setComms(&communication);
            module.setModuleControlWidget(&control);
            module.setDockWidgetWindow(&dock);
            module.parseData("CFG_" + specification(true));
            window = module.getWidget();
            QVERIFY(window->findChild<widgetChart *>());
            for (auto *series : window->findChild<widgetChart *>()->getChart()->series())
                QVERIFY(!series->useOpenGL());

            static QStringList messages;
            messages.clear();
            const QtMessageHandler previous = qInstallMessageHandler(
                [](QtMsgType, const QMessageLogContext &, const QString &message) { messages.append(message); });
            QMap<QString, QByteArray> layout;
            module.saveGeometry(layout);
            module.restoreGeometry(layout);
            qInstallMessageHandler(previous);
            const QStringList warnings = messages.filter("WARNING");
            QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
            QVERIFY(layout.contains(module.getModuleName() + "TriggerMode"));
            writes.clear();
        }
        // A stopped scope must not send STOP again; at shutdown the port is already closed.
        QVERIFY(writes.isEmpty());
        delete window;
    }
};

QTEST_MAIN(ScopeTest)
#include "scope_test.moc"
