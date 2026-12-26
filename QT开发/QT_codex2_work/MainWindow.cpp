#include "MainWindow.h"

#include "PressureBarWidget.h"
#include "PressureTrendWidget.h"
#include "SerialManager.h"
#include "network/NetworkManager.h"
#include "web/MobileWebServer.h"
#include "recording/RecordManager.h"
#include "ui/RecordPage.h"
#include "ui/NetworkPage.h"
#include "ui/RecordReplayDialog.h"
#include "ui/UsbExportDialog.h"
#include "ui/AutomaticExportDialog.h"
#include "ui/MeasurementRangeDialog.h"
#include "ui/UnitComboBox.h"
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
#include "input_simulate.h"
#endif

#include <QBoxLayout>
#include <QColor>
#include <QComboBox>
#include <QCheckBox>
#include <QDateTime>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QGroupBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QTableWidget>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QSizePolicy>
#include <QShowEvent>
#include <QStringList>
#include <QTimer>
#include <QtMath>

namespace {
class PressureValueLabel final : public QLabel
{
public:
    explicit PressureValueLabel(QWidget *parent = nullptr)
        : QLabel(parent)
    {
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.setFont(font());
        painter.setPen(palette().color(QPalette::WindowText));

        const QString displayText = text();
        if (displayText.isEmpty())
            return;

        // QLabel aligns by advance width, which leaves a visible trailing side
        // bearing on very large condensed digits. Align the tight glyph bounds
        // instead so the final decimal digit sits close to the navigation bar.
        const QFontMetricsF metrics(font());
        const QRectF bounds = metrics.tightBoundingRect(displayText);
        const qreal rightMargin = 2.0;
        const qreal x = width() - rightMargin - bounds.right();
        const qreal y = (height() - bounds.height()) / 2.0 - bounds.top();
        painter.drawText(QPointF(x, y), displayText);
    }
};

const int kScreenWidth = 1024;
const int kScreenHeight = 600;
const int kUpdateIntervalMs = 500;
const int kOverloadBlinkIntervalMs = 400;
const int kCommandAckTimeoutMs = 1000;
const int kCommandMaxAttempts = 3;
const double kMinimumSelectablePressureKPa = 0.0;
const double kMaximumSelectablePressureKPa = 600.0;
const double kDefaultMinimumPressureKPa = 0.0;
const double kDefaultMaximumPressureKPa = 600.0;
const double kOverloadBlinkRatio = 2.0;
const double kBurstPressureRatio = 5.0;
QColor blendColor(const QColor &start, const QColor &end, double progress)
{
    const double t = qBound(0.0, progress, 1.0);
    return QColor(qRound(start.red() + (end.red() - start.red()) * t),
                  qRound(start.green() + (end.green() - start.green()) * t),
                  qRound(start.blue() + (end.blue() - start.blue()) * t));
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_pressureBarWidget(nullptr),
      m_trendWidget(nullptr),
      m_valueLabel(nullptr),
      m_percentLabel(nullptr),
      m_statusLabel(nullptr),
      m_zeroOffsetLabel(nullptr),
      m_alarmLabel(nullptr),
      m_debugStatusLabel(nullptr),
      m_trendUnitLabel(nullptr),
      m_connectionStateLabel(nullptr),
      m_pageStack(nullptr),
      m_debugPageButton(nullptr),
      m_displayPageButton(nullptr),
      m_trendPageButton(nullptr),
      m_recordPageButton(nullptr),
      m_networkPageButton(nullptr),
      m_unitCombo(nullptr),
      m_timeWindowCombo(nullptr),
      m_openButton(nullptr),
      m_refreshButton(nullptr),
      m_clearChartButton(nullptr),
      m_measureButton(nullptr),
      m_zeroButton(nullptr),
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
      m_simulateButton(nullptr),
#endif
      m_portCombo(nullptr),
      m_baudCombo(nullptr),
      m_autoConnectCheck(nullptr),
      m_rangeButton(nullptr),
      m_recordPage(nullptr),
      m_networkPage(nullptr),
      m_serialManager(new SerialManager(this)),
      m_networkManager(new NetworkManager(this)),
      m_mobileWebServer(new MobileWebServer(this)),
      m_recordManager(new PressureRecord::RecordManager(this)),
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
      m_inputSimulate(new InputSimulate(this)),
#endif
      m_trendTimer(new QTimer(this)),
      m_overloadBlinkTimer(new QTimer(this)),
      m_commandAckTimer(new QTimer(this)),
      m_rangeMinimumKPa(kDefaultMinimumPressureKPa),
      m_rangeMaximumKPa(kDefaultMaximumPressureKPa),
      m_latestPressureKPa(0.0),
      m_zeroOffsetKPa(0.0),
      m_zeroEnabled(false),
      m_hasPressure(false),
      m_hasPendingPressure(false),
      m_overloadBlinkOn(false),
      m_measurementRunning(false),
      m_ignorePressureWhileStopped(false),
      m_firstFrameReported(false),
      m_controlState(ControlIdle),
      m_pendingCommand(PressureProtocol::ControlUnknown),
      m_nextControlSequence(1),
      m_pendingControlSequence(0),
      m_controlAttempts(0),
      m_dataGapReported(false),
      m_protocolDataFault(false),
      m_hasProtocolSequence(false),
      m_latestSourceType(PressureRecord::SourceSerial),
      m_lastProtocolSourceType(-1),
      m_lastProtocolSequence(0),
      m_lostProtocolFrames(0),
      m_sampleSequence(0),
      m_displayUnit(PressureProtocol::KPa)
{
    m_overloadBlinkTimer->setObjectName(QStringLiteral("overloadBlinkTimer"));
    m_overloadBlinkTimer->setInterval(kOverloadBlinkIntervalMs);
    m_commandAckTimer->setObjectName(QStringLiteral("commandAckTimer"));
    m_commandAckTimer->setSingleShot(true);
    m_commandAckTimer->setInterval(kCommandAckTimeoutMs);

    buildUi();
    m_mobileWebServer->setDisplayUnit(m_displayUnit);
    const bool mobileWebStarted = m_mobileWebServer->start(8080);
    m_mobileWebServer->updateRuntimeState(false, m_serialManager->isOpen(),
                                          QStringLiteral("\u7b49\u5f85\u6d4b\u91cf"));
    m_recordManager->initialize();
    connectSignals();
    populateSerialPorts(false);

    const bool autoSerialDisabled = qEnvironmentVariableIsSet("PRESSURE_MONITOR_DISABLE_AUTO_SERIAL")
                                    && qgetenv("PRESSURE_MONITOR_DISABLE_AUTO_SERIAL") != "0";
    if (autoSerialDisabled) {
        m_autoConnectCheck->setChecked(false);
        handleAutoConnectToggled(false);
    } else {
        m_autoConnectCheck->setChecked(true);
        handleAutoConnectToggled(true);
    }

    updateUnitAvailability();
    updatePressureDisplay();
    updateMeasurementButton();
    QTimer::singleShot(0, this, [this]() { updatePressureDisplay(); });

    m_trendTimer->setInterval(kUpdateIntervalMs);
    m_trendTimer->start();

    if (!mobileWebStarted) {
        setStatus(QStringLiteral("\u624b\u673a\u67e5\u770b\u7f51\u9875\u670d\u52a1\u542f\u52a8\u5931\u8d25\uff1a%1")
                      .arg(m_mobileWebServer->lastError()));
    }
}

MainWindow::~MainWindow()
{
    m_commandAckTimer->stop();
    m_serialManager->stopAutoDiscovery();
    if (m_serialManager->isOpen() && m_measurementRunning) {
        const QString stopFrame = PressureProtocol::buildControlFrame(
            PressureProtocol::ControlStop, m_nextControlSequence);
        m_serialManager->writeFrame(stopFrame);
    }
    if (m_measurementRunning)
        m_recordManager->stopMeasurement();
    m_serialManager->close();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_firstFrameReported
        && watched == m_pageStack
        && event->type() == QEvent::Paint
        && isVisible()) {
        m_firstFrameReported = true;

        // An event filter sees QEvent::Paint before the target widget finishes
        // drawing. Defer the signal to the next event-loop turn so the splash
        // is removed only after this frame has actually been rendered.
        QTimer::singleShot(0, this, [this]() {
            emit firstFrameReady();
        });
    }

    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);

