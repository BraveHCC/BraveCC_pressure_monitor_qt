#include "web/MobileWebServer.h"
#include "PressureProtocol.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QTextStream>
#include <QTimer>
#include <QtMath>

namespace {
QByteArray request(MobileWebServer &server, const QByteArray &method,
                   const QByteArray &path, bool *timedOut = nullptr)
{
    if (timedOut)
        *timedOut = false;

    QTcpSocket socket;
    QByteArray response;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);

    QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
        if (timedOut)
            *timedOut = true;
        socket.abort();
        loop.quit();
    });
    QObject::connect(&socket, &QTcpSocket::connected, &loop, [&]() {
        const QByteArray message = method + " " + path
            + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
        socket.write(message);
        socket.flush();
    });
    QObject::connect(&socket, &QTcpSocket::readyRead, &loop, [&]() {
        response.append(socket.readAll());
    });
    QObject::connect(&socket, &QTcpSocket::disconnected, &loop, [&]() {
        response.append(socket.readAll());
        loop.quit();
    });
    QObject::connect(&socket, &QAbstractSocket::errorOccurred,
                     &loop, [&]() {
        if (socket.state() == QAbstractSocket::UnconnectedState)
            loop.quit();
    });

    timeout.start(3000);
    socket.connectToHost(QStringLiteral("127.0.0.1"), server.serverPort());
    loop.exec();
    timeout.stop();
    return response;
}

QByteArray responseBody(const QByteArray &response)
{
    const int separator = response.indexOf("\r\n\r\n");
    return separator >= 0 ? response.mid(separator + 4) : QByteArray();
}

QJsonObject jsonBody(const QByteArray &response, bool *ok = nullptr)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(responseBody(response), &error);
    const bool valid = error.error == QJsonParseError::NoError && document.isObject();
    if (ok)
        *ok = valid;
    return valid ? document.object() : QJsonObject();
}

bool nearlyEqual(double left, double right, double tolerance)
{
    return qAbs(left - right) <= tolerance;
}
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);

    MobileWebServer server;
    if (!server.start(0) || !server.isRunning() || server.serverPort() == 0)
        return 1;

    bool timedOut = false;
    QByteArray response = request(server, "GET", "/", &timedOut);
    if (timedOut || !response.startsWith("HTTP/1.1 200 OK")
        || !responseBody(response).contains("/api/latest")
        || !responseBody(response).contains("/api/history")
        || !responseBody(response).contains("<canvas"))
        return 2;

    MobilePressureSample sample;
    sample.pressureKPa = 12.34;
    sample.statusText = QStringLiteral("??");
    sample.sequence = 7;
    sample.hasData = true;
    sample.acquiring = true;
    sample.serialOpen = true;
    sample.timestamp = QDateTime::fromMSecsSinceEpoch(1000);
    server.updateLatestSample(sample);

    bool jsonOk = false;
    QJsonObject latest = jsonBody(request(server, "GET", "/api/latest"), &jsonOk);
    if (!jsonOk || !latest.value("hasData").toBool()
        || latest.value("unit").toString() != QStringLiteral("kPa")
        || latest.value("displayText").toString() != QStringLiteral("12.34")
        || !nearlyEqual(latest.value("displayValue").toDouble(), 12.34, 1e-9)
        || latest.value("sequence").toInt() != 7
        || !latest.value("acquiring").toBool()
        || !latest.value("serialOpen").toBool())
        return 3;

    // Add 305 fresh points. Together with the initial point this verifies that
    // only the newest 300 samples are retained.
    for (int index = 1; index <= 305; ++index) {
        sample.pressureKPa = index / 10.0;
        sample.sequence = static_cast<quint32>(index);
        sample.timestamp = QDateTime::fromMSecsSinceEpoch(1000LL + index * 500LL);
        server.updateLatestSample(sample);
    }

    QJsonObject history = jsonBody(request(server, "GET", "/api/history"), &jsonOk);
    const QJsonArray kPaPoints = history.value("points").toArray();
    if (!jsonOk || history.value("count").toInt() != 300 || kPaPoints.size() != 300
        || kPaPoints.first().toObject().value("sequence").toInt() != 6
        || kPaPoints.last().toObject().value("sequence").toInt() != 305)
        return 4;

    server.setDisplayUnit(PressureProtocol::Pa);
    latest = jsonBody(request(server, "GET", "/api/latest"), &jsonOk);
    history = jsonBody(request(server, "GET", "/api/history"), &jsonOk);
    const QJsonArray paPoints = history.value("points").toArray();
    if (!jsonOk || latest.value("unit").toString() != QStringLiteral("Pa")
        || latest.value("displayText").toString() != QStringLiteral("30500")
        || !nearlyEqual(latest.value("displayValue").toDouble(), 30500.0, 1e-6)
        || history.value("unit").toString() != QStringLiteral("Pa")
        || !nearlyEqual(paPoints.last().toObject().value("v").toDouble(), 30500.0, 1e-6))
        return 5;

    server.setDisplayUnit(PressureProtocol::MmH2O);
    history = jsonBody(request(server, "GET", "/api/history"), &jsonOk);
    const double expectedMmH2O = PressureProtocol::convertFromKPa(30.5, PressureProtocol::MmH2O);
    const QString waterUnit = history.value("unit").toString();
    const double actualMmH2O = history.value("points").toArray().last().toObject().value("v").toDouble();
    if (!jsonOk || waterUnit != PressureProtocol::unitText(PressureProtocol::MmH2O)
        || !nearlyEqual(actualMmH2O, expectedMmH2O, 1e-6)) {
        QTextStream(stderr) << "mmH2O actual unit=" << waterUnit
                            << " expected unit=" << PressureProtocol::unitText(PressureProtocol::MmH2O)
                            << " actual value=" << QString::number(actualMmH2O, 'g', 17)
                            << " expected value=" << QString::number(expectedMmH2O, 'g', 17) << "\n";
        return 6;
    }

    server.clearLiveSample(QStringLiteral("?????"));
    latest = jsonBody(request(server, "GET", "/api/latest"), &jsonOk);
    history = jsonBody(request(server, "GET", "/api/history"), &jsonOk);
    if (!jsonOk || latest.value("hasData").toBool()
        || latest.value("acquiring").toBool()
        || latest.value("status").toString() != QStringLiteral("?????")
        || !nearlyEqual(latest.value("displayValue").toDouble(), 0.0, 1e-9)
        || history.value("count").toInt() != 300)
        return 7;

    response = request(server, "POST", "/api/latest");
    if (!response.startsWith("HTTP/1.1 405 Method Not Allowed"))
        return 8;
    response = request(server, "GET", "/missing");
    if (!response.startsWith("HTTP/1.1 404 Not Found"))
        return 9;

    server.stop();
    if (server.isRunning() || server.serverPort() != 0)
        return 10;

    out << "SUCCESS mobile web home page, latest/history APIs, 300-point retention, "
           "unit conversion, stop-to-zero state and HTTP error handling verified\n";
    return 0;
}
