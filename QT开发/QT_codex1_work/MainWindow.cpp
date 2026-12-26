#include "MainWindow.h"

#include "PressureBarWidget.h"
#include "PressureTrendWidget.h"
#include "SerialManager.h"
#include "recording/RecordManager.h"
#include "ui/RecordPage.h"
#include "ui/RecordReplayDialog.h"
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
#include "input_simulate.h"
#endif

#include <QBoxLayout>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFontMetrics>
#include <QGroupBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QStackedWidget>
#include <QTimer>
#include <QtMath>

namespace {
const int kScreenWidth = 1024;
const int kScreenHeight = 600;
const int kUpdateIntervalMs = 500;
const int kOverloadBlinkIntervalMs = 400;
const double kSensorMinimumPressureKPa = -100.0;
const double kDefaultFullScaleKPa = 1000.0;
const double kOverloadBlinkRatio = 2.0;
const double kBurstPressureRatio = 5.0;
const double kDisplayIntegerLimit = 1000000000.0; // Nine integer digits plus four decimals.

QString formatPressure(double value)
{
    if (qAbs(value) < 0.00005)
        value = 0.0;
    return QString::number(value, 'f', 4);
}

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
      m_barWidget(nullptr),
      m_trendWidget(nullptr),
      m_valueLabel(nullptr),
      m_percentLabel(nullptr),
      m_statusLabel(nullptr),
      m_zeroOffsetLabel(nullptr),
      m_alarmLabel(nullptr),
      m_debugStatusLabel(nullptr),
      m_pageStack(nullptr),
      m_debugPageButton(nullptr),
      m_displayPageButton(nullptr),
      m_recordPageButton(nullptr),
      m_unitCombo(nullptr),
      m_timeWindowCombo(nullptr),
      m_openButton(nullptr),
      m_refreshButton(nullptr),
      m_clearChartButton(nullptr),
      m_measureButton(nullptr),
      m_zeroButton(nullptr),
      m_cancelZeroButton(nullptr),
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
      m_simulateButton(nullptr),
#endif
      m_portCombo(nullptr),
      m_baudCombo(nullptr),
      m_fullScaleSpin(nullptr),
      m_recordPage(nullptr),
      m_serialManager(new SerialManager(this)),
      m_recordManager(new PressureRecord::RecordManager(this)),
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
      m_inputSimulate(new InputSimulate(this)),
#endif
      m_trendTimer(new QTimer(this)),
      m_overloadBlinkTimer(new QTimer(this)),
      m_latestPressureKPa(0.0),
      m_zeroOffsetKPa(0.0),
      m_hasPressure(false),
      m_hasPendingPressure(false),
      m_overloadBlinkOn(false),
      m_measurementRunning(false),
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

    buildUi();
    m_recordManager->initialize();
    connectSignals();
    refreshSerialPorts();
    updatePressureDisplay();
    updateMeasurementButton();

    m_trendTimer->setInterval(kUpdateIntervalMs);
    m_trendTimer->start();
}

