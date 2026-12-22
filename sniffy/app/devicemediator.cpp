#include "devicemediator.h"
#include "platform/platformservices.h"
#include "modules/resourcemanager.h"
#include <QTimer>
#include <QThread>
#include <QStandardPaths>
#include <QtEndian>
#include <utility>
#include "auth/authenticator.h"
#include "firmware/firmwarecompatibility.h"

namespace {

// The firmware answers a rejected token with ERR_ + a big-endian uint32 code (LEO_cube Common/Protocol/errors.h)
// and keeps the board in demo mode.
QString tokenRejectionMessage(const QByteArray &payload)
{
    if (payload.size() < 4) {
        return DeviceMediator::tr("License check failed on the device (firmware error %1), running in demo mode.")
            .arg(QString::fromLatin1(payload.toHex()));
    }
    const quint32 code = qFromBigEndian<quint32>(payload.constData());
    switch (code) {
    case 0xF003: // COMMS_INVALID_TOKEN
        return DeviceMediator::tr("License token rejected by the device (expired or issued for another account), "
                                  "running in demo mode. Log in again to refresh it.");
    case 0xF010: // SECURITY_ISSUE_TOKEN_DATE
    case 0xF011: // SECURITY_ISSUE_TIME
        return DeviceMediator::tr("License token rejected by the device (date/time check failed), running in demo mode. "
                                  "Check your computer's date and time, then reconnect.");
    case 0xF012: // SECURITY_ISSUE_UID
        return DeviceMediator::tr("This firmware is licensed for a different board (MCU UID mismatch), running in demo mode. "
                                  "Reinstall it for this board in Settings > Firmware > Install / Flash.");
    case 0xF013: // SECURITY_ISSUE_HASH
        return DeviceMediator::tr("License token signature rejected by the device, running in demo mode. "
                                  "Log in again to refresh it.");
    case 0xF014: // SECURITY_ISSUE_FLASH
        return DeviceMediator::tr("Firmware integrity check failed, running in demo mode. "
                                  "Reinstall it in Settings > Firmware > Install / Flash.");
    default:
        return DeviceMediator::tr("License check failed on the device (firmware error 0x%1), running in demo mode.")
            .arg(QString::number(code, 16).toUpper().rightJustified(4, QLatin1Char('0')));
    }
}

} // namespace

DeviceMediator::DeviceMediator(Authenticator *auth, QObject *parent, ITransport *transport)
    : QObject(parent), authenticator(auth)
{
    communication = transport ? transport : PlatformServices::createTransport(this);
    if (transport) transport->setParent(this);

    connect(communication, SIGNAL(devicesScaned(QList<DeviceDescriptor>)), this, SLOT(newDeviceList(QList<DeviceDescriptor>)), Qt::QueuedConnection);
    connect(communication, &ITransport::connectionOpened, this, &DeviceMediator::onConnectionOpened);
    connect(communication, &ITransport::connectionClosed, this, &DeviceMediator::onConnectionClosed, Qt::QueuedConnection);
    modules = createModulesList();

    connect(device, &Device::ScanDevices, this, &DeviceMediator::ScanDevices);
    connect(device, &Device::openDevice, this, &DeviceMediator::openDevice);
    connect(device, &Device::closeDevice, this, &DeviceMediator::close);
    connect(device, &Device::deviceSpecificationReady, this, &DeviceMediator::onDeviceSpecificationReady);

    tokenAckTimer = new QTimer(this);
    tokenAckTimer->setSingleShot(true);
    tokenAckTimer->setInterval(3000); // 3 seconds should be more than enough for flash operations
    connect(tokenAckTimer, &QTimer::timeout, this, &DeviceMediator::onTokenAckTimeout);

    deviceSpecificationTimer = new QTimer(this);
    deviceSpecificationTimer->setSingleShot(true);
    deviceSpecificationTimer->setInterval(3000);
    connect(deviceSpecificationTimer, &QTimer::timeout, this, &DeviceMediator::onDeviceSpecificationTimeout);

    renewalWaitTimer = new QTimer(this);
    renewalWaitTimer->setSingleShot(true);
    renewalWaitTimer->setTimerType(Qt::PreciseTimer);
    renewalWaitTimer->setInterval(2000);
    connect(renewalWaitTimer, &QTimer::timeout, this, &DeviceMediator::onRenewalDeadline);
    connect(authenticator, &Authenticator::authenticationSucceeded, this, &DeviceMediator::onAuthenticationSucceeded);
    connect(authenticator, &Authenticator::authenticationFailed, this, &DeviceMediator::onAuthenticationFailed);

    // initialize ResourceManager aggregates
    resourceManager.reset();
}

