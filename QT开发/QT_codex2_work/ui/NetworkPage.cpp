#include "NetworkPage.h"

#include "QrCodeWidget.h"
#include "VirtualKeyboard.h"
#include "../web/MobileWebServer.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>

NetworkPage::NetworkPage(NetworkManager *networkManager,
                         MobileWebServer *webServer,
                         QWidget *parent)
    : QWidget(parent),
      m_networkManager(networkManager),
      m_webServer(webServer),
      m_wifiCombo(nullptr),
      m_passwordEdit(nullptr),
      m_showPasswordCheck(nullptr),
      m_refreshButton(nullptr),
      m_connectButton(nullptr),
      m_wifiStateLabel(nullptr),
      m_ipLabel(nullptr),
      m_webStateLabel(nullptr),
      m_accessUrlLabel(nullptr),
      m_messageLabel(nullptr),
      m_qrCodeWidget(nullptr),
      m_virtualKeyboard(nullptr)
{
    setObjectName(QStringLiteral("networkPage"));
    setStyleSheet(QStringLiteral(
        "QWidget#networkPage { background:#f8fafc; }"
        "QGroupBox { background:#ffffff; border:1px solid #cbd5e1; border-radius:10px; "
        "margin-top:18px; font:bold 18px '文泉驿正黑'; color:#1e293b; }"
        "QGroupBox::title { subcontrol-origin:margin; left:16px; padding:0 8px; }"
        "QLabel { color:#334155; font:15px '文泉驿正黑'; background:transparent; }"
        "QComboBox, QLineEdit { min-height:46px; background:#f8fbff; border:1px solid #94a3b8; "
        "border-radius:7px; padding:0 10px; font:16px '文泉驿正黑'; color:#0f172a; }"
        "QPushButton { min-height:48px; border:0; border-radius:7px; "
        "background:#2563eb; color:#ffffff; font:bold 16px '文泉驿正黑'; }"
        "QPushButton:disabled { background:#94a3b8; color:#e2e8f0; }"
        "QCheckBox { color:#475569; font:14px '文泉驿正黑'; spacing:8px; }"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 4, 10, 6);
    root->setSpacing(6);

    QLabel *title = new QLabel(QStringLiteral("网络与在线查看"), this);
    title->setAlignment(Qt::AlignCenter);
    title->setFixedHeight(36);
    title->setStyleSheet(QStringLiteral("font:bold 24px '文泉驿正黑'; color:#0f172a;"));
    root->addWidget(title);

    QHBoxLayout *content = new QHBoxLayout;
    content->setSpacing(10);

    QGroupBox *wifiCard = new QGroupBox(QStringLiteral("WiFi 连接"), this);
    wifiCard->setMinimumWidth(500);
    QVBoxLayout *wifiLayout = new QVBoxLayout(wifiCard);
    wifiLayout->setContentsMargins(18, 28, 18, 16);
    wifiLayout->setSpacing(8);

    QLabel *wifiHint = new QLabel(
        QStringLiteral("手机和树莓派需连接同一 WiFi；也可以让树莓派连接手机热点。"), wifiCard);
    wifiHint->setWordWrap(true);
    wifiHint->setStyleSheet(QStringLiteral("color:#64748b; font:14px '文泉驿正黑';"));
    wifiLayout->addWidget(wifiHint);

    QHBoxLayout *scanRow = new QHBoxLayout;
    m_wifiCombo = new QComboBox(wifiCard);
    m_wifiCombo->setObjectName(QStringLiteral("wifiNetworkCombo"));
    m_wifiCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_wifiCombo->setMinimumContentsLength(22);
    scanRow->addWidget(m_wifiCombo, 1);
    m_refreshButton = new QPushButton(QStringLiteral("刷新 WiFi"), wifiCard);
    m_refreshButton->setObjectName(QStringLiteral("refreshWifiButton"));
    m_refreshButton->setFixedWidth(132);
    scanRow->addWidget(m_refreshButton);
    wifiLayout->addLayout(scanRow);

    m_passwordEdit = new QLineEdit(wifiCard);
    m_passwordEdit->setObjectName(QStringLiteral("wifiPasswordEdit"));
    m_passwordEdit->setPlaceholderText(QStringLiteral("点击输入 WiFi 密码；开放网络可留空"));
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->installEventFilter(this);
    wifiLayout->addWidget(m_passwordEdit);

    QHBoxLayout *passwordTools = new QHBoxLayout;
    m_showPasswordCheck = new QCheckBox(QStringLiteral("显示密码"), wifiCard);
    passwordTools->addWidget(m_showPasswordCheck);
    passwordTools->addStretch(1);
    wifiLayout->addLayout(passwordTools);

    m_connectButton = new QPushButton(QStringLiteral("连接所选 WiFi"), wifiCard);
    m_connectButton->setObjectName(QStringLiteral("connectWifiButton"));
    m_connectButton->setEnabled(false);
    wifiLayout->addWidget(m_connectButton);

    QLabel *divider = new QLabel(wifiCard);
    divider->setFixedHeight(1);
    divider->setStyleSheet(QStringLiteral("background:#e2e8f0;"));
    wifiLayout->addWidget(divider);

    m_wifiStateLabel = new QLabel(QStringLiteral("当前 WiFi：正在读取..."), wifiCard);
    m_wifiStateLabel->setObjectName(QStringLiteral("wifiStateLabel"));
    m_ipLabel = new QLabel(QStringLiteral("树莓派 IP：正在读取..."), wifiCard);
    m_ipLabel->setObjectName(QStringLiteral("wifiIpLabel"));
    m_webStateLabel = new QLabel(QStringLiteral("网页服务：正在启动..."), wifiCard);
    m_webStateLabel->setObjectName(QStringLiteral("mobileWebStateLabel"));
    wifiLayout->addWidget(m_wifiStateLabel);
    wifiLayout->addWidget(m_ipLabel);
    wifiLayout->addWidget(m_webStateLabel);

    m_messageLabel = new QLabel(QStringLiteral("点击“刷新 WiFi”扫描附近网络。"), wifiCard);
    m_messageLabel->setObjectName(QStringLiteral("networkMessageLabel"));
    m_messageLabel->setWordWrap(true);
    m_messageLabel->setMinimumHeight(44);
    m_messageLabel->setStyleSheet(QStringLiteral(
        "background:#eef2ff; border:1px solid #c7d2fe; border-radius:6px; "
        "padding:6px 9px; color:#334155; font:14px '文泉驿正黑';"));
    wifiLayout->addWidget(m_messageLabel);
    wifiLayout->addStretch(1);
    content->addWidget(wifiCard, 3);

    QGroupBox *mobileCard = new QGroupBox(QStringLiteral("手机访问"), this);
    QVBoxLayout *mobileLayout = new QVBoxLayout(mobileCard);
    mobileLayout->setContentsMargins(16, 26, 16, 14);
    mobileLayout->setSpacing(7);
    QLabel *scanHint = new QLabel(QStringLiteral("使用手机扫码，或在浏览器中输入下方地址："), mobileCard);
    scanHint->setWordWrap(true);
    scanHint->setAlignment(Qt::AlignCenter);
    mobileLayout->addWidget(scanHint);

    m_qrCodeWidget = new QrCodeWidget(mobileCard);
    m_qrCodeWidget->setFixedSize(226, 226);
    mobileLayout->addWidget(m_qrCodeWidget, 0, Qt::AlignHCenter);

    m_accessUrlLabel = new QLabel(QStringLiteral("尚未获取到 WiFi IP"), mobileCard);
    m_accessUrlLabel->setObjectName(QStringLiteral("mobileAccessUrlLabel"));
    m_accessUrlLabel->setAlignment(Qt::AlignCenter);
    m_accessUrlLabel->setWordWrap(true);
    m_accessUrlLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_accessUrlLabel->setMinimumHeight(54);
    m_accessUrlLabel->setStyleSheet(QStringLiteral(
        "background:#eff6ff; border:1px solid #93c5fd; border-radius:7px; "
        "padding:8px; color:#1d4ed8; font:bold 17px 'Piboto';"));
    mobileLayout->addWidget(m_accessUrlLabel);

    QLabel *mobileHint = new QLabel(
        QStringLiteral("网页完全由树莓派离线提供，不依赖互联网。"), mobileCard);
    mobileHint->setAlignment(Qt::AlignCenter);
    mobileHint->setWordWrap(true);
    mobileHint->setStyleSheet(QStringLiteral("color:#64748b; font:13px '文泉驿正黑';"));
    mobileLayout->addWidget(mobileHint);
    mobileLayout->addStretch(1);
    content->addWidget(mobileCard, 2);

    root->addLayout(content, 1);

    m_virtualKeyboard = new VirtualKeyboard(this);

    connect(m_refreshButton, &QPushButton::clicked,
            this, &NetworkPage::requestWifiScan);
    connect(m_connectButton, &QPushButton::clicked,
            this, &NetworkPage::connectSelectedWifi);
    connect(m_showPasswordCheck, &QCheckBox::toggled,
            this, [this](bool checked) {
        m_passwordEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
    });

    if (m_networkManager) {
        connect(m_networkManager, &NetworkManager::wifiScanFinished,
                this, &NetworkPage::handleWifiScanFinished);
        connect(m_networkManager, &NetworkManager::wifiConnectionFinished,
                this, &NetworkPage::handleWifiConnectionFinished);
        connect(m_networkManager, &NetworkManager::networkStateChanged,
                this, &NetworkPage::handleNetworkStateChanged);
        connect(m_networkManager, &NetworkManager::busyChanged,
                this, &NetworkPage::setBusy);
    }
    if (m_webServer) {
        connect(m_webServer, &MobileWebServer::runningChanged,
                this, &NetworkPage::handleServerStateChanged);
    }

    QTimer::singleShot(0, this, &NetworkPage::refreshAccessInformation);
}

bool NetworkPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_passwordEdit
        && (event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::TouchBegin)) {
        QTimer::singleShot(0, this, [this]() {
            if (m_virtualKeyboard)
                m_virtualKeyboard->openFor(m_passwordEdit, QStringLiteral("WiFi 密码"));
        });
    }
    return QWidget::eventFilter(watched, event);
}