    // The main window may be constructed while the splash screen is visible.
    // Re-activate the layouts after the window is actually shown, otherwise
    // the numeric font calculation sees the hidden label's temporary width
    // and leaves the pressure digits at the minimum font size.
    QTimer::singleShot(0, this, [this]() {
        if (!m_valueLabel)
            return;
        if (centralWidget() && centralWidget()->layout())
            centralWidget()->layout()->activate();
        updatePressureDisplay();
        if (m_pageStack)
            m_pageStack->update();
    });
}

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("压力传感器上位机 - Qt5 / Raspberry Pi"));
    setFixedSize(kScreenWidth, kScreenHeight);

    QWidget *central = new QWidget(this);
    central->setStyleSheet(QStringLiteral("background:#f8fafc;"));
    QHBoxLayout *shellLayout = new QHBoxLayout(central);
    shellLayout->setContentsMargins(8, 8, 8, 6);
    shellLayout->setSpacing(6);

    m_pageStack = new QStackedWidget(central);
    m_pageStack->setObjectName(QStringLiteral("mainPageStack"));
    m_pageStack->installEventFilter(this);

    // Page 1: primary product display. The pressure trend has its own page so
    // the numeric value remains the visual focus on the 1024x600 screen.
    QWidget *displayPage = new QWidget(m_pageStack);
    displayPage->setObjectName(QStringLiteral("displayPage"));
    QVBoxLayout *displayRoot = new QVBoxLayout(displayPage);
    displayRoot->setContentsMargins(2, 0, 2, 0);
    displayRoot->setSpacing(4);

    QWidget *monitorPanel = new QWidget(displayPage);
    monitorPanel->setObjectName(QStringLiteral("monitorPanel"));
    monitorPanel->setStyleSheet(QStringLiteral("QWidget#monitorPanel { background:transparent; }"));
    QVBoxLayout *monitorLayout = new QVBoxLayout(monitorPanel);
    monitorLayout->setContentsMargins(4, 3, 4, 2);
    monitorLayout->setSpacing(0);

    QWidget *valuePanel = new QWidget(monitorPanel);
    valuePanel->setObjectName(QStringLiteral("pressureValuePanel"));
    valuePanel->setStyleSheet(QStringLiteral("QWidget#pressureValuePanel { background:transparent; }"));
    QVBoxLayout *valueLayout = new QVBoxLayout(valuePanel);
    valueLayout->setContentsMargins(8, 3, 0, 3);
    valueLayout->setSpacing(5);

    // The pressure bar uses the range selected before measurement.
    // Use a two-column grid so the FS percentage is centred under the pressure
    // bar itself rather than under the combined bar-and-unit row.
    QGridLayout *scaleLayout = new QGridLayout;
    scaleLayout->setContentsMargins(8, 0, 0, 0);
    scaleLayout->setHorizontalSpacing(10);
    scaleLayout->setVerticalSpacing(0);
    scaleLayout->setColumnStretch(0, 1);
    scaleLayout->setColumnStretch(1, 0);

    m_pressureBarWidget = new PressureBarWidget(valuePanel);
    m_pressureBarWidget->setObjectName(QStringLiteral("pressureBarWidget"));
    m_pressureBarWidget->setFixedHeight(54);
    scaleLayout->addWidget(m_pressureBarWidget, 0, 0);

    m_unitCombo = new UnitComboBox(valuePanel);
    m_unitCombo->setObjectName(QStringLiteral("pressureUnitCombo"));
    setupUnitCombo();
    m_unitCombo->setFixedSize(168, 54);
    m_unitCombo->setStyleSheet(QStringLiteral(
        "QComboBox { background-color:#f8fbff; color:#1e3a5f; border:2px solid #60a5fa; "
        "border-radius:7px; padding:0px 27px 0px 9px; font:500 30px 'Piboto'; }"
        "QComboBox::drop-down { subcontrol-origin:padding; subcontrol-position:top right; width:26px; "
        "border-left:1px solid #a8c7ff; }"
        "QComboBox::down-arrow { width:0px; height:0px; border-left:6px solid transparent; "
        "border-right:6px solid transparent; border-top:8px solid #1e3a5f; }"
        "QComboBox QAbstractItemView { background-color:#ffffff; color:#1e3a5f; "
        "selection-background-color:#60a5fa; selection-color:#ffffff; outline:0px; "
        "font:500 26px 'Piboto'; min-width:164px; }"));
    scaleLayout->addWidget(m_unitCombo, 0, 1);

    m_percentLabel = new QLabel(QStringLiteral("0.0% FS"), valuePanel);
    m_percentLabel->setObjectName(QStringLiteral("pressurePercentLabel"));
    m_percentLabel->setAlignment(Qt::AlignCenter);
    m_percentLabel->setFixedHeight(28);
    m_percentLabel->setStyleSheet(QStringLiteral(
        "font:bold 18px '文泉驿正黑'; color:#0f172a; background:transparent;"));
    scaleLayout->addWidget(m_percentLabel, 1, 0);
    valueLayout->addLayout(scaleLayout);

    QHBoxLayout *numericRow = new QHBoxLayout;
    numericRow->setContentsMargins(18, 0, 0, 0);
    numericRow->setSpacing(0);

    m_valueLabel = new PressureValueLabel(valuePanel);
    m_valueLabel->setText(QStringLiteral("0.00"));
    m_valueLabel->setObjectName(QStringLiteral("pressureValueLabel"));
    m_valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_valueLabel->setMinimumHeight(245);
    m_valueLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    numericRow->addWidget(m_valueLabel, 1);
    valueLayout->addLayout(numericRow, 1);

    QHBoxLayout *actionRow = new QHBoxLayout;
    actionRow->setContentsMargins(0, 0, 0, 2);
    actionRow->setSpacing(12);

    QLabel *fullScaleLabel = new QLabel(QStringLiteral("\u91CF\u7A0B"), valuePanel);
    fullScaleLabel->setObjectName(QStringLiteral("fullScaleLabel"));
    fullScaleLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    fullScaleLabel->setFixedSize(62, 58);
    fullScaleLabel->setStyleSheet(QStringLiteral(
        "font:bold 18px 'WenQuanYi Zen Hei'; color:#334155; background:transparent;"));
    actionRow->addWidget(fullScaleLabel);

    m_rangeButton = new QPushButton(valuePanel);
    m_rangeButton->setObjectName(QStringLiteral("measurementRangeButton"));
    m_rangeButton->setFixedSize(226, 58);
    m_rangeButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#f8fbff; color:#1e3a5f; border:2px solid #60a5fa; "
        "border-radius:8px; padding:0 8px; font:500 20px 'Piboto'; }"
        "QPushButton:pressed { background:#dbeafe; border-color:#2563eb; }"
        "QPushButton:disabled { background:#e2e8f0; color:#64748b; border-color:#94a3b8; }"));
    m_rangeButton->setToolTip(QStringLiteral(
        "\u70B9\u51FB\u8BBE\u7F6E\u6D4B\u91CF\u91CF\u7A0B\uFF0C\u4EC5\u53EF\u5728\u505C\u6B62\u6D4B\u91CF\u65F6\u4FEE\u6539\u3002"));
    actionRow->addWidget(m_rangeButton);
    updateRangeButtonText();

    m_connectionStateLabel = new QLabel(QStringLiteral("查找设备"), valuePanel);
    m_connectionStateLabel->setObjectName(QStringLiteral("serialConnectionBadge"));
    m_connectionStateLabel->setAlignment(Qt::AlignCenter);
    m_connectionStateLabel->setFixedSize(112, 58);
    m_connectionStateLabel->setWordWrap(true);
    actionRow->addWidget(m_connectionStateLabel);
    setConnectionBadge(SerialManager::Searching, QStringLiteral("查找设备"));

    // Keep the range selector at the far left while pushing the measurement
    // controls against the navigation column on the right.
    actionRow->addStretch(1);

    m_measureButton = new QPushButton(QStringLiteral("开始测量"), valuePanel);
    m_measureButton->setObjectName(QStringLiteral("measureButton"));
    m_measureButton->setFixedSize(220, 66);
    actionRow->addWidget(m_measureButton);

    m_zeroButton = new QPushButton(QStringLiteral("零点清零"), valuePanel);
    m_zeroButton->setObjectName(QStringLiteral("zeroButton"));
    m_zeroButton->setFixedSize(220, 66);
    m_zeroButton->setEnabled(false);
    actionRow->addWidget(m_zeroButton);

    valueLayout->addLayout(actionRow);

    // Measurement/overload state and the optional zero-offset notice share one
    // row. When zeroing is disabled the alarm label automatically uses the
    // released space; when enabled the notice appears at the right-hand side.
    QHBoxLayout *stateRow = new QHBoxLayout;
    stateRow->setContentsMargins(12, 0, 0, 0);
    stateRow->setSpacing(12);

    m_alarmLabel = new QLabel(QStringLiteral("等待数据"), valuePanel);
    m_alarmLabel->setObjectName(QStringLiteral("pressureAlarmLabel"));
    m_alarmLabel->setAlignment(Qt::AlignCenter);
    m_alarmLabel->setFixedHeight(42);
    m_alarmLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    stateRow->addWidget(m_alarmLabel, 1);

    m_zeroOffsetLabel = new QLabel(valuePanel);
    m_zeroOffsetLabel->setObjectName(QStringLiteral("zeroOffsetLabel"));
    m_zeroOffsetLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_zeroOffsetLabel->setFixedSize(300, 42);
    m_zeroOffsetLabel->setStyleSheet(QStringLiteral(
        "font:bold 16px '文泉驿正黑'; color:#1d4ed8; background:#eff6ff; "
        "border:1px solid #93c5fd; border-radius:7px; padding:0 10px;"));
    m_zeroOffsetLabel->hide();
    stateRow->addWidget(m_zeroOffsetLabel);
    valueLayout->addLayout(stateRow);
    monitorLayout->addWidget(valuePanel, 1);
    displayRoot->addWidget(monitorPanel, 1);

    m_statusLabel = new QLabel(QStringLiteral("状态：未打开串口"), displayPage);
    m_statusLabel->setObjectName(QStringLiteral("displayStatusLabel"));
    m_statusLabel->setStyleSheet(QStringLiteral(
        "font:12px '文泉驿正黑'; color:#334155; padding:2px 6px; background:#eef2ff; "
        "border:1px solid #c7d2fe; border-radius:4px;"));
    m_statusLabel->setFixedHeight(28);
    displayRoot->addWidget(m_statusLabel);
    m_pageStack->addWidget(displayPage);

    // Page 2: full-width real-time trend.
    QWidget *trendPage = new QWidget(m_pageStack);
    trendPage->setObjectName(QStringLiteral("trendPage"));
    QVBoxLayout *trendRoot = new QVBoxLayout(trendPage);
    trendRoot->setContentsMargins(4, 4, 4, 2);
    trendRoot->setSpacing(5);

    QWidget *trendToolbar = new QWidget(trendPage);
    trendToolbar->setObjectName(QStringLiteral("trendToolbar"));
    trendToolbar->setFixedHeight(54);
    trendToolbar->setStyleSheet(QStringLiteral(
        "QWidget#trendToolbar { background:#eef2ff; border:1px solid #c7d2fe; border-radius:7px; }"
        "QLabel { background:transparent; color:#334155; font:bold 18px '文泉驿正黑'; }"
        "QComboBox { min-height:40px; background:#ffffff; border:1px solid #94a3b8; "
        "border-radius:6px; padding:0 10px; font:bold 18px '文泉驿正黑'; color:#0f172a; }"
        "QPushButton { min-height:40px; background:#2563eb; color:white; border:0; border-radius:6px; "
        "font:bold 18px '文泉驿正黑'; }"));
    QHBoxLayout *trendTools = new QHBoxLayout(trendToolbar);
    trendTools->setContentsMargins(12, 5, 12, 5);
    trendTools->setSpacing(10);
    trendTools->addWidget(new QLabel(QStringLiteral("时间窗口："), trendToolbar));
    m_timeWindowCombo = new QComboBox(trendToolbar);
    m_timeWindowCombo->setObjectName(QStringLiteral("timeWindowCombo"));
    m_timeWindowCombo->addItem(QStringLiteral("30 秒"), 30);
    m_timeWindowCombo->addItem(QStringLiteral("60 秒"), 60);
    m_timeWindowCombo->addItem(QStringLiteral("2 分钟"), 120);
    m_timeWindowCombo->addItem(QStringLiteral("5 分钟"), 300);
    m_timeWindowCombo->setCurrentIndex(m_timeWindowCombo->findData(60));
    m_timeWindowCombo->setFixedSize(130, 42);
    trendTools->addWidget(m_timeWindowCombo);
    trendTools->addStretch(1);
    m_trendUnitLabel = new QLabel(QStringLiteral("当前单位：kPa"), trendToolbar);
    m_trendUnitLabel->setObjectName(QStringLiteral("trendUnitLabel"));
    trendTools->addWidget(m_trendUnitLabel);
    m_clearChartButton = new QPushButton(QStringLiteral("清空曲线"), trendToolbar);
    m_clearChartButton->setFixedSize(130, 42);
    trendTools->addWidget(m_clearChartButton);
    trendRoot->addWidget(trendToolbar);

    m_trendWidget = new PressureTrendWidget(trendPage);
    m_trendWidget->setObjectName(QStringLiteral("pressureTrendWidget"));
    m_trendWidget->setTimeWindowSeconds(60);
    trendRoot->addWidget(m_trendWidget, 1);
    m_pageStack->addWidget(trendPage);

    // Page 3: persistent recording and retrospective data management.
    m_recordPage = new RecordPage(m_pageStack);
    m_recordPage->setObjectName(QStringLiteral("recordPage"));
    m_pageStack->addWidget(m_recordPage);

    // Page 4: WiFi configuration and offline mobile-browser access.
    m_networkPage = new NetworkPage(m_networkManager, m_mobileWebServer, m_pageStack);
    m_networkPage->setObjectName(QStringLiteral("networkPage"));
    m_pageStack->addWidget(m_networkPage);

    // Page 5: serial communication and simulator commissioning controls.
    QWidget *debugPage = new QWidget(m_pageStack);
    debugPage->setObjectName(QStringLiteral("debugPage"));
    QVBoxLayout *debugRoot = new QVBoxLayout(debugPage);
    debugRoot->setContentsMargins(18, 10, 18, 10);
    debugRoot->setSpacing(8);

    QLabel *debugTitle = new QLabel(QStringLiteral("调试页面"), debugPage);
    debugTitle->setAlignment(Qt::AlignCenter);
    debugTitle->setStyleSheet(QStringLiteral("font:bold 24px '文泉驿正黑'; color:#0f172a;"));
    debugRoot->addWidget(debugTitle);

    QLabel *debugDescription = new QLabel(
        QStringLiteral("\u914D\u7F6E USB \u4E32\u53E3\u548C\u901A\u4FE1\u6CE2\u7279\u7387\uFF1B\u6D4B\u91CF\u91CF\u7A0B\u8BF7\u5728\u663E\u793A\u9875\u9762\u9009\u62E9"), debugPage);
    debugDescription->setAlignment(Qt::AlignCenter);
    debugDescription->setStyleSheet(QStringLiteral("font:14px '文泉驿正黑'; color:#64748b;"));
    debugRoot->addWidget(debugDescription);

    QGroupBox *debugCard = new QGroupBox(QStringLiteral("设备调试与通信设置"), debugPage);
    debugCard->setFixedSize(690, 350);
    debugCard->setStyleSheet(QStringLiteral(
        "QGroupBox { background:#ffffff; border:1px solid #cbd5e1; border-radius:10px; margin-top:18px; "
        "font:bold 16px '文泉驿正黑'; color:#1e293b; }"
        "QGroupBox::title { subcontrol-origin:margin; subcontrol-position:top center; padding:0 10px; }"
        "QLabel { font:15px '文泉驿正黑'; color:#334155; background:transparent; }"
        "QComboBox, QDoubleSpinBox { min-height:42px; background:#f8fbff; border:1px solid #94a3b8; "
        "border-radius:6px; padding:0 10px; font:15px '文泉驿正黑'; color:#0f172a; }"
        "QPushButton { min-height:42px; border-radius:6px; font:bold 14px '文泉驿正黑'; }"));

    QGridLayout *settingsLayout = new QGridLayout(debugCard);
    settingsLayout->setContentsMargins(34, 34, 34, 22);
    settingsLayout->setHorizontalSpacing(12);
    settingsLayout->setVerticalSpacing(12);
    settingsLayout->setColumnStretch(1, 1);

    m_autoConnectCheck = new QCheckBox(QStringLiteral("自动识别并连接 USB 串口（推荐）"), debugCard);
    m_autoConnectCheck->setObjectName(QStringLiteral("autoConnectCheckBox"));
    m_autoConnectCheck->setChecked(true);
    m_autoConnectCheck->setFixedHeight(42);
    m_autoConnectCheck->setStyleSheet(QStringLiteral(
        "QCheckBox { font:bold 16px '文泉驿正黑'; color:#0f172a; spacing:10px; }"
        "QCheckBox::indicator { width:26px; height:26px; }"));

    m_portCombo = new QComboBox(debugCard);
    m_portCombo->setObjectName(QStringLiteral("serialPortCombo"));
    m_portCombo->setFixedHeight(42);
    m_refreshButton = new QPushButton(QStringLiteral("刷新串口"), debugCard);
    m_refreshButton->setObjectName(QStringLiteral("serialRefreshButton"));
    m_refreshButton->setFixedSize(112, 42);
    m_refreshButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#e2e8f0; color:#334155; border:1px solid #94a3b8; }"
        "QPushButton:pressed { background:#cbd5e1; }"));

    m_baudCombo = new QComboBox(debugCard);
    m_baudCombo->setObjectName(QStringLiteral("serialBaudCombo"));
    const QList<int> baudRates = {9600, 19200, 38400, 57600, 115200, 230400};
    for (int baud : baudRates)
        m_baudCombo->addItem(QString::number(baud), baud);
    m_baudCombo->setCurrentText(QStringLiteral("115200"));
    m_baudCombo->setFixedHeight(42);

    m_openButton = new QPushButton(QStringLiteral("打开串口"), debugCard);
    m_openButton->setObjectName(QStringLiteral("serialOpenButton"));
    m_openButton->setFixedSize(112, 42);
    m_openButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#2563eb; color:white; border:0; }"
        "QPushButton:pressed { background:#1d4ed8; }"));


    settingsLayout->addWidget(new QLabel(QStringLiteral("连接模式："), debugCard), 0, 0);
    settingsLayout->addWidget(m_autoConnectCheck, 0, 1, 1, 2);
    settingsLayout->addWidget(new QLabel(QStringLiteral("串口选择："), debugCard), 1, 0);
    settingsLayout->addWidget(m_portCombo, 1, 1);
    settingsLayout->addWidget(m_refreshButton, 1, 2);
    settingsLayout->addWidget(new QLabel(QStringLiteral("波特率："), debugCard), 2, 0);
    settingsLayout->addWidget(m_baudCombo, 2, 1);
    settingsLayout->addWidget(m_openButton, 2, 2);

