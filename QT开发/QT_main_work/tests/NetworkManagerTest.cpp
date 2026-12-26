#include "network/NetworkManager.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTextStream>
#include <QTimer>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);

    NetworkManager manager;
    const QString ip = manager.currentWifiIp();
    const QString ssid = manager.currentWifiSsid();
    if (!ip.isEmpty() && ssid.isEmpty())
        return 1;
    if (!ip.isEmpty() && manager.accessUrl(8080) != QStringLiteral("http://%1:8080").arg(ip))
        return 2;

    bool completed = false;
    QVector<WifiNetworkInfo> discovered;
    QString resultMessage;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&manager, &NetworkManager::wifiScanFinished, &loop,
                     [&](const QVector<WifiNetworkInfo> &networks, const QString &message) {
        completed = true;
        discovered = networks;
        resultMessage = message;
        loop.quit();
    });

    timeout.start(15000);
    manager.scanWifi();
    loop.exec();
    if (!completed || discovered.isEmpty()) {
        QTextStream(stderr) << "WiFi scan failed: " << resultMessage << "\n";
        return 3;
    }

    if (!ssid.isEmpty()) {
        bool foundCurrent = false;
        for (const WifiNetworkInfo &network : discovered) {
            if (network.ssid == ssid) {
                foundCurrent = true;
                break;
            }
        }
        if (!foundCurrent)
            return 4;
    }

    out << "SUCCESS current WiFi=" << ssid << ", IPv4=" << ip
        << ", scanned networks=" << discovered.size() << "\n";
    return 0;
}
