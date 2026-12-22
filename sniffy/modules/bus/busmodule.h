#ifndef BUSMODULE_H
#define BUSMODULE_H

#include <QPointer>
#include <functional>

#include "buswire.h"
#include "modules/abstractmodule.h"
#include "modules/resourcemanager.h"

class BusController;
class BusSpec;
class BusWindow;

// Bus instrument: independent I2C and SPI sessions (controller or passive listener).
// Discovery is a binary probe, not the text CFG? request; the control only appears once the
// firmware's capability schema validated. Pins are published only while sessions own them.
class BusModule : public AbstractModule
{
    Q_OBJECT
public:
    using ResourceCheck = std::function<QString(const ResourceSet &candidate)>;

    explicit BusModule(QObject *parent = nullptr);
    ~BusModule() override;

    void setResourceCheck(ResourceCheck check);
    // Called by the mediator before setComms; unsupported targets are never probed.
    void setProbeAllowed(bool allowed, const QString &reason = QString());
    // Orderly disconnect: shutdown requests were already written; forget every session.
    void transportClosed();

    void setComms(ITransport *communication) override;
    void parseData(QByteArray data) override;
    void writeConfiguration() override;
    void parseConfiguration(QByteArray config) override;
    QByteArray getConfiguration() override;
    QWidget *getWidget() override;
    void startModule() override;
    void stopModule() override;

    BusController *controller() const { return m_controller; }
    QList<PinFunctionInfo> resourcePinFunctions() const override { return m_publishedPins; }

protected:
    QList<PinFunctionInfo> activePinFunctions() const override { return m_publishedPins; }

private:
    BusController *m_controller;
    QPointer<BusWindow> m_window;
    BusSpec *m_spec;
    ResourceCheck m_resourceCheck;
    bool m_probeAllowed = false;
    bool m_stopping = false;
    QString m_probeBlockedReason;
    BusWire::Owned m_published;
    QList<PinFunctionInfo> m_publishedPins;

    QList<PinFunctionInfo> pinFunctions(const BusWire::Owned &owned) const;
    ResourceSet resourceSet(const BusWire::Owned &owned) const;
    QString checkResources(const BusWire::Owned &candidate);
    void onAccessChanged();
    void republish();
};

#endif // BUSMODULE_H
