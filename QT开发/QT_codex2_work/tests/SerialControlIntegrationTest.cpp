#include "../PressureProtocol.h"
#include "../SerialManager.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSerialPort>
#include <QTimer>
#include <QDebug>

namespace {

QString buildAck(const QString &command, quint32 sequence)
{
    const QString payload = QStringLiteral("A,%1,OK,%2,00")
                                .arg(command)
                                .arg(sequence, 6, 10, QLatin1Char('0'));
    const quint16 crc = PressureProtocol::crc16CcittFalse(payload.toLatin1());
    return QStringLiteral("@%1*%2\r\n")
        .arg(payload)
        .arg(crc, 4, 16, QLatin1Char('0'))
        .toUpper();
}

bool parseControl(const QString &line, QString *command, quint32 *sequence, QString *error)
{
    static const QRegularExpression expression(
        QStringLiteral("^@C,(START|STOP),(\\d{6})\\*([0-9A-Fa-f]{4})$"));
    const QRegularExpressionMatch match = expression.match(line.trimmed());
    if (!match.hasMatch()) {
        *error = QStringLiteral("control frame format mismatch: %1").arg(line);
        return false;
    }

    bool sequenceOk = false;
    bool crcOk = false;
    const quint32 parsedSequence = match.captured(2).toUInt(&sequenceOk, 10);
    const quint32 receivedCrc = match.captured(3).toUInt(&crcOk, 16);
    const int star = line.indexOf(QLatin1Char('*'));
    const QByteArray payload = line.mid(1, star - 1).toLatin1();
    const quint16 calculatedCrc = PressureProtocol::crc16CcittFalse(payload);
    if (!sequenceOk || !crcOk || receivedCrc != calculatedCrc) {
        *error = QStringLiteral("control CRC or sequence invalid");
        return false;
    }

    *command = match.captured(1);
    *sequence = parsedSequence;
    return true;
}

}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 3) {
        qCritical() << "usage: serial_control_integration_test <ui-pty> <stm32-pty>";
        return 2;
    }

    const QString uiPort = app.arguments().at(1);
    const QString stm32Port = app.arguments().at(2);
    SerialManager manager;
    QSerialPort stm32;
    QByteArray stm32Rx;
    int acknowledgedCommands = 0;
    bool failed = false;

    stm32.setPortName(stm32Port);
    stm32.setBaudRate(115200);
    stm32.setDataBits(QSerialPort::Data8);
    stm32.setParity(QSerialPort::NoParity);
    stm32.setStopBits(QSerialPort::OneStop);
    stm32.setFlowControl(QSerialPort::NoFlowControl);
    if (!stm32.open(QIODevice::ReadWrite)) {
        qCritical() << "cannot open STM32 PTY:" << stm32.errorString();
        return 3;
    }
    if (!manager.open(uiPort, 115200)) {
        qCritical() << "cannot open UI PTY:" << manager.errorString();
        return 4;
    }

    QObject::connect(&manager, &SerialManager::errorOccurred, [&](const QString &error) {
        failed = true;
        qCritical().noquote() << QStringLiteral("SerialManager error: %1").arg(error);
        app.exit(5);
    });

    QObject::connect(&stm32, &QSerialPort::readyRead, [&]() {
        stm32Rx.append(stm32.readAll());
        int newline = -1;
        while ((newline = stm32Rx.indexOf('\n')) >= 0) {
            const QString line = QString::fromLatin1(stm32Rx.left(newline)).trimmed();
            stm32Rx.remove(0, newline + 1);
            QString command;
            QString error;
            quint32 sequence = 0;
            if (!parseControl(line, &command, &sequence, &error)) {
                failed = true;
                qCritical().noquote() << error;
                app.exit(6);
                return;
            }
            qInfo().noquote() << QStringLiteral("STM32_RX=%1").arg(line);
            const QByteArray ack = buildAck(command, sequence).toLatin1();
            if (stm32.write(ack) != ack.size()) {
                failed = true;
                qCritical() << "STM32 ACK write failed";
                app.exit(7);
                return;
            }
            stm32.flush();
        }
    });

    QObject::connect(&manager, &SerialManager::lineReceived, [&](const QString &line) {
        qInfo().noquote() << QStringLiteral("UI_RX=%1").arg(line);
        const PressureProtocol::Ack ack = PressureProtocol::parseAckLine(line);
        if (!ack.valid || !ack.ok) {
            failed = true;
            qCritical().noquote() << QStringLiteral("invalid ACK: %1").arg(ack.error);
            app.exit(8);
            return;
        }

        ++acknowledgedCommands;
        if (acknowledgedCommands == 1) {
            if (ack.command != PressureProtocol::ControlStart || ack.sequence != 42U) {
                failed = true;
                qCritical() << "START ACK mismatch";
                app.exit(9);
                return;
            }
            manager.writeFrame(PressureProtocol::buildControlFrame(
                PressureProtocol::ControlStop, 43U));
        } else if (acknowledgedCommands == 2) {
            if (ack.command != PressureProtocol::ControlStop || ack.sequence != 43U) {
                failed = true;
                qCritical() << "STOP ACK mismatch";
                app.exit(10);
                return;
            }
            qInfo() << "SUCCESS full-duplex START/ACK/STOP/ACK serial flow verified";
            app.quit();
        }
    });

    QTimer::singleShot(0, [&]() {
        if (!manager.writeFrame(PressureProtocol::buildControlFrame(
                PressureProtocol::ControlStart, 42U))) {
            failed = true;
            app.exit(11);
        }
    });
    QTimer::singleShot(5000, [&]() {
        failed = true;
        qCritical() << "serial integration test timeout";
        app.exit(12);
    });

    const int result = app.exec();
    manager.close();
    stm32.close();
    return failed ? (result == 0 ? 1 : result) : result;
}
