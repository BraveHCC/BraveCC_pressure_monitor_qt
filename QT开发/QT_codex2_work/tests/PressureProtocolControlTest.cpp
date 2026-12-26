#include "../PressureProtocol.h"

#include <QCoreApplication>
#include <QDebug>
#include <QtMath>

namespace {

QString buildAck(const QString &command, const QString &result, quint32 sequence, quint8 status)
{
    const QString payload = QStringLiteral("A,%1,%2,%3,%4")
                                .arg(command, result)
                                .arg(sequence % 1000000U, 6, 10, QLatin1Char('0'))
                                .arg(status, 2, 16, QLatin1Char('0'))
                                .toUpper();
    const quint16 crc = PressureProtocol::crc16CcittFalse(payload.toLatin1());
    return QStringLiteral("@%1*%2\r\n")
        .arg(payload)
        .arg(crc, 4, 16, QLatin1Char('0'))
        .toUpper();
}

bool require(bool condition, const QString &message)
{
    if (!condition)
        qCritical().noquote() << QStringLiteral("FAILED: %1").arg(message);
    return condition;
}

}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    struct UnitCase {
        PressureProtocol::Unit unit;
        double expectedAt600KPa;
        double tolerance;
    };
    const UnitCase unitCases[] = {
        { PressureProtocol::HPa, 6000.0, 0.001 },
        { PressureProtocol::Atm, 5.9215396, 0.000001 },
        { PressureProtocol::KgfPerCm2, 6.1182973, 0.000001 },
        { PressureProtocol::MmH2O, 61182.9728, 0.001 },
        { PressureProtocol::CmH2O, 6118.2973, 0.001 },
        { PressureProtocol::InH2O, 2408.7785, 0.001 },
        { PressureProtocol::MmHg, 4500.3690, 0.001 },
        { PressureProtocol::Torr, 4500.3701, 0.001 },
        { PressureProtocol::InHg, 177.1799, 0.001 },
        { PressureProtocol::MilliTorr, 4500370.0962, 0.01 }
    };
    for (const UnitCase &unitCase : unitCases) {
        const double converted = PressureProtocol::convertFromKPa(600.0, unitCase.unit);
        if (!require(qAbs(converted - unitCase.expectedAt600KPa) <= unitCase.tolerance,
                     QStringLiteral("600 kPa conversion failed for %1")
                         .arg(PressureProtocol::unitText(unitCase.unit)))
            || !require(qAbs(PressureProtocol::convertToKPa(converted, unitCase.unit) - 600.0) < 1e-9,
                        QStringLiteral("round-trip conversion failed for %1")
                            .arg(PressureProtocol::unitText(unitCase.unit))))
            return 1;
    }
    if (!require(PressureProtocol::unitText(PressureProtocol::KgfPerCm2) == QStringLiteral("kgf/cm\u00B2"),
                 QStringLiteral("kgf/cm2 display text is incorrect"))
        || !require(PressureProtocol::unitText(PressureProtocol::MmH2O) == QStringLiteral("mmH\u2082O"),
                    QStringLiteral("mmH2O display text is incorrect"))
        || !require(PressureProtocol::unitText(PressureProtocol::CmH2O) == QStringLiteral("cmH\u2082O"),
                    QStringLiteral("cmH2O display text is incorrect"))
        || !require(PressureProtocol::unitText(PressureProtocol::InH2O) == QStringLiteral("inH\u2082O"),
                    QStringLiteral("inH2O display text is incorrect"))
        || !require(PressureProtocol::unitText(PressureProtocol::MicroTorr) == QStringLiteral("\u03BCTorr"),
                    QStringLiteral("microTorr display text is incorrect"))
        || !require(static_cast<int>(PressureProtocol::UnitCount) == 17,
                    QStringLiteral("unit list should contain seventeen entries")))
        return 1;

    struct FormatCase {
        PressureProtocol::Unit unit;
        double pressureKPa;
        QString expected;
    };
    const FormatCase formatCases[] = {
        { PressureProtocol::Pa, 600.0, QStringLiteral("600000") },
        { PressureProtocol::HPa, 600.0, QStringLiteral("6000.0") },
        { PressureProtocol::KPa, 600.0, QStringLiteral("600.00") },
        { PressureProtocol::MPa, 600.0, QStringLiteral("0.60000") },
        { PressureProtocol::MBar, 600.0, QStringLiteral("6000.0") },
        { PressureProtocol::Bar, 600.0, QStringLiteral("6.0000") },
        { PressureProtocol::Psi, 600.0, QStringLiteral("87.0226") },
        { PressureProtocol::Atm, 600.0, QStringLiteral("5.9215396") },
        { PressureProtocol::KgfPerCm2, 600.0, QStringLiteral("6.11830") },
        { PressureProtocol::MmH2O, 600.0, QStringLiteral("61182.9728") },
        { PressureProtocol::CmH2O, 600.0, QStringLiteral("6118.2973") },
        { PressureProtocol::InH2O, 600.0, QStringLiteral("2408.77846") },
        { PressureProtocol::MmHg, 600.0, QStringLiteral("4500.3690") },
        { PressureProtocol::InHg, 600.0, QStringLiteral("177.17988") },
        { PressureProtocol::Torr, 600.0, QStringLiteral("4500.3701") },
        { PressureProtocol::MilliTorr, 600.0, QStringLiteral("4500370.1") },
        { PressureProtocol::MicroTorr, 100.0, QStringLiteral("750061683") }
    };
    for (const FormatCase &formatCase : formatCases) {
        if (!require(PressureProtocol::formatFromKPa(formatCase.pressureKPa, formatCase.unit)
                         == formatCase.expected,
                     QStringLiteral("display formatting failed for %1")
                         .arg(PressureProtocol::unitText(formatCase.unit))))
            return 1;
    }
    if (!require(!PressureProtocol::fitsNineDigitDisplay(600.0, PressureProtocol::MicroTorr),
                 QStringLiteral("600 kPa in microTorr should exceed nine digits"))
        || !require(PressureProtocol::fitsNineDigitDisplay(100.0, PressureProtocol::MicroTorr),
                    QStringLiteral("100 kPa in microTorr should fit nine digits"))
        || !require(PressureProtocol::formatFromKPa(123.456, PressureProtocol::Pa)
                        == QStringLiteral("123450"),
                    QStringLiteral("Pa display should use truncated 0.01 kPa increments"))
        || !require(PressureProtocol::formatFromKPa(1.239, PressureProtocol::KPa)
                        == QStringLiteral("1.23"),
                    QStringLiteral("positive kPa display should truncate instead of round"))
        || !require(PressureProtocol::formatFromKPa(-1.239, PressureProtocol::KPa)
                        == QStringLiteral("-1.23"),
                    QStringLiteral("negative kPa display should truncate toward zero"))
        || !require(PressureProtocol::formatFromKPa(1.2300, PressureProtocol::KPa)
                        == QStringLiteral("1.23"),
                    QStringLiteral("exact hundredths must survive floating-point normalization")))
        return 1;

    const QString startFrame = PressureProtocol::buildControlFrame(
        PressureProtocol::ControlStart, 1);
    if (!require(startFrame.startsWith(QStringLiteral("@C,START,000001*")),
                 QStringLiteral("START frame payload or sequence is incorrect"))
        || !require(startFrame.endsWith(QStringLiteral("\r\n")),
                    QStringLiteral("START frame terminator is incorrect")))
        return 1;

    const QString stopFrame = PressureProtocol::buildControlFrame(
        PressureProtocol::ControlStop, 1000002U);
    if (!require(stopFrame.startsWith(QStringLiteral("@C,STOP,000002*")),
                 QStringLiteral("control sequence wrap is incorrect"))
        || !require(PressureProtocol::buildControlFrame(
                        PressureProtocol::ControlUnknown, 1).isEmpty(),
                    QStringLiteral("unknown command should not produce a frame")))
        return 1;

    const PressureProtocol::Ack startAck = PressureProtocol::parseAckLine(
        buildAck(QStringLiteral("START"), QStringLiteral("OK"), 1, 0x00));
    if (!require(startAck.valid, QStringLiteral("valid START ACK was rejected"))
        || !require(startAck.ok, QStringLiteral("START ACK result was not OK"))
        || !require(startAck.command == PressureProtocol::ControlStart,
                    QStringLiteral("START ACK command was parsed incorrectly"))
        || !require(startAck.sequence == 1U, QStringLiteral("START ACK sequence was parsed incorrectly")))
        return 1;

    const PressureProtocol::Ack stopErrorAck = PressureProtocol::parseAckLine(
        buildAck(QStringLiteral("STOP"), QStringLiteral("ERR"), 9, 0x08));
    if (!require(stopErrorAck.valid, QStringLiteral("valid ERR ACK was rejected"))
        || !require(!stopErrorAck.ok, QStringLiteral("ERR ACK was parsed as OK"))
        || !require(stopErrorAck.command == PressureProtocol::ControlStop,
                    QStringLiteral("STOP ACK command was parsed incorrectly"))
        || !require(stopErrorAck.status == 0x08,
                    QStringLiteral("ACK status was parsed incorrectly")))
        return 1;

    QString corrupted = buildAck(QStringLiteral("START"), QStringLiteral("OK"), 7, 0x00).trimmed();
    corrupted[corrupted.size() - 1] = corrupted.endsWith(QLatin1Char('0')) ? QLatin1Char('1') : QLatin1Char('0');
    const PressureProtocol::Ack badCrcAck = PressureProtocol::parseAckLine(corrupted);
    if (!require(!badCrcAck.valid && badCrcAck.error.contains(QStringLiteral("CRC")),
                 QStringLiteral("corrupted ACK CRC was not rejected")))
        return 1;

    const PressureProtocol::Ack malformed = PressureProtocol::parseAckLine(
        QStringLiteral("@A,START,OK,1,00*0000"));
    if (!require(!malformed.valid, QStringLiteral("malformed ACK was accepted")))
        return 1;

    qInfo() << "SUCCESS unit formatting, nine-digit capacity, control frames and ACK parsing verified";
    qInfo().noquote() << startFrame.trimmed();
    qInfo().noquote() << stopFrame.trimmed();
    return 0;
}
