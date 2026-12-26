#include "SerialManager.h"

#include <QIODevice>
#include <QSerialPortInfo>
#include <QTimer>

namespace {
const quint16 kSiliconLabsVendorId = 0x10C4;
const quint16 kCp210xProductId = 0xEA60;
// The currently commissioned product adapter. A unique VID/PID match is still
// accepted so a service replacement works; this serial is used to disambiguate
// only when more than one CP210x bridge is connected.
const char kPreferredCp2102nSerial[] = "0e7fbcad81ceed11bcd9e437cda106c3";
const int kAutomaticBaudRate = 115200;
const int kDiscoveryIntervalMs = 1000;
}

SerialManager::SerialManager(QObject *parent)
    : QObject(parent),
      m_serial(new QSerialPort(this)),
      m_discoveryTimer(new QTimer(this)),
      m_autoConnectEnabled(false),
      m_wasEverConnected(false),
      m_closingPort(false),
      m_openedAutomatically(false),
      m_connectionState(Searching)
{
    m_discoveryTimer->setObjectName(QStringLiteral("serialAutoDiscoveryTimer"));
    m_discoveryTimer->setInterval(kDiscoveryIntervalMs);

    connect(m_serial, &QSerialPort::readyRead, this, &SerialManager::handleReadyRead);
    connect(m_serial, QOverload<QSerialPort::SerialPortError>::of(&QSerialPort::error),
            this, &SerialManager::handleSerialError);
    connect(m_discoveryTimer, &QTimer::timeout,
            this, &SerialManager::scanAndAutoConnect);
}

SerialManager::~SerialManager()
{
    stopAutoDiscovery();
    closePort(false, false);
}

QList<SerialManager::PortInfo> SerialManager::availablePorts() const
{
    QList<PortInfo> result;
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports) {
        PortInfo item;
        item.portName = info.portName();
        item.systemLocation = info.systemLocation();
        item.description = info.description();
        item.manufacturer = info.manufacturer();
        item.serialNumber = info.serialNumber();
        item.hasVendorIdentifier = info.hasVendorIdentifier();
        item.hasProductIdentifier = info.hasProductIdentifier();
        if (item.hasVendorIdentifier)
            item.vendorIdentifier = info.vendorIdentifier();
        if (item.hasProductIdentifier)
            item.productIdentifier = info.productIdentifier();
        item.targetUsbSerial = isTargetUsbSerial(item);

        item.displayName = item.portName;
        if (!item.description.isEmpty())
            item.displayName += QStringLiteral(" - ") + item.description;
        if (item.hasVendorIdentifier && item.hasProductIdentifier) {
            item.displayName += QStringLiteral(" [%1:%2]")
                                    .arg(item.vendorIdentifier, 4, 16, QLatin1Char('0'))
                                    .arg(item.productIdentifier, 4, 16, QLatin1Char('0'))
                                    .toUpper();
        }
        if (item.targetUsbSerial)
            item.displayName += QStringLiteral("  [CP2102N 自动目标]");
        result.append(item);
    }
    return result;
}

bool SerialManager::open(const QString &portName, int baudRate)
{
    return openPort(portName, baudRate, false);
}

bool SerialManager::openPort(const QString &portName, int baudRate, bool automatic)
{
    if (portName.trimmed().isEmpty()) {
        const QString message = QStringLiteral("串口名称为空，无法打开。");
        setConnectionState(Fault, message);
        emit errorOccurred(message);
        return false;
    }

    if (m_serial->isOpen())
        closePort(false, false);

    m_rxBuffer.clear();
    m_serial->setPortName(portName);
    m_serial->setBaudRate(baudRate);
    m_serial->setDataBits(QSerialPort::Data8);
    m_serial->setParity(QSerialPort::NoParity);
    m_serial->setStopBits(QSerialPort::OneStop);
    m_serial->setFlowControl(QSerialPort::NoFlowControl);
    setConnectionState(Opening,
                       QStringLiteral("正在打开 %1（%2 bps，8N1）...")
                           .arg(portName).arg(baudRate));

    if (!m_serial->open(QIODevice::ReadWrite)) {
        const QString message = QStringLiteral("无法打开串口 %1：%2")
                                    .arg(portName, m_serial->errorString());
        setConnectionState(Fault, message);
        emit errorOccurred(message);
        return false;
    }

    m_openedAutomatically = automatic;
    m_wasEverConnected = true;
    const QString message = automatic
        ? QStringLiteral("已自动连接产品 USB 串口：%1，115200 bps，等待开始测量。").arg(portName)
        : QStringLiteral("串口已打开：%1，%2 bps，等待开始测量。").arg(portName).arg(baudRate);
    setConnectionState(ConnectedIdle, message);
    emit statusChanged(message);
    emit portOpened(portName, baudRate, automatic);
    return true;
}

