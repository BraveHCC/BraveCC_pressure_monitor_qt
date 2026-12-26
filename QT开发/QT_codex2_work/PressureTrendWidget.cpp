#include "PressureTrendWidget.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace {
const double kSampleIntervalSeconds = 0.5;

// Round an automatically calculated outer limit upward to a stable,
// instrument-friendly number. For example: 50 -> 60, 500 -> 600,
// 1000 -> 1200. This leaves visible headroom above the latest peak.
double niceScaleCeiling(double value)
{
    if (!qIsFinite(value) || value <= 0.0)
        return 0.0;

    const double exponent = qFloor(qLn(value) / qLn(10.0));
    const double base = qPow(10.0, exponent);
    const double normalized = value / base;
    const double steps[] = {1.0, 1.2, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0};
    for (double step : steps) {
        if (normalized <= step + 1e-12)
            return step * base;
    }
    return 10.0 * base;
}
}

PressureTrendWidget::PressureTrendWidget(QWidget *parent)
    : QWidget(parent),
      m_unit(PressureProtocol::KPa),
      m_timeWindowSeconds(60),
      m_maxSamples(120),
      m_axisMinimum(-1.0),
      m_axisMaximum(1.0)
{
    setMinimumSize(650, 420);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PressureTrendWidget::appendPressureKPa(double pressureKPa)
{
    if (!qIsFinite(pressureKPa))
        return;

    m_samplesKPa.append(pressureKPa);
    while (m_samplesKPa.size() > m_maxSamples)
        m_samplesKPa.removeFirst();
    updateAxisRange();
    update();
}

void PressureTrendWidget::setDisplayUnit(PressureProtocol::Unit unit)
{
    m_unit = unit;
    updateAxisRange();
    update();
}

void PressureTrendWidget::setTimeWindowSeconds(int seconds)
{
    m_timeWindowSeconds = qMax(1, seconds);
    m_maxSamples = qMax(1, qRound(m_timeWindowSeconds / kSampleIntervalSeconds));
    while (m_samplesKPa.size() > m_maxSamples)
        m_samplesKPa.removeFirst();
    updateAxisRange();
    update();
}

int PressureTrendWidget::timeWindowSeconds() const
{
    return m_timeWindowSeconds;
}

double PressureTrendWidget::axisMinimum() const
{
    return m_axisMinimum;
}

double PressureTrendWidget::axisMaximum() const
{
    return m_axisMaximum;
}

void PressureTrendWidget::clear()
{
    m_samplesKPa.clear();
    updateAxisRange();
    update();
}

void PressureTrendWidget::updateAxisRange()
{
    if (m_samplesKPa.isEmpty()) {
        const double oneKPa = qAbs(PressureProtocol::convertFromKPa(1.0, m_unit));
        const double fallback = qMax(oneKPa, 1e-6);
        m_axisMinimum = -fallback;
        m_axisMaximum = fallback;
        return;
    }

    double dataMinimum = 0.0;
    double dataMaximum = 0.0;
    bool hasFiniteValue = false;
    for (double pressureKPa : m_samplesKPa) {
        const double value = PressureProtocol::convertFromKPa(pressureKPa, m_unit);
        if (!qIsFinite(value))
            continue;
        if (!hasFiniteValue) {
            dataMinimum = value;
            dataMaximum = value;
            hasFiniteValue = true;
        } else {
            dataMinimum = qMin(dataMinimum, value);
            dataMaximum = qMax(dataMaximum, value);
        }
    }

    if (!hasFiniteValue) {
        const double oneKPa = qAbs(PressureProtocol::convertFromKPa(1.0, m_unit));
        const double fallback = qMax(oneKPa, 1e-6);
        m_axisMinimum = -fallback;
        m_axisMaximum = fallback;
        return;
    }

    // Always include the physical zero baseline. The previous min/max-only
    // scaling followed a rising signal upward, so the curve stayed visually
    // tall instead of being compressed as pressure increased.
    m_axisMinimum = dataMinimum < 0.0
        ? -niceScaleCeiling(qAbs(dataMinimum) * 1.10)
        : 0.0;
    m_axisMaximum = dataMaximum > 0.0
        ? niceScaleCeiling(dataMaximum * 1.10)
        : 0.0;

    if (qFuzzyCompare(m_axisMinimum, m_axisMaximum)) {
        const double oneKPa = qAbs(PressureProtocol::convertFromKPa(1.0, m_unit));
        const double fallback = qMax(oneKPa, 1e-6);
        m_axisMinimum = -fallback;
        m_axisMaximum = fallback;
    }
}

void PressureTrendWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const int left = 16;
    const int right = 16;
    const int top = 14;
    const int bottom = 60;
    const QRect plot(left, top, width() - left - right, height() - top - bottom);

    painter.setPen(QPen(QColor(148, 163, 184), 2));
    painter.setBrush(QColor(248, 250, 252));
    painter.drawRoundedRect(plot, 6, 6);

    if (m_samplesKPa.isEmpty()) {
        painter.setPen(QColor(100, 116, 139));
        QFont waitingFont(QStringLiteral("文泉驿正黑"));
        waitingFont.setPixelSize(20);
        waitingFont.setBold(true);
        painter.setFont(waitingFont);
        painter.drawText(plot, Qt::AlignCenter, QStringLiteral("等待串口压力数据..."));
        return;
    }

    QVector<double> values;
    values.reserve(m_samplesKPa.size());
    for (double kpa : m_samplesKPa) {
        const double value = PressureProtocol::convertFromKPa(kpa, m_unit);
        if (qIsFinite(value))
            values.append(value);
    }

    if (values.isEmpty()) {
        painter.setPen(QColor(220, 38, 38));
        QFont invalidFont(QStringLiteral("文泉驿正黑"));
        invalidFont.setPixelSize(20);
        invalidFont.setBold(true);
        painter.setFont(invalidFont);
        painter.drawText(plot, Qt::AlignCenter, QStringLiteral("数据异常"));
        return;
    }

    const double minValue = m_axisMinimum;
    const double maxValue = m_axisMaximum;

    QFont axisFont(QStringLiteral("Piboto Condensed"));
    axisFont.setPixelSize(15);
    axisFont.setBold(true);
    painter.setFont(axisFont);

    // Y-axis values are deliberately drawn inside the plot so the full page is
    // available to the pressure curve on the 1024x600 product display.
    for (int i = 0; i <= 4; ++i) {
        const int y = plot.bottom() - qRound(plot.height() * i / 4.0);
        const double value = minValue + (maxValue - minValue) * i / 4.0;
        painter.setPen(QPen(QColor(203, 213, 225), 1));
        painter.drawLine(plot.left(), y, plot.right(), y);

        const QString label = PressureProtocol::formatUnitValue(value, m_unit);
        const QFontMetrics metrics(axisFont);
        QRect labelRect(plot.left() + 7, y - 12, metrics.horizontalAdvance(label) + 14, 24);
        labelRect.moveTop(qBound(plot.top() + 2, labelRect.top(), plot.bottom() - labelRect.height()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(248, 250, 252, 220));
        painter.drawRoundedRect(labelRect, 4, 4);
        painter.setPen(QColor(30, 41, 59));
        painter.drawText(labelRect, Qt::AlignCenter, label);
    }

    QFont timeFont(QStringLiteral("Piboto Condensed"));
    timeFont.setPixelSize(14);
    timeFont.setBold(true);
    painter.setFont(timeFont);
    for (int i = 0; i <= 5; ++i) {
        const int x = plot.left() + qRound(plot.width() * i / 5.0);
        painter.setPen(QPen(QColor(226, 232, 240), 1));
        painter.drawLine(x, plot.top(), x, plot.bottom());

        const int secondsFromLeft = qRound(m_timeWindowSeconds * i / 5.0);
        painter.setPen(QColor(51, 65, 85));
        painter.drawText(QRect(x - 42, plot.bottom() + 5, 84, 24),
                         Qt::AlignCenter,
                         QStringLiteral("%1 s").arg(secondsFromLeft));
    }

    QPainterPath curvePath;
    for (int i = 0; i < values.size(); ++i) {
        const double xRatio = m_maxSamples <= 1
            ? 0.0
            : static_cast<double>(i) / (m_maxSamples - 1);
        const double yRatio = (values.at(i) - minValue) / (maxValue - minValue);
        const QPointF point(plot.left() + plot.width() * xRatio,
                            plot.bottom() - plot.height() * yRatio);
        if (i == 0)
            curvePath.moveTo(point);
        else
            curvePath.lineTo(point);
    }

    painter.setPen(QPen(QColor(37, 99, 235), 3.0));
    painter.drawPath(curvePath);

    const double historySeconds = qMin(static_cast<double>(m_timeWindowSeconds),
                                       values.size() * kSampleIntervalSeconds);
    QFont summaryFont(QStringLiteral("文泉驿正黑"));
    summaryFont.setPixelSize(17);
    summaryFont.setBold(true);
    painter.setFont(summaryFont);
    painter.setPen(QColor(15, 23, 42));
    painter.drawText(QRect(plot.left(), plot.bottom() + 31, plot.width(), 26),
                     Qt::AlignCenter,
                     QStringLiteral("最近值：") + PressureProtocol::formatFromKPa(m_samplesKPa.last(), m_unit)
                         + QStringLiteral(" ") + PressureProtocol::unitText(m_unit)
                         + QStringLiteral("    已绘制：") + QString::number(historySeconds, 'f', 1)
                         + QStringLiteral(" / %1 s").arg(m_timeWindowSeconds));
}
