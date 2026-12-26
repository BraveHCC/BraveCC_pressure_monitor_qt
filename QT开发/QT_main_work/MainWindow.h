#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "PressureProtocol.h"
#include "SerialManager.h"
#include "recording/PressureSample.h"

#include <QMainWindow>
#include <QDateTime>

class QLabel;
class QPushButton;
class QComboBox;
class QCheckBox;
class QEvent;
class QKeyEvent;
class QShowEvent;
class QTimer;
class QStackedWidget;
class PressureBarWidget;
class PressureTrendWidget;
class RecordPage;
class NetworkPage;
class NetworkManager;
class MobileWebServer;
namespace PressureRecord { class RecordManager; }
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
class InputSimulate;
#endif

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

signals:
    // Emitted once the real application page has completed its first paint.
    // The startup splash keeps covering the desktop until this signal arrives.
    void firstFrameReady();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void refreshSerialPorts();
    void toggleSerialPort();
    void handleSerialLine(const QString &line);
    void handleSerialError(const QString &error);
    void handleAutoConnectToggled(bool enabled);
    void handleSerialConnectionStateChanged(SerialManager::ConnectionState state, const QString &message);
    void handleUnitChanged(int index);
    void handleTimeWindowChanged(int index);
    void appendTrendSample();
    void clearTrend();
    void toggleZeroOffset();
    void toggleMeasurement();
    void handleControlTimeout();
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    void toggleSimulation();
    void handleSimulationRunningChanged(bool running);
#endif

private:
    enum PageIndex {
        DisplayPageIndex = 0,
        TrendPageIndex = 1,
        RecordPageIndex = 2,
        NetworkPageIndex = 3,
        DebugPageIndex = 4
    };

    enum MeasurementState {
        NoData,
        NormalMeasurement,
        OverrangeWarning,
        CriticalOverrange,
        InvalidMeasurement
    };

    enum ControlState {
        ControlIdle,
        ControlStarting,
        ControlRunning,
        ControlStopping
    };

    void buildUi();
    void processPressureLine(const QString &line, int sourceType);
    void handleAckFrame(const QString &line);
    void sendControlCommand(PressureProtocol::ControlCommand command);
    void transmitPendingControlFrame();
    void failPendingControlCommand(const QString &reason, bool showDialog = true);
    void clearPendingControl();
    void finishMeasurementStart(const QString &statusText);
    void finishMeasurementStop(const QString &statusText);
    void resetProtocolTracking();
    PressureRecord::PressureSample makeCurrentRecordSample(int sourceType) const;
    void updateMeasurementButton();
    void updateZeroButton();
    void setZeroOffset();
    void cancelZeroOffset(bool announce = true);
    void connectSignals();
    void setupUnitCombo();
    void updateUnitAvailability();
    bool chooseMeasurementRange();
    void applyMeasurementRange(double minimumKPa, double maximumKPa);
    void updateRangeButtonText();
    void updatePressureDisplay();
    void updateValueLabelStyle(MeasurementState state, bool displayOverflow, double rangeRatio, const QString &text);
    void updateZeroOffsetLabel();
    void populateSerialPorts(bool announce);
    void updateSerialControls();
    void setConnectionBadge(SerialManager::ConnectionState state, const QString &text);
    void setStatus(const QString &text);
    double correctedPressureKPa() const;
    double measurementRangeRatio(double pressureKPa) const;
    MeasurementState measurementState(double pressureKPa) const;
    bool exceedsDisplayCapacity(double pressureKPa) const;
    QString currentUnitText() const;

private:
    PressureBarWidget *m_pressureBarWidget;
    PressureTrendWidget *m_trendWidget;
    QLabel *m_valueLabel;
    QLabel *m_percentLabel;
    QLabel *m_statusLabel;
    QLabel *m_zeroOffsetLabel;
    QLabel *m_alarmLabel;
    QLabel *m_debugStatusLabel;
    QLabel *m_trendUnitLabel;
    QLabel *m_connectionStateLabel;
    QStackedWidget *m_pageStack;
    QPushButton *m_debugPageButton;
    QPushButton *m_displayPageButton;
    QPushButton *m_trendPageButton;
    QPushButton *m_recordPageButton;
    QPushButton *m_networkPageButton;
    QComboBox *m_unitCombo;
    QComboBox *m_timeWindowCombo;
    QPushButton *m_openButton;
    QPushButton *m_refreshButton;
    QPushButton *m_clearChartButton;
    QPushButton *m_measureButton;
    QPushButton *m_zeroButton;
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    QPushButton *m_simulateButton;
#endif
    QComboBox *m_portCombo;
    QComboBox *m_baudCombo;
    QCheckBox *m_autoConnectCheck;
    QPushButton *m_rangeButton;
    RecordPage *m_recordPage;
    NetworkPage *m_networkPage;

    SerialManager *m_serialManager;
    NetworkManager *m_networkManager;
    MobileWebServer *m_mobileWebServer;
    PressureRecord::RecordManager *m_recordManager;
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    InputSimulate *m_inputSimulate;
#endif
    QTimer *m_trendTimer;
    QTimer *m_overloadBlinkTimer;
    QTimer *m_commandAckTimer;

    double m_rangeMinimumKPa;
    double m_rangeMaximumKPa;
    double m_latestPressureKPa;
    double m_zeroOffsetKPa;
    bool m_zeroEnabled;
    bool m_hasPressure;
    bool m_hasPendingPressure;
    bool m_overloadBlinkOn;
    bool m_measurementRunning;
    bool m_ignorePressureWhileStopped;
    bool m_firstFrameReported;
    ControlState m_controlState;
    PressureProtocol::ControlCommand m_pendingCommand;
    quint32 m_nextControlSequence;
    quint32 m_pendingControlSequence;
    int m_controlAttempts;
    QString m_pendingControlFrame;
    bool m_dataGapReported;
    bool m_protocolDataFault;
    bool m_hasProtocolSequence;
    QDateTime m_lastDataTime;
    int m_latestSourceType;
    int m_lastProtocolSourceType;
    quint32 m_lastProtocolSequence;
    quint64 m_lostProtocolFrames;
    mutable quint64 m_sampleSequence;
    PressureProtocol::Unit m_displayUnit;
};

#endif // MAINWINDOW_H