#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    m_simulateButton = new QPushButton(QStringLiteral("启动模拟"), debugCard);
    m_simulateButton->setFixedSize(150, 42);
    m_simulateButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#7c3aed; color:white; border:0; }"
        "QPushButton:pressed { background:#6d28d9; }"));
    settingsLayout->addWidget(new QLabel(QStringLiteral("调试数据源："), debugCard), 3, 0);
    settingsLayout->addWidget(m_simulateButton, 3, 1, 1, 2, Qt::AlignLeft);
#endif

    QHBoxLayout *debugCardRow = new QHBoxLayout;
    debugCardRow->addStretch();
    debugCardRow->addWidget(debugCard);
    debugCardRow->addStretch();
    debugRoot->addLayout(debugCardRow);

    m_debugStatusLabel = new QLabel(QStringLiteral("状态：未打开串口"), debugPage);
    m_debugStatusLabel->setAlignment(Qt::AlignCenter);
    m_debugStatusLabel->setWordWrap(true);
    m_debugStatusLabel->setFixedHeight(48);
    m_debugStatusLabel->setStyleSheet(QStringLiteral(
        "background:#eef2ff; color:#334155; border:1px solid #c7d2fe; border-radius:6px; "
        "font:12px '文泉驿正黑'; padding:5px 10px;"));
    debugRoot->addWidget(m_debugStatusLabel);
    debugRoot->addStretch(1);
    m_pageStack->addWidget(debugPage);

    // Persistent product navigation on the far right.
    QWidget *navigationPanel = new QWidget(central);
    navigationPanel->setObjectName(QStringLiteral("navigationPanel"));
    navigationPanel->setFixedWidth(82);
    navigationPanel->setStyleSheet(QStringLiteral(
        "QWidget#navigationPanel { background:#eaf1fb; border:1px solid #cbd5e1; border-radius:8px; }"
        "QLabel { background:transparent; color:#475569; font:bold 13px '文泉驿正黑'; }"
        "QPushButton { background:#ffffff; color:#334155; border:1px solid #94a3b8; border-radius:8px; "
        "font:bold 15px '文泉驿正黑'; }"
        "QPushButton:hover { background:#eff6ff; border-color:#60a5fa; }"
        "QPushButton:checked { background:#2563eb; color:#ffffff; border-color:#1d4ed8; }"));
    QVBoxLayout *navigationLayout = new QVBoxLayout(navigationPanel);
    navigationLayout->setContentsMargins(7, 10, 7, 10);
    navigationLayout->setSpacing(8);

    QLabel *navigationTitle = new QLabel(QStringLiteral("页面"), navigationPanel);
    navigationTitle->setAlignment(Qt::AlignCenter);
    navigationLayout->addWidget(navigationTitle);

    m_displayPageButton = new QPushButton(QStringLiteral("\u663e\u793a"), navigationPanel);
    m_trendPageButton = new QPushButton(QStringLiteral("\u8d8b\u52bf"), navigationPanel);
    m_recordPageButton = new QPushButton(QStringLiteral("\u8bb0\u5f55"), navigationPanel);
    m_networkPageButton = new QPushButton(QStringLiteral("\u7f51\u7edc"), navigationPanel);
    m_debugPageButton = new QPushButton(QStringLiteral("\u8c03\u8bd5"), navigationPanel);
    const QList<QPushButton *> pageButtons = {
        m_displayPageButton, m_trendPageButton, m_recordPageButton,
        m_networkPageButton, m_debugPageButton
    };
    const QStringList pageButtonNames = {
        QStringLiteral("displayPageButton"), QStringLiteral("trendPageButton"),
        QStringLiteral("recordPageButton"), QStringLiteral("networkPageButton"),
        QStringLiteral("debugPageButton")
    };
    for (int i = 0; i < pageButtons.size(); ++i) {
        pageButtons.at(i)->setObjectName(pageButtonNames.at(i));
        pageButtons.at(i)->setCheckable(true);
        pageButtons.at(i)->setAutoExclusive(true);
        pageButtons.at(i)->setFixedSize(66, 62);
        navigationLayout->addWidget(pageButtons.at(i));
    }
    navigationLayout->addStretch(1);

    shellLayout->addWidget(m_pageStack, 1);
    shellLayout->addWidget(navigationPanel, 0);
    setCentralWidget(central);

    m_pageStack->setCurrentIndex(DisplayPageIndex);
    m_displayPageButton->setChecked(true);
}
void MainWindow::connectSignals()
{
    connect(m_refreshButton, &QPushButton::clicked, this, &MainWindow::refreshSerialPorts);
    connect(m_openButton, &QPushButton::clicked, this, &MainWindow::toggleSerialPort);
    connect(m_autoConnectCheck, &QCheckBox::toggled,
            this, &MainWindow::handleAutoConnectToggled);
    connect(m_displayPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(DisplayPageIndex);
    });
    connect(m_trendPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(TrendPageIndex);
    });
    connect(m_recordPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(RecordPageIndex);
    });
    connect(m_networkPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(NetworkPageIndex);
        if (m_networkPage)
            m_networkPage->refreshAccessInformation();
    });
    connect(m_debugPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(DebugPageIndex);
    });
    connect(m_unitCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::handleUnitChanged);
    connect(m_timeWindowCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::handleTimeWindowChanged);
    connect(m_measureButton, &QPushButton::clicked, this, &MainWindow::toggleMeasurement);
    connect(m_clearChartButton, &QPushButton::clicked, this, &MainWindow::clearTrend);
    connect(m_zeroButton, &QPushButton::clicked, this, &MainWindow::toggleZeroOffset);
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    connect(m_simulateButton, &QPushButton::clicked, this, &MainWindow::toggleSimulation);
#endif

    connect(m_rangeButton, &QPushButton::clicked, this, [this]() {
        if (chooseMeasurementRange())
            setStatus(QStringLiteral("\u6D4B\u91CF\u91CF\u7A0B\u5DF2\u66F4\u65B0\u4E3A %1\uFF5E%2 kPa\u3002")
                          .arg(QString::number(m_rangeMinimumKPa, 'f', 2),
                               QString::number(m_rangeMaximumKPa, 'f', 2)));
    });

    connect(m_serialManager, &SerialManager::lineReceived, this, &MainWindow::handleSerialLine);
    connect(m_serialManager, &SerialManager::errorOccurred, this, &MainWindow::handleSerialError);
    connect(m_serialManager, &SerialManager::statusChanged, this, &MainWindow::setStatus);
    connect(m_serialManager, &SerialManager::connectionStateChanged,
            this, &MainWindow::handleSerialConnectionStateChanged);
    connect(m_serialManager, &SerialManager::portOpened, this,
            [this](const QString &portName, int baudRate, bool automatic) {
        populateSerialPorts(false);
        const int portIndex = m_portCombo->findData(portName);
        if (portIndex >= 0)
            m_portCombo->setCurrentIndex(portIndex);
        const int baudIndex = m_baudCombo->findData(baudRate);
        if (baudIndex >= 0)
            m_baudCombo->setCurrentIndex(baudIndex);
        clearPendingControl();
        m_controlState = ControlIdle;
        resetProtocolTracking();
        updateSerialControls();
        updateMeasurementButton();
        setStatus(automatic
                      ? QStringLiteral("CP2102N %1 已自动连接，波特率固定为 115200；请点击“开始测量”。").arg(portName)
                      : QStringLiteral("串口 %1 已手动打开；请点击“开始测量”。").arg(portName));
    });
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    connect(m_inputSimulate, &InputSimulate::lineGenerated, this, [this](const QString &line) {
        processPressureLine(line, PressureRecord::SourceSimulator);
    });
    connect(m_inputSimulate, &InputSimulate::runningChanged, this, &MainWindow::handleSimulationRunningChanged);
