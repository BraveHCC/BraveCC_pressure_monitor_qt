#ifndef INPUT_SIMULATE_H
#define INPUT_SIMULATE_H

#include <QObject>
#include <QtGlobal>

class QTimer;

class InputSimulate : public QObject
{
    Q_OBJECT

public:
    explicit InputSimulate(QObject *parent = nullptr);

    bool isRunning() const;
    void setIntervalMs(int intervalMs);
    // minKPa is the sensor lower limit; maxKPa is the rated positive full scale (100% FS).
    void setRangeKPa(double minKPa, double maxKPa);

public slots:
    void start();
    void stop();
    void toggle();

signals:
    // Simulates one complete STM32 protocol frame with sequence, status and CRC16.
    void lineGenerated(const QString &line);
    void pressureGenerated(double pressureKPa);
    void runningChanged(bool running);

private slots:
    void generateOneSample();

private:
    void resetRamp();

    QTimer *m_timer;
    double m_currentKPa;
    double m_minKPa;
    double m_maxKPa;
    int m_peakHoldSamplesRemaining;
    quint32 m_sequence;
};

#endif // INPUT_SIMULATE_H