MainWindow::~MainWindow()
{
    m_serialManager->close();
}

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("\u538b\u529b\u4f20\u611f\u5668\u4e0a\u4f4d\u673a - Qt5 / Raspberry Pi"));
    setFixedSize(kScreenWidth, kScreenHeight);

    QWidget *central = new QWidget(this);
    central->setStyleSheet(QStringLiteral("background:#f8fafc;"));
    QHBoxLayout *shellLayout = new QHBoxLayout(central);
    shellLayout->setContentsMargins(8, 8, 8, 6);
    shellLayout->setSpacing(6);

    m_pageStack = new QStackedWidget(central);
    m_pageStack->setObjectName(QStringLiteral("mainPageStack"));

    // Page 1: serial and sensor commissioning controls.
    QWidget *debugPage = new QWidget(m_pageStack);
    debugPage->setObjectName(QStringLiteral("debugPage"));
    QVBoxLayout *debugRoot = new QVBoxLayout(debugPage);
    debugRoot->setContentsMargins(18, 14, 18, 14);
    debugRoot->setSpacing(12);

    QLabel *debugTitle = new QLabel(QStringLiteral("\u8c03\u8bd5\u9875\u9762"), debugPage);
    debugTitle->setAlignment(Qt::AlignCenter);
    debugTitle->setStyleSheet(QStringLiteral("font:bold 24px 'Microsoft YaHei'; color:#0f172a;"));
    debugRoot->addWidget(debugTitle);

    QLabel *debugDescription = new QLabel(
        QStringLiteral("\u914d\u7f6e USB-TTL \u4e32\u53e3\u3001\u901a\u4fe1\u6ce2\u7279\u7387\u548c\u4f20\u611f\u5668\u6ee1\u91cf\u7a0b"), debugPage);
    debugDescription->setAlignment(Qt::AlignCenter);
    debugDescription->setStyleSheet(QStringLiteral("font:14px 'Microsoft YaHei'; color:#64748b;"));
    debugRoot->addWidget(debugDescription);
    debugRoot->addStretch(1);

    QGroupBox *debugCard = new QGroupBox(QStringLiteral("\u8bbe\u5907\u8c03\u8bd5\u4e0e\u901a\u4fe1\u8bbe\u7f6e"), debugPage);
    debugCard->setFixedSize(650, 310);
    debugCard->setStyleSheet(QStringLiteral(
        "QGroupBox { background:#ffffff; border:1px solid #cbd5e1; border-radius:10px; margin-top:18px; "
        "font:bold 16px 'Microsoft YaHei'; color:#1e293b; }"
        "QGroupBox::title { subcontrol-origin:margin; subcontrol-position:top center; padding:0 10px; }"
        "QLabel { font:15px 'Microsoft YaHei'; color:#334155; background:transparent; }"
        "QComboBox, QDoubleSpinBox { min-height:42px; background:#f8fbff; border:1px solid #94a3b8; "
        "border-radius:6px; padding:0 10px; font:15px 'Microsoft YaHei'; color:#0f172a; }"
        "QPushButton { min-height:42px; border-radius:6px; font:bold 14px 'Microsoft YaHei'; }"));

    QGridLayout *settingsLayout = new QGridLayout(debugCard);
    settingsLayout->setContentsMargins(34, 36, 34, 28);
    settingsLayout->setHorizontalSpacing(12);
    settingsLayout->setVerticalSpacing(18);
    settingsLayout->setColumnStretch(1, 1);

    m_portCombo = new QComboBox(debugCard);
    m_portCombo->setFixedHeight(42);

    m_refreshButton = new QPushButton(QStringLiteral("\u5237\u65b0\u4e32\u53e3"), debugCard);
    m_refreshButton->setFixedSize(112, 42);
    m_refreshButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#e2e8f0; color:#334155; border:1px solid #94a3b8; }"
        "QPushButton:pressed { background:#cbd5e1; }"));

    m_baudCombo = new QComboBox(debugCard);
    const QList<int> baudRates = {9600, 19200, 38400, 57600, 115200, 230400};
    for (int baud : baudRates)
        m_baudCombo->addItem(QString::number(baud), baud);
    m_baudCombo->setCurrentText(QStringLiteral("115200"));
    m_baudCombo->setFixedHeight(42);

    m_openButton = new QPushButton(QStringLiteral("\u6253\u5f00\u4e32\u53e3"), debugCard);
    m_openButton->setFixedSize(112, 42);
    m_openButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#2563eb; color:white; border:0; }"
        "QPushButton:pressed { background:#1d4ed8; }"));

    m_fullScaleSpin = new QDoubleSpinBox(debugCard);
    m_fullScaleSpin->setRange(0.0001, 100000000.0);
    m_fullScaleSpin->setDecimals(4);
    m_fullScaleSpin->setValue(kDefaultFullScaleKPa);
    m_fullScaleSpin->setSuffix(QStringLiteral(" kPa"));
    m_fullScaleSpin->setFixedHeight(42);

    settingsLayout->addWidget(new QLabel(QStringLiteral("\u4e32\u53e3\u9009\u62e9\uff1a"), debugCard), 0, 0);
    settingsLayout->addWidget(m_portCombo, 0, 1);
    settingsLayout->addWidget(m_refreshButton, 0, 2);
    settingsLayout->addWidget(new QLabel(QStringLiteral("\u6ce2\u7279\u7387\uff1a"), debugCard), 1, 0);
    settingsLayout->addWidget(m_baudCombo, 1, 1);
    settingsLayout->addWidget(m_openButton, 1, 2);
    settingsLayout->addWidget(new QLabel(QStringLiteral("\u6ee1\u91cf\u7a0b\uff1a"), debugCard), 2, 0);
    settingsLayout->addWidget(m_fullScaleSpin, 2, 1, 1, 2);

    QHBoxLayout *debugCardRow = new QHBoxLayout;
    debugCardRow->addStretch();
    debugCardRow->addWidget(debugCard);
    debugCardRow->addStretch();
    debugRoot->addLayout(debugCardRow);

    m_debugStatusLabel = new QLabel(QStringLiteral("\u72b6\u6001\uff1a\u672a\u6253\u5f00\u4e32\u53e3"), debugPage);
    m_debugStatusLabel->setAlignment(Qt::AlignCenter);
    m_debugStatusLabel->setWordWrap(true);
    m_debugStatusLabel->setFixedHeight(48);
    m_debugStatusLabel->setStyleSheet(QStringLiteral(
        "background:#eef2ff; color:#334155; border:1px solid #c7d2fe; border-radius:6px; "
        "font:12px 'Microsoft YaHei'; padding:5px 10px;"));
    debugRoot->addWidget(m_debugStatusLabel);
    debugRoot->addStretch(1);
    m_pageStack->addWidget(debugPage);

    // Page 2: all pressure visualization and measurement controls.
    QWidget *displayPage = new QWidget(m_pageStack);
    displayPage->setObjectName(QStringLiteral("displayPage"));
    QVBoxLayout *displayRoot = new QVBoxLayout(displayPage);
    displayRoot->setContentsMargins(0, 0, 0, 0);
    displayRoot->setSpacing(6);

    QHBoxLayout *displayTools = new QHBoxLayout;
    displayTools->setContentsMargins(4, 0, 2, 0);
    displayTools->setSpacing(6);
    QLabel *displayTitle = new QLabel(QStringLiteral("\u538b\u529b\u76d1\u6d4b\u663e\u793a"), displayPage);
    displayTitle->setStyleSheet(QStringLiteral("font:bold 16px 'Microsoft YaHei'; color:#334155;"));
    displayTools->addWidget(displayTitle);
    displayTools->addStretch();

    m_measureButton = new QPushButton(QStringLiteral("\u5f00\u59cb\u6d4b\u91cf"), displayPage);
    m_measureButton->setFixedSize(92, 32);
    m_measureButton->setStyleSheet(QStringLiteral("QPushButton { background:#16a34a; color:white; border:0; border-radius:5px; font:bold 12px 'Microsoft YaHei'; } QPushButton:pressed { background:#15803d; }"));
    displayTools->addWidget(m_measureButton);

    m_clearChartButton = new QPushButton(QStringLiteral("\u6e05\u7a7a\u66f2\u7ebf"), displayPage);
    m_clearChartButton->setFixedSize(82, 32);
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    m_simulateButton = new QPushButton(QStringLiteral("\u542f\u52a8\u6a21\u62df"), displayPage);
    m_simulateButton->setFixedSize(82, 32);
    displayTools->addWidget(m_simulateButton);
