#ifndef SERIALMANAGER_H
#define SERIALMANAGER_H

#include <QObject>
#include <QSerialPort>
#include <QStringList>

class SerialManager : public QObject
{
    Q_OBJECT

public:
    struct PortInfo {
        QString portName;
        QString description;
        QString displayName;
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

signals:
    void lineReceived(const QString &line);
    void rawBytesReceived(const QByteArray &bytes);
    void statusChanged(const QString &status);
    void errorOccurred(const QString &error);

private slots:
    void handleReadyRead();
    void handleSerialError(QSerialPort::SerialPortError error);

private:
    QSerialPort *m_serial;
    QByteArray m_rxBuffer;
};

#endif // SERIALMANAGER_H
