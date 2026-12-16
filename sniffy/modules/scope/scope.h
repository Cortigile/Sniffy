#ifndef SCOPE_H
#define SCOPE_H

#include <QObject>
#include <QDebug>
#include <QDataStream>
#include <QPointF>
#include <QList>
#include <QSettings>
#include <QTimer>

#include "timebaseandmemory.h"
#include "scopewindow.h"
#include "scopeconfig.h"
#include "scopespec.h"
#include "fftengine.h"
#include "capturehistory.h"


#include "communication/commands.h"
#include "communication/itransport.h"
#include "measurement.h"
#include "meascalculations.h"
#include "mathcalculations.h"

#include "../abstractmodule.h"

class Scope : public AbstractModule
{
    Q_OBJECT
    friend class ScopeTest;
public:
    explicit Scope(QObject *parent = nullptr);
    ~Scope() override; // custom to ensure orderly shutdown before QObject chain

    Q_DISABLE_COPY(Scope)

    QWidget* getWidget();
    ScopeConfig* getConfig() const { return config; }

public slots:
    void parseData(QByteArray data);
    void writeConfiguration();
    void parseConfiguration(QByteArray config);
    QByteArray getConfiguration();

    void startModule();
    void stopModule();

    void updateTimebase(float div);
    void updateCustomSamplingFreq(int freq);
    void updatePretrigger(float percentage);
    void updateTriggerLevel(float percentage);
    void updateTriggerMode(ScopeTriggerMode mode);
    void updateTriggerEdge(ScopeTriggerEdge edge);
    void updateTriggerChannel(int index);
    void updateMemoryPolicy(int memPolicyIndex);
    void updateMemoryCustomLength(int length);
    void updateResolution(int resolution);
    void updateChannelsEnable(int buttonStatus);
    void addMeasurement(Measurement *m);
    void updateMeasurement(QList<Measurement*> m);
    void updateMath(int errorPosition);
    void updateMathExpression(QString exp);
    void updateFFTConfig(int length, FFTWindow window, FFTType type, int channelIndex);
    void updateFFT();
    void clearMeasurement();
    void selectHistoryCapture(int index);
    void resumeLive();
    void setAverageWindow(int window);

private:
    // Raw pointers below are owned and deleted via QObject parent/child hierarchy
    // (they are constructed with 'this' or have their own internal lifetime). Adding
    // documentation here clarifies that manual delete is intentionally omitted.
    ScopeWindow *scpWindow = nullptr;        // QObject child
    ScopeConfig *config = nullptr;           // QObject child
    TimeBaseAndMemory *timeAndMemoryHandle = nullptr; // QObject child
    ScopeSpec *specification = nullptr;      // QObject child
    MeasCalculations *measCalc = nullptr;    // QObject child
    MathCalculations *mathCalc = nullptr;    // QObject child
    FFTengine *FFTCalc = nullptr;            // QObject child (thread)
    QVector<QVector<QPointF>> scopeData;     // value storage (was pointer)
    QString mathExpression;
    CaptureHistory history;
    int historyIndex = -1;
    bool browsingHistory = false;
    bool samplingActive = false;
    QByteArray inputMapping = "----";
    unsigned captureMask = 0;
    QTimer mappingTimeout;
    bool resumeAfterMapping = false;
    void applyMapping(const QByteArray &mapping, int enabled);
    void updatePinReservation(const QList<ScopeInput> &inputs, int enabled);
    int displayedSamplingRate = 0;
    void displayCapture(int index, bool averaged);
    void updateHistoryControls();
    void clearCaptures();
    void resetAverage();

    int FFTlength = 0;
    FFTWindow FFTwindow;
    FFTType FFTtype;
    int FFTChannelIndex = 0;

    QList<PinFunctionInfo> activePinFunctions() const override;

    void buildModuleDescription(ScopeSpec *spec);

    //private functions - writing into device only - no logic
    void stopSampling();
    void startSampling();
    void restartSampling();
    void setNumberOfChannels(int num);
    void setResolution(int res);
    void setTriggerChannel(int chan);
    void setTriggerMode(ScopeTriggerMode mode);
    void setTriggerEdge(ScopeTriggerEdge edge);
    void setSamplingFrequency(int samplingFreq);
    void setDataLength(int dataLength);

};

#endif // SCOPE_H