#endif
    displayTools->addWidget(m_clearChartButton);
    displayRoot->addLayout(displayTools);

    QGroupBox *monitorGroup = new QGroupBox(displayPage);
    monitorGroup->setObjectName(QStringLiteral("monitorGroup"));
    monitorGroup->setStyleSheet(QStringLiteral(
        "QGroupBox#monitorGroup { border:1px solid #cbd5e1; border-radius:2px; background:transparent; }"));

    QHBoxLayout *mainLayout = new QHBoxLayout(monitorGroup);
    mainLayout->setContentsMargins(3, 0, 3, 0);
    mainLayout->setSpacing(3);

    const QString sectionGroupStyle = QStringLiteral(
        "QGroupBox { border:none; margin-top:16px; }"
        "QGroupBox::title { subcontrol-origin:margin; subcontrol-position:top left; padding:0px 2px; color:#334155; }");

    QGroupBox *barGroup = new QGroupBox(QStringLiteral("\u91cf\u7a0b\u767e\u5206\u6bd4"), monitorGroup);
    barGroup->setStyleSheet(sectionGroupStyle);
    QVBoxLayout *barLayout = new QVBoxLayout(barGroup);
    barLayout->setContentsMargins(6, 10, 6, 6);
    barLayout->setSpacing(4);
    m_barWidget = new PressureBarWidget(displayPage);
    m_percentLabel = new QLabel(QStringLiteral("0.0% \u6ee1\u91cf\u7a0b"), displayPage);
    m_percentLabel->setAlignment(Qt::AlignCenter);
    m_percentLabel->setStyleSheet(QStringLiteral("font:bold 17px 'Microsoft YaHei'; color:#0f172a;"));
    m_percentLabel->setFixedHeight(30);
    barLayout->addWidget(m_barWidget, 1);
    barLayout->addWidget(m_percentLabel);
    barGroup->setFixedWidth(145);
    mainLayout->addWidget(barGroup, 0);

    QGroupBox *valueGroup = new QGroupBox(QStringLiteral("\u5f53\u524d\u538b\u529b\u503c"), monitorGroup);
    valueGroup->setStyleSheet(sectionGroupStyle);
    QVBoxLayout *valueLayout = new QVBoxLayout(valueGroup);
    valueLayout->setContentsMargins(8, 12, 8, 12);
    valueLayout->setSpacing(7);

    m_valueLabel = new QLabel(QStringLiteral("0.0000"), displayPage);
    m_valueLabel->setObjectName(QStringLiteral("pressureValueLabel"));
    m_valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_valueLabel->setFixedSize(256, 78);

    m_unitCombo = new QComboBox(displayPage);
    m_unitCombo->setObjectName(QStringLiteral("pressureUnitCombo"));
    setupUnitCombo();
    m_unitCombo->setFixedSize(81, 78);
    m_unitCombo->setStyleSheet(QStringLiteral(
        "QComboBox { background-color:#f8fbff; color:#1e3a5f; border:2px solid #60a5fa; border-radius:3px; padding:0px 4px 0px 5px; font:30px 'Times New Roman'; }"
        "QComboBox::drop-down { subcontrol-origin:padding; subcontrol-position:top right; width:18px; border-left:1px solid #a8c7ff; }"
        "QComboBox::down-arrow { width:0px; height:0px; border-left:5px solid transparent; border-right:5px solid transparent; border-top:7px solid #1e3a5f; }"
        "QComboBox QAbstractItemView { background-color:#ffffff; color:#1e3a5f; selection-background-color:#60a5fa; selection-color:#ffffff; outline:0px; font:26px 'Times New Roman'; }"));

    valueLayout->addStretch(2);
    QHBoxLayout *displayRow = new QHBoxLayout;
    displayRow->setSpacing(5);
    displayRow->addStretch();
    displayRow->addWidget(m_valueLabel, 0);
    displayRow->addWidget(m_unitCombo, 0);
    displayRow->addStretch();
    valueLayout->addLayout(displayRow);

    m_alarmLabel = new QLabel(QStringLiteral("\u7b49\u5f85\u6570\u636e"), displayPage);
    m_alarmLabel->setObjectName(QStringLiteral("pressureAlarmLabel"));
    m_alarmLabel->setAlignment(Qt::AlignCenter);
    m_alarmLabel->setFixedHeight(30);
    valueLayout->addWidget(m_alarmLabel);

    m_zeroOffsetLabel = new QLabel(QStringLiteral("\u96f6\u70b9\u504f\u79fb\uff1a0.0000 kPa"), displayPage);
    m_zeroOffsetLabel->setAlignment(Qt::AlignCenter);
    m_zeroOffsetLabel->setStyleSheet(QStringLiteral("font:13px 'Microsoft YaHei'; color:#334155;"));
    m_zeroOffsetLabel->setFixedHeight(26);
    valueLayout->addWidget(m_zeroOffsetLabel);

    QVBoxLayout *zeroColumn = new QVBoxLayout;
    zeroColumn->setSpacing(10);
    m_zeroButton = new QPushButton(QStringLiteral("\u4ee5\u5f53\u524d\u503c\u6e05\u96f6"), displayPage);
    m_cancelZeroButton = new QPushButton(QStringLiteral("\u53d6\u6d88\u6e05\u96f6"), displayPage);
    m_zeroButton->setFixedSize(158, 42);
    m_cancelZeroButton->setFixedSize(158, 42);
    m_zeroButton->setEnabled(false);
    m_zeroButton->setStyleSheet(QStringLiteral("QPushButton { background:#2563eb; color:white; border:0; border-radius:6px; font:bold 14px 'Microsoft YaHei'; } QPushButton:disabled { background:#94a3b8; } QPushButton:pressed { background:#1d4ed8; }"));
    m_cancelZeroButton->setStyleSheet(QStringLiteral("QPushButton { background:#e2e8f0; color:#334155; border:1px solid #94a3b8; border-radius:6px; font:bold 14px 'Microsoft YaHei'; } QPushButton:pressed { background:#cbd5e1; }"));
    zeroColumn->addWidget(m_zeroButton, 0, Qt::AlignHCenter);
    zeroColumn->addWidget(m_cancelZeroButton, 0, Qt::AlignHCenter);
    valueLayout->addLayout(zeroColumn);
    valueLayout->addStretch(3);
    valueGroup->setFixedWidth(360);
    mainLayout->addWidget(valueGroup, 0);

    QGroupBox *trendGroup = new QGroupBox(QStringLiteral("\u538b\u529b\u53d8\u5316\u8d8b\u52bf"), monitorGroup);
    trendGroup->setStyleSheet(sectionGroupStyle);
    QVBoxLayout *trendLayout = new QVBoxLayout(trendGroup);
    trendLayout->setContentsMargins(0, 10, 0, 6);
    trendLayout->setSpacing(4);

    QHBoxLayout *trendTools = new QHBoxLayout;
    trendTools->setSpacing(5);
    trendTools->addStretch();
    trendTools->addWidget(new QLabel(QStringLiteral("\u65f6\u95f4\u7a97\u53e3\uff1a"), displayPage));
    m_timeWindowCombo = new QComboBox(displayPage);
    m_timeWindowCombo->setObjectName(QStringLiteral("timeWindowCombo"));
    m_timeWindowCombo->addItem(QStringLiteral("30 \u79d2"), 30);
    m_timeWindowCombo->addItem(QStringLiteral("60 \u79d2"), 60);
    m_timeWindowCombo->addItem(QStringLiteral("2 \u5206\u949f"), 120);
    m_timeWindowCombo->addItem(QStringLiteral("5 \u5206\u949f"), 300);
    m_timeWindowCombo->setCurrentIndex(m_timeWindowCombo->findData(60));
    m_timeWindowCombo->setFixedSize(88, 28);
    trendTools->addWidget(m_timeWindowCombo);
    trendLayout->addLayout(trendTools);

    m_trendWidget = new PressureTrendWidget(displayPage);
    m_trendWidget->setTimeWindowSeconds(60);
    trendLayout->addWidget(m_trendWidget);
    mainLayout->addWidget(trendGroup, 1);

    displayRoot->addWidget(monitorGroup, 1);

    m_statusLabel = new QLabel(QStringLiteral("\u72b6\u6001\uff1a\u672a\u6253\u5f00\u4e32\u53e3"), displayPage);
    m_statusLabel->setStyleSheet(QStringLiteral("font:10px 'Microsoft YaHei'; color:#334155; padding:1px 4px;"));
    m_statusLabel->setFixedHeight(22);
    displayRoot->addWidget(m_statusLabel);
    m_pageStack->addWidget(displayPage);

    // Page 3: persistent data recording and retrospective data management.
    m_recordPage = new RecordPage(m_pageStack);
    m_pageStack->addWidget(m_recordPage);

    // Persistent navigation column on the far right.
    QWidget *navigationPanel = new QWidget(central);
    navigationPanel->setObjectName(QStringLiteral("navigationPanel"));
    navigationPanel->setFixedWidth(82);
    navigationPanel->setStyleSheet(QStringLiteral(
        "QWidget#navigationPanel { background:#eaf1fb; border:1px solid #cbd5e1; border-radius:8px; }"
        "QLabel { background:transparent; color:#475569; font:bold 13px 'Microsoft YaHei'; }"
        "QPushButton { background:#ffffff; color:#334155; border:1px solid #94a3b8; border-radius:8px; "
        "font:bold 15px 'Microsoft YaHei'; }"
        "QPushButton:hover { background:#eff6ff; border-color:#60a5fa; }"
        "QPushButton:checked { background:#2563eb; color:#ffffff; border-color:#1d4ed8; }"));
    QVBoxLayout *navigationLayout = new QVBoxLayout(navigationPanel);
    navigationLayout->setContentsMargins(7, 12, 7, 12);
    navigationLayout->setSpacing(10);

    QLabel *navigationTitle = new QLabel(QStringLiteral("\u9875\u9762"), navigationPanel);
    navigationTitle->setAlignment(Qt::AlignCenter);
    navigationLayout->addWidget(navigationTitle);

    m_debugPageButton = new QPushButton(QStringLiteral("\u8c03\u8bd5"), navigationPanel);
    m_displayPageButton = new QPushButton(QStringLiteral("\u663e\u793a"), navigationPanel);
    m_recordPageButton = new QPushButton(QStringLiteral("\u8bb0\u5f55"), navigationPanel);
    m_debugPageButton->setObjectName(QStringLiteral("debugPageButton"));
    m_displayPageButton->setObjectName(QStringLiteral("displayPageButton"));
    m_recordPageButton->setObjectName(QStringLiteral("recordPageButton"));
    m_debugPageButton->setCheckable(true);
    m_displayPageButton->setCheckable(true);
    m_recordPageButton->setCheckable(true);
    m_debugPageButton->setAutoExclusive(true);
    m_displayPageButton->setAutoExclusive(true);
    m_recordPageButton->setAutoExclusive(true);
    m_debugPageButton->setFixedSize(66, 62);
    m_displayPageButton->setFixedSize(66, 62);
    m_recordPageButton->setFixedSize(66, 62);
    navigationLayout->addWidget(m_debugPageButton);
    navigationLayout->addWidget(m_displayPageButton);
    navigationLayout->addWidget(m_recordPageButton);
    navigationLayout->addStretch();

    shellLayout->addWidget(m_pageStack, 1);
    shellLayout->addWidget(navigationPanel, 0);
    setCentralWidget(central);

    // The product starts on the pressure display page; commissioning remains one click away.
    m_pageStack->setCurrentIndex(1);
    m_displayPageButton->setChecked(true);
}
void MainWindow::connectSignals()
{
    connect(m_refreshButton, &QPushButton::clicked, this, &MainWindow::refreshSerialPorts);
    connect(m_openButton, &QPushButton::clicked, this, &MainWindow::toggleSerialPort);
    connect(m_debugPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(0);
    });
    connect(m_displayPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(1);
    });
    connect(m_recordPageButton, &QPushButton::clicked, this, [this]() {
        m_pageStack->setCurrentIndex(2);
    });
    connect(m_unitCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::handleUnitChanged);
    connect(m_timeWindowCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::handleTimeWindowChanged);
    connect(m_measureButton, &QPushButton::clicked, this, &MainWindow::toggleMeasurement);
    connect(m_clearChartButton, &QPushButton::clicked, this, &MainWindow::clearTrend);
    connect(m_zeroButton, &QPushButton::clicked, this, &MainWindow::setZeroOffset);
    connect(m_cancelZeroButton, &QPushButton::clicked, this, &MainWindow::cancelZeroOffset);
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    connect(m_simulateButton, &QPushButton::clicked, this, &MainWindow::toggleSimulation);
#endif
    connect(m_fullScaleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updatePressureDisplay(); });

    connect(m_serialManager, &SerialManager::lineReceived, this, &MainWindow::handleSerialLine);
    connect(m_serialManager, &SerialManager::errorOccurred, this, &MainWindow::handleSerialError);
    connect(m_serialManager, &SerialManager::statusChanged, this, &MainWindow::setStatus);
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    connect(m_inputSimulate, &InputSimulate::lineGenerated, this, [this](const QString &line) {
        processPressureLine(line, PressureRecord::SourceSimulator);
    });
    connect(m_inputSimulate, &InputSimulate::runningChanged, this, &MainWindow::handleSimulationRunningChanged);