#endif
    connect(m_trendTimer, &QTimer::timeout, this, &MainWindow::appendTrendSample);
    connect(m_commandAckTimer, &QTimer::timeout, this, &MainWindow::handleControlTimeout);
    connect(m_overloadBlinkTimer, &QTimer::timeout, this, [this]() {
        m_overloadBlinkOn = !m_overloadBlinkOn;
        updatePressureDisplay();
    });

    connect(m_recordManager, &PressureRecord::RecordManager::automaticStatusChanged,
            m_recordPage, &RecordPage::setAutomaticStatus);
    connect(m_recordManager, &PressureRecord::RecordManager::manualSlotsChanged,
            m_recordPage, &RecordPage::setManualSlots);
    connect(m_recordManager, &PressureRecord::RecordManager::message, this, &MainWindow::setStatus);
    connect(m_recordPage, &RecordPage::startManualRequested, this, [this](int slot, const QString &name, const QString &remark, bool overwrite) {
        QString error;
        if (!m_recordManager->startManualSlot(slot, name, remark, overwrite, &error))
            QMessageBox::warning(this, QStringLiteral("\u624B\u52A8\u8BB0\u5F55\u5931\u8D25"), error);
    });
    connect(m_recordPage, &RecordPage::updateSlotMetadataRequested, this,
            [this](int slot, const QString &name, const QString &remark) {
        QString error;
        if (!m_recordManager->updateManualSlotMetadata(slot, name, remark, &error)) {
            QMessageBox::warning(this, QStringLiteral("保存失败"), error);
            return;
        }
        setStatus(QStringLiteral("第%1组的记录名称和备注已更新。")
                      .arg(slot, 2, 10, QLatin1Char('0')));
    });
    connect(m_recordPage, &RecordPage::stopManualRequested, m_recordManager, &PressureRecord::RecordManager::stopManualSlot);
    connect(m_recordPage, &RecordPage::deleteSlotRequested, this, [this](int slot) {
        QString error;
        if (!m_recordManager->deleteManualSlot(slot, &error))
            QMessageBox::warning(this, QStringLiteral("\u5220\u9664\u5931\u8D25"), error);
    });
    connect(m_recordPage, &RecordPage::replayRequested, this, [this](int slot) {
        PressureRecord::ManualSlotInfo selectedInfo;
        const QVector<PressureRecord::ManualSlotInfo> slotInfos = m_recordManager->manualSlots();
        for (const PressureRecord::ManualSlotInfo &info : slotInfos) {
            if (info.slot == slot) {
                selectedInfo = info;
                break;
            }
        }
        if (selectedInfo.slot <= 0) {
            QMessageBox::warning(this, QStringLiteral("\u56DE\u653E\u5931\u8D25"),
                                 QStringLiteral("\u672A\u627E\u5230\u9009\u4E2D\u7684\u8BB0\u5F55\u5206\u7EC4\u3002"));
            return;
        }

        QVector<PressureRecord::PressureSample> samples;
        if (selectedInfo.sampleCount > 0) {
            QString error;
            if (!m_recordManager->loadManualSlotSamples(slot, &samples, &error)) {
                QMessageBox::warning(this, QStringLiteral("\u56DE\u653E\u5931\u8D25"), error);
                return;
            }
        }

        RecordReplayDialog dialog(selectedInfo, samples, this);
        dialog.exec();
    });
    connect(m_recordPage, &RecordPage::exportRequested, this, [this](int slot) {
        PressureExport::RecordExportSource source;
        QString error;
        if (!m_recordManager->manualSlotExportSource(slot, &source, &error)) {
            QMessageBox::warning(this, QStringLiteral("导出失败"), error);
            return;
        }
        UsbExportDialog dialog(source, this);
        dialog.exec();
    });
    connect(m_recordPage, &RecordPage::automaticExportRequested, this, [this]() {
        AutomaticExportDialog dialog(m_recordManager->automaticStorageDirectory(),
                                     m_recordManager->automaticCurrentFilePath(), this);
        connect(&dialog, &AutomaticExportDialog::exportProtectionRequested,
                m_recordManager, &PressureRecord::RecordManager::protectAutomaticExportFiles);
        connect(&dialog, &AutomaticExportDialog::exportProtectionReleased,
                m_recordManager, &PressureRecord::RecordManager::releaseAutomaticExportFiles);
        dialog.exec();
    });
    connect(m_recordPage, &RecordPage::infoMessageRequested, this, &MainWindow::setStatus);

    m_recordPage->setAutomaticStatus(m_recordManager->automaticStatus());
    m_recordPage->setManualSlots(m_recordManager->manualSlots());
}

void MainWindow::setupUnitCombo()
{
    for (PressureProtocol::Unit unit : PressureProtocol::supportedUnits())
        m_unitCombo->addItem(PressureProtocol::unitText(unit), unit);
    m_unitCombo->setCurrentIndex(m_unitCombo->findData(m_displayUnit));
}

void MainWindow::updateUnitAvailability()
{
    if (!m_unitCombo)
        return;

    QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_unitCombo->model());
    if (!model)
        return;

    for (int index = 0; index < m_unitCombo->count(); ++index) {
        QStandardItem *item = model->item(index);
        if (!item)
            continue;
        const PressureProtocol::Unit unit = static_cast<PressureProtocol::Unit>(
            m_unitCombo->itemData(index).toInt());
        const bool enabled = PressureProtocol::fitsNineDigitDisplay(m_rangeMinimumKPa, unit)
                             && PressureProtocol::fitsNineDigitDisplay(m_rangeMaximumKPa, unit);
        item->setEnabled(enabled);
        item->setData(enabled ? QColor(248, 250, 252) : QColor(148, 163, 184),
                      Qt::BackgroundRole);
        item->setData(enabled ? QColor(30, 58, 95) : QColor(71, 85, 105),
                      Qt::ForegroundRole);
        item->setToolTip(enabled
                             ? QString()
                             : QStringLiteral("\u5F53\u524D\u91CF\u7A0B\u7AEF\u70B9\u6362\u7B97\u540E\u8D85\u8FC7 9 \u4F4D\u6570\u5B57\uFF0C\u8BF7\u7F29\u5C0F\u91CF\u7A0B\u6216\u5207\u6362\u5176\u4ED6\u5355\u4F4D\u3002"));
    }

    const QModelIndex currentModelIndex = model->index(m_unitCombo->currentIndex(), 0);
    if (currentModelIndex.isValid() && !(model->flags(currentModelIndex) & Qt::ItemIsEnabled)) {
        const int kPaIndex = m_unitCombo->findData(PressureProtocol::KPa);
        if (kPaIndex >= 0)
            m_unitCombo->setCurrentIndex(kPaIndex);
        setStatus(QStringLiteral("\u5F53\u524D\u5355\u4F4D\u5728\u6240\u9009\u91CF\u7A0B\u4E0B\u8D85\u8FC7 9 \u4F4D\u6570\u5B57\uFF0C\u5DF2\u81EA\u52A8\u5207\u6362\u4E3A kPa\u3002"));
    }
}

bool MainWindow::chooseMeasurementRange()
{
    MeasurementRangeDialog dialog(m_rangeMinimumKPa, m_rangeMaximumKPa, this);
    if (dialog.exec() != QDialog::Accepted)
        return false;

    applyMeasurementRange(dialog.minimumKPa(), dialog.maximumKPa());
    return true;
}

void MainWindow::applyMeasurementRange(double minimumKPa, double maximumKPa)
{
    const double boundedMinimum = qBound(kMinimumSelectablePressureKPa,
                                         minimumKPa,
                                         kMaximumSelectablePressureKPa - 0.01);
    const double boundedMaximum = qBound(boundedMinimum + 0.01,
                                         maximumKPa,
                                         kMaximumSelectablePressureKPa);
    m_rangeMinimumKPa = boundedMinimum;
    m_rangeMaximumKPa = boundedMaximum;
    updateRangeButtonText();
    updateUnitAvailability();
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    m_inputSimulate->setRangeKPa(m_rangeMinimumKPa, m_rangeMaximumKPa);
#endif
    updatePressureDisplay();
}

