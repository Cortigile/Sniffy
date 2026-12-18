#include "scopeconfig.h"
#include <QDataStream>
#include <QIODevice>
#include <algorithm>

static constexpr quint32 scopeConfigV2 = 0x53435032; // SCP2

ScopeConfig::ScopeConfig(QObject *parent)
{
    Q_UNUSED(parent);
    std::fill_n(channelScale, TOTAL_SCOPE_TRACES, 1.f);
    std::fill_n(channelScaleIndex, TOTAL_SCOPE_TRACES, -1.f);
    std::fill_n(channelOffsetIndex, TOTAL_SCOPE_TRACES, -1.f);
}

void ScopeConfig::parse(QByteArray config)
{
    QDataStream stream(config);
    quint32 version = 0;
    stream >> version;
    const bool legacy = version != scopeConfigV2;
    if (legacy)
        stream.device()->seek(0);
    stream >> realSamplingRate;// = 1000;
    stream >> ADCresolution;// = 12;
    stream >> dataLength;// = 1200;
    stream >> rangeMin;// = 0; //mV
    stream >> rangeMax;// = 3300; //mv

    stream >> numberOfChannels;// = 1;
    stream >> triggerLevel;// = 32767; //16bit number
    stream >> pretrigger;// = 32767; //16bit number

    //parameters for GUI
    stream >> triggerLevelPercent;// = 50; //0-100% number
    stream >> pretriggerPercent;// = 50; //0-100% number
    stream >> memPolicy;
    stream >> requestedSamplingRate;// = 10000;

    //params common for both
    stream >> triggerMode;// = ScopeTriggerMode::TRIG_AUTO;
    stream >> triggerChannelIndex;// = 0;
    stream >> triggerEdge;// = ScopeTriggerEdge::EDGE_RISING;
    stream >> timeBase;// = 0.001;

    stream >> selectedChannelIndexVertical;

    const int traces = legacy ? 4 : TOTAL_SCOPE_TRACES;
    for (float *values : {channelScale, channelOffset, channelOffsetIndex, channelScaleIndex})
        for (int i = 0; i < traces; ++i)
            stream >> values[i];

    stream >> cursorChannelIndex;
    if (legacy) {
        if (selectedChannelIndexVertical == 4) selectedChannelIndexVertical = MATH_CHANNEL_INDEX;
        if (cursorChannelIndex == 4) cursorChannelIndex = MATH_CHANNEL_INDEX;
    }
    stream >> cursorsActiveIndex;
    stream >> FFTenabled;
    stream >> timeMin;// = -0.01;
    stream >> timeMax;// = 0.01;
    stream >> measCount;

    MeasurementType type;
    QString label;
    qint32 channelIndex;

    scopeMeasList.clear();
    for(int i = 0; i<measCount;i++){
        stream >> type;
        stream >> label;
        stream >> channelIndex;
        Measurement *m = new Measurement(type,channelIndex);
        m->setLabel(label);
        scopeMeasList.append(m);
    }
    isConfigurationLoaded = true;

   // qDebug() << "Cofig from scope is being parsed "+config;
}

QByteArray ScopeConfig::serialize()
{
    QByteArray data; // stack allocated avoids leak
    QDataStream stream(&data, QIODevice::WriteOnly);

    stream << scopeConfigV2;
    stream << realSamplingRate;// = 1000;
    stream << ADCresolution;// = 12;
    stream << dataLength;// = 1200;
    stream << rangeMin;// = 0; //mV
    stream << rangeMax;// = 3300; //mv

    stream << numberOfChannels;// = 1;
    stream << triggerLevel;// = 32767; //16bit number
    stream << pretrigger;// = 32767; //16bit number

    //parameters for GUI
    stream << triggerLevelPercent;// = 50; //0-100% number
    stream << pretriggerPercent;// = 50; //0-100% number
    stream << memPolicy;
    stream << requestedSamplingRate;// = 10000;

    //params common for both
    stream << triggerMode;// = ScopeTriggerMode::TRIG_AUTO;
    stream << triggerChannelIndex;// = 0;
    stream << triggerEdge;// = ScopeTriggerEdge::EDGE_RISING;
    stream << timeBase;// = 0.001;

    stream << selectedChannelIndexVertical;

    for (const float *values : {channelScale, channelOffset, channelOffsetIndex, channelScaleIndex})
        for (int i = 0; i < TOTAL_SCOPE_TRACES; ++i)
            stream << values[i];

    stream << cursorChannelIndex;
    stream << cursorsActiveIndex;
    stream << FFTenabled;
    stream << timeMin;// = -0.01;
    stream << timeMax;// = 0.01;
    stream << measCount;
    for(int i = 0; i<measCount;i++){
        stream << scopeMeasList[i]->getType();
        stream << scopeMeasList[i]->getLabel();
        stream << scopeMeasList[i]->getChannelIndex();
    }


 //   qDebug() << "Cofig from scope is being serialized "+data;
     return data;

}


