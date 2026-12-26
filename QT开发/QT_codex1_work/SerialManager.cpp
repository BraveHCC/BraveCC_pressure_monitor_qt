#include "SerialManager.h"

#include <QIODevice>
#include <QSerialPortInfo>

SerialManager::SerialManager(QObject *parent)
    : QObject(parent),
      m_serial(new QSerialPort(this))
{
    connect(m_serial, &QSerialPort::readyRead, this, &SerialManager::handleReadyRead);
    connect(m_serial, QOverload<QSerialPort::SerialPortError>::of(&QSerialPort::error),
            this, &SerialManager::handleSerialError);
}

SerialManager::~SerialManager()
{
    close();
}

QList<SerialManager::PortInfo> SerialManager::availablePorts() const
{
    QList<PortInfo> result;
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports) {
        PortInfo item;
        item.portName = info.portName();
        item.description = info.description();
        item.displayName = item.portName;
        if (!item.description.isEmpty())
            item.displayName += QStringLiteral(" - ") + item.description;
        result.append(item);
    }
    return result;
}

bool SerialManager::open(const QString &portName, int baudRate)
{
    if (m_serial->isOpen())
        m_serial->close();

    m_rxBuffer.clear();
    m_serial->setPortName(portName);
    m_serial->setBaudRate(baudRate);
    m_serial->setDataBits(QSerialPort::Data8);
    m_serial->setParity(QSerialPort::NoParity);
    m_serial->setStopBits(QSerialPort::OneStop);
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadOnly)) {
        emit errorOccurred(m_serial->errorString());
        return false;
    }

    emit statusChanged(QStringLiteral("serial opened: %1, %2 bps").arg(portName).arg(baudRate));
    return true;
}

void SerialManager::close()
{
    if (!m_serial->isOpen())
        return;

    const QString name = m_serial->portName();
    m_serial->close();
    m_rxBuffer.clear();
    emit statusChanged(QStringLiteral("serial closed: %1").arg(name));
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
        emit errorOccurred(QStringLiteral("serial receive buffer overflow, buffer cleared"));
    }
}

void SerialManager::handleSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError)
        return;
    emit errorOccurred(m_serial->errorString());
}
