#include "platform/platformservices.h"

#include "webtransport.h"
#include "webusbflasher.h"

namespace PlatformServices {

ITransport *createTransport(QObject *parent)
{
    return new WebTransport(parent);
}

IFlasher *createFlasher()
{
    return new WebUsbFlasher();
}

void setFlasherTargetHint(const QString &, const QString &)
{
}

}