void NetworkPage::refreshAccessInformation()
{
    if (m_networkManager) {
        m_networkManager->refreshNetworkState();
        m_currentIp = m_networkManager->currentWifiIp();
        m_currentSsid = m_networkManager->currentWifiSsid();
    }
    m_wifiStateLabel->setText(m_currentSsid.isEmpty()
                                  ? QStringLiteral("当前 WiFi：未连接或无法识别")
                                  : QStringLiteral("当前 WiFi：%1").arg(m_currentSsid));
    m_ipLabel->setText(m_currentIp.isEmpty()
                           ? QStringLiteral("树莓派 IP：未获取")
                           : QStringLiteral("树莓派 IP：%1").arg(m_currentIp));
    if (m_webServer) {
        handleServerStateChanged(m_webServer->isRunning(), m_webServer->serverPort(),
                                 m_webServer->isRunning()
                                     ? QStringLiteral("网页服务运行中")
                                     : m_webServer->lastError());
    } else {
        updateAccessUrl();
    }
}

void NetworkPage::requestWifiScan()
{
    if (!m_networkManager)
        return;
    setMessage(QStringLiteral("正在扫描附近 WiFi，请稍候..."));
    m_networkManager->scanWifi();
}

void NetworkPage::connectSelectedWifi()
{
    if (!m_networkManager)
        return;
    const QString ssid = m_wifiCombo->currentData().toString().isEmpty()
                             ? m_wifiCombo->currentText()
                             : m_wifiCombo->currentData().toString();
    setMessage(QStringLiteral("正在连接 WiFi：%1").arg(ssid));
    m_networkManager->connectToWifi(ssid, m_passwordEdit->text());
}