void SerialManager::close()
{
    closePort(false, true);
}

void SerialManager::closePort(bool unexpected, bool announce)
{
    if (!m_serial->isOpen()) {
        m_rxBuffer.clear();
        return;
    }

    const QString name = m_serial->portName();
    m_closingPort = true;
    m_serial->close();
    m_closingPort = false;
    m_rxBuffer.clear();
    m_openedAutomatically = false;

    if (announce) {
        const QString message = unexpected
            ? QStringLiteral("设备 %1 已断开。").arg(name)
            : QStringLiteral("串口已关闭：%1").arg(name);
        emit statusChanged(message);
    }
    emit portClosed(name, unexpected);

    if (m_autoConnectEnabled) {
        setConnectionState(m_wasEverConnected ? Reconnecting : Searching,
                           unexpected
                               ? QStringLiteral("设备已断开，正在重新查找 CP2102N...")
                               : QStringLiteral("正在查找 CP2102N USB 串口..."));
    }
}

bool SerialManager::isOpen() const
{
    return m_serial->isOpen();
}

QString SerialManager::portName() const
{
    return m_serial->portName();
}

QString SerialManager::errorString() const
{
    return m_serial->errorString();
}

bool SerialManager::writeFrame(const QString &frame)
{
    if (!m_serial->isOpen() || !m_serial->isWritable()) {
        emit errorOccurred(QStringLiteral("串口未打开或不可写。"));
        return false;
    }

    const QByteArray data = frame.toLatin1();
    if (data.isEmpty()) {
        emit errorOccurred(QStringLiteral("不能发送空串口帧。"));
        return false;
    }

    const qint64 queued = m_serial->write(data);
    if (queued != data.size()) {
        emit errorOccurred(QStringLiteral("串口帧写入队列失败：%1/%2 字节")
                               .arg(queued).arg(data.size()));
        return false;
    }

    m_serial->flush();
    if (m_serial->bytesToWrite() > 0
        && !m_serial->waitForBytesWritten(250)
        && m_serial->bytesToWrite() > 0) {
        emit errorOccurred(QStringLiteral("串口帧发送超时。"));
        return false;
    }
    return true;
}

void SerialManager::setAutoConnectEnabled(bool enabled)
{
    if (m_autoConnectEnabled == enabled)
        return;

    m_autoConnectEnabled = enabled;
    if (enabled) {
        startAutoDiscovery();
    } else {
        stopAutoDiscovery();
        if (m_serial->isOpen()) {
            setConnectionState(ConnectedIdle,
                               QStringLiteral("已切换到手动维护模式，当前串口保持连接。"));
        } else {
            setConnectionState(Searching,
                               QStringLiteral("自动连接已关闭，可手动选择串口。"));
        }
    }
}

bool SerialManager::autoConnectEnabled() const
{
    return m_autoConnectEnabled;
}

void SerialManager::startAutoDiscovery()
{
    m_autoConnectEnabled = true;
    if (!m_discoveryTimer->isActive())
        m_discoveryTimer->start();
    if (!m_serial->isOpen()) {
        setConnectionState(m_wasEverConnected ? Reconnecting : Searching,
                           m_wasEverConnected
                               ? QStringLiteral("正在重新查找 CP2102N USB 串口...")
                               : QStringLiteral("正在查找 CP2102N USB 串口..."));
    }
    QTimer::singleShot(0, this, &SerialManager::scanAndAutoConnect);
}

void SerialManager::stopAutoDiscovery()
{
    m_discoveryTimer->stop();
}

void SerialManager::restartAutoDiscovery()
{
    if (!m_autoConnectEnabled)
        m_autoConnectEnabled = true;
    if (m_serial->isOpen())
        closePort(false, false);
    else
        m_rxBuffer.clear();
    setConnectionState(m_wasEverConnected ? Reconnecting : Searching,
                       QStringLiteral("正在重新扫描 CP2102N USB 串口..."));
    if (!m_discoveryTimer->isActive())
        m_discoveryTimer->start();
    QTimer::singleShot(0, this, &SerialManager::scanAndAutoConnect);
}

SerialManager::ConnectionState SerialManager::connectionState() const
{
    return m_connectionState;
}

QString SerialManager::connectionStateMessage() const
{
    return m_connectionStateMessage;
}

int SerialManager::automaticBaudRate()
{
    return kAutomaticBaudRate;
}

