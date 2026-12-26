#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "PressureProtocol.h"
#include "recording/PressureSample.h"

#include <QMainWindow>
#include <QDateTime>

class QLabel;
class QPushButton;
class QComboBox;
class QDoubleSpinBox;
class QKeyEvent;
class QTimer;
class QStackedWidget;
class PressureBarWidget;
class PressureTrendWidget;
class SerialManager;
class RecordPage;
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

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void refreshSerialPorts();
    void toggleSerialPort();
    void handleSerialLine(const QString &line);
    void handleSerialError(const QString &error);
    void handleUnitChanged(int index);
    void handleTimeWindowChanged(int index);
    void appendTrendSample();
    void clearTrend();
    void setZeroOffset();
    void cancelZeroOffset();
    void toggleMeasurement();
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    void toggleSimulation();
    void handleSimulationRunningChanged(bool running);
#endif

private:
    enum MeasurementState {
        NoData,
        NormalMeasurement,
        OverrangeWarning,
        CriticalOverrange,
        InvalidMeasurement
    };

    void buildUi();
    void processPressureLine(const QString &line, int sourceType);
    void resetProtocolTracking();
    PressureRecord::PressureSample makeCurrentRecordSample(int sourceType) const;
    void updateMeasurementButton();
    void connectSignals();
    void setupUnitCombo();
    void updatePressureDisplay();
    void updateValueLabelStyle(MeasurementState state, bool displayOverflow, double rangeRatio, const QString &text);
    void updateZeroOffsetLabel();
    void setSerialControlsEnabled(bool enabled);
    void setStatus(const QString &text);
    double correctedPressureKPa() const;
    double measurementRangeRatio(double pressureKPa) const;
    MeasurementState measurementState(double pressureKPa) const;
    bool exceedsDisplayCapacity(double displayValue) const;
    QString currentUnitText() const;

private:
    PressureBarWidget *m_barWidget;
    PressureTrendWidget *m_trendWidget;
    QLabel *m_valueLabel;
    QLabel *m_percentLabel;
    QLabel *m_statusLabel;
    QLabel *m_zeroOffsetLabel;
    QLabel *m_alarmLabel;
    QLabel *m_debugStatusLabel;
    QStackedWidget *m_pageStack;
    QPushButton *m_debugPageButton;
    QPushButton *m_displayPageButton;
    QPushButton *m_recordPageButton;
    QComboBox *m_unitCombo;
    QComboBox *m_timeWindowCombo;
    QPushButton *m_openButton;
    QPushButton *m_refreshButton;
    QPushButton *m_clearChartButton;
    QPushButton *m_measureButton;
    QPushButton *m_zeroButton;
    QPushButton *m_cancelZeroButton;
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    QPushButton *m_simulateButton;
#endif
    QComboBox *m_portCombo;
    QComboBox *m_baudCombo;
    QDoubleSpinBox *m_fullScaleSpin;
    RecordPage *m_recordPage;

    SerialManager *m_serialManager;
    PressureRecord::RecordManager *m_recordManager;
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    InputSimulate *m_inputSimulate;
#endif
    QTimer *m_trendTimer;
    QTimer *m_overloadBlinkTimer;

    double m_latestPressureKPa;
    double m_zeroOffsetKPa;
    bool m_hasPressure;
    bool m_hasPendingPressure;
    bool m_overloadBlinkOn;
    bool m_measurementRunning;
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