void MainWindow::updateRangeButtonText()
{
    if (!m_rangeButton)
        return;

    m_rangeButton->setText(QStringLiteral("%1\uFF5E%2 kPa")
                               .arg(QString::number(m_rangeMinimumKPa, 'f', 2),
                                    QString::number(m_rangeMaximumKPa, 'f', 2)));
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && isFullScreen()) {
        showNormal();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::refreshSerialPorts()
{
    populateSerialPorts(true);
}

void MainWindow::populateSerialPorts(bool announce)
{
    const QString current = m_serialManager->isOpen()
                                ? m_serialManager->portName()
                                : m_portCombo->currentData().toString();
    m_portCombo->clear();

    int targetCount = 0;
    const auto ports = m_serialManager->availablePorts();
    for (const SerialManager::PortInfo &info : ports) {
        m_portCombo->addItem(info.displayName, info.portName);
        if (info.targetUsbSerial)
            ++targetCount;
    }

    if (m_portCombo->count() == 0 && !m_serialManager->autoConnectEnabled()) {
        m_portCombo->addItem(QStringLiteral("ttyUSB0（手动默认）"), QStringLiteral("ttyUSB0"));
        m_portCombo->addItem(QStringLiteral("ttyACM0（手动默认）"), QStringLiteral("ttyACM0"));
    }

    int selectedIndex = m_portCombo->findData(current);
    if (selectedIndex < 0) {
        for (int index = 0; index < m_portCombo->count(); ++index) {
            if (m_portCombo->itemText(index).contains(QStringLiteral("[CP2102N 自动目标]"))) {
                selectedIndex = index;
                break;
            }
        }
    }
    if (selectedIndex >= 0)
        m_portCombo->setCurrentIndex(selectedIndex);

    if (!announce)
        return;

    if (m_serialManager->autoConnectEnabled()) {
        if (targetCount == 0) {
            setStatus(QStringLiteral("未发现 CP2102N（VID 10C4 / PID EA60），程序将每 1 秒继续扫描。"));
        } else if (targetCount == 1) {
            setStatus(QStringLiteral("已发现唯一 CP2102N，自动连接逻辑正在处理。"));
        } else {
            setStatus(QStringLiteral("发现 %1 个 CP2102N，为避免误连接，请切换到手动维护模式选择端口。")
                          .arg(targetCount));
        }
    } else if (ports.isEmpty()) {
        setStatus(QStringLiteral("未自动发现串口，可在手动维护模式尝试 ttyUSB0/ttyACM0。"));
    } else {
        setStatus(QStringLiteral("手动维护模式已发现 %1 个串口，请选择对应端口。")
                      .arg(ports.size()));
    }
}

void MainWindow::handleAutoConnectToggled(bool enabled)
{
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    if (enabled && m_inputSimulate->isRunning()) {
        m_autoConnectCheck->blockSignals(true);
        m_autoConnectCheck->setChecked(false);
        m_autoConnectCheck->blockSignals(false);
        setStatus(QStringLiteral("请先停止模拟数据源，再启用串口自动连接。"));
        return;
    }
#endif

    if ((m_controlState == ControlStarting || m_controlState == ControlStopping
         || m_measurementRunning)
        && enabled != m_serialManager->autoConnectEnabled()) {
        m_autoConnectCheck->blockSignals(true);
        m_autoConnectCheck->setChecked(m_serialManager->autoConnectEnabled());
        m_autoConnectCheck->blockSignals(false);
        setStatus(QStringLiteral("测量或控制命令执行期间不能切换串口连接模式。"));
        return;
    }

    if (enabled) {
        const int baudIndex = m_baudCombo->findData(SerialManager::automaticBaudRate());
        if (baudIndex >= 0)
            m_baudCombo->setCurrentIndex(baudIndex);
        if (m_serialManager->isOpen() && !m_serialManager->autoConnectEnabled())
            m_serialManager->close();
        m_serialManager->setAutoConnectEnabled(true);
        m_serialManager->startAutoDiscovery();
        setStatus(QStringLiteral("自动连接已启用：每 1 秒识别 CP2102N（VID 10C4 / PID EA60），固定使用 115200、8N1。"));
    } else {
        m_serialManager->setAutoConnectEnabled(false);
        setStatus(m_serialManager->isOpen()
                      ? QStringLiteral("已切换到手动维护模式，当前串口保持连接；关闭后可重新选择端口和波特率。")
                      : QStringLiteral("已切换到手动维护模式，可手动选择串口和波特率。"));
    }

    populateSerialPorts(false);
    updateSerialControls();
    updateMeasurementButton();
}

void MainWindow::handleSerialConnectionStateChanged(SerialManager::ConnectionState state,
                                                     const QString &message)
{
    switch (state) {
    case SerialManager::Searching:
        setConnectionBadge(state, QStringLiteral("查找设备"));
        break;
    case SerialManager::Opening:
        setConnectionBadge(state, QStringLiteral("正在连接"));
        break;
    case SerialManager::ConnectedIdle:
        setConnectionBadge(state, m_measurementRunning
                                      ? QStringLiteral("测量中")
                                      : QStringLiteral("设备已连接"));
        break;
    case SerialManager::Reconnecting:
        setConnectionBadge(state, QStringLiteral("自动重连"));
        break;
    case SerialManager::Fault:
        setConnectionBadge(state, QStringLiteral("连接故障"));
        break;
    }

    if (!m_serialManager->isOpen()
        && (state == SerialManager::Searching
            || state == SerialManager::Reconnecting
            || state == SerialManager::Fault)) {
        if (m_pendingCommand != PressureProtocol::ControlUnknown)
            failPendingControlCommand(QStringLiteral("设备连接已中断，控制命令已取消。"), false);
        if (m_measurementRunning)
            finishMeasurementStop(QStringLiteral("USB 串口已断开，本地测量和自动记录已停止；重新连接后需再次点击“开始测量”。"));
        resetProtocolTracking();
        m_hasPendingPressure = false;
    }

    populateSerialPorts(false);
    updateSerialControls();
    updateMeasurementButton();
    QString webStatus = m_measurementRunning ? QStringLiteral("\u6d4b\u91cf\u4e2d")
                                             : QStringLiteral("\u7b49\u5f85\u6d4b\u91cf");
    if (!m_serialManager->isOpen()) {
        webStatus = state == SerialManager::Fault
                        ? QStringLiteral("\u4e32\u53e3\u8fde\u63a5\u6545\u969c")
                        : QStringLiteral("\u4e32\u53e3\u672a\u8fde\u63a5");
    }
    m_mobileWebServer->updateRuntimeState(m_measurementRunning,
                                          m_serialManager->isOpen(), webStatus);
    if (!message.isEmpty())
        setStatus(message);
}

void MainWindow::toggleSerialPort()
{
    if (m_serialManager->autoConnectEnabled()) {
        if (m_controlState == ControlStarting || m_controlState == ControlStopping
            || m_measurementRunning) {
            QMessageBox::information(this, QStringLiteral("暂不能重新连接"),
                                     QStringLiteral("请先停止测量并等待控制命令完成，再重新连接 USB 串口。"));
            return;
        }
        clearPendingControl();
        resetProtocolTracking();
        m_serialManager->restartAutoDiscovery();
        updateSerialControls();
        setStatus(QStringLiteral("已请求重新扫描并连接 CP2102N。"));
        return;
    }

    if (m_serialManager->isOpen()) {
        if (m_controlState == ControlStarting || m_controlState == ControlStopping) {
            QMessageBox::information(this, QStringLiteral("命令执行中"),
                                     QStringLiteral("正在等待 STM32 应答，请稍后再关闭串口。"));
            return;
        }
        if (m_measurementRunning) {
            QMessageBox::information(this, QStringLiteral("请先停止测量"),
                                     QStringLiteral("请先点击“停止测量”，并在收到 STOP ACK 后再关闭串口。"));
            return;
        }
        clearPendingControl();
        m_serialManager->close();
        resetProtocolTracking();
        m_controlState = ControlIdle;
        updateSerialControls();
        updateMeasurementButton();
        return;
    }

    const QString portName = m_portCombo->currentData().toString();
    const int baud = m_baudCombo->currentData().toInt();
    if (!m_serialManager->open(portName, baud)) {
        QMessageBox::warning(this, QStringLiteral("串口打开失败"),
                             QStringLiteral("无法打开串口 %1：\n%2")
                                 .arg(portName, m_serialManager->errorString()));
        return;
    }

    clearPendingControl();
    m_controlState = ControlIdle;
    resetProtocolTracking();
    updateSerialControls();
    updateMeasurementButton();
}

void MainWindow::handleSerialLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.startsWith(QStringLiteral("@P,"))) {
        processPressureLine(trimmed, PressureRecord::SourceSerial);
    } else if (trimmed.startsWith(QStringLiteral("@A,"))) {
        handleAckFrame(trimmed);
    } else {
        setStatus(QStringLiteral("\u672a\u77e5\u4e32\u53e3\u5e27\u5df2\u4e22\u5f03\uff1a%1").arg(trimmed));
    }
}

void MainWindow::processPressureLine(const QString &line, int sourceType)
{
    const PressureProtocol::Sample sample = PressureProtocol::parseLine(line);
    if (!sample.valid || !qIsFinite(sample.pressureKPa)) {
        setStatus(QStringLiteral("\u534f\u8bae\u5e27\u5df2\u4e22\u5f03\uff1a%1\uff1b\u539f\u56e0\uff1a%2")
                      .arg(line.trimmed(), sample.valid ? QStringLiteral("\u538b\u529b\u503c\u4e0d\u662f\u6709\u9650\u6570") : sample.error));
        return;
    }

    const quint32 sequenceModulo = 1000000U;
    quint32 missingFrames = 0;
    bool sequenceResynchronized = false;

    if (!m_hasProtocolSequence || m_lastProtocolSourceType != sourceType) {
        m_hasProtocolSequence = true;
        m_lastProtocolSourceType = sourceType;
        m_lastProtocolSequence = sample.sequence;
    } else if (sample.sequence == m_lastProtocolSequence) {
        setStatus(QStringLiteral("\u91cd\u590d\u5e27\u5df2\u4e22\u5f03\uff1a\u5e8f\u53f7 %1\uff0cCRC \u6b63\u786e\u3002")
                      .arg(sample.sequence, 6, 10, QLatin1Char('0')));
        return;
    } else {
        const quint32 forwardDistance =
            (sample.sequence + sequenceModulo - m_lastProtocolSequence) % sequenceModulo;
        if (forwardDistance >= 1U && forwardDistance <= sequenceModulo / 2U) {
            missingFrames = forwardDistance - 1U;
            m_lostProtocolFrames += missingFrames;
        } else {
            // A large backward jump is treated as an STM32 restart or explicit sequence reset.
            sequenceResynchronized = true;
        }
        m_lastProtocolSequence = sample.sequence;
    }

    // Once measurement has been stopped, late/queued STM32 frames must not
    // repopulate the live numeric display or pressure bar. The next confirmed
    // START re-enables live samples.
    if (m_ignorePressureWhileStopped && !m_measurementRunning)
        return;

    const QString statusHex = QStringLiteral("%1")
                                  .arg(sample.status, 2, 16, QLatin1Char('0'))
                                  .toUpper();
    if (PressureProtocol::statusIndicatesInvalidData(sample.status)) {
        m_protocolDataFault = true;
        m_hasPendingPressure = false;
        updateZeroButton();
        updatePressureDisplay();
        m_mobileWebServer->updateRuntimeState(m_measurementRunning,
                                              m_serialManager->isOpen(),
                                              QStringLiteral("\u8bbe\u5907\u6570\u636e\u5f02\u5e38"));
        setStatus(QStringLiteral("\u8bbe\u5907\u72b6\u6001\u5f02\u5e38\uff0c\u538b\u529b\u503c\u672a\u91c7\u7528\u3002\u5e8f\u53f7:%1 \u72b6\u6001:0x%2\uff08%3\uff09 CRC:OK")
                      .arg(sample.sequence, 6, 10, QLatin1Char('0'))
                      .arg(statusHex)
                      .arg(PressureProtocol::statusText(sample.status)));
        return;
    }

    m_protocolDataFault = false;
    m_latestPressureKPa = sample.pressureKPa;
    m_latestSourceType = sourceType;
    m_lastDataTime = QDateTime::currentDateTime();
    m_dataGapReported = false;
    m_hasPressure = true;
    m_hasPendingPressure = true;
    updateZeroButton();

    QString receiveStatus = QStringLiteral("\u6709\u6548\u5e27 \u5e8f\u53f7:%1 \u72b6\u6001:0x%2\uff08%3\uff09 CRC:OK \u538b\u529b:%4 kPa")
                                .arg(sample.sequence, 6, 10, QLatin1Char('0'))
                                .arg(statusHex)
                                .arg(PressureProtocol::statusText(sample.status))
                                .arg(sample.pressureKPa, 0, 'f', 4);
    if (missingFrames > 0U) {
        receiveStatus += QStringLiteral("\uff1b\u7591\u4f3c\u4e22\u5931 %1 \u5e27\uff0c\u7d2f\u8ba1 %2 \u5e27")
                             .arg(missingFrames)
                             .arg(m_lostProtocolFrames);
    } else if (sequenceResynchronized) {
        receiveStatus += QStringLiteral("\uff1b\u68c0\u6d4b\u5230\u5e8f\u53f7\u56de\u9000\uff0c\u5df2\u6309 STM32 \u91cd\u542f\u91cd\u65b0\u540c\u6b65");
    }
    setStatus(receiveStatus);
}

void MainWindow::resetProtocolTracking()
{
    m_protocolDataFault = false;
    m_hasProtocolSequence = false;
    m_lastProtocolSourceType = -1;
    m_lastProtocolSequence = 0;
    m_lostProtocolFrames = 0;
}

void MainWindow::handleSerialError(const QString &error)
{
    if (error.isEmpty())
        return;

    setStatus(QStringLiteral("\u4e32\u53e3\u63d0\u793a\uff1a") + error);
    if (m_serialManager->isOpen())
        return;

    if (m_pendingCommand != PressureProtocol::ControlUnknown)
        failPendingControlCommand(QStringLiteral("\u4e32\u53e3\u8fde\u63a5\u5df2\u65ad\u5f00\uff0c\u65e0\u6cd5\u5b8c\u6210\u63a7\u5236\u547d\u4ee4\u3002"), false);
    if (m_measurementRunning)
        finishMeasurementStop(QStringLiteral("\u4e32\u53e3\u8fde\u63a5\u5df2\u65ad\u5f00\uff0c\u672c\u5730\u6d4b\u91cf\u548c\u81ea\u52a8\u8bb0\u5f55\u5df2\u505c\u6b62\u3002"));
}

void MainWindow::handleUnitChanged(int index)
{
    if (index < 0)
        return;
    const QModelIndex modelIndex = m_unitCombo->model()->index(index, 0);
    if (!(m_unitCombo->model()->flags(modelIndex) & Qt::ItemIsEnabled)) {
        const int kPaIndex = m_unitCombo->findData(PressureProtocol::KPa);
        if (kPaIndex >= 0 && kPaIndex != index)
            m_unitCombo->setCurrentIndex(kPaIndex);
        return;
    }
    m_displayUnit = static_cast<PressureProtocol::Unit>(m_unitCombo->itemData(index).toInt());
    m_trendWidget->setDisplayUnit(m_displayUnit);
    m_mobileWebServer->setDisplayUnit(m_displayUnit);
    m_trendUnitLabel->setText(QStringLiteral("当前单位：") + currentUnitText());
    updatePressureDisplay();
}

