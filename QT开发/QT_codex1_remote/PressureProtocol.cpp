#include "PressureProtocol.h"

#include <QRegularExpression>

namespace {
constexpr double KPaToPsi = 0.14503773773020923;
}

PressureProtocol::Sample PressureProtocol::parseLine(const QString &line)
{
    Sample sample;
    sample.rawLine = line.trimmed();

    if (sample.rawLine.isEmpty()) {
        sample.error = QStringLiteral("empty line");
        return sample;
    }

    static const QRegularExpression numberExpression(
        QStringLiteral("[-+]?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?"));

    const QRegularExpressionMatch match = numberExpression.match(sample.rawLine);
    if (!match.hasMatch()) {
        sample.error = QStringLiteral("no numeric pressure value");
        return sample;
    }

    bool ok = false;
    double value = match.captured(0).toDouble(&ok);
    if (!ok) {
        sample.error = QStringLiteral("invalid numeric pressure value");
        return sample;
    }

    const QString lower = sample.rawLine.toLower();
    Unit sourceUnit = KPa;

    if (lower.contains(QStringLiteral("mpa"))) {
        sourceUnit = MPa;
    } else if (lower.contains(QStringLiteral("kpa"))) {
        sourceUnit = KPa;
    } else if (lower.contains(QStringLiteral("bar"))) {
        sourceUnit = Bar;
    } else if (lower.contains(QStringLiteral("psi"))) {
        sourceUnit = Psi;
    } else if (lower.contains(QStringLiteral("pa"))) {
        sourceUnit = Pa;
    }

    sample.pressureKPa = convertToKPa(value, sourceUnit);
    sample.valid = true;
    return sample;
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