DeviceMediator::~DeviceMediator()
{
    // Modules (Scope, etc.) call comm->write() from their destructors, so they must be
    // torn down before communication - QObject child destruction order isn't guaranteed.
    // They can also emit resource signals while stopping; detach them first so no callback
    // iterates a partially destroyed module list.
    const QList<QSharedPointer<AbstractModule>> doomed = std::exchange(modules, {});
    for (const QSharedPointer<AbstractModule> &module : doomed)
        module->disconnect(this);
}

QList<QSharedPointer<AbstractModule>> DeviceMediator::createModulesList()
{
    QList<QSharedPointer<AbstractModule>> tmpModules;
    tmpModules.append(QSharedPointer<AbstractModule>(device = new Device(this)));
    auto *scope = new Scope(this);
    static_cast<ScopeWindow *>(scope->getWidget())->pinConflict = [this, scope](const ScopeInput &input) {
        ResourceSet candidate;
        candidate.pins.insert(input.name());
        const int gpio = input.gpio;
        const quint32 bit = 1u << (gpio % 16);
        if (gpio < 16) candidate.gpioA = bit;
        else if (gpio < 32) candidate.gpioB = bit;
        else candidate.gpioC = bit;
        for (const auto &other : modules)
            if (other.data() != scope && other->isActive() &&
                ResourceSet::collide(candidate, ResourceSet::fromModule(other)))
                return tr("Selected input conflicts with %1. Choose another pin.").arg(other->getModuleName());
        return QString{};
    };
    tmpModules.append(QSharedPointer<AbstractModule>(scope));
    tmpModules.append(QSharedPointer<AbstractModule>(new Counter(this)));
    tmpModules.append(QSharedPointer<AbstractModule>(new Voltmeter(this)));
    tmpModules.append(QSharedPointer<AbstractModule>(new SyncPwm(this)));
    auto *generator = new ArbGenerator(this);
    tmpModules.append(QSharedPointer<AbstractModule>(generator));
    tmpModules.append(QSharedPointer<AbstractModule>(new ArbGenerator(this, true)));
    tmpModules.append(QSharedPointer<AbstractModule>(new PatternGenerator(this)));
    tmpModules.append(QSharedPointer<AbstractModule>(new VoltageSource(this)));
    frequencyAnalysis = new FrequencyAnalysisModule(scope, generator, this);
    tmpModules.append(QSharedPointer<AbstractModule>(frequencyAnalysis));
    frequencyAnalysis->setResourceCheck([this](const ResourceSet &candidate) {
        for (const auto &other : modules) {
            if (other.data() != frequencyAnalysis && other->isActive()
                && ResourceSet::collide(candidate, ResourceSet::fromModule(other))) {
                return tr("Selected ADC pins conflict with %1. Stop that module or choose different pins.")
                    .arg(other->getModuleName());
            }
        }
        return QString{};
    });
    busModule = new BusModule(this);
    tmpModules.append(QSharedPointer<AbstractModule>(busModule));
    busModule->setResourceCheck([this](const ResourceSet &candidate) {
        for (const auto &other : modules) {
            if (other.data() != busModule && other->isActive()
                && ResourceSet::collide(candidate, ResourceSet::fromModule(other))) {
                return tr("Bus pins or peripherals conflict with %1. Stop that module or choose a different setup.")
                    .arg(other->getModuleName());
            }
        }
        return QString{};
    });
    //   tmpModules.append(QSharedPointer<AbstractModule> (new TemplateModule(this)));

    for (const QSharedPointer<AbstractModule> &mod : tmpModules)
    {
        connect(mod.data(), &AbstractModule::blockConflictingModules, this, &DeviceMediator::blockConflictingModulesCallback);
        connect(mod.data(), &AbstractModule::releaseConflictingModules, this, &DeviceMediator::releaseConflictingModulesCallback);
        connect(mod.data(), &AbstractModule::moduleDescription, device, &Device::addModuleDescription);
        connect(mod.data(), &AbstractModule::modulePinFunctions, device, &Device::registerModulePinFunctions);
        connect(mod.data(), &AbstractModule::moduleActivePinFunctionsChanged, device, &Device::setModuleActivePinFunctions);
    }

    return tmpModules;
}

QList<QSharedPointer<AbstractModule>> DeviceMediator::getModulesList()
{
    return modules;
}

