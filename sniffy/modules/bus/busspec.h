#ifndef BUSSPEC_H
#define BUSSPEC_H

#include "modules/abstractspecification.h"
#include "buswire.h"

// The Bus module has no text CFG_ specification. Its resources and GPIO masks are the
// union of the pins the sessions currently own or have reserved, never the advertised set.
class BusSpec : public AbstractSpecification
{
public:
    explicit BusSpec(QObject *parent = nullptr) : AbstractSpecification(parent) {}

    void parseSpecification(QByteArray) override {}

    void setPublished(const BusWire::Owned &owned)
    {
        resources = int(owned.resources);
        setGpioMasks(owned.gpio[0], owned.gpio[1], owned.gpio[2], owned.gpio[3]);
        isSpecificationLoaded = true;
    }
};

#endif // BUSSPEC_H
