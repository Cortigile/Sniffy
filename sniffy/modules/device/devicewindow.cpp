#include "devicewindow.h"
#include "ui_devicewindow.h"
#include <QEvent>
#include <QMouseEvent>
#include <QResizeEvent>

DeviceWindow::DeviceWindow(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::DeviceWindow)
{
    ui->setupUi(this);

    // ********************* Insert buttons and labels into Scan Window  **************************
    QSizePolicy sizePolicy(QSizePolicy::Preferred, QSizePolicy::MinimumExpanding);//horizontal , vertical
    scrollAreaSpecification = new QScrollArea();
    scrollAreaSpecification->setWidgetResizable(true);
    scrollAreaSpecification->setSizePolicy(sizePolicy);

    WidgetSpecification = new QWidget();
    WidgetSpecification->setSizePolicy(sizePolicy);
    verticalLayoutSpecification = new QVBoxLayout(WidgetSpecification);

    scrollAreaSpecification->setContentsMargins(0,0,0,0);
    verticalLayoutSpecification->setSpacing(3);
    verticalLayoutSpecification->setContentsMargins(5,0,5,0);

    scrollAreaSpecification->setWidget(WidgetSpecification);
    ui->verticalLayout_specification->addWidget(scrollAreaSpecification);

    //add items - only specified widgets like buttons, dials, labels, separators....
    WidgetSeparator *availableDevices = new WidgetSeparator(WidgetSpecification,"Available devices");
    verticalLayoutSpecification->addWidget(availableDevices);

    deviceSelection = new WidgetSelection(WidgetSpecification);
    verticalLayoutSpecification->addWidget(deviceSelection);
#ifdef Q_OS_WASM
    deviceSelection->addOption(tr("Checking permitted serial ports..."), -1);
    deviceSelection->setToolTip(tr("Previously permitted ports are checked automatically at startup. "
                                  "To allow another port, connect your board, click Scan, and choose "
                                  "its serial/COM port in the browser."));
#else
    deviceSelection->addOption("Scanning for available devices",-1);
#endif

    deviceConnectButton = new WidgetButtons(WidgetSpecification,2);
    deviceConnectButton->setObjectName("connectbutton");
    deviceConnectButton->setText("Connect",0);
    deviceConnectButton->setDisabledButton(true,0);
    deviceConnectButton->setText("Scan",1);

    verticalLayoutSpecification->addWidget(deviceConnectButton);

    modulesDescriptions = new QList<WidgetDesciptionExpand *>;

    descriptorsLayout = new QVBoxLayout();
    verticalLayoutSpecification->addLayout(descriptorsLayout);

    verticalSpacer = new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Expanding);
    verticalLayoutSpecification->addItem(verticalSpacer);

    // *************************** end adding widgets to specification area *************************

    // Firmware shortcut pinned below the scroll area so it stays visible however long the specification gets
    QWidget *firmwareArea = new QWidget(ui->widget_specification);
    QVBoxLayout *firmwareLayout = new QVBoxLayout(firmwareArea);
    firmwareLayout->setSpacing(3);
    firmwareLayout->setContentsMargins(5,0,5,5);

    WidgetSeparator *firmwareSeparator = new WidgetSeparator(firmwareArea,"Firmware");
    firmwareLayout->addWidget(firmwareSeparator);

    firmwareButton = new WidgetButtons(firmwareArea,1);
    firmwareButton->setObjectName("firmwarebutton");
    firmwareButton->setText("Find device and flash / update firmware",0);
    firmwareButton->setToolTip(tr("Opens Settings > Firmware and installs the latest firmware "
                                  "to the board found through the ST-Link."));
    firmwareLayout->addWidget(firmwareButton);

    ui->verticalLayout_specification->addWidget(firmwareArea);

    // Create vector pinout widget, overlaid inside widget_device
    pinoutWidget = new PinoutWidget(ui->widget_device);
    pinoutWidget->hide();
    // Initial size sync; kept in sync via Resize event in eventFilter
    pinoutWidget->setGeometry(ui->widget_device->rect());
        connect(pinoutWidget, &PinoutWidget::togglePinoutRequested,
            this, &DeviceWindow::togglePinoutDisplay);

    hideSpecification();
    ui->widget_device->installEventFilter(this);
}

DeviceWindow::~DeviceWindow()
{
    delete ui;
}

void DeviceWindow::showSpecification(DeviceSpec *spec){
    //qDebug() << "update specification got to GUI";
    const QString baseName = spec->device; // e.g. Nucleo-F303RE
    const QString boardImg = Graphics::getBoardImage(baseName);
    ui->widget_device->setStyleSheet("image: url(" + boardImg + ");");
    currentDeviceBaseImage = baseName;
    showingPinout = false;
    pinFunctionModuleOrder.clear();
    activePinFunctionsByDisplayName.clear();
    pinoutWidget->setBoard(baseName);
    pinoutWidget->clearPinFunctions();
    pinoutWidget->hide();

    QList<WidgetDesciptionExpand *>::iterator it;
    for (it = modulesDescriptions->begin(); it != modulesDescriptions->end(); ++it){
        (*it)->show();
    }
}