void DeviceMediator::ScanDevices()
{
    if (firmwareOperationPending) return;
    hasFirmwareTarget = false;
    reconnectFirmwareTarget = false;
    // Explicit Scan button press: never auto-connect.
    // The user wants to see the list and choose. Auto-connect is only
    // for the initial background scan at startup (default true).
    autoConnectOnSingleDevice = false;
    communication->scanForDevices();
}

void DeviceMediator::newDeviceList(QList<DeviceDescriptor> deviceList)
{
    // Ignore scan results while a device is connected (or mid-auth handshake).
    if (isConnected || waitingForTokenAck || pendingReconnectRequest != 0 || firmwareOperationPending)
        return;

    this->deviceList = deviceList;
    if (reconnectFirmwareTarget && hasFirmwareTarget) {
        device->updateGUIDeviceList(deviceList, false);
        for (int index = 0; index < deviceList.size(); ++index) {
            const DeviceDescriptor &candidate = deviceList.at(index);
            const bool matchesTarget = firmwareTargetSerial.isEmpty()
                ? candidate.port == firmwareTarget.port
                : communication->serialNumberForPort(candidate.port).compare(firmwareTargetSerial, Qt::CaseInsensitive) == 0;
            if (matchesTarget && candidate.connType == firmwareTarget.connType) {
                reconnectFirmwareTarget = false;
                device->connectDevice(index);
                return;
            }
        }
        communication->close();
        return;
    }
    device->updateGUIDeviceList(deviceList, autoConnectOnSingleDevice);
}

void DeviceMediator::openDevice(int deviceIndex)
{
    if (firmwareOperationPending) return;
    hasFirmwareTarget = false;
    reconnectFirmwareTarget = false;
    pendingReconnectRequest = 0;
    // Remember which index is currently opened so we can reopen after login
    currentDeviceIndex = deviceIndex;
    communication->open(deviceList.at(deviceIndex));
}

void DeviceMediator::onConnectionOpened(bool success)
{
    const quint64 generation = ++connectionGeneration;
    renewalWaitTimer->stop();
    waitingForRenewal = false;
    firstTokenChosen = false;
    pendingGrantApplication = false;
    sentTier = CustomSettings::LicenseTier::Unknown;
    authenticator->setConnectedDevice(QString(), QString(), generation);
    waitingForDeviceSpecification = false;
    waitingForAuthRecovery = false;
    waitingForTokenAck = false;
    remainingModulesWired = false;
    deviceSpecificationTimer->stop();
    tokenAckTimer->stop();
    isConnected = success;
    isDemoMode = true;
    isDemoFirmware = false;
    authenticator->setDemoMode(true);
    if (!isConnected)
    {
        device->errorHandler("Device cannot be opened");
        qDebug() << "ERROR wait for comm to be opened";
        return;
    }

    connect(communication, &ITransport::newData, this, &DeviceMediator::parseData);
    connect(communication, &ITransport::communicationError, this, &DeviceMediator::handleError);

    pendingDevName = deviceList.at(currentDeviceIndex).deviceName;
    pendingDeviceIndex = currentDeviceIndex;

    // Clear previous right-side specifications before we start receiving CFG_/ACK_ again
    device->clearAllModuleDescriptions();

    // Immediately request MCU reset so it starts in known state.
    // USB-CDC re-enumeration takes ~100ms, give it 150ms total.
    communication->write(Commands::RESET_DEVICE+";");

    QTimer::singleShot(150, this, [this, generation]() {
        if (isConnected && connectionGeneration == generation) {
            requestDeviceSpecification();
        }
    });
}

void DeviceMediator::requestDeviceSpecification()
{
    waitingForDeviceSpecification = true;
    deviceSpecificationTimer->start();
    device->setComms(communication);
}

