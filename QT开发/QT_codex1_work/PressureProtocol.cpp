#include "PressureProtocol.h"

#include <QRegularExpression>
#include <QStringList>
#include <QtMath>

namespace {
constexpr double KPaToPsi = 0.14503773773020923;
constexpr quint8 KnownStatusMask = 0x1F;
constexpr quint8 InvalidStatusMask = PressureProtocol::StatusSensorCommunicationFault
                                     | PressureProtocol::StatusAdcFault
                                     | PressureProtocol::StatusDataInvalid
                                     | PressureProtocol::StatusInternalFault;
}

PressureProtocol::Sample PressureProtocol::parseLine(const QString &line)
{
    Sample sample;
    sample.rawLine = line.trimmed();

    if (sample.rawLine.isEmpty()) {
        sample.error = QStringLiteral("empty frame");
        return sample;
    }

    static const QRegularExpression frameExpression(
        QStringLiteral("^@P,([-+]?\\d+\\.\\d{4}),kPa,(\\d{6}),([0-9A-Fa-f]{2})\\*([0-9A-Fa-f]{4})$"));
    const QRegularExpressionMatch match = frameExpression.match(sample.rawLine);
    if (!match.hasMatch()) {
        sample.error = QStringLiteral("frame format mismatch");
        return sample;
    }

    bool pressureOk = false;
    bool sequenceOk = false;
    bool statusOk = false;
    bool crcOk = false;
    const double pressure = match.captured(1).toDouble(&pressureOk);
    const quint32 sequence = match.captured(2).toUInt(&sequenceOk, 10);
    const quint32 statusValue = match.captured(3).toUInt(&statusOk, 16);
    const quint32 receivedCrc = match.captured(4).toUInt(&crcOk, 16);

    if (!pressureOk || !qIsFinite(pressure)) {
        sample.error = QStringLiteral("invalid pressure value");
        return sample;
    }
    if (!sequenceOk || sequence > 999999U) {
        sample.error = QStringLiteral("invalid sequence");
        return sample;
    }
    if (!statusOk || statusValue > 0xFFU) {
        sample.error = QStringLiteral("invalid status code");
        return sample;
    }
    if (!crcOk || receivedCrc > 0xFFFFU) {
        sample.error = QStringLiteral("invalid CRC field");
        return sample;
    }

    const int starIndex = sample.rawLine.indexOf(QLatin1Char('*'));
    const QByteArray payload = sample.rawLine.mid(1, starIndex - 1).toLatin1();
    const quint16 calculatedCrc = crc16CcittFalse(payload);

    sample.pressureKPa = pressure;
    sample.sequence = sequence;
    sample.status = static_cast<quint8>(statusValue);
    sample.receivedCrc = static_cast<quint16>(receivedCrc);
    sample.calculatedCrc = calculatedCrc;

    if (sample.receivedCrc != sample.calculatedCrc) {
        sample.error = QStringLiteral("CRC mismatch: received %1, calculated %2")
                           .arg(sample.receivedCrc, 4, 16, QLatin1Char('0'))
                           .arg(sample.calculatedCrc, 4, 16, QLatin1Char('0'))
                           .toUpper();
        return sample;
    }

    sample.valid = true;
    return sample;
}

quint16 PressureProtocol::crc16CcittFalse(const QByteArray &data)
{
    quint16 crc = 0xFFFF;
    for (char rawByte : data) {
        crc ^= static_cast<quint16>(static_cast<quint8>(rawByte)) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x8000)
                crc = static_cast<quint16>((crc << 1) ^ 0x1021);
            else
                crc = static_cast<quint16>(crc << 1);
        }
    }
    return crc;
}

QString PressureProtocol::buildPressureFrame(double pressureKPa, quint32 sequence, quint8 status)
{
    if (!qIsFinite(pressureKPa))
        return QString();

    sequence %= 1000000U;
    const QString statusHex = QStringLiteral("%1")
                                  .arg(status, 2, 16, QLatin1Char('0'))
                                  .toUpper();
    const QString payload = QStringLiteral("P,%1,kPa,%2,%3")
                                .arg(QString::number(pressureKPa, 'f', 4))
                                .arg(sequence, 6, 10, QLatin1Char('0'))
                                .arg(statusHex);
    const quint16 crc = crc16CcittFalse(payload.toLatin1());
    const QString crcHex = QStringLiteral("%1")
                               .arg(crc, 4, 16, QLatin1Char('0'))
                               .toUpper();
    return QStringLiteral("@%1*%2\r\n").arg(payload, crcHex);
}

QString PressureProtocol::statusText(quint8 status)
{
    if (status == StatusNormal)
        return QStringLiteral("\u6b63\u5e38");

    QStringList descriptions;
    if (status & StatusSensorCommunicationFault)
        descriptions << QStringLiteral("\u4f20\u611f\u5668\u901a\u4fe1\u6545\u969c");
    if (status & StatusAdcFault)
        descriptions << QStringLiteral("ADC\u91c7\u96c6\u5f02\u5e38");
    if (status & StatusOverFullScale)
        descriptions << QStringLiteral("\u8d85\u8fc7\u6ee1\u91cf\u7a0b");
    if (status & StatusDataInvalid)
        descriptions << QStringLiteral("\u6570\u636e\u65e0\u6548");
    if (status & StatusInternalFault)
        descriptions << QStringLiteral("STM32\u5185\u90e8\u5f02\u5e38");

    const quint8 unknownBits = static_cast<quint8>(status & static_cast<quint8>(~KnownStatusMask));
    if (unknownBits != 0) {
        descriptions << QStringLiteral("\u672a\u77e5\u72b6\u60010x%1")
                            .arg(unknownBits, 2, 16, QLatin1Char('0'))
                            .toUpper();
    }
    return descriptions.join(QStringLiteral("\u3001"));
}

bool PressureProtocol::statusIndicatesInvalidData(quint8 status)
{
    const bool knownFault = (status & InvalidStatusMask) != 0;
    const bool unknownFault = (status & static_cast<quint8>(~KnownStatusMask)) != 0;
    return knownFault || unknownFault;
}

double PressureProtocol::convertFromKPa(double valueKPa, Unit targetUnit)
{
    switch (targetUnit) {
    case Pa: return valueKPa * 1000.0;
    case KPa: return valueKPa;
    case MPa: return valueKPa / 1000.0;
    case Bar: return valueKPa / 100.0;
    case Psi: return valueKPa * KPaToPsi;
    default: return valueKPa;
    }
}

double PressureProtocol::convertToKPa(double value, Unit sourceUnit)
{
    switch (sourceUnit) {
    case Pa: return value / 1000.0;
    case KPa: return value;
    case MPa: return value * 1000.0;
    case Bar: return value * 100.0;
    case Psi: return value / KPaToPsi;
    default: return value;
    }
}

QString PressureProtocol::unitText(Unit unit)
{
    switch (unit) {
    case Pa: return QStringLiteral("Pa");
    case KPa: return QStringLiteral("kPa");
    case MPa: return QStringLiteral("MPa");
    case Bar: return QStringLiteral("bar");
    case Psi: return QStringLiteral("psi");
    default: return QStringLiteral("kPa");
    }
}

PressureProtocol::Unit PressureProtocol::nextUnit(Unit unit)
{
    const int next = (static_cast<int>(unit) + 1) % static_cast<int>(UnitCount);
    return static_cast<Unit>(next);
}
