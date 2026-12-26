#include "PressureProtocol.h"

#include <QRegularExpression>
#include <QStringList>
#include <QtMath>

#include <cmath>

namespace {
constexpr double KPaToPsi = 0.14503773773020923;
constexpr double PaPerAtmosphere = 101325.0;
constexpr double PaPerKgfPerCm2 = 98066.5;
constexpr double PaPerMmH2O = 9.80665;       // Conventional water column at 4 C.
constexpr double PaPerCmH2O = 98.0665;
constexpr double PaPerInH2O = 249.08891;
constexpr double PaPerMmHg = 133.3224;       // Conventional mercury column at 0 C.
constexpr double PaPerTorr = 101325.0 / 760.0;
constexpr double PaPerInHg = 3386.389;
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

QString PressureProtocol::buildControlFrame(ControlCommand command, quint32 sequence)
{
    const QString commandText = controlCommandText(command);
    if (commandText.isEmpty())
        return QString();

    sequence %= 1000000U;
    const QString payload = QStringLiteral("C,%1,%2")
                                .arg(commandText)
                                .arg(sequence, 6, 10, QLatin1Char('0'));
    const quint16 crc = crc16CcittFalse(payload.toLatin1());
    return QStringLiteral("@%1*%2\r\n")
        .arg(payload)
        .arg(crc, 4, 16, QLatin1Char('0'))
        .toUpper();
}

PressureProtocol::Ack PressureProtocol::parseAckLine(const QString &line)
{
    Ack ack;
    ack.rawLine = line.trimmed();
    if (ack.rawLine.isEmpty()) {
        ack.error = QStringLiteral("empty ACK frame");
        return ack;
    }

    static const QRegularExpression frameExpression(
        QStringLiteral("^@A,(START|STOP),(OK|ERR),(\\d{6}),([0-9A-Fa-f]{2})\\*([0-9A-Fa-f]{4})$"));
    const QRegularExpressionMatch match = frameExpression.match(ack.rawLine);
    if (!match.hasMatch()) {
        ack.error = QStringLiteral("ACK frame format mismatch");
        return ack;
    }

    bool sequenceOk = false;
    bool statusOk = false;
    bool crcOk = false;
    const quint32 sequence = match.captured(3).toUInt(&sequenceOk, 10);
    const quint32 statusValue = match.captured(4).toUInt(&statusOk, 16);
    const quint32 receivedCrc = match.captured(5).toUInt(&crcOk, 16);
    if (!sequenceOk || sequence > 999999U) {
        ack.error = QStringLiteral("invalid ACK sequence");
        return ack;
    }
    if (!statusOk || statusValue > 0xFFU) {
        ack.error = QStringLiteral("invalid ACK status code");
        return ack;
    }
    if (!crcOk || receivedCrc > 0xFFFFU) {
        ack.error = QStringLiteral("invalid ACK CRC field");
        return ack;
    }

    const int starIndex = ack.rawLine.indexOf(QLatin1Char('*'));
    const QByteArray payload = ack.rawLine.mid(1, starIndex - 1).toLatin1();
    ack.command = match.captured(1) == QStringLiteral("START") ? ControlStart : ControlStop;
    ack.ok = match.captured(2) == QStringLiteral("OK");
    ack.sequence = sequence;
    ack.status = static_cast<quint8>(statusValue);
    ack.receivedCrc = static_cast<quint16>(receivedCrc);
    ack.calculatedCrc = crc16CcittFalse(payload);
    if (ack.receivedCrc != ack.calculatedCrc) {
        ack.error = QStringLiteral("ACK CRC mismatch: received %1, calculated %2")
                        .arg(ack.receivedCrc, 4, 16, QLatin1Char('0'))
                        .arg(ack.calculatedCrc, 4, 16, QLatin1Char('0'))
                        .toUpper();
        return ack;
    }

    ack.valid = true;
    return ack;
}

QString PressureProtocol::controlCommandText(ControlCommand command)
{
    switch (command) {
    case ControlStart: return QStringLiteral("START");
    case ControlStop: return QStringLiteral("STOP");
    default: return QString();
    }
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
    case HPa: return valueKPa * 10.0;
    case KPa: return valueKPa;
    case MPa: return valueKPa / 1000.0;
    case MBar: return valueKPa * 10.0;
    case Bar: return valueKPa / 100.0;
    case Psi: return valueKPa * KPaToPsi;
    case Atm: return valueKPa * 1000.0 / PaPerAtmosphere;
    case KgfPerCm2: return valueKPa * 1000.0 / PaPerKgfPerCm2;
    case MmH2O: return valueKPa * 1000.0 / PaPerMmH2O;
    case CmH2O: return valueKPa * 1000.0 / PaPerCmH2O;
    case InH2O: return valueKPa * 1000.0 / PaPerInH2O;
    case MmHg: return valueKPa * 1000.0 / PaPerMmHg;
    case InHg: return valueKPa * 1000.0 / PaPerInHg;
    case Torr: return valueKPa * 1000.0 / PaPerTorr;
    case MilliTorr: return valueKPa * 1000.0 / PaPerTorr * 1000.0;
    case MicroTorr: return valueKPa * 1000.0 / PaPerTorr * 1000000.0;
    default: return valueKPa;
    }
}

