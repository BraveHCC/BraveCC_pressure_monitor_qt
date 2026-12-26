#include "input_simulate.h"

#include "PressureProtocol.h"

#include <QTimer>
#include <QtGlobal>

namespace {
const double kRampStartRatio = 0.80;   // Start inside the rated range.
const double kRampStepRatio = 0.10;    // Increase by 10% FS per sample.
const double kRampPeakRatio = 5.00;    // Sensor burst-pressure specification: 500% FS.
const int kPeakHoldSamples = 6;        // 6 samples x 500 ms = about 3 seconds.
}

InputSimulate::InputSimulate(QObject *parent)
    : QObject(parent),
      m_timer(new QTimer(this)),
      m_currentKPa(800.0),
      m_minKPa(-100.0),
      m_maxKPa(1000.0),
      m_peakHoldSamplesRemaining(0),
      m_sequence(0)
{
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, &InputSimulate::generateOneSample);
}

bool InputSimulate::isRunning() const
{
    return m_timer->isActive();
}

void InputSimulate::setIntervalMs(int intervalMs)
{
    m_timer->setInterval(qMax(20, intervalMs));
}

void InputSimulate::setRangeKPa(double minKPa, double maxKPa)
{
    if (maxKPa <= 0.0 || maxKPa <= minKPa)
        return;

    m_minKPa = minKPa;
    m_maxKPa = maxKPa;
    resetRamp();
}

void InputSimulate::start()
{
    if (m_timer->isActive())
        return;

    // Restart the demonstration from 80% FS every time the user presses Start.
    resetRamp();
    m_sequence = 0;
    m_timer->start();
    emit runningChanged(true);
    generateOneSample();
}

void InputSimulate::stop()
{
    if (!m_timer->isActive())
        return;

    m_timer->stop();
    emit runningChanged(false);
}

void InputSimulate::toggle()
{
    if (isRunning())
        stop();
    else
        start();
}

void InputSimulate::generateOneSample()
{
    const double peakKPa = m_maxKPa * kRampPeakRatio;
    const double pressureKPa = qMin(m_currentKPa, peakKPa);
    const quint8 status = pressureKPa > m_maxKPa
                              ? PressureProtocol::StatusOverFullScale
                              : PressureProtocol::StatusNormal;
    const QString line = PressureProtocol::buildPressureFrame(pressureKPa, m_sequence, status);
    m_sequence = (m_sequence + 1U) % 1000000U;

    emit pressureGenerated(pressureKPa);
    emit lineGenerated(line);

    if (pressureKPa >= peakKPa) {
        if (m_peakHoldSamplesRemaining > 0) {
            --m_peakHoldSamplesRemaining;
        } else {
            // Repeat automatically so the complete warning sequence can be observed again.
            resetRamp();
        }
        return;
    }

    m_currentKPa = qMin(peakKPa, m_currentKPa + m_maxKPa * kRampStepRatio);
    if (m_currentKPa >= peakKPa)
        m_peakHoldSamplesRemaining = kPeakHoldSamples - 1;
}

void InputSimulate::resetRamp()
{
    m_currentKPa = qMax(m_minKPa, m_maxKPa * kRampStartRatio);
    m_peakHoldSamplesRemaining = 0;
}