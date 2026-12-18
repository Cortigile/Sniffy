#include "scopespec.h"
#include "modules/specutils.h"

#include <QDebug>
#include <QDataStream>
#include <QIODevice>
#include <QSet>

ScopeSpec::ScopeSpec(QObject *parent)
{
    Q_UNUSED(parent);
}

void ScopeSpec::parseSpecification(QByteArray spec){

    QDataStream stream(spec);
    scanGroups = 0;
    pairedRate12 = pairedRate8 = 0;
    extraInputs.clear();
    for (QString &pin : channelPins) pin.clear();

    int tmpVref;
    int tmpVrefInt;

    stream >> resources >> maxSamplingRate12B >> maxSamplingRate8BInterleaved ;
    stream >> memorySize>> maxADCChannels >> tmpVref >> tmpVrefInt;
    if (stream.status() != QDataStream::Ok || maxADCChannels < 1 || maxADCChannels > 4 ||
        memorySize <= 0 || stream.device()->bytesAvailable() < maxADCChannels * 4 + 16) {
        qWarning() << "Invalid oscilloscope base specification";
        maxADCChannels = 0;
        return;
    }

    Vref = tmpVref;
    VrefInt = tmpVrefInt;

    SpecParsing::readPins4(stream, maxADCChannels, [&](int i, const QString &pin){ channelPins[i] = pin; });

    for (auto &mask : baseMasks) stream >> mask;
    applyExtraPins({}, 0);
    if (!stream.atEnd() && !parseExtension(stream))
        qWarning() << "Invalid oscilloscope extension; extra inputs disabled";
}

bool ScopeSpec::parseExtension(QDataStream &stream)
{
    const QByteArray tag = stream.device()->read(4);
    quint8 length = 0, groups = 0;
    stream >> length;
    if (tag == "GRP1" && maxADCChannels == 4 && length == 2 && stream.atEnd()) {
        scanGroups = length;
        return true;
    }
    if (tag != "XCH1" || length != stream.device()->bytesAvailable() || length < 9 ||
        (length - 9) % 2 || maxADCChannels < 3) return false;
    int rate12 = 0, rate8 = 0;
    stream >> groups >> rate12 >> rate8;
    if (groups != maxADCChannels || rate12 <= 0 || rate8 <= 0) return false;
    QList<QList<ScopeInput>> routes(groups);
    QSet<int> seen;
    while (!stream.atEnd()) {
        quint8 route = 0, gpio = 0;
        stream >> route >> gpio;
        const int group = route >> 4;
        if (stream.status() != QDataStream::Ok || group >= groups || seen.contains(route) ||
            gpio >= 48 || (baseMasks[gpio / 16] & (1u << (gpio % 16)))) return false;
        seen.insert(route);
        routes[group].append({route & 15, gpio});
    }
    for (const auto &options : routes)
        if (options.isEmpty()) return false;
    pairedRate12 = rate12;
    pairedRate8 = rate8;
    extraInputs = routes;
    return true;
}

void ScopeSpec::applyExtraPins(const QList<ScopeInput> &inputs, int enabledMask)
{
    quint32 masks[] = {baseMasks[0], baseMasks[1], baseMasks[2], baseMasks[3]};
    for (int i = maxADCChannels; i < MAX_SCOPE_CHANNELS; ++i)
        channelPins[i].clear();
    for (int i = 0; i < inputs.size(); ++i) {
        const int channel = maxADCChannels + i;
        channelPins[channel] = inputs[i].name();
        if (enabledMask & (1 << channel))
            masks[inputs[i].gpio / 16] |= 1u << (inputs[i].gpio % 16);
    }
    setGpioMasks(masks[0], masks[1], masks[2], masks[3]);
}
