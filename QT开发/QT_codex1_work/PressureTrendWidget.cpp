#include "PressureTrendWidget.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace {
const double kSampleIntervalSeconds = 0.5;
}

PressureTrendWidget::PressureTrendWidget(QWidget *parent)
    : QWidget(parent),
      m_unit(PressureProtocol::KPa),
      m_timeWindowSeconds(60),
      m_maxSamples(120)
{
    setMinimumSize(410, 330);
}

void PressureTrendWidget::appendPressureKPa(double pressureKPa)
{
    if (!qIsFinite(pressureKPa))
        return;

    m_samplesKPa.append(pressureKPa);
    while (m_samplesKPa.size() > m_maxSamples)
        m_samplesKPa.removeFirst();
    update();
}

void PressureTrendWidget::setDisplayUnit(PressureProtocol::Unit unit)
{
    m_unit = unit;
    update();
}

void PressureTrendWidget::setTimeWindowSeconds(int seconds)
{
    m_timeWindowSeconds = qMax(1, seconds);
    m_maxSamples = qMax(1, qRound(m_timeWindowSeconds / kSampleIntervalSeconds));
    while (m_samplesKPa.size() > m_maxSamples)
        m_samplesKPa.removeFirst();
    update();
}

int PressureTrendWidget::timeWindowSeconds() const
{
    return m_timeWindowSeconds;
}

void PressureTrendWidget::clear()
{
    m_samplesKPa.clear();
    update();
}

void PressureTrendWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const int left = 68;
    const int right = 14;
    const int top = 30;
    const int bottom = 44;
    const QRect plot(left, top, width() - left - right, height() - top - bottom);

    painter.setPen(QPen(QColor(226, 232, 240), 1));
    painter.setBrush(QColor(248, 250, 252));
    painter.drawRect(plot);

    painter.setFont(QFont(QStringLiteral("Microsoft YaHei"), 9));
    painter.setPen(QColor(30, 41, 59));
    painter.drawText(QRect(plot.left(), 4, plot.width(), 24), Qt::AlignCenter,
                     QStringLiteral("\u538b\u529b\u5b9e\u65f6\u66f2\u7ebf\uff080.5 \u79d2\u5237\u65b0\uff0c\u7a97\u53e3 %1 s\uff0c%2\uff09")
                         .arg(m_timeWindowSeconds)
                         .arg(PressureProtocol::unitText(m_unit)));

    if (m_samplesKPa.isEmpty()) {
        painter.setPen(QColor(100, 116, 139));
        painter.drawText(plot, Qt::AlignCenter, QStringLiteral("\u7b49\u5f85\u4e32\u53e3\u538b\u529b\u6570\u636e..."));
        return;
    }

    QVector<double> values;
    values.reserve(m_samplesKPa.size());
    double minValue = PressureProtocol::convertFromKPa(m_samplesKPa.first(), m_unit);
    double maxValue = minValue;
    for (double kpa : m_samplesKPa) {
        const double v = PressureProtocol::convertFromKPa(kpa, m_unit);
        if (!qIsFinite(v))
            continue;
        values.append(v);
        minValue = qMin(minValue, v);
        maxValue = qMax(maxValue, v);
    }

    if (values.isEmpty()) {
        painter.setPen(QColor(220, 38, 38));
        painter.drawText(plot, Qt::AlignCenter, QStringLiteral("\u6570\u636e\u5f02\u5e38"));
        return;
    }

    if (qFuzzyCompare(minValue, maxValue)) {
        const double pad = qMax(0.0001, qAbs(maxValue) * 0.1);
        minValue -= pad;
        maxValue += pad;
    } else {
        const double pad = (maxValue - minValue) * 0.12;
        minValue -= pad;
        maxValue += pad;
    }

    painter.setFont(QFont(QStringLiteral("Consolas"), 8));
    for (int i = 0; i <= 4; ++i) {
        const int y = plot.bottom() - qRound(plot.height() * i / 4.0);
        const double v = minValue + (maxValue - minValue) * i / 4.0;
        painter.setPen(QPen(QColor(226, 232, 240), 1));
        painter.drawLine(plot.left(), y, plot.right(), y);
        painter.setPen(QColor(71, 85, 105));
        painter.drawText(QRect(0, y - 10, left - 8, 20),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(v, 'f', 4));
    }

    for (int i = 0; i <= 5; ++i) {
        const int x = plot.left() + qRound(plot.width() * i / 5.0);
        painter.setPen(QPen(QColor(241, 245, 249), 1));
        painter.drawLine(x, plot.top(), x, plot.bottom());

        const int secondsFromLeft = qRound(m_timeWindowSeconds * i / 5.0);
        painter.setPen(QColor(100, 116, 139));
        painter.drawText(QRect(x - 24, plot.bottom() + 2, 48, 16),
                         Qt::AlignCenter,
                         i == 5
                             ? QStringLiteral("%1 s").arg(secondsFromLeft)
                             : QString::number(secondsFromLeft));
    }

    QPainterPath path;
    for (int i = 0; i < values.size(); ++i) {
        // Use the selected time-window capacity as the fixed horizontal scale.
        // Until the window is full, samples remain on the left and advance right.
        const double xRatio = m_maxSamples <= 1
            ? 0.0
            : static_cast<double>(i) / (m_maxSamples - 1);
        const double yRatio = (values.at(i) - minValue) / (maxValue - minValue);
        const QPointF point(plot.left() + plot.width() * xRatio,
                            plot.bottom() - plot.height() * yRatio);
        if (i == 0)
            path.moveTo(point);
        else
            path.lineTo(point);
    }

    painter.setPen(QPen(QColor(37, 99, 235), 2.5));
    painter.drawPath(path);

    const double latest = values.last();
    const double historySeconds = qMin(static_cast<double>(m_timeWindowSeconds), values.size() * kSampleIntervalSeconds);
    painter.setPen(QColor(15, 23, 42));
    painter.setFont(QFont(QStringLiteral("Microsoft YaHei"), 8, QFont::Bold));
    painter.drawText(QRect(plot.left(), plot.bottom() + 19, plot.width(), 22),
                     Qt::AlignCenter,
                     QStringLiteral("\u6700\u8fd1\u503c\uff1a") + QString::number(latest, 'f', 4)
                         + QStringLiteral(" ") + PressureProtocol::unitText(m_unit)
                         + QStringLiteral("    \u5df2\u7ed8\u5236\uff1a") + QString::number(historySeconds, 'f', 1)
                         + QStringLiteral(" / %1 s").arg(m_timeWindowSeconds));
}