void NetworkPage::handleWifiScanFinished(const QVector<WifiNetworkInfo> &networks,
                                         const QString &message)
{
    const QString previous = m_wifiCombo->currentData().toString();
    m_wifiCombo->clear();
    for (const WifiNetworkInfo &network : networks) {
        const QString label = QStringLiteral("%1  (%2% · %3)")
                                  .arg(network.ssid)
                                  .arg(network.signalPercent)
                                  .arg(network.security);
        m_wifiCombo->addItem(label, network.ssid);
    }
    int previousIndex = m_wifiCombo->findData(previous);
    if (previousIndex < 0 && !m_currentSsid.isEmpty())
        previousIndex = m_wifiCombo->findData(m_currentSsid);
    if (previousIndex >= 0)
        m_wifiCombo->setCurrentIndex(previousIndex);
    m_connectButton->setEnabled(!networks.isEmpty());
    setMessage(message, networks.isEmpty());
}

void NetworkPage::handleWifiConnectionFinished(bool success, const QString &message)
{
    setMessage(message, !success);
    if (!success)
        return;
    m_passwordEdit->clear();
    QTimer::singleShot(500, this, &NetworkPage::refreshAccessInformation);
}

void NetworkPage::handleNetworkStateChanged(const QString &ssid,
                                            const QString &ipAddress)
{
    m_currentSsid = ssid;
    m_currentIp = ipAddress;
    m_wifiStateLabel->setText(ssid.isEmpty()
                                  ? QStringLiteral("当前 WiFi：未连接或无法识别")
                                  : QStringLiteral("当前 WiFi：%1").arg(ssid));
    m_ipLabel->setText(ipAddress.isEmpty()
                           ? QStringLiteral("树莓派 IP：未获取")
                           : QStringLiteral("树莓派 IP：%1").arg(ipAddress));
    updateAccessUrl();
}

