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
    // Kept for compatibility with the production UI. The step source itself is fixed at 0/1 kPa.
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
    QTimer *m_timer;
    bool m_highPhase;
    quint32 m_sequence;
};

#endif // INPUT_SIMULATE_H
