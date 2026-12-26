#ifndef NETWORKMANAGER_H
#define NETWORKMANAGER_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVector>

class QTimer;

struct WifiNetworkInfo
{
    QString ssid;
    int signalPercent = 0;
    QString security;
};

class NetworkManager : public QObject
{
    Q_OBJECT

public:
    explicit NetworkManager(QObject *parent = nullptr);

    QString currentWifiIp() const;
    QString currentWifiSsid() const;
    QString accessUrl(quint16 port) const;
    bool operationInProgress() const;

public slots:
    void scanWifi();
    void connectToWifi(const QString &ssid, const QString &password);
    void refreshNetworkState();

signals:
    void wifiScanStarted();
    void wifiScanFinished(const QVector<WifiNetworkInfo> &networks, const QString &message);
    void wifiConnectionFinished(bool success, const QString &message);
    void networkStateChanged(const QString &ssid, const QString &ipv4Address);
    void busyChanged(bool busy);

private slots:
    void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void handleProcessError(QProcess::ProcessError error);

private:
    enum Operation {
        NoOperation,
        ScanOperation,
        ConnectOperation
    };

    static QStringList splitNmcliFields(const QString &line);
    static QString normalizedSecurity(const QString &security);
    static bool interfaceHasUsableIpv4(const QString &interfaceName, QString *address);
    void finishOperation(bool processSucceeded, const QString &standardOutput,
                         const QString &standardError);
    void setBusy(bool busy);

private:
    QProcess *m_process;
    QTimer *m_stateTimer;
    Operation m_operation;
    QString m_pendingSsid;
    QString m_lastSsid;
    QString m_lastIp;
    bool m_busy;
};

Q_DECLARE_METATYPE(WifiNetworkInfo)
Q_DECLARE_METATYPE(QVector<WifiNetworkInfo>)

#endif // NETWORKMANAGER_H