void DeviceWindow::hideSpecification(){
    QList<WidgetDesciptionExpand *>::iterator it;
    for (it = modulesDescriptions->begin(); it != modulesDescriptions->end(); ++it){
        (*it)->hide();
    }
    //ui->widget_device->setStyleSheet("image: none;");
    //ui->widget_device->setStyleSheet("image: url("+Graphics::tintedPath(Graphics::getCommonPath()+"no_device.png")+");");
    ui->widget_device->setStyleSheet("image: url(" + Graphics::getCommonPath()+"no_device_full.png" + ");");

    pinFunctionModuleOrder.clear();
    activePinFunctionsByDisplayName.clear();
    if(pinoutWidget){
        pinoutWidget->clearPinFunctions();
        pinoutWidget->hide();
    }
    showingPinout = false;
}

void DeviceWindow::addModuleDescription(QString name, QList<QString> labels, QList<QString> values)
{
    WidgetDesciptionExpand *newDesc = new WidgetDesciptionExpand(WidgetSpecification,name);
    for (int i = 0;i<labels.length() && i<values.length() ; i++) {
        newDesc->addLabel(labels.at(i),values.at(i));
    }

    modulesDescriptions->append(newDesc);
    descriptorsLayout->addWidget(newDesc);
}

void DeviceWindow::registerModulePinFunctions(const QString &moduleName,
                                              const QList<PinFunctionInfo> &pins)
{
    Q_UNUSED(pins);
    if(!pinFunctionModuleOrder.contains(moduleName))
        pinFunctionModuleOrder.append(moduleName);
}

void DeviceWindow::setModuleActivePinFunctions(const QString &moduleName,
                                               const QList<PinFunctionInfo> &pins)
{
    if(!pinFunctionModuleOrder.contains(moduleName))
        pinFunctionModuleOrder.append(moduleName);

    if(pins.isEmpty())
        activePinFunctionsByDisplayName.remove(moduleName);
    else
        activePinFunctionsByDisplayName.insert(moduleName, pins);

    rebuildPinoutFunctions();
}

void DeviceWindow::clearModuleDescriptions()
{
    QList<WidgetDesciptionExpand *>::iterator it;
    for (it = modulesDescriptions->begin(); it != modulesDescriptions->end(); ++it){
      //  (*it)->clearLabels();
        (*it)->deleteLater();
    }
    verticalLayoutSpecification->removeItem(descriptorsLayout);
    verticalLayoutSpecification->removeItem(verticalSpacer);

    descriptorsLayout->deleteLater();
    descriptorsLayout = new QVBoxLayout();

    verticalLayoutSpecification->addLayout(descriptorsLayout);
    verticalLayoutSpecification->addItem(verticalSpacer);

    modulesDescriptions->clear();
}

void DeviceWindow::rebuildPinoutFunctions()
{
    QList<PinFunctionInfo> activeFunctions;
    for(const QString &moduleName : pinFunctionModuleOrder){
        activeFunctions.append(activePinFunctionsByDisplayName.value(moduleName));
    }

    if(pinoutWidget)
        pinoutWidget->setPinFunctions(activeFunctions);
}

bool DeviceWindow::eventFilter(QObject *watched, QEvent *event){
    if(watched == ui->widget_device){
        // Keep the vector pinout widget filling widget_device
        if(event->type() == QEvent::Resize && pinoutWidget){
            pinoutWidget->setGeometry(ui->widget_device->rect());
        }

        if(event->type() == QEvent::MouseButtonRelease){
            auto *me = static_cast<QMouseEvent*>(event);
            if(me->button() == Qt::RightButton)
                return togglePinoutDisplay();
        }
    }
    return QWidget::eventFilter(watched, event);
}

bool DeviceWindow::togglePinoutDisplay()
{
    if(currentDeviceBaseImage.isEmpty())
        return false;

    // If the vector pinout can be shown, use it; otherwise fall back to static PNG
    const bool hasVectorPinout = !m_pins_empty();
    const bool hasStaticPinout = !Graphics::getBoardPinoutImage(currentDeviceBaseImage).isEmpty();

    if(!hasVectorPinout && !hasStaticPinout)
        return false;

    if(!showingPinout){
        if(hasVectorPinout){
            // Show vector pinout overlay on top
            pinoutWidget->setGeometry(ui->widget_device->rect());
            pinoutWidget->show();
            pinoutWidget->raise();
        } else {
            // Fallback: old static PNG behaviour
            ui->widget_device->setStyleSheet(
                "image: url(" + Graphics::getBoardPinoutImage(currentDeviceBaseImage) + ");");
        }
        showingPinout = true;
    } else {
        if(hasVectorPinout){
            pinoutWidget->hide();
        } else {
            ui->widget_device->setStyleSheet(
                "image: url(" + Graphics::getBoardImage(currentDeviceBaseImage) + ");");
        }
        showingPinout = false;
    }

    return true;
}

// Returns true if the pinout widget has board data loaded
bool DeviceWindow::m_pins_empty() const
{
    return pinoutWidget == nullptr || currentDeviceBaseImage.isEmpty();
}



