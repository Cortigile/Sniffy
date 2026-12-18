#ifndef SCOPESPEC_H
#define SCOPESPEC_H

#include <QObject>
#include "scopedefs.h"
#include "../abstractspecification.h"

struct ScopeInput {
    int selector;
    int gpio;
    QString name() const {
        return QStringLiteral("P%1%2").arg(QChar('A' + gpio / 16)).arg(gpio % 16);
    }
};

class ScopeSpec : public AbstractSpecification
{

public:
    explicit ScopeSpec(QObject *parent = nullptr);
    void parseSpecification(QByteArray spec);

    int maxSamplingRate12B;
    int maxSamplingRate8BInterleaved;
    int memorySize;
    int maxADCChannels = 0;
    int scanGroups = 0;
    int pairedRate12 = 0;
    int pairedRate8 = 0;
    QList<QList<ScopeInput>> extraInputs;
    void applyExtraPins(const QList<ScopeInput> &inputs, int enabledMask);
    QString channelPins[MAX_SCOPE_CHANNELS];
    qreal Vref;
    qreal VrefInt;
private:
    quint32 baseMasks[4] = {};
    bool parseExtension(QDataStream &stream);
};

#endif // SCOPESPEC_H