void MainWindow::handleTimeWindowChanged(int index)
{
    if (index < 0)
        return;
    const int seconds = m_timeWindowCombo->itemData(index).toInt();
    m_trendWidget->setTimeWindowSeconds(seconds);
    setStatus(QStringLiteral("\u538b\u529b\u8d8b\u52bf\u65f6\u95f4\u7a97\u53e3\u5df2\u8bbe\u4e3a %1 \u79d2\u3002").arg(seconds));
}

void MainWindow::appendTrendSample()
{
    if (!m_hasPressure || !m_hasPendingPressure) {
        if (m_measurementRunning && m_hasPressure && !m_dataGapReported
            && m_lastDataTime.isValid() && m_lastDataTime.msecsTo(QDateTime::currentDateTime()) > 3000) {
            m_recordManager->noteDataGap();
            m_dataGapReported = true;
        }
        return;
    }

    // One coherent UI update every 500 ms. No new input means no new trend point.
    m_hasPendingPressure = false;
    const double correctedKPa = correctedPressureKPa();
    updatePressureDisplay();

    const MeasurementState state = measurementState(correctedKPa);
    m_recordManager->appendSample(makeCurrentRecordSample(m_latestSourceType));
    // Every finite measurement, including critical overload, belongs in the trend.
    // Only protocol-invalid/no-data states are excluded. This prevents the curve
    // from freezing when the pressure rises beyond 200% FS.
    if (state != InvalidMeasurement && state != NoData) {
        m_trendWidget->appendPressureKPa(correctedKPa);

        MobilePressureSample mobileSample;
        mobileSample.pressureKPa = correctedKPa;
        mobileSample.sequence = m_lastProtocolSequence;
        mobileSample.hasData = true;
        mobileSample.acquiring = m_measurementRunning;
        mobileSample.serialOpen = m_serialManager->isOpen();
        mobileSample.timestamp = QDateTime::currentDateTime();
        switch (state) {
        case NormalMeasurement:
            mobileSample.statusText = QStringLiteral("\u6b63\u5e38");
            break;
        case OverrangeWarning:
            mobileSample.statusText = QStringLiteral("\u8d85\u91cf\u7a0b\u8b66\u544a");
            break;
        case CriticalOverrange:
            mobileSample.statusText = QStringLiteral("\u8fc7\u8f7d\u5371\u9669");
            break;
        case InvalidMeasurement:
            mobileSample.statusText = QStringLiteral("\u6570\u636e\u5f02\u5e38");
            break;
        case NoData:
            mobileSample.statusText = QStringLiteral("\u65e0\u6570\u636e");
            break;
        }
        m_mobileWebServer->updateLatestSample(mobileSample, true);
    }
}

void MainWindow::clearTrend()
{
    m_trendWidget->clear();
    setStatus(QStringLiteral("\u66f2\u7ebf\u5df2\u6e05\u7a7a\u3002"));
}

void MainWindow::toggleMeasurement()
{
    if (m_controlState == ControlStarting || m_controlState == ControlStopping)
        return;

#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    if (m_inputSimulate->isRunning()) {
        if (!m_measurementRunning) {
            m_controlState = ControlRunning;
            finishMeasurementStart(QStringLiteral("\u6a21\u62df\u6d4b\u91cf\u5df2\u5f00\u59cb\uff0c\u81ea\u52a8\u56de\u6eaf\u8bb0\u5f55\u5c06\u4ece\u7b2c\u4e00\u6761\u6709\u6548\u6570\u636e\u5f00\u59cb\u3002"));
        } else {
            finishMeasurementStop(QStringLiteral("\u6a21\u62df\u6d4b\u91cf\u5df2\u505c\u6b62\uff0c\u81ea\u52a8\u56de\u6eaf\u8bb0\u5f55\u5df2\u505c\u6b62\u3002"));
        }
        return;
    }
#endif

    if (!m_serialManager->isOpen()) {
        QMessageBox::warning(this, QStringLiteral("\u4e32\u53e3\u672a\u6253\u5f00"),
                             QStringLiteral("\u8bf7\u5148\u5728\u8c03\u8bd5\u9875\u9762\u9009\u62e9 USB \u4e32\u53e3\u5e76\u6253\u5f00\uff0c\u518d\u5f00\u59cb\u6d4b\u91cf\u3002"));
        return;
    }

    sendControlCommand(m_measurementRunning
                           ? PressureProtocol::ControlStop
                           : PressureProtocol::ControlStart);
}

void MainWindow::sendControlCommand(PressureProtocol::ControlCommand command)
{
    if (command == PressureProtocol::ControlUnknown
        || m_pendingCommand != PressureProtocol::ControlUnknown)
        return;
    if (!m_serialManager->isOpen()) {
        setStatus(QStringLiteral("\u4e32\u53e3\u672a\u6253\u5f00\uff0c\u63a7\u5236\u547d\u4ee4\u672a\u53d1\u9001\u3002"));
        return;
    }

    m_pendingCommand = command;
    m_pendingControlSequence = m_nextControlSequence;
    ++m_nextControlSequence;
    if (m_nextControlSequence > 999999U)
        m_nextControlSequence = 1U;
    m_controlAttempts = 0;
    m_pendingControlFrame = PressureProtocol::buildControlFrame(command, m_pendingControlSequence);
    m_controlState = command == PressureProtocol::ControlStart ? ControlStarting : ControlStopping;
    updateMeasurementButton();
    transmitPendingControlFrame();
}

void MainWindow::transmitPendingControlFrame()
{
    if (m_pendingCommand == PressureProtocol::ControlUnknown || m_pendingControlFrame.isEmpty())
        return;
    if (!m_serialManager->isOpen()) {
        failPendingControlCommand(QStringLiteral("\u4e32\u53e3\u5df2\u65ad\u5f00\uff0c\u547d\u4ee4\u672a\u53d1\u9001\u3002"));
        return;
    }

    ++m_controlAttempts;
    if (!m_serialManager->writeFrame(m_pendingControlFrame)) {
        failPendingControlCommand(QStringLiteral("\u4e32\u53e3\u53d1\u9001\u5931\u8d25\uff0c\u8bf7\u68c0\u67e5 USB \u4e32\u53e3\u8fde\u63a5\u3002"));
        return;
    }

    m_commandAckTimer->start();
    setStatus(QStringLiteral("\u5df2\u53d1\u9001 %1 \u547d\u4ee4\uff08\u5e8f\u53f7 %2\uff0c\u7b2c %3/%4 \u6b21\uff09\uff0c\u6b63\u5728\u7b49\u5f85 STM32 ACK\u3002")
                  .arg(PressureProtocol::controlCommandText(m_pendingCommand))
                  .arg(m_pendingControlSequence, 6, 10, QLatin1Char('0'))
                  .arg(m_controlAttempts)
                  .arg(kCommandMaxAttempts));
}

void MainWindow::handleControlTimeout()
{
    if (m_pendingCommand == PressureProtocol::ControlUnknown)
        return;
    if (m_controlAttempts < kCommandMaxAttempts) {
        transmitPendingControlFrame();
        return;
    }

    failPendingControlCommand(QStringLiteral("STM32 \u5728 %1 \u6b21\u5c1d\u8bd5\u540e\u4ecd\u672a\u8fd4\u56de %2 ACK\uff0c\u8bf7\u68c0\u67e5 RX/TX \u63a5\u7ebf\u3001\u6ce2\u7279\u7387\u548c STM32 \u7a0b\u5e8f\u3002")
                                  .arg(kCommandMaxAttempts)
                                  .arg(PressureProtocol::controlCommandText(m_pendingCommand)));
}

void MainWindow::handleAckFrame(const QString &line)
{
    const PressureProtocol::Ack ack = PressureProtocol::parseAckLine(line);
    if (!ack.valid) {
        setStatus(QStringLiteral("ACK \u5e27\u5df2\u4e22\u5f03\uff1a%1\uff1b\u539f\u56e0\uff1a%2").arg(line, ack.error));
        return;
    }

    if (m_pendingCommand == PressureProtocol::ControlUnknown) {
        setStatus(QStringLiteral("\u6536\u5230\u65e0\u5f85\u5904\u7406\u547d\u4ee4\u7684 %1 ACK\uff08\u5e8f\u53f7 %2\uff09\uff0c\u5df2\u5ffd\u7565\u3002")
                      .arg(PressureProtocol::controlCommandText(ack.command))
                      .arg(ack.sequence, 6, 10, QLatin1Char('0')));
        return;
    }

    if (ack.command != m_pendingCommand || ack.sequence != m_pendingControlSequence) {
        setStatus(QStringLiteral("\u6536\u5230\u8fc7\u671f\u6216\u4e0d\u5339\u914d ACK\uff1a%1/%2\uff0c\u5f53\u524d\u7b49\u5f85 %3/%4\uff0c\u5df2\u5ffd\u7565\u3002")
                      .arg(PressureProtocol::controlCommandText(ack.command))
                      .arg(ack.sequence, 6, 10, QLatin1Char('0'))
                      .arg(PressureProtocol::controlCommandText(m_pendingCommand))
                      .arg(m_pendingControlSequence, 6, 10, QLatin1Char('0')));
        return;
    }

    m_commandAckTimer->stop();
    const QString commandText = PressureProtocol::controlCommandText(ack.command);
    const QString statusHex = QStringLiteral("%1").arg(ack.status, 2, 16, QLatin1Char('0')).toUpper();
    if (!ack.ok) {
        failPendingControlCommand(QStringLiteral("STM32 \u62d2\u7edd %1 \u547d\u4ee4\uff0c\u72b6\u6001 0x%2\uff08%3\uff09\u3002")
                                      .arg(commandText, statusHex, PressureProtocol::statusText(ack.status)));
        return;
    }

    clearPendingControl();
    if (ack.command == PressureProtocol::ControlStart) {
        m_controlState = ControlRunning;
        finishMeasurementStart(QStringLiteral("STM32 \u5df2\u786e\u8ba4 START\uff0c\u6d4b\u91cf\u4e0e\u81ea\u52a8\u56de\u6eaf\u8bb0\u5f55\u5df2\u5f00\u59cb\u3002ACK \u72b6\u6001\uff1a0x%1\u3002").arg(statusHex));
    } else {
        finishMeasurementStop(QStringLiteral("STM32 \u5df2\u786e\u8ba4 STOP\uff0c\u6d4b\u91cf\u4e0e\u81ea\u52a8\u56de\u6eaf\u8bb0\u5f55\u5df2\u505c\u6b62\u3002ACK \u72b6\u6001\uff1a0x%1\u3002").arg(statusHex));
    }
}

void MainWindow::failPendingControlCommand(const QString &reason, bool showDialog)
{
    const QString commandText = PressureProtocol::controlCommandText(m_pendingCommand);
    clearPendingControl();
    m_controlState = m_measurementRunning ? ControlRunning : ControlIdle;
    updateMeasurementButton();
    setStatus(reason);
    if (showDialog)
        QMessageBox::warning(this, QStringLiteral("%1 \u547d\u4ee4\u5931\u8d25").arg(commandText), reason);
}

void MainWindow::clearPendingControl()
{
    m_commandAckTimer->stop();
    m_pendingCommand = PressureProtocol::ControlUnknown;
    m_pendingControlSequence = 0;
    m_controlAttempts = 0;
    m_pendingControlFrame.clear();
}

