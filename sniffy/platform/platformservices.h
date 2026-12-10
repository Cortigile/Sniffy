#ifndef PLATFORMSERVICES_H
#define PLATFORMSERVICES_H

#include <QString>

class QObject;
class ITransport;
class IFlasher;

// Per-platform factories. Exactly one implementation is compiled in:
// platform/native (desktop: QtSerialPort + ST-Link/libusb) or platform/web (WebAssembly:
// Web Serial + browser flashing backend).
namespace PlatformServices {

ITransport *createTransport(QObject *parent);
IFlasher *createFlasher();

// Tells the flasher backend which ST-Link belongs to the board that was just disconnected.
void setFlasherTargetHint(const QString &port, const QString &serialNumber);

}

#endif // PLATFORMSERVICES_H
