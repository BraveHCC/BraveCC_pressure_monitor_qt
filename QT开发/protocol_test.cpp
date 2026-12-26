#include "PressureProtocol.h"

#include <QCoreApplication>
#include <QDebug>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    int failed = 0;
    const QByteArray payload("P,123.4567,kPa,000123,00");
    const quint16 crc = PressureProtocol::crc16CcittFalse(payload);
    if (crc != 0x3B85) {
        qCritical() << "CRC check failed" << QString::number(crc, 16);
        ++failed;
    }

    const QString frame = PressureProtocol::buildPressureFrame(123.4567, 123, PressureProtocol::StatusNormal);
    if (frame != QStringLiteral("@P,123.4567,kPa,000123,00*3B85\r\n")) {
        qCritical() << "frame build failed" << frame;
        ++failed;
    }

    const PressureProtocol::Sample good = PressureProtocol::parseLine(frame);
    if (!good.valid || good.sequence != 123 || good.status != 0 || good.pressureKPa != 123.4567) {
        qCritical() << "valid frame parse failed" << good.error;
        ++failed;
    }

    QString corrupt = frame;
    corrupt.replace(QStringLiteral("3B85"), QStringLiteral("3B84"));
    if (PressureProtocol::parseLine(corrupt).valid) {
        qCritical() << "bad CRC was accepted";
        ++failed;
    }

    if (PressureProtocol::parseLine(QStringLiteral("P:123.4567")).valid) {
        qCritical() << "legacy frame was accepted";
        ++failed;
    }

    const QString faultFrame = PressureProtocol::buildPressureFrame(0.0, 124, PressureProtocol::StatusDataInvalid);
    const PressureProtocol::Sample fault = PressureProtocol::parseLine(faultFrame);
    if (!fault.valid || !PressureProtocol::statusIndicatesInvalidData(fault.status)) {
        qCritical() << "fault status test failed";
        ++failed;
    }

    qInfo() << (failed == 0 ? "ALL_PROTOCOL_TESTS_PASSED" : "PROTOCOL_TESTS_FAILED") << failed;
    return failed == 0 ? 0 : 1;
}