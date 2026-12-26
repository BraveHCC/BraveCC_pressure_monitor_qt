#include "input_simulate.h"

#include "PressureProtocol.h"

#include <QTimer>
#include <QtGlobal>

namespace {
const int kHalfPeriodMs = 500;
const double kLowLevelKPa = 0.0;
const double kHighLevelKPa = 1.0;
}

InputSimulate::InputSimulate(QObject *parent)
    : QObject(parent),
      m_timer(new QTimer(this)),
      m_highPhase(false),
      m_sequence(0)
{
    // 0 kPa for 0.5 s and 1 kPa for 0.5 s: one complete period is 1 second.
    m_timer->setInterval(kHalfPeriodMs);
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
    Q_UNUSED(minKPa)
    Q_UNUSED(maxKPa)
    // The debug source intentionally remains a fixed 0/1 kPa step signal.
}

void InputSimulate::start()
{
    if (m_timer->isActive())
        return;

    m_highPhase = false;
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
    const double pressureKPa = m_highPhase ? kHighLevelKPa : kLowLevelKPa;
    const QString line = PressureProtocol::buildPressureFrame(
        pressureKPa, m_sequence, PressureProtocol::StatusNormal);
    m_sequence = (m_sequence + 1U) % 1000000U;

    emit pressureGenerated(pressureKPa);
    emit lineGenerated(line);
    m_highPhase = !m_highPhase;
}
