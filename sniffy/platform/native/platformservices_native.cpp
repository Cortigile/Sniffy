#include "platform/platformservices.h"

#include "communication/comms.h"
#include "flasher/stlinkconnector.h"
#include "flasher/stlinkflasher.h"

namespace PlatformServices {

ITransport *createTransport(QObject *parent)
{
    return new Comms(parent);
}

IFlasher *createFlasher()
{
    return new StLinkFlasher();
}

void setFlasherTargetHint(const QString &port, const QString &serialNumber)
{
    StLinkConnector::setPreferredPortHint(port, serialNumber);
}

}