#endif
    connect(m_trendTimer, &QTimer::timeout, this, &MainWindow::appendTrendSample);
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
    connect(m_recordPage, &RecordPage::infoMessageRequested, this, &MainWindow::setStatus);

    m_recordPage->setAutomaticStatus(m_recordManager->automaticStatus());
    m_recordPage->setManualSlots(m_recordManager->manualSlots());
}

void MainWindow::setupUnitCombo()
{
    m_unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::Pa), PressureProtocol::Pa);
    m_unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::KPa), PressureProtocol::KPa);
    m_unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::MPa), PressureProtocol::MPa);
    m_unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::Bar), PressureProtocol::Bar);
    m_unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::Psi), PressureProtocol::Psi);
    m_unitCombo->setCurrentIndex(m_unitCombo->findData(m_displayUnit));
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
    const QString current = m_portCombo->currentData().toString();
    m_portCombo->clear();

    const auto ports = m_serialManager->availablePorts();
    for (const SerialManager::PortInfo &info : ports)
        m_portCombo->addItem(info.displayName, info.portName);

    if (m_portCombo->count() == 0) {
        m_portCombo->addItem(QStringLiteral("ttyUSB0\uff08\u624b\u52a8\u9ed8\u8ba4\uff09"), QStringLiteral("ttyUSB0"));
        m_portCombo->addItem(QStringLiteral("ttyACM0\uff08\u624b\u52a8\u9ed8\u8ba4\uff09"), QStringLiteral("ttyACM0"));
        setStatus(QStringLiteral("\u672a\u81ea\u52a8\u53d1\u73b0\u4e32\u53e3\uff0c\u53ef\u5c1d\u8bd5 ttyUSB0/ttyACM0\u3002"));
    } else {
        const int oldIndex = m_portCombo->findData(current);
        if (oldIndex >= 0)
            m_portCombo->setCurrentIndex(oldIndex);
        setStatus(QStringLiteral("\u5df2\u53d1\u73b0 %1 \u4e2a\u4e32\u53e3\u3002\u8bf7\u9009\u62e9 USB-TTL \u5bf9\u5e94\u7aef\u53e3\u3002").arg(m_portCombo->count()));
    }
}

