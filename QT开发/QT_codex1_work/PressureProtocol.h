#ifndef PRESSUREPROTOCOL_H
#define PRESSUREPROTOCOL_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>

class PressureProtocol
{
public:
    enum Unit {
        Pa = 0,
        KPa,
        MPa,
        Bar,
        Psi,
        UnitCount
    };

    enum StatusFlag {
        StatusNormal = 0x00,
        StatusSensorCommunicationFault = 0x01,
        StatusAdcFault = 0x02,
        StatusOverFullScale = 0x04,
        StatusDataInvalid = 0x08,
        StatusInternalFault = 0x10
    };

    struct Sample {
        bool valid = false;
        double pressureKPa = 0.0;
        quint32 sequence = 0;
        quint8 status = StatusNormal;
        quint16 receivedCrc = 0;
        quint16 calculatedCrc = 0;
        QString rawLine;
        QString error;
    };

public:
    // Strict STM32 frame:
    // @P,<pressure kPa with 4 decimals>,kPa,<6-digit sequence>,<2-digit hex status>*<CRC16>\r\n
    // Example: @P,123.4567,kPa,000123,00*3B85\r\n
    static Sample parseLine(const QString &line);

    static quint16 crc16CcittFalse(const QByteArray &data);
    static QString buildPressureFrame(double pressureKPa, quint32 sequence, quint8 status);
    static QString statusText(quint8 status);
    static bool statusIndicatesInvalidData(quint8 status);

    static double convertFromKPa(double valueKPa, Unit targetUnit);
    static double convertToKPa(double value, Unit sourceUnit);
    static QString unitText(Unit unit);
    static Unit nextUnit(Unit unit);
};

#endif // PRESSUREPROTOCOL_H