void DeviceMediator::beginTokenAuthentication()
{
    renewalWaitTimer->stop();
    waitingForRenewal = false;
    firstTokenChosen = true;
    tokenAccount = CustomSettings::getUserEmail();
    sentTier = CustomSettings::LicenseTier::Demo;
    if (tokenAccount.isEmpty() || tokenAccount == "Unknown user" || !CustomSettings::hasValidLogin()) {
        finalizeDeviceOpen(pendingDeviceIndex, pendingDevName);
        return;
    }

    sentTier = CustomSettings::getTokenTier();
    QByteArray token = CustomSettings::getLoginToken();
    if (token.size() == 384) {
        token = QByteArray::fromHex(token);
    }

    waitingForTokenAck = true;
    tokenAckTimer->start();
    communication->write("SYST:MAIL:" + CustomSettings::getUserEmail().toUtf8() + ";");
    communication->write("SYST:TIME:" + QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss").toUtf8() + ";");
    communication->write("TKN_:DATA:" + token + ";");
    qDebug() << "[Auth] Protocol accepted, token sent; waiting for FW ACK before loading modules";
}

void DeviceMediator::reopenDeviceAfterLogin()
{
    // Only reopen if a device was actually connected before this login attempt.
    // Otherwise there's nothing to reconnect - trying to open a stale/absent
    // device just spams "wait for serport to be opened" and fails.
    // Demo firmware has no token to apply, so a login change never needs a reconnect.
    if (!isConnected || isDemoFirmware || currentDeviceIndex < 0 || deviceList.isEmpty()) return;

    const QString account = CustomSettings::getUserEmail();
    const QString mcu = device->getMcuId();
    autoConnectOnSingleDevice = false;
    pendingReconnectRequest = shutdownConnection(false);
    if (CustomSettings::hasValidLogin() && !account.isEmpty()) {
        grantReopenAccount = account;
        grantReopenMcu = mcu;
    }
    ShowDeviceModule();
}

void DeviceMediator::onConnectionClosed(quint64 requestId)
{
    if (firmwareOperationPending && pendingFirmwareCloseRequest == requestId) {
        pendingFirmwareCloseRequest = 0;
        emit firmwareOperationReady();
        return;
    }
    if (pendingReconnectRequest == 0 || pendingReconnectRequest != requestId) {
        return;
    }
    pendingReconnectRequest = 0;
    if (!isConnected && currentDeviceIndex >= 0 && currentDeviceIndex < deviceList.size()) {
        device->connectDevice(currentDeviceIndex);
    }
}

void DeviceMediator::prepareFirmwareOperation()
{
    if (firmwareOperationPending) return;
    firmwareOperationPending = true;
    reconnectFirmwareTarget = false;
    if (isConnected && currentDeviceIndex >= 0 && currentDeviceIndex < deviceList.size()) {
        firmwareTarget = deviceList.at(currentDeviceIndex);
        firmwareTargetSerial = communication->serialNumberForPort(firmwareTarget.port);
        hasFirmwareTarget = true;
    }
    PlatformServices::setFlasherTargetHint(hasFirmwareTarget ? firmwareTarget.port : QString(),
                                           hasFirmwareTarget ? firmwareTargetSerial : QString());
    device->disconnectDevice();
    pendingFirmwareCloseRequest = communication->close(false);
}

void DeviceMediator::finishFirmwareOperation(bool success, bool flashed)
{
    if (!firmwareOperationPending) return;
    firmwareOperationPending = false;
    pendingFirmwareCloseRequest = 0;
    if (success && !flashed && hasFirmwareTarget) {
        for (int index = deviceList.size() - 1; index >= 0; --index) {
            if (deviceList.at(index).port == firmwareTarget.port && deviceList.at(index).connType == firmwareTarget.connType) {
                deviceList.removeAt(index);
            }
        }
    }
    currentDeviceIndex = -1;
    device->updateGUIDeviceList(deviceList, false);
    autoConnectOnSingleDevice = success && flashed;
    reconnectFirmwareTarget = success && flashed && hasFirmwareTarget;
    communication->close();
}

void DeviceMediator::disableModules()
{
    for (const QSharedPointer<AbstractModule> &mod : modules)
    {
        mod->disableModule();
    }
}

void DeviceMediator::closeModules()
{
    for (const QSharedPointer<AbstractModule> &mod : modules)
    {
        mod->closeModule();
    }
}


quint64 DeviceMediator::shutdownConnection(bool restartScanner)
{
    pendingReconnectRequest = 0;
    ++connectionGeneration;
    renewalWaitTimer->stop();
    waitingForRenewal = false;
    firstTokenChosen = false;
    isDemoFirmware = false;
    pendingGrantApplication = false;
    grantReopenAccount.clear();
    grantReopenMcu.clear();
    authenticator->setConnectedDevice(QString(), QString(), connectionGeneration);
    waitingForDeviceSpecification = false;
    waitingForAuthRecovery = false;
    deviceSpecificationTimer->stop();
    waitingForTokenAck = false;
    tokenAckTimer->stop();

    disconnect(communication, &ITransport::newData, this, &DeviceMediator::parseData);
    disconnect(communication, &ITransport::communicationError, this, &DeviceMediator::handleError);
    return disconnectDevice(restartScanner);
}

quint64 DeviceMediator::disconnectDevice(bool restartScanner)
{
    if (isConnected)
    {
        emit saveLayoutUponExit();
        disableModules();
        const quint64 requestId = communication->close(restartScanner);
        busModule->transportClosed();
        isConnected = false;
        return requestId;
    }
    return 0;
}

void DeviceMediator::blockConflictingModulesCallback(QString moduleName, int resources)
{
    // Find the module that is starting
    QSharedPointer<AbstractModule> starter;
    for (const QSharedPointer<AbstractModule> &m : modules) {
        if (m->getModuleName() == moduleName) {
            starter = m;
            break;
        }
    }
    // Prepare aggregate set including the starter's masks
    ResourceSet starterSet = ResourceSet::fromModule(starter, resources);
    for (const QSharedPointer<AbstractModule> &mod : modules) {
        if (mod->getModuleName() == moduleName)
            continue;
        ResourceSet set = ResourceSet::fromModule(mod);
        bool lock = ResourceSet::collide(set, starterSet);
        if (lock)
            mod->setModuleStatus(ModuleStatus::LOCKED);
    }
    resourceManager.reserve(starterSet);
}

void DeviceMediator::releaseConflictingModulesCallback(QString moduleName, int resources)
{
    // release masks of the stopping module
    for (const QSharedPointer<AbstractModule> &m : modules) {
        if (m->getModuleName() == moduleName) {
            ResourceSet set = ResourceSet::fromModule(m, resources);
            resourceManager.release(set);
            break;
        }
    }
    // Check all other modules if they can be unlocked now
    for (const QSharedPointer<AbstractModule> &mod : modules) {
        // Skip the module that is being released
        if (mod->getModuleName() == moduleName)
            continue;
        if (mod->getModuleStatus() == ModuleStatus::LOCKED) {
            ResourceSet reservedNow = resourceManager.reserved();
            ResourceSet modSet = ResourceSet::fromModule(mod, mod->getResources());
            const bool stillConflicts = ResourceSet::collide(modSet, reservedNow);
            if (!stillConflicts) {
                // Transition back to STOP to indicate "unlocked"; previous code used STOP for unlock state
                mod->setModuleStatus(ModuleStatus::STOP);
            }
        }
    }
}

void DeviceMediator::close()
{
    if (!firmwareOperationPending) hasFirmwareTarget = false;
    reconnectFirmwareTarget = false;
    // Suppress auto-connect after manual disconnect so the background scanner
    // doesn't immediately reconnect to the device the user just left.
    autoConnectOnSingleDevice = false;

    shutdownConnection(!firmwareOperationPending);
    ShowDeviceModule();
}

void DeviceMediator::closeApp()
{
    shutdownConnection(true);

}

void DeviceMediator::handleError(QByteArray error)
{
    frequencyAnalysis->instrumentError(QString::fromUtf8(error));
    device->errorHandler(error);
}

void DeviceMediator::parseData(QByteArray data)
{
    bool isDataPassed = false;
    QByteArray dataHeader = data.left(4);
    QByteArray dataToPass = data.right(data.length() - 4);

    // Bus frames are binary and carry their own correlation; the module decides what is stale.
    if (dataHeader == busModule->getCommandPrefix()) {
        busModule->parseData(dataToPass);
        return;
    }

    if (dataHeader == Commands::SCOPE
        && (dataToPass.left(4) == "INP_"
            || (dataToPass.left(4) == "NACK" && frequencyAnalysis->isDiscoveringInputs()))) {
        for (const auto &module : modules) {
            if (auto *voltmeter = qobject_cast<Voltmeter *>(module.data()))
                voltmeter->parseData(dataToPass);
        }
        frequencyAnalysis->parseInstrumentData(dataHeader, dataToPass);
        if (frequencyAnalysis->isAvailable() && !frequencyAnalysis->isActive()
            && resourceManager.conflicts(ResourceSet::fromModule(frequencyAnalysis))) {
            frequencyAnalysis->setModuleStatus(ModuleStatus::LOCKED);
        }
        return;
    }

    // The host-side analyzer owns these instruments while its resources are reserved.
    if (frequencyAnalysis->isActive()
        && (dataHeader == Commands::SCOPE || dataHeader == Commands::SIGNAL_GENERATOR)
        && dataToPass.left(4) != Commands::CONFIG) {
        frequencyAnalysis->parseInstrumentData(dataHeader, dataToPass);
        return;
    }

    // A module that was just stopped can still receive a frame the firmware sent before STOP.
    bool belongsToInactiveModule = false;
    for (const QSharedPointer<AbstractModule> &module : modules)
    {
        if (dataHeader == module->getCommandPrefix() && (module->isActive() || dataToPass.left(4) == Commands::CONFIG || dataToPass.left(4) == Commands::ACK || dataToPass.left(4) == Commands::INACTIVE))
        {
            module->parseData(dataToPass);
            isDataPassed = true;
            if(dataToPass.left(4) == Commands::INACTIVE){
                qDebug() << "Module" << module->getModuleName() << "is inactive.";
                module->closeModule();
            }
            if(dataToPass.left(4) == Commands::CONFIG){
                module->setModuleConfigured();
                frequencyAnalysis->refreshAvailability();
                if (frequencyAnalysis->isAvailable() && !frequencyAnalysis->isActive()
                    && resourceManager.conflicts(ResourceSet::fromModule(frequencyAnalysis))) {
                    frequencyAnalysis->setModuleStatus(ModuleStatus::LOCKED);
                }
            }
        }
        else if (dataHeader == module->getCommandPrefix())
        {
            belongsToInactiveModule = true;
        }
    }
    if(dataHeader == Commands::TOKEN && dataToPass.left(4) == Commands::ACK){
        isDataPassed = true;
        if (!isConnected || (!waitingForTokenAck && !waitingForAuthRecovery)) {
            return;
        }
        if (dataToPass.contains("DEMO")) {
            emit popupMessageRequested("Running in demo mode");
            isDemoMode = true;
            authenticator->setDemoMode(true);
        } else {
            isDemoMode = false;
            authenticator->setDemoMode(false);
        }

        // Deterministic auth: FW has finished all flash operations and verified
        // the token. NOW it's safe to wire modules — they will get correct
        // auth-required responses instead of IACT.
        if (waitingForTokenAck) {
            waitingForTokenAck = false;
            tokenAckTimer->stop();
            qDebug() << "[Auth] FW ACK received, proceeding to load modules (demo=" << isDemoMode << ")";
            finalizeDeviceOpen(pendingDeviceIndex, pendingDevName);
        }
    }
    if(dataHeader == Commands::ERROR){
        frequencyAnalysis->instrumentError(
            QStringLiteral("Firmware error: %1").arg(QString::fromLatin1(dataToPass.toHex())));
        qDebug() << "ERROR " << dataToPass.toHex();
        //emit popupMessageRequested("Device Error: " + QString::fromUtf8(dataToPass.toHex()));
        isDataPassed = true;

        if (waitingForTokenAck) {
            waitingForTokenAck = false;
            tokenAckTimer->stop();
            emit popupMessageRequested(tokenRejectionMessage(dataToPass));
            waitingForAuthRecovery = true;
            requestDeviceSpecification();
        } else if (waitingForDeviceSpecification && !waitingForAuthRecovery) {
            failDeviceOpen(QStringLiteral("Device setup failed (firmware error %1). Please reconnect the device.")
                               .arg(QString::fromLatin1(dataToPass.toHex())));
        }
    }
    if(dataHeader == Commands::DEBUG){
        qDebug() << "DEVICE DEBUG " << dataToPass;
        isDataPassed = true;
    }
    if (!isDataPassed && !belongsToInactiveModule)
    {
        if (data.length() < 30)
        {
            qDebug() << "ERROR: this data was not passed to any module" << data;
        }
        else
        {
            qDebug() << "ERROR: this data was not passed to any module" << data.left(15) << " ... " << data.right(10);
        }       
    }
}

void DeviceMediator::finalizeDeviceOpen(int deviceIndex, QString devName)
{
    if (!isConnected || remainingModulesWired) {
        return;
    }
    const quint64 generation = connectionGeneration;
    // Check for session file before setting comms, so layout can be loaded
    // and modules can access JSON data when they show their controls
    if (devName.isEmpty())
    {
        CustomSettings::setNoSessionfound();
    }
    else
    {
        QString sessionFile = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/sessions/" + devName + ".json";
        QFile file(sessionFile);
        if (file.exists())
        {
            CustomSettings::askForSessionRestore(devName, qobject_cast<QWidget*>(this->parent()));
        }
        else
        {
            CustomSettings::setNoSessionfound();
        }
    }

    if (!isConnected || connectionGeneration != generation) {
        return;
    }

    // Emit loadLayoutUponOpen BEFORE setComms so MainWindow can load the session
    // data (pendingSessionData) before modules start showing their controls
    if (CustomSettings::isSessionRestoreRequest() && deviceIndex >= 0 && deviceIndex < deviceList.size()) {
        emit loadLayoutUponOpen(deviceList.at(deviceIndex).deviceName);
    } else {
        // No session to restore, load default layout instead
        emit loadLayoutUponOpen("layoutOnly");
    }

    if (!isConnected || connectionGeneration != generation) {
        return;
    }
    wireRemainingModules();
    applyPendingGrant();
}

void DeviceMediator::wireRemainingModules()
{
    if (remainingModulesWired) {
        return;
    }

    remainingModulesWired = true;
    if (const auto *spec = device->getDeviceSpec())
        frequencyAnalysis->setTransferRate(!spec->useUsb && spec->uartSpeed > 0
                                              ? spec->uartSpeed / 10.0 : 0);
    const auto *spec = device->getDeviceSpec();
    const QString mcu = spec ? spec->MCU : QString();
    busModule->setProbeAllowed(spec && spec->hasBusProtocol && !spec->isDemoFirmware
                                   && spec->IsProtocolCompatible && !spec->FW_Version.isEmpty()
                                   && mcu.compare(QStringLiteral("STM32G474RE"), Qt::CaseInsensitive) == 0,
                               tr("Bus requires compatible licensed G474RE firmware (connected: %1).")
                                   .arg(mcu.isEmpty() ? tr("this board") : mcu));
    for (int index = 1; index < modules.size(); ++index)
    {
        modules.at(index)->setComms(communication);
    }
}

void DeviceMediator::ShowDeviceModule()
{
    device->showModuleWindow();
    device->showModuleControl();
    device->setModuleStatus(ModuleStatus::PLAY);
    device->hideModuleStatus();
}

bool DeviceMediator::getIsConnected() const
{
    return isConnected;
}

bool DeviceMediator::getIsDemoMode() const
{
    return isDemoMode;
}

bool DeviceMediator::getIsDemoFirmware() const
{
    return isDemoFirmware;
}

QString DeviceMediator::getDeviceName()
{
    return device->getName();
}

QString DeviceMediator::getMcuId()
{
    return device->getMcuId();
}

ResourceSet DeviceMediator::getResourcesInUse() const
{
    return resourceManager.reserved();
}

void DeviceMediator::setResourcesInUse(ResourceSet resources)
{
    resourceManager.reserve(resources);
}

void DeviceMediator::onTokenAckTimeout()
{
    if (!waitingForTokenAck) return; // already handled
    failDeviceOpen(QStringLiteral("Device authentication timed out. Please reconnect the device."));
}

void DeviceMediator::onDeviceSpecificationTimeout()
{
    if (!waitingForDeviceSpecification) return;
    failDeviceOpen(QStringLiteral("Device did not provide its specification. Please reconnect the device."));
}

void DeviceMediator::failDeviceOpen(const QString &message)
{
    device->disconnectDevice();
    emit popupMessageRequested(message);
}

void DeviceMediator::onDeviceSpecificationReady()
{
    if (!isConnected || !waitingForDeviceSpecification) {
        return;
    }
    waitingForDeviceSpecification = false;
    const bool completingAuthRecovery = waitingForAuthRecovery;
    waitingForAuthRecovery = false;
    deviceSpecificationTimer->stop();
    DeviceSpec *spec = device->getDeviceSpec();
    if (spec != nullptr && spec->HasCompatibilityMetadata) {
        spec->IsProtocolCompatible = FirmwareCompatibility::isSupportedProtocolVersion(spec->Protocol_Version);
        if (!spec->IsProtocolCompatible) {
            spec->CompatibilityMessage = QStringLiteral(
                                            "Firmware protocol version %1 is not supported by desktop version %2.")
                                            .arg(spec->Protocol_Version_Text,
                                                 FirmwareCompatibility::applicationVersionText());
            emit popupMessageRequested(spec->CompatibilityMessage);
        } else {
            spec->CompatibilityMessage.clear();
        }
    } else if (spec != nullptr) {
        spec->IsProtocolCompatible = true;
        spec->CompatibilityMessage.clear();
    }

    if (spec == nullptr || spec->IsProtocolCompatible) {
        if (spec != nullptr && spec->isDemoFirmware) {
            openDemoFirmware();
        } else if (completingAuthRecovery) {
            finalizeDeviceOpen(pendingDeviceIndex, pendingDevName);
        } else {
            if (device->getMcuId().isEmpty()) {
                failDeviceOpen(tr("Device did not provide its MCU ID. Please reconnect the device."));
                return;
            }
            authenticator->setConnectedDevice(device->getName(), device->getMcuId(), connectionGeneration,
                                              spec ? spec->FW_Version : QString(),
                                              spec ? spec->Protocol_Version_Text : QString());
            chooseFirstToken();
        }
    }
}

void DeviceMediator::openDemoFirmware()
{
    // The demo firmware has no licensing code, so there is nothing to authenticate. The board is not
    // announced to the authenticator: no token request, no enrollment on the server, no renewal and
    // no transport reopen after a token arrives (firstTokenChosen stays false).
    isDemoFirmware = true;
    isDemoMode = true;
    authenticator->setDemoMode(true);
    qDebug() << "[Auth] Demo firmware detected, skipping token authentication";
    emit popupMessageRequested(tr("Demo firmware connected. Log in and flash the licensed firmware to unlock all instruments."));
    finalizeDeviceOpen(pendingDeviceIndex, pendingDevName);
}

void DeviceMediator::refreshDeviceToken()
{
    if (!waitingForRenewal && lastRefreshAccount == CustomSettings::getUserEmail()
        && lastRefreshMcu == device->getMcuId() && lastTokenRefresh.isValid()
        && lastTokenRefresh.secsTo(QDateTime::currentDateTime()) < 30) {
        qDebug() << "[Auth] Skipping renewal for the same account and MCU (last result < 30s ago)";
        return;
    }
    authenticator->tokenRefresh(device->getName(), device->getMcuId());
}

void DeviceMediator::chooseFirstToken()
{
    const QString account = CustomSettings::getUserEmail();
    const bool signedIn = !account.isEmpty() && account != "Unknown user";
    const bool useFreshGrant = signedIn && account == grantReopenAccount
        && device->getMcuId() == grantReopenMcu && CustomSettings::hasValidLogin();
    grantReopenAccount.clear();
    grantReopenMcu.clear();
    if (!signedIn || useFreshGrant) {
        beginTokenAuthentication();
        return;
    }
    if (CustomSettings::hasValidLogin()
        && CustomSettings::getTokenTier() != CustomSettings::LicenseTier::Demo) {
        beginTokenAuthentication();
        refreshDeviceToken();
        return;
    }
    tokenAccount = account;
    waitingForRenewal = true;
    renewalWaitTimer->start();
    refreshDeviceToken();
}

void DeviceMediator::onRenewalDeadline()
{
    if (!isConnected || !waitingForRenewal) return;
    if (tokenAccount != CustomSettings::getUserEmail()) {
        reopenDeviceAfterLogin();
        return;
    }
    beginTokenAuthentication();
}

void DeviceMediator::onAuthenticationSucceeded(const QDateTime &, const QByteArray &, bool)
{
    if (!isConnected || firmwareOperationPending
        || (waitingForDeviceSpecification && !waitingForAuthRecovery)) return;
    lastRefreshAccount = CustomSettings::getUserEmail();
    lastRefreshMcu = device->getMcuId();
    lastTokenRefresh = QDateTime::currentDateTime();
    if (waitingForRenewal) {
        beginTokenAuthentication();
        return;
    }
    if (!firstTokenChosen) return;
    pendingGrantApplication = true;
    // The old token's ACK must finish before a late result can reopen the transport.
    if (!waitingForTokenAck && !waitingForAuthRecovery)
        applyPendingGrant();
}

void DeviceMediator::onAuthenticationFailed(const QString &code, const QString &message)
{
    if (!isConnected || firmwareOperationPending) return;
    lastRefreshAccount = CustomSettings::getUserEmail();
    lastRefreshMcu = device->getMcuId();
    lastTokenRefresh = QDateTime::currentDateTime();
    if (!code.startsWith("network-") && !code.startsWith("http-"))
        emit popupMessageRequested(message);
    if (waitingForRenewal)
        onRenewalDeadline();
}

void DeviceMediator::applyPendingGrant()
{
    if (!pendingGrantApplication) return;
    pendingGrantApplication = false;
    const auto tier = CustomSettings::getTokenTier();
    const auto effectiveTier = isDemoMode ? CustomSettings::LicenseTier::Demo : sentTier;
    const bool tierChanged = tier != CustomSettings::LicenseTier::Unknown
        && (effectiveTier == CustomSettings::LicenseTier::Unknown
            ? tier == CustomSettings::LicenseTier::Demo : tier != effectiveTier);
    const bool reopen = tokenAccount != CustomSettings::getUserEmail() || tierChanged;
    if (reopen)
        reopenDeviceAfterLogin();
}
