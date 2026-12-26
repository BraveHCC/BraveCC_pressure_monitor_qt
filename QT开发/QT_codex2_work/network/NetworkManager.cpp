#include "NetworkManager.h"

#include <QAbstractSocket>
#include <QHostAddress>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>
#include <QTimer>

#include <algorithm>

NetworkManager::NetworkManager(QObject *parent)
    : QObject(parent),
      m_process(new QProcess(this)),
      m_stateTimer(new QTimer(this)),
      m_operation(NoOperation),
      m_busy(false)
{
    qRegisterMetaType<QVector<WifiNetworkInfo> >("QVector<WifiNetworkInfo>");

    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    QProcessEnvironment nmcliEnvironment = QProcessEnvironment::systemEnvironment();
    nmcliEnvironment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    nmcliEnvironment.insert(QStringLiteral("LANG"), QStringLiteral("C"));
    m_process->setProcessEnvironment(nmcliEnvironment);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &NetworkManager::handleProcessFinished);
    connect(m_process, &QProcess::errorOccurred,
            this, &NetworkManager::handleProcessError);

    m_stateTimer->setInterval(2000);
    connect(m_stateTimer, &QTimer::timeout, this, &NetworkManager::refreshNetworkState);
    m_stateTimer->start();
    QTimer::singleShot(0, this, &NetworkManager::refreshNetworkState);
}

bool NetworkManager::interfaceHasUsableIpv4(const QString &interfaceName, QString *address)
{
    const QNetworkInterface interface = QNetworkInterface::interfaceFromName(interfaceName);
    if (!interface.isValid()
        || !(interface.flags() & QNetworkInterface::IsUp)
        || !(interface.flags() & QNetworkInterface::IsRunning)) {
        return false;
    }

    for (const QNetworkAddressEntry &entry : interface.addressEntries()) {
        const QHostAddress ip = entry.ip();
        if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLoopback())
            continue;
        if (address)
            *address = ip.toString();
        return true;
    }
    return false;
}

QString NetworkManager::currentWifiIp() const
{
    QString address;
    if (interfaceHasUsableIpv4(QStringLiteral("wlan0"), &address))
        return address;

    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &interface : interfaces) {
        if (!(interface.flags() & QNetworkInterface::IsUp)
            || !(interface.flags() & QNetworkInterface::IsRunning)
            || interface.flags().testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const QString name = interface.name().toLower();
        if (!name.startsWith(QStringLiteral("wl")))
            continue;
        if (interfaceHasUsableIpv4(interface.name(), &address))
            return address;
    }
    return QString();
}

QString NetworkManager::currentWifiSsid() const
{
    QProcess process;
    QProcessEnvironment nmcliEnvironment = QProcessEnvironment::systemEnvironment();
    nmcliEnvironment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    nmcliEnvironment.insert(QStringLiteral("LANG"), QStringLiteral("C"));
    process.setProcessEnvironment(nmcliEnvironment);
    process.start(QStringLiteral("nmcli"),
                  QStringList() << QStringLiteral("-t")
                                << QStringLiteral("-f")
                                << QStringLiteral("ACTIVE,SSID")
                                << QStringLiteral("device")
                                << QStringLiteral("wifi"));
    if (!process.waitForStarted(500) || !process.waitForFinished(1200))
        return QString();

    const QString output = QString::fromUtf8(process.readAllStandardOutput());
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList fields = splitNmcliFields(line.trimmed());
        if (fields.size() >= 2 && fields.at(0).compare(QStringLiteral("yes"), Qt::CaseInsensitive) == 0)
            return fields.mid(1).join(QStringLiteral(":"));
    }
    return QString();
}

QString NetworkManager::accessUrl(quint16 port) const
{
    const QString ip = currentWifiIp();
    if (ip.isEmpty())
        return QString();
    return QStringLiteral("http://%1:%2").arg(ip).arg(port);
}

bool NetworkManager::operationInProgress() const
{
    return m_busy;
}

void NetworkManager::scanWifi()
{
    if (m_busy) {
        emit wifiScanFinished(QVector<WifiNetworkInfo>(),
                              QStringLiteral("网络操作正在进行，请稍候。"));
        return;
    }

    m_operation = ScanOperation;
    setBusy(true);
    emit wifiScanStarted();
    m_process->start(QStringLiteral("nmcli"),
                     QStringList() << QStringLiteral("-t")
                                   << QStringLiteral("--escape")
                                   << QStringLiteral("yes")
                                   << QStringLiteral("-f")
                                   << QStringLiteral("SSID,SIGNAL,SECURITY")
                                   << QStringLiteral("device")
                                   << QStringLiteral("wifi")
                                   << QStringLiteral("list")
                                   << QStringLiteral("--rescan")
                                   << QStringLiteral("yes"));
}