double PressureProtocol::convertToKPa(double value, Unit sourceUnit)
{
    switch (sourceUnit) {
    case Pa: return value / 1000.0;
    case HPa: return value / 10.0;
    case KPa: return value;
    case MPa: return value * 1000.0;
    case MBar: return value / 10.0;
    case Bar: return value * 100.0;
    case Psi: return value / KPaToPsi;
    case Atm: return value * PaPerAtmosphere / 1000.0;
    case KgfPerCm2: return value * PaPerKgfPerCm2 / 1000.0;
    case MmH2O: return value * PaPerMmH2O / 1000.0;
    case CmH2O: return value * PaPerCmH2O / 1000.0;
    case InH2O: return value * PaPerInH2O / 1000.0;
    case MmHg: return value * PaPerMmHg / 1000.0;
    case InHg: return value * PaPerInHg / 1000.0;
    case Torr: return value * PaPerTorr / 1000.0;
    case MilliTorr: return value / 1000.0 * PaPerTorr / 1000.0;
    case MicroTorr: return value / 1000000.0 * PaPerTorr / 1000.0;
    default: return value;
    }
}

QVector<PressureProtocol::Unit> PressureProtocol::supportedUnits()
{
    return QVector<Unit>()
        << Pa << HPa << KPa << MPa << MBar << Bar
        << Psi << Atm << KgfPerCm2 << MmH2O << CmH2O << InH2O
        << MmHg << InHg << Torr << MilliTorr << MicroTorr;
}

QString PressureProtocol::unitText(Unit unit)
{
    switch (unit) {
    case Pa: return QStringLiteral("Pa");
    case HPa: return QStringLiteral("hPa");
    case KPa: return QStringLiteral("kPa");
    case MPa: return QStringLiteral("MPa");
    case MBar: return QStringLiteral("mbar");
    case Bar: return QStringLiteral("bar");
    case Psi: return QStringLiteral("psi");
    case Atm: return QStringLiteral("atm");
    case KgfPerCm2: return QStringLiteral("kgf/cm\u00B2");
    case MmH2O: return QStringLiteral("mmH\u2082O");
    case CmH2O: return QStringLiteral("cmH\u2082O");
    case InH2O: return QStringLiteral("inH\u2082O");
    case MmHg: return QStringLiteral("mmHg");
    case InHg: return QStringLiteral("inHg");
    case Torr: return QStringLiteral("Torr");
    case MilliTorr: return QStringLiteral("mTorr");
    case MicroTorr: return QStringLiteral("\u03BCTorr");
    default: return QStringLiteral("kPa");
    }
}

int PressureProtocol::displayDecimals(Unit unit)
{
    switch (unit) {
    case Pa:
    case MicroTorr:
        return 0;
    case HPa:
    case MBar:
    case MilliTorr:
        return 1;
    case KPa:
        return 2;
    case MPa:
    case KgfPerCm2:
    case InH2O:
    case InHg:
        return 5;
    case Atm:
        return 7;
    case Bar:
    case Psi:
    case MmH2O:
    case CmH2O:
    case MmHg:
    case Torr:
        return 4;
    default:
        return 2;
    }
}

QString PressureProtocol::formatFromKPa(double valueKPa, Unit targetUnit)
{
    if (!qIsFinite(valueKPa))
        return QString();

    // The product's base readout resolution is 0.01 kPa. Truncate toward zero
    // in the source unit first so discarded digits never increase the measured
    // magnitude. The tiny epsilon only neutralizes binary floating-point noise
    // around exact hundredths (for example, a parsed 1.2300 must stay 1.23).
    const double scaledKPa = valueKPa * 100.0;
    const double adjustedScaledKPa = scaledKPa >= 0.0
                                         ? scaledKPa + 1.0e-9
                                         : scaledKPa - 1.0e-9;
    const double truncatedKPa = std::trunc(adjustedScaledKPa) / 100.0;
    return formatUnitValue(convertFromKPa(truncatedKPa, targetUnit), targetUnit);
}

QString PressureProtocol::formatUnitValue(double value, Unit unit)
{
    if (!qIsFinite(value))
        return QString();

    const int decimals = displayDecimals(unit);
    const double zeroThreshold = 0.5 * qPow(10.0, -decimals);
    if (qAbs(value) < zeroThreshold)
        value = 0.0;
    return QString::number(value, 'f', decimals);
}

bool PressureProtocol::fitsNineDigitDisplay(double valueKPa, Unit targetUnit)
{
    const QString text = formatFromKPa(valueKPa, targetUnit);
    if (text.isEmpty())
        return false;

    int digitCount = 0;
    for (const QChar character : text) {
        if (character.isDigit())
            ++digitCount;
    }
    return digitCount <= 9;
}

PressureProtocol::Unit PressureProtocol::nextUnit(Unit unit)
{
    const int next = (static_cast<int>(unit) + 1) % static_cast<int>(UnitCount);
    return static_cast<Unit>(next);
}
