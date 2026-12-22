#include "devicespec.h"

namespace {

QString normalizeVersionString(QString version)
{
    if (version.isEmpty()) {
        return version;
    }

    if (version.startsWith(QLatin1Char('V'))) {
        version[0] = QLatin1Char('v');
        return version;
    }

    if (!version.startsWith(QLatin1Char('v'))) {
        version.prepend(QLatin1Char('v'));
    }

    return version;
}

} // namespace

DeviceSpec::DeviceSpec(QObject *parent)
{
    Q_UNUSED(parent);
}

void DeviceSpec::parseSpecification(QByteArray spec){
    QList<QByteArray> specParams = spec.split(':');

    if(specParams.length()>=15){
        device = specParams[0];
        if(specParams[1] == "NACK"){
            isShield = false;
        }else{
            isShield = true;
            shieldName = specParams[1];
        }
        MCU = specParams[2];

        QDataStream streamCLK(specParams[3]);
        streamCLK>>CoreClock;

        // Convert the raw MCU_ID data to hex string
        MCU_ID = specParams[4].toHex().toUpper();

        Build_Date = specParams[5];

        FW_Version = normalizeVersionString(QString::fromUtf8(specParams[7]));
        OS_Version = QString::fromUtf8(specParams[8]);
        Protocol_Version_Text = QString::fromUtf8(specParams[9]).trimmed();
        Protocol_Version = FirmwareCompatibility::parseProtocolVersion(Protocol_Version_Text);
        HasCompatibilityMetadata = (Protocol_Version > 0);
        IsProtocolCompatible = true;
        CompatibilityMessage.clear();

        QDataStream streamBuffLeng(specParams[11]);
        streamBuffLeng>>bufferLength;

        QDataStream streamUARTSpeed(specParams[12]);
        streamUARTSpeed>>uartSpeed;

        TX_pin = specParams[13];
        RX_pin = specParams[14];

        isDemoFirmware = false;
        hasBusProtocol = false;
        if(specParams.length()>=18 && specParams[15] == "USB_"){
            useUsb = true;
            DP_pin = specParams[16];
            DM_pin = specParams[17];
        }
        // Demo firmware appends "FLAV:DEMO:" after the optional USB block. Boards without the marker are
        // treated as licensed firmware.
        for(int i = 15; i + 1 < specParams.length(); ++i){
            if(specParams[i] == "FEAT" && specParams[i + 1] == "BUS2")
                hasBusProtocol = true;
            if(specParams[i] == "FLAV" && specParams[i + 1] == "DEMO"){
                isDemoFirmware = true;
                break;
            }
        }
        isSpecificationLoaded = true;
    }
}
