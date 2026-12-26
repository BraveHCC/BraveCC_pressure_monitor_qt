#ifndef PRESSUREPROTOCOL_H
#define PRESSUREPROTOCOL_H

#include <QString>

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

    struct Sample {
        bool valid = false;
        double pressureKPa = 0.0;
        QString rawLine;
        QString error;
    };

public:
    // Recommended STM32 protocol: P:12.345\n, default unit is kPa.
    // Compatible with: 12.345, 12.345 kPa, 12345 Pa, 0.012 MPa, 0.123 bar, 1.79 psi.
    static Sample parseLine(const QString &line);

    static double convertFromKPa(double valueKPa, Unit targetUnit);
    static double convertToKPa(double value, Unit sourceUnit);
    static QString unitText(Unit unit);
    static Unit nextUnit(Unit unit);
};

#endif // PRESSUREPROTOCOL_H