void NetworkManager::connectToWifi(const QString &ssid, const QString &password)
{
    const QString trimmedSsid = ssid.trimmed();
    if (trimmedSsid.isEmpty()) {
        emit wifiConnectionFinished(false, QStringLiteral("请先选择 WiFi。"));
        return;
    }
    if (m_busy) {
        emit wifiConnectionFinished(false, QStringLiteral("网络操作正在进行，请稍候。"));
        return;
    }

    QStringList arguments;
    arguments << QStringLiteral("device") << QStringLiteral("wifi")
              << QStringLiteral("connect") << trimmedSsid;
    if (!password.isEmpty())
        arguments << QStringLiteral("password") << password;

    m_pendingSsid = trimmedSsid;
    m_operation = ConnectOperation;
    setBusy(true);
    m_process->start(QStringLiteral("nmcli"), arguments);
}

void NetworkManager::refreshNetworkState()
{
    const QString ip = currentWifiIp();
    QString ssid = m_lastSsid;
    if (ip != m_lastIp || ssid.isEmpty())
        ssid = currentWifiSsid();

    if (ip == m_lastIp && ssid == m_lastSsid)
        return;

    m_lastIp = ip;
    m_lastSsid = ssid;
    emit networkStateChanged(m_lastSsid, m_lastIp);
}

void NetworkManager::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    const QString output = QString::fromUtf8(m_process->readAllStandardOutput()).trimmed();
    const QString error = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    finishOperation(exitStatus == QProcess::NormalExit && exitCode == 0, output, error);
}

void NetworkManager::handleProcessError(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart) {
        const Operation failedOperation = m_operation;
        m_operation = NoOperation;
        setBusy(false);
        const QString message = QStringLiteral("无法启动 nmcli，请确认树莓派已安装并启用 NetworkManager。");
        if (failedOperation == ScanOperation)
            emit wifiScanFinished(QVector<WifiNetworkInfo>(), message);
        else if (failedOperation == ConnectOperation)
            emit wifiConnectionFinished(false, message);
    }
}

QStringList NetworkManager::splitNmcliFields(const QString &line)
{
    QStringList fields;
    QString current;
    bool escaped = false;
    for (const QChar character : line) {
        if (escaped) {
            current.append(character);
            escaped = false;
        } else if (character == QLatin1Char('\\')) {
            escaped = true;
        } else if (character == QLatin1Char(':')) {
            fields.append(current);
            current.clear();
        } else {
            current.append(character);
        }
    }
    if (escaped)
        current.append(QLatin1Char('\\'));
    fields.append(current);
    return fields;
}

QString NetworkManager::normalizedSecurity(const QString &security)
{
    const QString trimmed = security.trimmed();
    return trimmed.isEmpty() || trimmed == QStringLiteral("--")
               ? QStringLiteral("开放网络")
               : trimmed;
}

void NetworkManager::finishOperation(bool processSucceeded, const QString &standardOutput,
                                     const QString &standardError)
{
    const Operation completedOperation = m_operation;
    m_operation = NoOperation;
    setBusy(false);

    if (completedOperation == ScanOperation) {
        if (!processSucceeded) {
            emit wifiScanFinished(QVector<WifiNetworkInfo>(),
                                  standardError.isEmpty()
                                      ? QStringLiteral("WiFi 扫描失败。")
                                      : QStringLiteral("WiFi 扫描失败：%1").arg(standardError));
            return;
        }

        QVector<WifiNetworkInfo> networks;
        QSet<QString> seenSsids;
        const QStringList lines = standardOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            const QStringList fields = splitNmcliFields(line.trimmed());
            if (fields.size() < 3)
                continue;
            const QString ssid = fields.at(0).trimmed();
            if (ssid.isEmpty() || seenSsids.contains(ssid))
                continue;

            bool signalOk = false;
            const int signal = fields.at(1).toInt(&signalOk);
            WifiNetworkInfo info;
            info.ssid = ssid;
            info.signalPercent = signalOk ? qBound(0, signal, 100) : 0;
            info.security = normalizedSecurity(fields.mid(2).join(QStringLiteral(":")));
            networks.append(info);
            seenSsids.insert(ssid);
        }
        std::sort(networks.begin(), networks.end(), [](const WifiNetworkInfo &left,
                                                       const WifiNetworkInfo &right) {
            return left.signalPercent > right.signalPercent;
        });
        emit wifiScanFinished(networks,
                              networks.isEmpty()
                                  ? QStringLiteral("未扫描到可用 WiFi。")
                                  : QStringLiteral("已发现 %1 个 WiFi。请选择网络并输入密码。")
                                        .arg(networks.size()));
        refreshNetworkState();
        return;
    }

    if (completedOperation == ConnectOperation) {
        if (processSucceeded) {
            m_lastSsid = m_pendingSsid;
            emit wifiConnectionFinished(true,
                                        QStringLiteral("已连接到 WiFi：%1").arg(m_pendingSsid));
            QTimer::singleShot(350, this, &NetworkManager::refreshNetworkState);
        } else {
            emit wifiConnectionFinished(false,
                                        standardError.isEmpty()
                                            ? QStringLiteral("WiFi 连接失败，请检查密码和信号。")
                                            : QStringLiteral("WiFi 连接失败：%1").arg(standardError));
        }
        m_pendingSsid.clear();
    }
}

void NetworkManager::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged(m_busy);
}
