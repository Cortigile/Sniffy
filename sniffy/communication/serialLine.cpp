#include "serialLine.h"
#include "protocolcodec.h"
#include <QMutex>

namespace {

QMutex &currentOpenPortMutex()
{
    static QMutex mutex;
    return mutex;
}

QString &currentOpenPortStorage()
{
    static QString portName;
    return portName;
}

void setCurrentOpenPort(const QString &portName)
{
    QMutexLocker locker(&currentOpenPortMutex());
    currentOpenPortStorage() = portName;
}

} // namespace

SerialLine::SerialLine(QObject *parent) : QObject(parent), busFrameTimer(new QTimer(this))
{
    buffer.reserve(8192);
    busFrameTimer->setSingleShot(true);
    connect(busFrameTimer, &QTimer::timeout, this, [this] { handleError(QSerialPort::ReadError); });
}

SerialLine::~SerialLine()
{
    closeLine();
    resetPort();
}

int SerialLine::getAvailableDevices(QList<DeviceDescriptor> *list, int setFirstIndex){

    QSerialPort *sPort;
    const QList<QSerialPortInfo> ports = QSerialPortInfo::availablePorts();

    int numberOfDevices = 0;
    QByteArray received;

    for (const QSerialPortInfo &tmpPortInfo : ports){
        QSerialPortInfo portIn (tmpPortInfo.portName());

        sPort = new QSerialPort(portIn,nullptr);

        sPort->setBaudRate(ProtocolCodec::serialBaudRate);
        sPort->setDataBits(QSerialPort::DataBits::Data8);
        sPort->setParity(QSerialPort::Parity::NoParity);
        sPort->setStopBits(QSerialPort::StopBits::OneStop);

        if(sPort->open(QIODevice::ReadWrite)){
            // Brief settle for USB-CDC link after open
            QThread::msleep(20);
            sPort->clear();
            sPort->readAll();   // discard any stale OS-driver buffer data

            sPort->write(ProtocolCodec::identificationRequest());
            sPort->waitForBytesWritten(100);

            // Read in a loop until we see the full delimiter or time out.
            // USB-CDC can fragment responses, so a single waitForReadyRead
            // + readAll often returns an incomplete message.
            received.clear();
            int elapsed = 0;
            const int timeoutMs = 300;
            const int stepMs = 30;
            while (elapsed < timeoutMs) {
                if (sPort->waitForReadyRead(stepMs)) {
                    received.append(sPort->readAll());
                    if (ProtocolCodec::isIdentificationComplete(received))
                        break; // full response received
                }
                elapsed += stepMs;
            }

            QString deviceName;
            if (ProtocolCodec::parseIdentification(received, &deviceName)){
                DeviceDescriptor desc;
                desc.port = sPort->portName();
                desc.speed = sPort->baudRate();
                desc.connType = Connection::SERIAL;
                desc.index = setFirstIndex + numberOfDevices;
                desc.deviceName = deviceName;
                list->append(desc);
                numberOfDevices++;
            }
            sPort->close();
        }
        delete sPort;
    }
    return numberOfDevices;
}

QString SerialLine::currentOpenPort()
{
    QMutexLocker locker(&currentOpenPortMutex());
    return currentOpenPortStorage();
}

void SerialLine::openSerialLine(DeviceDescriptor desc){

    //qDebug()<< "serial line open"<<this->thread();
    bool success = false;
    resetPort();
    serPort = new QSerialPort();
    serPort->setPortName(desc.port);
    serPort->setBaudRate(desc.speed);

    buffer.clear();

    int i = 0;
    while(!serPort->open(QIODevice::ReadWrite)){
        QThread::msleep(200);
        i++;
        if(i>25){
            break;
        }
         qDebug() << "ERROR wait for serport to be opened";
    }
    if(serPort->isOpen()){
        success=true;
    setCurrentOpenPort(desc.port);
    serialReader = new SerialPortReader(serPort,this);
    serialWriter = new SerialPortWriter(serPort,this);

        connect(serialReader,&SerialPortReader::newData, this, &SerialLine::receiveData);
        connect(serPort, SIGNAL(errorOccurred(QSerialPort::SerialPortError)), this, SLOT(handleError(QSerialPort::SerialPortError)));
    }else{
        qDebug () << "Serial port error opening";
        setCurrentOpenPort(QString());
        handleError(QSerialPort::OpenError);
    }

    isOpen=success;
    emit connectionOpened(success);
}

void SerialLine::closeLine(quint64 requestId){
    busFrameTimer->stop();
    if (serPort && serPort->isOpen()){
        serPort->flush();
        serPort->close();
    }
    setCurrentOpenPort(QString());
    isOpen = false;
    emit connectionClosed(requestId);
}

void SerialLine::handleError(QSerialPort::SerialPortError error){
    // QSerialPort emits errorOccurred(NoError) when the error state clears.
    // Treating that as a fatal error would trigger a spurious disconnect.
    if (error == QSerialPort::NoError)
        return;

    qDebug()<<"FATAL ERROR occured on serial line" << error;
    emit serialLineError("SerialLine Error");
}


void SerialLine::receiveData(QByteArray data){
    bool lostFraming;
    const auto frames = ProtocolCodec::appendAndExtractFrames(buffer, data, &lostFraming);
    if (buffer.startsWith("BUS_"))
        busFrameTimer->start(ProtocolCodec::busFrameTimeoutMs);
    else
        busFrameTimer->stop();
    for (const QByteArray &frame : frames)
        emit newMessage(frame);
    if (lostFraming)
        handleError(QSerialPort::ReadError);
}

void SerialLine::resetPort()
{
    busFrameTimer->stop();
    setCurrentOpenPort(QString());
    if (serPort){
        if(serPort->isOpen()){
            serPort->flush();
            serPort->close();
        }
        delete serPort;
        serPort = nullptr;
    }
    serialReader = nullptr; // QObject children auto-deleted
    serialWriter = nullptr;
}

bool SerialLine::getIsOpen() const
{
    return isOpen;
}

void SerialLine::write(const QByteArray &writeData){
    QDateTime date = QDateTime::currentDateTime();
    //qDebug() << "Sent" <<  date.time() <<":" << writeData;
    if(serPort->isOpen()){
        serialWriter->write(writeData);
    }else{
        qDebug() << "ERROR port is closed. Data cannot be send ("<<writeData<<")";
    }
}