bool SerialManager::isTargetUsbSerial(const PortInfo &port)
{
    // Hardware identifiers are authoritative whenever Qt exposes them.
    if (port.hasVendorIdentifier && port.hasProductIdentifier) {
        return port.vendorIdentifier == kSiliconLabsVendorId
               && port.productIdentifier == kCp210xProductId;
    }

    // Some Linux/Qt combinations omit VID/PID. Keep the fallback deliberately
    // strict so an unrelated ttyUSB device is never selected by name alone.
    const QString identity = (port.description + QLatin1Char(' ')
                              + port.manufacturer).toLower();
    const bool ttyUsbPort = port.portName.startsWith(QStringLiteral("ttyUSB"))
                            || port.systemLocation.contains(QStringLiteral("/dev/ttyUSB"));
    return ttyUsbPort
           && (identity.contains(QStringLiteral("cp2102"))
               || identity.contains(QStringLiteral("cp2102n"))
               || identity.contains(QStringLiteral("cp210x"))
               || identity.contains(QStringLiteral("silicon labs"))
               || identity.contains(QStringLiteral("usb to uart")));
}

QList<SerialManager::PortInfo> SerialManager::targetPorts(const QList<PortInfo> &ports) const
{
    QList<PortInfo> result;
    for (const PortInfo &port : ports) {
        if (port.targetUsbSerial)
            result.append(port);
    }
    return result;
}

bool SerialManager::currentPortStillPresent(const QList<PortInfo> &ports) const
{
    if (!m_serial->isOpen())
        return false;
    const QString current = m_serial->portName();
    for (const PortInfo &port : ports) {
        if (port.portName == current)
            return true;
    }
    return false;
}

void SerialManager::scanAndAutoConnect()
{
    if (!m_autoConnectEnabled)
        return;

    const QList<PortInfo> ports = availablePorts();
    if (m_serial->isOpen()) {
        if (!currentPortStillPresent(ports)) {
            const QString name = m_serial->portName();
            closePort(true, false);
            const QString message = QStringLiteral("CP2102N %1 已拔出，正在自动重连...").arg(name);
            setConnectionState(Reconnecting, message);
            emit errorOccurred(message);
        }
        return;
    }

    const QList<PortInfo> candidates = targetPorts(ports);
    if (candidates.isEmpty()) {
        setConnectionState(m_wasEverConnected ? Reconnecting : Searching,
                           m_wasEverConnected
                               ? QStringLiteral("未发现 CP2102N，正在等待设备重新插入...")
                               : QStringLiteral("正在查找 CP2102N USB 串口（VID 10C4，PID EA60）..."));
        return;
    }

    if (candidates.size() > 1) {
        QList<PortInfo> preferred;
        const QString preferredSerial = QString::fromLatin1(kPreferredCp2102nSerial);
        for (const PortInfo &port : candidates) {
            if (port.serialNumber.compare(preferredSerial, Qt::CaseInsensitive) == 0)
                preferred.append(port);
        }
        if (preferred.size() == 1) {
            openPort(preferred.first().portName, automaticBaudRate(), true);
            return;
        }

        setConnectionState(Fault,
                           QStringLiteral("发现 %1 个 CP2102N，且无法按产品序列号唯一识别；为避免误连接，请在调试页切换到手动模式。")
                               .arg(candidates.size()));
        return;
    }

    openPort(candidates.first().portName, automaticBaudRate(), true);
}

void SerialManager::setConnectionState(ConnectionState state, const QString &message)
{
    if (m_connectionState == state && m_connectionStateMessage == message)
        return;
    m_connectionState = state;
    m_connectionStateMessage = message;
    emit connectionStateChanged(state, message);
}

void SerialManager::handleReadyRead()
{
    const QByteArray bytes = m_serial->readAll();
    if (bytes.isEmpty())
        return;

    emit rawBytesReceived(bytes);
    m_rxBuffer.append(bytes);

    int newlineIndex = -1;
    while ((newlineIndex = m_rxBuffer.indexOf('\n')) >= 0) {
        QByteArray lineBytes = m_rxBuffer.left(newlineIndex);
        m_rxBuffer.remove(0, newlineIndex + 1);
        lineBytes = lineBytes.trimmed();
        if (!lineBytes.isEmpty())
            emit lineReceived(QString::fromUtf8(lineBytes));
    }

    if (m_rxBuffer.size() > 4096) {
        m_rxBuffer.clear();
        emit errorOccurred(QStringLiteral("串口接收缓冲区超过 4096 字节，已清空。"));
    }
}

void SerialManager::handleSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError || m_closingPort)
        return;

    const QString message = m_serial->errorString();
    const bool connectionLost = error == QSerialPort::ResourceError
                                || error == QSerialPort::DeviceNotFoundError
                                || error == QSerialPort::PermissionError;
    if (connectionLost) {
        const QString name = m_serial->portName();
        closePort(true, false);
        const QString detail = QStringLiteral("串口 %1 连接异常：%2")
                                   .arg(name, message);
        setConnectionState(m_autoConnectEnabled ? Reconnecting : Fault,
                           m_autoConnectEnabled
                               ? detail + QStringLiteral("；正在自动重连...")
                               : detail);
        emit errorOccurred(detail);
        return;
    }

    emit errorOccurred(message);
}
