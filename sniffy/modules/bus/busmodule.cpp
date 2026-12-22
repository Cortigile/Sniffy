#include "busmodule.h"

#include "buscontroller.h"
#include "busspec.h"
#include "buswindow.h"
#include "communication/itransport.h"
#include "graphics/graphics.h"

using namespace BusWire;

BusModule::BusModule(QObject *parent)
    : AbstractModule(parent), m_controller(new BusController(this))
{
    comm = nullptr;
    cmd = nullptr;
    moduleName = QStringLiteral("Bus");
    moduleCommandPrefix = "BUS_";
    moduleIconURI = Graphics::getCommonPath() + "icon_bus.png";
    m_spec = new BusSpec(this);
    moduleSpecification = m_spec;
    m_window = new BusWindow(m_controller);
    m_controller->setSender([this](const QByteArray &frame) {
        if (comm)
            comm->write(frame);
    });
    m_controller->setResourceGate([this](quint8, const Owned &candidate) { return checkResources(candidate); });
    connect(m_controller, &BusController::accessChanged, this, &BusModule::onAccessChanged);
    connect(m_controller, &BusController::ownershipChanged, this, &BusModule::republish);
}

BusModule::~BusModule()
{
    delete m_window.data();
}

void BusModule::setResourceCheck(ResourceCheck check)
{
    m_resourceCheck = std::move(check);
}

void BusModule::setProbeAllowed(bool allowed, const QString &reason)
{
    m_probeAllowed = allowed;
    m_probeBlockedReason = reason;
}

void BusModule::transportClosed()
{
    m_controller->reset(tr("The board was disconnected."));
}

void BusModule::setComms(ITransport *communication)
{
    if (isAvailable())
        disableModule();
    comm = communication;
    m_controller->reset(tr("New connection."));
    if (!comm)
        return;
    if (!m_probeAllowed) {
        m_controller->setUnavailable(m_probeBlockedReason.isEmpty()
                                         ? tr("The Bus instrument is not available on this board.")
                                         : m_probeBlockedReason);
        return;
    }
    m_controller->probe();
}

void BusModule::parseData(QByteArray data)
{
    m_controller->handleFrame(data);
}

void BusModule::writeConfiguration() {}

void BusModule::parseConfiguration(QByteArray config)
{
    QString error;
    if (m_window && !m_window->restore(config, error)) {
        m_window->setStatus(error, 1);
        qWarning() << "Bus preferences:" << error;
    }
}

QByteArray BusModule::getConfiguration()
{
    return m_window ? m_window->serialize() : QByteArray();
}

QWidget *BusModule::getWidget()
{
    return m_window;
}

void BusModule::startModule()
{
    // Opening the instrument never drives pins; it only republishes sessions still held.
    republish();
    if (m_window && !m_controller->hasActiveSession())
        m_window->setStatus(tr("Choose a mode and press Initialize or Start listening. "
                               "No pin is driven before that."));
}

void BusModule::stopModule()
{
    // Closing the window releases both sessions; their pins stop counting as claimed right away.
    m_stopping = true;
    republish();
    m_controller->releaseAll();
    m_stopping = false;
}

QList<PinFunctionInfo> BusModule::pinFunctions(const Owned &owned) const
{
    QList<PinFunctionInfo> pins;
    const Capabilities &caps = m_controller->capabilities();
    for (const quint8 bus : {busI2c, busSpi})
        for (const Pin &pin : caps.ownedPins(bus, owned))
            pins.append({pin.gpio, busName(bus) + QLatin1Char(' ') + pin.role, QStringLiteral("bus")});
    return pins;
}

ResourceSet BusModule::resourceSet(const Owned &owned) const
{
    ResourceSet set;
    set.resources = int(owned.resources);
    set.gpioA = owned.gpio[0];
    set.gpioB = owned.gpio[1];
    set.gpioC = owned.gpio[2];
    set.gpioD = owned.gpio[3];
    for (const PinFunctionInfo &pin : pinFunctions(owned))
        set.pins.insert(pin.pin.trimmed().toUpper());
    return set;
}

QString BusModule::checkResources(const Owned &candidate)
{
    if (!isActive())
        return tr("Open the Bus instrument before claiming pins.");
    return m_resourceCheck ? m_resourceCheck(resourceSet(candidate)) : QString();
}

void BusModule::onAccessChanged()
{
    switch (m_controller->access()) {
    case BusController::Access::Ready: {
        if (m_window)
            m_window->applyCapabilities();
        const Capabilities &caps = m_controller->capabilities();
        QList<PinFunctionInfo> advertised;
        for (const quint8 bus : {busI2c, busSpi})
            for (const Pin &pin : caps.pins(bus))
                advertised.append({pin.gpio, busName(bus) + QLatin1Char(' ') + pin.role, QStringLiteral("bus")});
        const bool alreadyAvailable = isAvailable();
        setModuleConfigured();
        if (!alreadyAvailable)
            showModuleControl();
        showModulePinFunctions(moduleName, advertised);
        QStringList i2cModes, spiModes;
        for (const quint8 mode : {modeController, modeListener}) {
            if (caps.modeAvailable(busI2c, mode))
                i2cModes.append(modeName(mode));
            if (caps.modeAvailable(busSpi, mode))
                spiModes.append(modeName(mode));
        }
        QStringList speeds;
        for (quint32 speed : caps.i2c.speeds)
            speeds.append(QString::number(speed / 1000) + QStringLiteral(" kHz"));
        QStringList i2cPins, spiPins;
        for (const Pin &pin : caps.pins(busI2c))
            i2cPins.append(pin.role + QLatin1Char(' ') + (pin.label.isEmpty() ? pin.gpio : pin.label));
        for (const Pin &pin : caps.pins(busSpi))
            spiPins.append(pin.role + QLatin1Char(' ') + (pin.label.isEmpty() ? pin.gpio : pin.label));
        showModuleDescription(moduleName,
                              {tr("I2C"), tr("I2C pins"), tr("SPI"), tr("SPI pins"), tr("Notes")},
                              {i2cModes.join(QStringLiteral(", ")) + QStringLiteral(" (")
                                   + speeds.join(QStringLiteral(", ")) + QLatin1Char(')'),
                               i2cPins.join(QStringLiteral(", ")),
                               spiModes.join(QStringLiteral(", ")) + tr(" (modes 0..3, up to %1 CS)")
                                   .arg(caps.spi.csLabels.size()),
                               spiPins.join(QStringLiteral(", ")),
                               tr("3.3 V logic; I2C needs external pull-ups")});
        break;
    }
    case BusController::Access::Denied:
    case BusController::Access::Unsupported:
        if (isAvailable())
            disableModule();
        if (m_window)
            m_window->setStatus(m_controller->accessMessage(), 1);
        break;
    case BusController::Access::Unknown:
    case BusController::Access::Probing:
        break;
    }
}

void BusModule::republish()
{
    const Owned next = (!m_stopping && isActive()) ? m_controller->published() : Owned();
    if (next == m_published)
        return;
    // Release the old set while the specification still describes it, then claim the new one.
    if (!m_published.isEmpty())
        emit releaseConflictingModules(moduleName, m_spec->getResources());
    m_published = next;
    m_publishedPins = pinFunctions(next);
    m_spec->setPublished(next);
    notifyActivePinFunctionsChanged();
    if (!next.isEmpty())
        emit blockConflictingModules(moduleName, m_spec->getResources());
}
