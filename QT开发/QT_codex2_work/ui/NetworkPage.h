#ifndef NETWORKPAGE_H
#define NETWORKPAGE_H

#include "../network/NetworkManager.h"

#include <QWidget>

class QLabel;
class QComboBox;
class QLineEdit;
class QPushButton;
class QCheckBox;
class QEvent;
class MobileWebServer;
class QrCodeWidget;
class VirtualKeyboard;

class NetworkPage : public QWidget
{
    Q_OBJECT

public:
    explicit NetworkPage(NetworkManager *networkManager,
                         MobileWebServer *webServer,
                         QWidget *parent = nullptr);

    void refreshAccessInformation();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void requestWifiScan();
    void connectSelectedWifi();
    void handleWifiScanFinished(const QVector<WifiNetworkInfo> &networks,
                                const QString &message);
    void handleWifiConnectionFinished(bool success, const QString &message);
    void handleNetworkStateChanged(const QString &ssid, const QString &ipAddress);
    void handleServerStateChanged(bool running, quint16 port, const QString &message);
    void setBusy(bool busy);

private:
    void updateAccessUrl();
    void setMessage(const QString &message, bool warning = false);

private:
    NetworkManager *m_networkManager;
    MobileWebServer *m_webServer;
    QComboBox *m_wifiCombo;
    QLineEdit *m_passwordEdit;
    QCheckBox *m_showPasswordCheck;
    QPushButton *m_refreshButton;
    QPushButton *m_connectButton;
    QLabel *m_wifiStateLabel;
    QLabel *m_ipLabel;
    QLabel *m_webStateLabel;
    QLabel *m_accessUrlLabel;
    QLabel *m_messageLabel;
    QrCodeWidget *m_qrCodeWidget;
    VirtualKeyboard *m_virtualKeyboard;
    QString m_currentSsid;
    QString m_currentIp;
};

#endif // NETWORKPAGE_H
