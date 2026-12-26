#ifndef MOBILEWEBSERVER_H
#define MOBILEWEBSERVER_H

#include "../PressureProtocol.h"

#include <QDateTime>
#include <QObject>
#include <QVector>

class QTcpServer;
class QTcpSocket;

struct MobilePressureSample
{
    double pressureKPa = 0.0;
    QString statusText = QStringLiteral("无数据");
    quint32 sequence = 0;
    bool hasData = false;
    bool acquiring = false;
    bool serialOpen = false;
    QDateTime timestamp;
};

class MobileWebServer : public QObject
{
    Q_OBJECT

public:
    explicit MobileWebServer(QObject *parent = nullptr);

    bool start(quint16 port = 8080);
    void stop();
    bool isRunning() const;
    quint16 serverPort() const;
    QString lastError() const;

    void setDisplayUnit(PressureProtocol::Unit unit);
    void updateLatestSample(const MobilePressureSample &sample, bool appendHistory = true);
    void updateRuntimeState(bool acquiring, bool serialOpen, const QString &statusText);
    void clearLiveSample(const QString &statusText);

signals:
    void runningChanged(bool running, quint16 port, const QString &message);

private slots:
    void handleNewConnection();
    void handleSocketReadyRead();

private:
    QByteArray homePageHtml() const;
    QByteArray latestJson() const;
    QByteArray historyJson() const;
    void processRequest(QTcpSocket *socket, const QByteArray &request);
    void sendResponse(QTcpSocket *socket, int statusCode, const QByteArray &reason,
                      const QByteArray &contentType, const QByteArray &body) const;
    QString displayText(double pressureKPa) const;
    double displayValue(double pressureKPa) const;

private:
    QTcpServer *m_server;
    MobilePressureSample m_latest;
    QVector<MobilePressureSample> m_history;
    PressureProtocol::Unit m_displayUnit;
    int m_maxHistoryCount;
    quint16 m_port;
    QString m_lastError;
};

#endif // MOBILEWEBSERVER_H