void MainWindow::finishMeasurementStart(const QString &statusText)
{
    m_ignorePressureWhileStopped = false;
    if (!m_measurementRunning) {
        m_measurementRunning = true;
        m_recordManager->startMeasurement();
    }
    m_controlState = ControlRunning;
    setConnectionBadge(SerialManager::ConnectedIdle, QStringLiteral("测量中"));
    updateSerialControls();
    updateMeasurementButton();
    m_mobileWebServer->updateRuntimeState(true, m_serialManager->isOpen(),
                                          QStringLiteral("\u6d4b\u91cf\u4e2d"));
    setStatus(statusText);
}

void MainWindow::finishMeasurementStop(const QString &statusText)
{
    if (m_measurementRunning) {
        m_measurementRunning = false;
        m_recordManager->stopMeasurement();
    }
    if (m_zeroEnabled)
        cancelZeroOffset(false);

    // Product stop semantics: preserve the historical trend, but immediately
    // clear both live indicators and reject any pressure frame queued before
    // the STM32 completed STOP. A later START re-enables sample acceptance.
    m_ignorePressureWhileStopped = true;
    m_latestPressureKPa = 0.0;
    m_hasPressure = false;
    m_hasPendingPressure = false;
    m_protocolDataFault = false;
    m_lastDataTime = QDateTime();
    m_dataGapReported = false;
    updateZeroButton();
    updatePressureDisplay();

    m_controlState = ControlIdle;
    if (m_serialManager->isOpen())
        setConnectionBadge(SerialManager::ConnectedIdle, QStringLiteral("设备已连接"));
    updateSerialControls();
    updateMeasurementButton();
    m_mobileWebServer->clearLiveSample(QStringLiteral("\u6d4b\u91cf\u5df2\u505c\u6b62"));
    m_mobileWebServer->updateRuntimeState(false, m_serialManager->isOpen(),
                                          QStringLiteral("\u6d4b\u91cf\u5df2\u505c\u6b62"));
    if (!statusText.isEmpty())
        setStatus(statusText);
}

void MainWindow::updateMeasurementButton()
{
    if (!m_measureButton)
        return;

    bool sourceReady = m_serialManager->isOpen();
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    sourceReady = sourceReady || m_inputSimulate->isRunning();
#endif

    const QString common = QStringLiteral(
        "QPushButton { color:white; border:0; border-radius:10px; font:bold 22px '文泉驿正黑'; }");
    if (m_controlState == ControlStarting) {
        m_measureButton->setEnabled(false);
        m_measureButton->setText(QStringLiteral("正在启动..."));
        m_measureButton->setStyleSheet(common + QStringLiteral("QPushButton { background:#d97706; }"));
    } else if (m_controlState == ControlStopping) {
        m_measureButton->setEnabled(false);
        m_measureButton->setText(QStringLiteral("正在停止..."));
        m_measureButton->setStyleSheet(common + QStringLiteral("QPushButton { background:#d97706; }"));
    } else if (m_measurementRunning) {
        m_measureButton->setEnabled(true);
        m_measureButton->setText(QStringLiteral("停止测量"));
        m_measureButton->setStyleSheet(common + QStringLiteral(
            "QPushButton { background:#dc2626; } QPushButton:pressed { background:#b91c1c; }"));
    } else if (sourceReady) {
        m_measureButton->setEnabled(true);
        m_measureButton->setText(QStringLiteral("开始测量"));
        m_measureButton->setStyleSheet(common + QStringLiteral(
            "QPushButton { background:#16a34a; } QPushButton:pressed { background:#15803d; }"));
    } else {
        m_measureButton->setEnabled(false);
        m_measureButton->setText(QStringLiteral("等待设备"));
        m_measureButton->setStyleSheet(common + QStringLiteral(
            "QPushButton { background:#94a3b8; color:#f1f5f9; }"));
    }

    const bool rangeEditable = !m_measurementRunning
                               && m_controlState != ControlStarting
                               && m_controlState != ControlStopping;
    if (m_rangeButton)
        m_rangeButton->setEnabled(rangeEditable);
    updateZeroButton();
}

void MainWindow::updateZeroButton()
{
    if (!m_zeroButton)
        return;

    const bool commandPending = m_controlState == ControlStarting || m_controlState == ControlStopping;
    // Keep the button clickable throughout measurement. If no valid sample is
    // available yet, setZeroOffset() reports the reason instead of silently
    // presenting a disabled button.
    const bool canZero = m_measurementRunning && !commandPending;
    m_zeroButton->setEnabled(canZero);
    m_zeroButton->setText(m_zeroEnabled ? QStringLiteral("取消清零") : QStringLiteral("零点清零"));

    if (m_zeroEnabled) {
        m_zeroButton->setStyleSheet(QStringLiteral(
            "QPushButton { background:#475569; color:white; border:0; border-radius:10px; "
            "font:bold 22px '文泉驿正黑'; }"
            "QPushButton:pressed { background:#334155; }"
            "QPushButton:disabled { background:#94a3b8; color:#e2e8f0; }"));
    } else {
        m_zeroButton->setStyleSheet(QStringLiteral(
            "QPushButton { background:#2563eb; color:white; border:0; border-radius:10px; "
            "font:bold 22px '文泉驿正黑'; }"
            "QPushButton:pressed { background:#1d4ed8; }"
            "QPushButton:disabled { background:#94a3b8; color:#e2e8f0; }"));
    }
}

PressureRecord::PressureSample MainWindow::makeCurrentRecordSample(int sourceType) const
{
    PressureRecord::PressureSample sample;
    sample.timestampMs = QDateTime::currentMSecsSinceEpoch();
    sample.sequence = m_sampleSequence + 1;
    sample.rawPressureKPa = m_latestPressureKPa;
    sample.pressureKPa = correctedPressureKPa();
    sample.fullScaleKPa = m_rangeMaximumKPa;
    const double ratio = measurementRangeRatio(sample.pressureKPa);
    sample.percentageFS = qIsFinite(ratio) ? ratio * 100.0 : 0.0;
    sample.tareOffsetKPa = m_zeroEnabled ? m_zeroOffsetKPa : 0.0;
    sample.displayUnit = static_cast<int>(m_displayUnit);
    const MeasurementState state = measurementState(sample.pressureKPa);
    if (state == OverrangeWarning)
        sample.alarmLevel = PressureRecord::AlarmOverrange;
    else if (state == CriticalOverrange)
        sample.alarmLevel = PressureRecord::AlarmCritical;
    else if (state == InvalidMeasurement)
        sample.alarmLevel = PressureRecord::AlarmInvalid;
    else
        sample.alarmLevel = PressureRecord::AlarmNone;
    sample.dataQuality = (state == InvalidMeasurement || state == NoData) ? 1 : 0;
    sample.sourceType = sourceType;
    sample.serialConnected = m_serialManager->isOpen() ? 1 : 0;
    sample.overload = (state == CriticalOverrange) ? 1 : 0;
    m_sampleSequence = sample.sequence;
    return sample;
}

void MainWindow::toggleZeroOffset()
{
    if (m_zeroEnabled)
        cancelZeroOffset(true);
    else
        setZeroOffset();
}

void MainWindow::setZeroOffset()
{
    if (!m_measurementRunning) {
        setStatus(QStringLiteral("请先开始测量，再执行零点清零。"));
        return;
    }
    if (!m_hasPressure || m_protocolDataFault || !qIsFinite(m_latestPressureKPa)) {
        setStatus(QStringLiteral("尚无有效压力数据，无法执行零点清零。"));
        return;
    }

    if (measurementRangeRatio(m_latestPressureKPa) > 1.0) {
        setStatus(QStringLiteral("当前原始值已经超出对应方向的额定量程，为防止掩盖超量程状态，已拒绝清零。"));
        return;
    }

    m_zeroOffsetKPa = m_latestPressureKPa;
    m_zeroEnabled = true;
    m_trendWidget->clear();
    m_hasPendingPressure = true;
    updateZeroButton();
    updatePressureDisplay();
    setStatus(QStringLiteral("零点清零已开启：后续显示压力 = 原始压力 - 当前零点偏移。趋势曲线已重新开始。"));
}

void MainWindow::cancelZeroOffset(bool announce)
{
    m_zeroOffsetKPa = 0.0;
    m_zeroEnabled = false;
    m_trendWidget->clear();
    m_hasPendingPressure = m_hasPressure && m_measurementRunning;
    updateZeroButton();
    updatePressureDisplay();
    if (announce)
        setStatus(QStringLiteral("零点清零已取消，恢复显示原始压力。趋势曲线已重新开始。"));
}

#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
void MainWindow::toggleSimulation()
{
    if (!m_inputSimulate->isRunning()) {
        if (m_controlState == ControlStarting || m_controlState == ControlStopping || m_measurementRunning) {
            QMessageBox::information(this, QStringLiteral("\u8bf7\u5148\u505c\u6b62\u6d4b\u91cf"),
                                     QStringLiteral("\u4e32\u53e3\u63a7\u5236\u6216\u6d4b\u91cf\u6b63\u5728\u8fdb\u884c\uff0c\u8bf7\u5148\u505c\u6b62\u6d4b\u91cf\u540e\u518d\u542f\u52a8\u6a21\u62df\u3002"));
            return;
        }
        if (m_autoConnectCheck->isChecked()) {
            m_autoConnectCheck->blockSignals(true);
            m_autoConnectCheck->setChecked(false);
            m_autoConnectCheck->blockSignals(false);
            m_serialManager->setAutoConnectEnabled(false);
        }
        if (m_serialManager->isOpen())
            m_serialManager->close();
        updateSerialControls();
        clearPendingControl();
        m_controlState = ControlIdle;
        updateMeasurementButton();
        resetProtocolTracking();
        m_inputSimulate->setRangeKPa(m_rangeMinimumKPa, m_rangeMaximumKPa);
        m_inputSimulate->start();
        setConnectionBadge(SerialManager::ConnectedIdle, QStringLiteral("模拟数据"));
        updateMeasurementButton();
        setStatus(QStringLiteral("0/1 kPa \u9636\u8DC3\u6A21\u62DF\u5DF2\u542F\u52A8\uFF1A\u4F4E\u7535\u5E73 0.5 \u79D2\uFF0C\u9AD8\u7535\u5E73 0.5 \u79D2\uFF0C\u5B8C\u6574\u5468\u671F 1 \u79D2\u3002"));
    } else {
        m_inputSimulate->stop();
        if (m_measurementRunning)
            finishMeasurementStop(QString());
        resetProtocolTracking();
        m_hasPendingPressure = false;
        setConnectionBadge(SerialManager::Searching, QStringLiteral("手动模式"));
        updateSerialControls();
        updateMeasurementButton();
        setStatus(QStringLiteral("\u6a21\u62df\u6570\u636e\u6e90\u5df2\u505c\u6b62\uff0c\u66f2\u7ebf\u4e0e\u81ea\u52a8\u8bb0\u5f55\u4e0d\u518d\u66f4\u65b0\u3002"));
    }
}

void MainWindow::handleSimulationRunningChanged(bool running)
{
    m_simulateButton->setText(running ? QStringLiteral("\u505c\u6b62\u6a21\u62df")
                                      : QStringLiteral("\u542f\u52a8\u6a21\u62df"));
    if (running)
        setConnectionBadge(SerialManager::ConnectedIdle, QStringLiteral("模拟数据"));
    updateSerialControls();
    updateMeasurementButton();
}
#endif

