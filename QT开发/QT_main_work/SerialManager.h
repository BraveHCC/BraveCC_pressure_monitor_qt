#ifndef SERIALMANAGER_H
#define SERIALMANAGER_H

#include <QObject>
#include <QSerialPort>
#include <QStringList>

class QTimer;

class SerialManager : public QObject
{
    Q_OBJECT

public:
    enum ConnectionState {
        Searching,
        Opening,
        ConnectedIdle,
        Reconnecting,
        Fault
    };
    Q_ENUM(ConnectionState)

    struct PortInfo {
        QString portName;
        QString systemLocation;
        QString description;
        QString manufacturer;
        QString serialNumber;
        QString displayName;
        quint16 vendorIdentifier = 0;
        quint16 productIdentifier = 0;
        bool hasVendorIdentifier = false;
        bool hasProductIdentifier = false;
        bool targetUsbSerial = false;
    };

public:
    explicit SerialManager(QObject *parent = nullptr);
    ~SerialManager() override;

    QList<PortInfo> availablePorts() const;
    bool open(const QString &portName, int baudRate);
    void close();
    bool isOpen() const;
    QString portName() const;
    QString errorString() const;
    bool writeFrame(const QString &frame);

    void setAutoConnectEnabled(bool enabled);
    bool autoConnectEnabled() const;
    void startAutoDiscovery();
    void stopAutoDiscovery();
    void restartAutoDiscovery();
    ConnectionState connectionState() const;
    QString connectionStateMessage() const;

    static int automaticBaudRate();
    static bool isTargetUsbSerial(const PortInfo &port);

signals:
    void lineReceived(const QString &line);
    void rawBytesReceived(const QByteArray &bytes);
    void statusChanged(const QString &status);
    void errorOccurred(const QString &error);
    void connectionStateChanged(SerialManager::ConnectionState state, const QString &message);
    void portOpened(const QString &portName, int baudRate, bool automatic);
    void portClosed(const QString &portName, bool unexpected);

private slots:
    void handleReadyRead();
    void handleSerialError(QSerialPort::SerialPortError error);
    void scanAndAutoConnect();

private:
    bool openPort(const QString &portName, int baudRate, bool automatic);
    void closePort(bool unexpected, bool announce);
    void setConnectionState(ConnectionState state, const QString &message);
    QList<PortInfo> targetPorts(const QList<PortInfo> &ports) const;
    bool currentPortStillPresent(const QList<PortInfo> &ports) const;

private:
    QSerialPort *m_serial;
    QTimer *m_discoveryTimer;
    QByteArray m_rxBuffer;
    bool m_autoConnectEnabled;
    bool m_wasEverConnected;
    bool m_closingPort;
    bool m_openedAutomatically;
    ConnectionState m_connectionState;
    QString m_connectionStateMessage;
};

#endif // SERIALMANAGER_H