void NetworkPage::handleServerStateChanged(bool running, quint16 port,
                                           const QString &message)
{
    if (running) {
        m_webStateLabel->setText(QStringLiteral("网页服务：运行中，端口 %1").arg(port));
        m_webStateLabel->setStyleSheet(QStringLiteral("color:#15803d; font:bold 15px '文泉驿正黑';"));
    } else {
        m_webStateLabel->setText(QStringLiteral("网页服务：未运行%1")
                                     .arg(message.isEmpty() ? QString()
                                                            : QStringLiteral("（%1）").arg(message)));
        m_webStateLabel->setStyleSheet(QStringLiteral("color:#dc2626; font:bold 15px '文泉驿正黑';"));
    }
    updateAccessUrl();
}

void NetworkPage::setBusy(bool busy)
{
    m_refreshButton->setEnabled(!busy);
    m_connectButton->setEnabled(!busy && m_wifiCombo->count() > 0);
    m_wifiCombo->setEnabled(!busy);
}

void NetworkPage::updateAccessUrl()
{
    if (!m_webServer || !m_webServer->isRunning()) {
        m_accessUrlLabel->setText(QStringLiteral("网页服务未运行"));
        m_qrCodeWidget->clear();
        return;
    }

    if (m_currentIp.isEmpty() && m_networkManager)
        m_currentIp = m_networkManager->currentWifiIp();
    if (m_currentIp.isEmpty()) {
        m_accessUrlLabel->setText(QStringLiteral("尚未获取到 WiFi IP"));
        m_qrCodeWidget->clear();
        return;
    }

    const QString url = QStringLiteral("http://%1:%2")
                            .arg(m_currentIp)
                            .arg(m_webServer->serverPort());
    m_accessUrlLabel->setText(url);
    m_qrCodeWidget->setText(url);
}

void NetworkPage::setMessage(const QString &message, bool warning)
{
    m_messageLabel->setText(message);
    m_messageLabel->setStyleSheet(warning
        ? QStringLiteral("background:#fef2f2; border:1px solid #fecaca; border-radius:6px; padding:6px 9px; color:#b91c1c; font:14px '文泉驿正黑';")
        : QStringLiteral("background:#eef2ff; border:1px solid #c7d2fe; border-radius:6px; padding:6px 9px; color:#334155; font:14px '文泉驿正黑';"));
}