void MainWindow::updatePressureDisplay()
{
    const double correctedKPa = correctedPressureKPa();
    const MeasurementState state = measurementState(correctedKPa);
    const double rangeRatio = measurementRangeRatio(correctedKPa);
    const bool displayOverflow = state != InvalidMeasurement && exceedsDisplayCapacity(correctedKPa);

    if (state == CriticalOverrange) {
        if (!m_overloadBlinkTimer->isActive()) {
            m_overloadBlinkOn = true;
            m_overloadBlinkTimer->start();
        }
    } else {
        m_overloadBlinkTimer->stop();
        m_overloadBlinkOn = false;
    }

    QString valueText;
    if (state == InvalidMeasurement)
        valueText = QStringLiteral("DATA ERR");
    else if (displayOverflow)
        valueText = QStringLiteral("OVER");
    else
        valueText = PressureProtocol::formatFromKPa(correctedKPa, m_displayUnit);

    m_valueLabel->setText(valueText);
    updateValueLabelStyle(state, displayOverflow, rangeRatio, valueText);
    updateZeroOffsetLabel();

    m_pressureBarWidget->setPressure(correctedKPa, m_rangeMinimumKPa, m_rangeMaximumKPa);
    m_pressureBarWidget->setBlinkOn(state != CriticalOverrange || m_overloadBlinkOn);
    const double actualPercent = qIsFinite(rangeRatio) ? rangeRatio * 100.0 : 0.0;
    const double scalePercent = qBound(0.0, actualPercent, 100.0);

    if (state == InvalidMeasurement) {
        m_percentLabel->setText(QStringLiteral("数据异常"));
        m_percentLabel->setStyleSheet(QStringLiteral(
            "font:bold 19px '文泉驿正黑'; color:#dc2626; background:transparent;"));
        m_alarmLabel->setText(QStringLiteral("数据异常：请检查串口和传感器"));
        m_alarmLabel->setStyleSheet(QStringLiteral(
            "background:#fee2e2; color:#b91c1c; border-radius:6px; font:bold 17px '文泉驿正黑';"));
        m_pressureBarWidget->setAlertLevel(PressureBarWidget::InvalidAlert);
    } else if (state == CriticalOverrange) {
        m_percentLabel->setText(QStringLiteral("100.0% FS"));
        m_percentLabel->setStyleSheet(QStringLiteral(
            "font:bold 19px '文泉驿正黑'; color:#7f1d1d; background:transparent;"));
        m_alarmLabel->setText(QStringLiteral("过载危险：已达到 200% FS"));
        m_alarmLabel->setStyleSheet(QStringLiteral(
            "background:#fecaca; color:#7f1d1d; border-radius:6px; font:bold 17px '文泉驿正黑';"));
        m_pressureBarWidget->setAlertLevel(PressureBarWidget::CriticalAlert);
    } else if (state == OverrangeWarning) {
        m_percentLabel->setText(QStringLiteral("100.0% FS"));
        m_percentLabel->setStyleSheet(QStringLiteral(
            "font:bold 19px '文泉驿正黑'; color:#b91c1c; background:transparent;"));
        m_alarmLabel->setText(QStringLiteral("超量程：当前为 %1% FS")
                                  .arg(QString::number(actualPercent, 'f', 1)));
        m_alarmLabel->setStyleSheet(QStringLiteral(
            "background:#fee2e2; color:#991b1b; border-radius:6px; font:bold 17px '文泉驿正黑';"));
        m_pressureBarWidget->setAlertLevel(PressureBarWidget::WarningAlert);
    } else if (displayOverflow) {
        m_percentLabel->setText(QStringLiteral("%1% FS")
                                    .arg(QString::number(scalePercent, 'f', 1)));
        m_percentLabel->setStyleSheet(QStringLiteral(
            "font:bold 19px '文泉驿正黑'; color:#0f172a; background:transparent;"));
        m_alarmLabel->setText(QStringLiteral("显示位数溢出：请切换较大单位"));
        m_alarmLabel->setStyleSheet(QStringLiteral(
            "background:#fef3c7; color:#92400e; border-radius:6px; font:bold 17px '文泉驿正黑';"));
        m_pressureBarWidget->setAlertLevel(PressureBarWidget::WarningAlert);
    } else {
        m_percentLabel->setText(QStringLiteral("%1% FS")
                                    .arg(QString::number(scalePercent, 'f', 1)));
        m_percentLabel->setStyleSheet(QStringLiteral(
            "font:bold 19px '文泉驿正黑'; color:#0f172a; background:transparent;"));
        m_alarmLabel->setText(m_hasPressure ? QStringLiteral("测量正常") : QStringLiteral("等待数据"));
        m_alarmLabel->setStyleSheet(QStringLiteral(
            "background:#dcfce7; color:#166534; border-radius:6px; font:bold 17px '文泉驿正黑';"));
        m_pressureBarWidget->setAlertLevel(PressureBarWidget::NormalAlert);
    }
}

void MainWindow::updateValueLabelStyle(MeasurementState state,
                                           bool displayOverflow,
                                           double rangeRatio,
                                           const QString &text)
{
    QColor textColor(30, 64, 175); // Clear deep blue on the light product page.
    if (state == OverrangeWarning) {
        const double progress = qBound(0.0, rangeRatio - 1.0, 1.0);
        textColor = blendColor(QColor(239, 68, 68), QColor(127, 29, 29), progress);
    } else if (state == CriticalOverrange) {
        textColor = m_overloadBlinkOn ? QColor(127, 29, 29) : QColor(252, 165, 165);
    } else if (state == InvalidMeasurement) {
        textColor = QColor(153, 27, 27);
    } else if (displayOverflow) {
        textColor = QColor(180, 83, 9);
    }

    // The numeric readout intentionally has no box, matching the product-style
    // reference UI. Only the digits change colour for alarms.
    m_valueLabel->setStyleSheet(QStringLiteral(
        "QLabel { background:transparent; border:none; padding:0px; }"));
    QPalette valuePalette = m_valueLabel->palette();
    valuePalette.setColor(QPalette::WindowText, textColor);
    m_valueLabel->setPalette(valuePalette);

    QFont font(QStringLiteral("Piboto Condensed"));
    font.setBold(true);
    int pixelSize = 240;
    const int availableWidth = qMax(120, m_valueLabel->width() - 4);
    const int availableHeight = qMax(80, m_valueLabel->height() - 4);
    while (pixelSize > 60) {
        font.setPixelSize(pixelSize);
        const QFontMetrics metrics(font);
        const QRect tightBounds = metrics.tightBoundingRect(text);
        if (tightBounds.width() <= availableWidth
            && tightBounds.height() <= availableHeight)
            break;
        --pixelSize;
    }
    m_valueLabel->setFont(font);
}

void MainWindow::updateZeroOffsetLabel()
{
    if (!m_zeroEnabled) {
        m_zeroOffsetLabel->clear();
        m_zeroOffsetLabel->hide();
        return;
    }
    m_zeroOffsetLabel->setText(QStringLiteral("清零已开启  偏移 %1 %2")
                                   .arg(PressureProtocol::formatFromKPa(m_zeroOffsetKPa, m_displayUnit),
                                        currentUnitText()));
    m_zeroOffsetLabel->show();
}

void MainWindow::updateSerialControls()
{
    if (!m_autoConnectCheck || !m_portCombo || !m_baudCombo
        || !m_refreshButton || !m_openButton)
        return;

    const bool commandPending = m_controlState == ControlStarting
                                || m_controlState == ControlStopping;
    const bool locked = commandPending || m_measurementRunning;
    const bool automatic = m_serialManager->autoConnectEnabled();
    m_autoConnectCheck->setEnabled(!locked);

    if (automatic) {
        m_portCombo->setEnabled(false);
        m_baudCombo->setEnabled(false);
        m_refreshButton->setEnabled(false);
        m_openButton->setEnabled(!locked);
        m_openButton->setText(QStringLiteral("重新连接"));
        m_openButton->setToolTip(QStringLiteral("关闭当前连接并重新扫描唯一的 CP2102N USB 串口。"));
    } else {
        const bool portOpen = m_serialManager->isOpen();
        m_portCombo->setEnabled(!portOpen && !locked);
        m_baudCombo->setEnabled(!portOpen && !locked);
        m_refreshButton->setEnabled(!portOpen && !locked);
        m_openButton->setEnabled(!locked);
        m_openButton->setText(portOpen ? QStringLiteral("关闭串口")
                                       : QStringLiteral("打开串口"));
        m_openButton->setToolTip(QStringLiteral("手动维护模式下打开或关闭所选串口。"));
    }
}

void MainWindow::setConnectionBadge(SerialManager::ConnectionState state,
                                    const QString &text)
{
    if (!m_connectionStateLabel)
        return;

    QString background = QStringLiteral("#e2e8f0");
    QString foreground = QStringLiteral("#475569");
    QString border = QStringLiteral("#94a3b8");
    if (state == SerialManager::Opening) {
        background = QStringLiteral("#dbeafe");
        foreground = QStringLiteral("#1d4ed8");
        border = QStringLiteral("#60a5fa");
    } else if (state == SerialManager::ConnectedIdle) {
        background = QStringLiteral("#dcfce7");
        foreground = QStringLiteral("#166534");
        border = QStringLiteral("#4ade80");
    } else if (state == SerialManager::Reconnecting) {
        background = QStringLiteral("#ffedd5");
        foreground = QStringLiteral("#9a3412");
        border = QStringLiteral("#fb923c");
    } else if (state == SerialManager::Fault) {
        background = QStringLiteral("#fee2e2");
        foreground = QStringLiteral("#991b1b");
        border = QStringLiteral("#f87171");
    }

    m_connectionStateLabel->setText(text);
    m_connectionStateLabel->setStyleSheet(QStringLiteral(
        "QLabel { background:%1; color:%2; border:2px solid %3; border-radius:8px; "
        "font:bold 15px '文泉驿正黑'; padding:2px; }")
        .arg(background, foreground, border));
}

void MainWindow::setStatus(const QString &text)
{
    const QString statusText = QStringLiteral("\u72b6\u6001\uff1a")
                               + QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))
                               + QStringLiteral("  ") + text;
    m_statusLabel->setText(statusText);
    m_debugStatusLabel->setText(statusText);
}

double MainWindow::correctedPressureKPa() const
{
    if (!m_hasPressure)
        return 0.0;
    const double corrected = m_latestPressureKPa - (m_zeroEnabled ? m_zeroOffsetKPa : 0.0);
    return qAbs(corrected) < 0.00000005 ? 0.0 : corrected;
}

double MainWindow::measurementRangeRatio(double pressureKPa) const
{
    if (!qIsFinite(pressureKPa)
        || !qIsFinite(m_rangeMinimumKPa)
        || !qIsFinite(m_rangeMaximumKPa)
        || m_rangeMinimumKPa < kMinimumSelectablePressureKPa
        || m_rangeMaximumKPa > kMaximumSelectablePressureKPa
        || m_rangeMaximumKPa <= m_rangeMinimumKPa)
        return qQNaN();

    return (pressureKPa - m_rangeMinimumKPa)
           / (m_rangeMaximumKPa - m_rangeMinimumKPa);
}

MainWindow::MeasurementState MainWindow::measurementState(double pressureKPa) const
{
    if (m_protocolDataFault)
        return InvalidMeasurement;
    if (!m_hasPressure)
        return NoData;

    const double ratio = measurementRangeRatio(pressureKPa);
    if (!qIsFinite(ratio))
        return InvalidMeasurement;
    if (ratio >= kOverloadBlinkRatio)
        return CriticalOverrange;
    if (ratio > 1.0)
        return OverrangeWarning;
    return NormalMeasurement;
}

bool MainWindow::exceedsDisplayCapacity(double pressureKPa) const
{
    return !PressureProtocol::fitsNineDigitDisplay(pressureKPa, m_displayUnit);
}

QString MainWindow::currentUnitText() const
{
    return PressureProtocol::unitText(m_displayUnit);
}