void MainWindow::toggleSerialPort()
{
    if (m_serialManager->isOpen()) {
        m_serialManager->close();
        resetProtocolTracking();
        m_openButton->setText(QStringLiteral("\u6253\u5f00\u4e32\u53e3"));
        setSerialControlsEnabled(true);
        return;
    }

    const QString portName = m_portCombo->currentData().toString();
    const int baud = m_baudCombo->currentData().toInt();
    if (!m_serialManager->open(portName, baud)) {
        QMessageBox::warning(this, QStringLiteral("\u4e32\u53e3\u6253\u5f00\u5931\u8d25"),
                             QStringLiteral("\u65e0\u6cd5\u6253\u5f00\u4e32\u53e3 %1\uff1a\n%2").arg(portName, m_serialManager->errorString()));
        return;
    }

    resetProtocolTracking();
    m_openButton->setText(QStringLiteral("\u5173\u95ed\u4e32\u53e3"));
    setSerialControlsEnabled(false);
}

void MainWindow::handleSerialLine(const QString &line)
{
    processPressureLine(line, PressureRecord::SourceSerial);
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

    const QString statusHex = QStringLiteral("%1")
                                  .arg(sample.status, 2, 16, QLatin1Char('0'))
                                  .toUpper();
    if (PressureProtocol::statusIndicatesInvalidData(sample.status)) {
        m_protocolDataFault = true;
        m_hasPendingPressure = false;
        m_zeroButton->setEnabled(false);
        updatePressureDisplay();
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
    m_zeroButton->setEnabled(true);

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
    if (!error.isEmpty())
        setStatus(QStringLiteral("\u4e32\u53e3\u63d0\u793a\uff1a") + error);
}

void MainWindow::handleUnitChanged(int index)
{
    if (index < 0)
        return;
    m_displayUnit = static_cast<PressureProtocol::Unit>(m_unitCombo->itemData(index).toInt());
    m_trendWidget->setDisplayUnit(m_displayUnit);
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
    // Critical/invalid readings are excluded so they are not presented as normal trend data.
    if (state == NormalMeasurement || state == OverrangeWarning)
        m_trendWidget->appendPressureKPa(correctedKPa);
}

void MainWindow::clearTrend()
{
    m_trendWidget->clear();
    setStatus(QStringLiteral("\u66f2\u7ebf\u5df2\u6e05\u7a7a\u3002"));
}

void MainWindow::toggleMeasurement()
{
    if (!m_measurementRunning) {
        m_measurementRunning = true;
        m_recordManager->startMeasurement();
        setStatus(QStringLiteral("\u6D4B\u91CF\u5DF2\u5F00\u59CB\uFF0C\u81EA\u52A8\u56DE\u6EAF\u8BB0\u5F55\u5C06\u4ECE\u7B2C\u4E00\u6761\u6709\u6548\u6570\u636E\u5F00\u59CB\u3002"));
    } else {
        m_measurementRunning = false;
        m_recordManager->stopMeasurement();
        setStatus(QStringLiteral("\u6D4B\u91CF\u5DF2\u505C\u6B62\uFF0C\u81EA\u52A8\u56DE\u6EAF\u8BB0\u5F55\u5DF2\u505C\u6B62\u3002"));
    }
    updateMeasurementButton();
}

void MainWindow::updateMeasurementButton()
{
    if (!m_measureButton)
        return;
    if (m_measurementRunning) {
        m_measureButton->setText(QStringLiteral("\u505C\u6B62\u6D4B\u91CF"));
        m_measureButton->setStyleSheet(QStringLiteral("QPushButton { background:#dc2626; color:white; border:0; border-radius:5px; font:bold 12px 'Microsoft YaHei'; } QPushButton:pressed { background:#b91c1c; }"));
    } else {
        m_measureButton->setText(QStringLiteral("\u5F00\u59CB\u6D4B\u91CF"));
        m_measureButton->setStyleSheet(QStringLiteral("QPushButton { background:#16a34a; color:white; border:0; border-radius:5px; font:bold 12px 'Microsoft YaHei'; } QPushButton:pressed { background:#15803d; }"));
    }
}

PressureRecord::PressureSample MainWindow::makeCurrentRecordSample(int sourceType) const
{
    PressureRecord::PressureSample sample;
    sample.timestampMs = QDateTime::currentMSecsSinceEpoch();
    sample.sequence = m_sampleSequence + 1;
    sample.rawPressureKPa = m_latestPressureKPa;
    sample.pressureKPa = correctedPressureKPa();
    sample.fullScaleKPa = m_fullScaleSpin->value();
    const double ratio = measurementRangeRatio(sample.pressureKPa);
    sample.percentageFS = qIsFinite(ratio) ? ratio * 100.0 : 0.0;
    sample.tareOffsetKPa = m_zeroOffsetKPa;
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

void MainWindow::setZeroOffset()
{
    if (!m_hasPressure || !qIsFinite(m_latestPressureKPa)) {
        setStatus(QStringLiteral("\u5c1a\u65e0\u6709\u6548\u538b\u529b\u6570\u636e\uff0c\u65e0\u6cd5\u6e05\u96f6\u3002"));
        return;
    }

    if (measurementRangeRatio(m_latestPressureKPa) > 1.0) {
        setStatus(QStringLiteral("\u5f53\u524d\u539f\u59cb\u503c\u5df2\u8d85\u51fa\u989d\u5b9a\u91cf\u7a0b\uff0c\u4e3a\u9632\u6b62\u63a9\u76d6\u8d85\u91cf\u7a0b\u72b6\u6001\uff0c\u5df2\u62d2\u7edd\u6e05\u96f6\u3002"));
        return;
    }

    m_zeroOffsetKPa = m_latestPressureKPa;
    m_trendWidget->clear();
    m_hasPendingPressure = true;
    updatePressureDisplay();
    setStatus(QStringLiteral("\u6e05\u96f6\u5df2\u751f\u6548\uff1a\u540e\u7eed\u538b\u529b = \u539f\u59cb\u538b\u529b - \u5f53\u524d\u96f6\u70b9\u504f\u79fb\u3002\u66f2\u7ebf\u5df2\u91cd\u65b0\u5f00\u59cb\u3002"));
}

void MainWindow::cancelZeroOffset()
{
    m_zeroOffsetKPa = 0.0;
    m_trendWidget->clear();
    m_hasPendingPressure = m_hasPressure;
    updatePressureDisplay();
    setStatus(QStringLiteral("\u5df2\u53d6\u6d88\u6e05\u96f6\u504f\u79fb\uff0c\u6062\u590d\u663e\u793a\u539f\u59cb\u538b\u529b\u3002\u66f2\u7ebf\u5df2\u91cd\u65b0\u5f00\u59cb\u3002"));
}

#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
void MainWindow::toggleSimulation()
{
    if (!m_inputSimulate->isRunning()) {
        if (m_serialManager->isOpen()) {
            m_serialManager->close();
            m_openButton->setText(QStringLiteral("\u6253\u5f00\u4e32\u53e3"));
            setSerialControlsEnabled(true);
        }
        resetProtocolTracking();
        m_inputSimulate->setRangeKPa(kSensorMinimumPressureKPa, m_fullScaleSpin->value());
        m_inputSimulate->start();
        setStatus(QStringLiteral("FS \u5347\u538b\u6a21\u62df\u5df2\u542f\u52a8\uff1a\u4ece 80% FS \u5f00\u59cb\uff0c\u6bcf 0.5 \u79d2\u589e\u52a0 10% FS\uff0c\u81f3 500% FS \u540e\u5faa\u73af\u3002"));
    } else {
        m_inputSimulate->stop();
        resetProtocolTracking();
        m_hasPendingPressure = false;
        setStatus(QStringLiteral("\u6a21\u62df\u6570\u636e\u6e90\u5df2\u505c\u6b62\uff0c\u66f2\u7ebf\u4e0d\u518d\u66f4\u65b0\u3002"));
    }
}

void MainWindow::handleSimulationRunningChanged(bool running)
{
    m_simulateButton->setText(running ? QStringLiteral("\u505c\u6b62\u6a21\u62df") : QStringLiteral("\u542f\u52a8\u6a21\u62df"));
}
#endif

void MainWindow::updatePressureDisplay()
{
    const double correctedKPa = correctedPressureKPa();
    const MeasurementState state = measurementState(correctedKPa);
    const double rangeRatio = measurementRangeRatio(correctedKPa);
    const double displayValue = PressureProtocol::convertFromKPa(correctedKPa, m_displayUnit);
    const bool displayOverflow = state != InvalidMeasurement && exceedsDisplayCapacity(displayValue);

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
        valueText = formatPressure(displayValue);

    m_valueLabel->setText(valueText);
    updateValueLabelStyle(state, displayOverflow, rangeRatio, valueText);
    updateZeroOffsetLabel();

    const double percent = qIsFinite(rangeRatio) ? rangeRatio * 100.0 : 0.0;
    m_barWidget->setPercent(qBound(0.0, percent, 100.0));

    if (state == InvalidMeasurement) {
        m_percentLabel->setText(QStringLiteral("\u6570\u636e\u5f02\u5e38"));
        m_percentLabel->setStyleSheet(QStringLiteral("font:bold 14px 'Microsoft YaHei'; color:#dc2626;"));
        m_alarmLabel->setText(QStringLiteral("\u6570\u636e\u5f02\u5e38\uff1a\u8bf7\u68c0\u67e5\u4e32\u53e3\u548c\u4f20\u611f\u5668"));
        m_alarmLabel->setStyleSheet(QStringLiteral("background:#fee2e2; color:#b91c1c; border-radius:5px; font:bold 13px 'Microsoft YaHei';"));
        m_barWidget->setAlertLevel(PressureBarWidget::InvalidAlert);
    } else if (state == CriticalOverrange) {
        m_percentLabel->setText(QStringLiteral("%1% FS \u8fc7\u8f7d\u5371\u9669").arg(QString::number(percent, 'f', 1)));
        m_percentLabel->setStyleSheet(QStringLiteral("font:bold 12px 'Microsoft YaHei'; color:#7f1d1d;"));
        if (rangeRatio >= kBurstPressureRatio)
            m_alarmLabel->setText(QStringLiteral("\u5371\u9669\uff1a\u5df2\u8fbe\u5230\u6216\u8d85\u8fc7\u7206\u7834\u538b\u529b 500% FS"));
        else
            m_alarmLabel->setText(QStringLiteral("\u8fc7\u8f7d\u5371\u9669\uff1a\u538b\u529b >= 200% FS"));
        m_alarmLabel->setStyleSheet(QStringLiteral("background:#fecaca; color:#7f1d1d; border-radius:5px; font:bold 13px 'Microsoft YaHei';"));
        m_barWidget->setAlertLevel(PressureBarWidget::CriticalAlert);
    } else if (state == OverrangeWarning) {
        m_percentLabel->setText(QStringLiteral("%1% FS \u8d85\u91cf\u7a0b").arg(QString::number(percent, 'f', 1)));
        m_percentLabel->setStyleSheet(QStringLiteral("font:bold 13px 'Microsoft YaHei'; color:#b91c1c;"));
        m_alarmLabel->setText(QStringLiteral("\u8d85\u91cf\u7a0b\u8b66\u544a\uff1a100% - 200% FS"));
        m_alarmLabel->setStyleSheet(QStringLiteral("background:#fee2e2; color:#991b1b; border-radius:5px; font:bold 13px 'Microsoft YaHei';"));
        m_barWidget->setAlertLevel(PressureBarWidget::WarningAlert);
    } else if (displayOverflow) {
        m_percentLabel->setText(QString::number(percent, 'f', 1) + QStringLiteral("% FS"));
        m_percentLabel->setStyleSheet(QStringLiteral("font:bold 14px 'Microsoft YaHei'; color:#0f172a;"));
        m_alarmLabel->setText(QStringLiteral("\u663e\u793a\u4f4d\u6570\u6ea2\u51fa\uff1a\u8bf7\u5207\u6362\u8f83\u5927\u5355\u4f4d"));
        m_alarmLabel->setStyleSheet(QStringLiteral("background:#fef3c7; color:#92400e; border-radius:5px; font:bold 13px 'Microsoft YaHei';"));
        m_barWidget->setAlertLevel(PressureBarWidget::WarningAlert);
    } else {
        m_percentLabel->setText(QString::number(percent, 'f', 1) + QStringLiteral("% FS"));
        m_percentLabel->setStyleSheet(QStringLiteral("font:bold 14px 'Microsoft YaHei'; color:#0f172a;"));
        m_alarmLabel->setText(m_hasPressure ? QStringLiteral("\u6d4b\u91cf\u6b63\u5e38") : QStringLiteral("\u7b49\u5f85\u6570\u636e"));
        m_alarmLabel->setStyleSheet(QStringLiteral("background:#dcfce7; color:#166534; border-radius:5px; font:bold 13px 'Microsoft YaHei';"));
        m_barWidget->setAlertLevel(PressureBarWidget::NormalAlert);
    }
}

void MainWindow::updateValueLabelStyle(MeasurementState state,
                                           bool displayOverflow,
                                           double rangeRatio,
                                           const QString &text)
{
    // Normal readings use a clear blue on the light instrument panel.
    QColor textColor(37, 99, 235);       // #2563EB
    QColor borderColor(96, 165, 250);
    QColor backgroundColor(248, 251, 255);

    if (state == OverrangeWarning) {
        // From 100% FS to 200% FS, progressively deepen red.
        const double progress = qBound(0.0, rangeRatio - 1.0, 1.0);
        textColor = blendColor(QColor(239, 68, 68), QColor(127, 29, 29), progress);
        borderColor = blendColor(QColor(248, 113, 113), QColor(153, 27, 27), progress);
        backgroundColor = blendColor(QColor(254, 242, 242), QColor(254, 202, 202), progress);
    } else if (state == CriticalOverrange) {
        // At and above 200% FS, remain deep red and flash until pressure recovers.
        textColor = m_overloadBlinkOn ? QColor(127, 29, 29) : QColor(252, 165, 165);
        borderColor = m_overloadBlinkOn ? QColor(153, 27, 27) : QColor(252, 165, 165);
        backgroundColor = m_overloadBlinkOn ? QColor(254, 202, 202) : QColor(255, 247, 247);
    } else if (state == InvalidMeasurement) {
        textColor = QColor(153, 27, 27);
        borderColor = QColor(220, 38, 38);
        backgroundColor = QColor(254, 242, 242);
    } else if (displayOverflow) {
        textColor = QColor(180, 83, 9);
        borderColor = QColor(245, 158, 11);
        backgroundColor = QColor(255, 251, 235);
    }

    m_valueLabel->setStyleSheet(QStringLiteral("QLabel { background-color:%1; color:%2; border:2px solid %3; border-radius:9px; padding:0px 10px; }")
                                    .arg(backgroundColor.name(), textColor.name(), borderColor.name()));

    QFont font(QStringLiteral("Consolas"));
    font.setBold(true);
    int pointSize = 38;
    const int availableWidth = m_valueLabel->width() - 32;
    while (pointSize > 18) {
        font.setPointSize(pointSize);
        const QFontMetrics metrics(font);
        if (metrics.boundingRect(text).width() <= availableWidth)
            break;
        --pointSize;
    }
    m_valueLabel->setFont(font);
}

void MainWindow::updateZeroOffsetLabel()
{
    const double displayOffset = PressureProtocol::convertFromKPa(m_zeroOffsetKPa, m_displayUnit);
    m_zeroOffsetLabel->setText(QStringLiteral("\u96f6\u70b9\u504f\u79fb\uff1a%1 %2")
                                   .arg(formatPressure(displayOffset), currentUnitText()));
}

void MainWindow::setSerialControlsEnabled(bool enabled)
{
    m_portCombo->setEnabled(enabled);
    m_baudCombo->setEnabled(enabled);
    m_refreshButton->setEnabled(enabled);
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
    const double corrected = m_latestPressureKPa - m_zeroOffsetKPa;
    return qAbs(corrected) < 0.00000005 ? 0.0 : corrected;
}

double MainWindow::measurementRangeRatio(double pressureKPa) const
{
    if (!qIsFinite(pressureKPa))
        return qQNaN();

    if (pressureKPa < 0.0)
        return qAbs(pressureKPa) / qAbs(kSensorMinimumPressureKPa);

    const double fullScaleKPa = m_fullScaleSpin->value();
    if (!qIsFinite(fullScaleKPa) || fullScaleKPa <= 0.0)
        return qQNaN();
    return pressureKPa / fullScaleKPa;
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

bool MainWindow::exceedsDisplayCapacity(double displayValue) const
{
    return !qIsFinite(displayValue) || qAbs(displayValue) >= kDisplayIntegerLimit;
}

QString MainWindow::currentUnitText() const
{
    return PressureProtocol::unitText(m_displayUnit);
}

