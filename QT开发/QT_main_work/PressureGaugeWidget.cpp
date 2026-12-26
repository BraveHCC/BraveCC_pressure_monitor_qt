#include "PressureGaugeWidget.h"

#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QtMath>

namespace {
QColor blendColor(const QColor &from, const QColor &to, double ratio)
{
    const double bounded = qBound(0.0, ratio, 1.0);
    return QColor(qRound(from.red() + (to.red() - from.red()) * bounded),
                  qRound(from.green() + (to.green() - from.green()) * bounded),
                  qRound(from.blue() + (to.blue() - from.blue()) * bounded));
}

QPointF pointOnDial(const QPointF &center, double radius, double degrees)
{
    const double radians = qDegreesToRadians(degrees);
    return QPointF(center.x() + qCos(radians) * radius,
                   center.y() - qSin(radians) * radius);
}

QRectF dialRect(const QPointF &center, double radius)
{
    return QRectF(center.x() - radius,
                  center.y() - radius,
                  radius * 2.0,
                  radius * 2.0);
}

void drawProgressArc(QPainter &painter,
                     const QRectF &rect,
                     double startPercent,
                     double endPercent,
                     const QColor &color,
                     double width)
{
    const double boundedStart = qBound(0.0, startPercent, 100.0);
    const double boundedEnd = qBound(boundedStart, endPercent, 100.0);
    if (boundedEnd <= boundedStart)
        return;

    const double startAngle = 180.0 - boundedEnd * 1.8;
    const double spanAngle = (boundedEnd - boundedStart) * 1.8;
    painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
    painter.drawArc(rect, qRound(startAngle * 16.0), qRound(spanAngle * 16.0));
}
}

PressureGaugeWidget::PressureGaugeWidget(QWidget *parent)
    : QWidget(parent),
      m_percent(0.0),
      m_alertLevel(NormalAlert),
      m_blinkOn(false)
{
    setMinimumSize(340, 175);
    setMaximumHeight(210);
}

void PressureGaugeWidget::setPercent(double percent)
{
    const double bounded = qIsFinite(percent) ? qMax(0.0, percent) : 0.0;
    if (qFuzzyCompare(m_percent + 1.0, bounded + 1.0))
        return;
    m_percent = bounded;
    update();
}

void PressureGaugeWidget::setAlertLevel(AlertLevel level)
{
    if (m_alertLevel == level)
        return;
    m_alertLevel = level;
    update();
}

void PressureGaugeWidget::setBlinkOn(bool on)
{
    if (m_blinkOn == on)
        return;
    m_blinkOn = on;
    update();
}

QColor PressureGaugeWidget::activeColor() const
{
    if (m_alertLevel == InvalidAlert)
        return QColor(220, 38, 38);

    if (m_alertLevel == CriticalAlert)
        return m_blinkOn ? QColor(69, 10, 10) : QColor(185, 28, 28);

    if (m_alertLevel == WarningAlert) {
        const double overloadRatio = (m_percent - 100.0) / 100.0;
        return blendColor(QColor(239, 68, 68), QColor(127, 29, 29), overloadRatio);
    }

    if (m_percent >= 90.0)
        return QColor(234, 88, 12);
    if (m_percent >= 70.0)
        return QColor(245, 158, 11);
    return QColor(22, 163, 74);
}

void PressureGaugeWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const QPointF center(width() / 2.0, height() - 18.0);
    const double outerRadius = qMin((width() - 62.0) / 2.0, center.y() - 28.0);
    const double innerRadius = outerRadius - 27.0;
    if (innerRadius <= 45.0)
        return;

    const QRectF outerRect = dialRect(center, outerRadius);
    const QRectF innerRect = dialRect(center, innerRadius);
    const double innerPercent = qBound(0.0, m_percent, 100.0);
    const double overloadPercent = qBound(0.0, m_percent - 100.0, 100.0);
    const double innerDegrees = innerPercent * 1.8;
    const QColor overloadColor = activeColor();

    // The fan-shaped fill belongs to the normal 0-100% range. Above full scale
    // it remains full while the separate outer overload ring starts advancing.
    if (innerDegrees > 0.0) {
        QColor sectorColor;
        if (m_percent > 100.0)
            sectorColor = overloadColor;
        else if (innerPercent >= 90.0)
            sectorColor = QColor(234, 88, 12);
        else if (innerPercent >= 70.0)
            sectorColor = QColor(245, 158, 11);
        else
            sectorColor = QColor(22, 163, 74);

        QPainterPath sector;
        sector.moveTo(center);
        sector.lineTo(pointOnDial(center, innerRadius - 8.0, 180.0));
        sector.arcTo(innerRect.adjusted(8.0, 8.0, -8.0, -8.0),
                     180.0,
                     -innerDegrees);
        sector.closeSubpath();
        sectorColor.setAlpha(m_alertLevel == CriticalAlert && m_blinkOn ? 90 : 35);
        painter.fillPath(sector, sectorColor);
    }

    // Outer ring: 100-200% FS overload range.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(254, 226, 226), 14.0, Qt::SolidLine, Qt::FlatCap));
    painter.drawArc(outerRect, 0, 180 * 16);

    if (overloadPercent > 0.0) {
        drawProgressArc(painter,
                        outerRect,
                        0.0,
                        overloadPercent,
                        overloadColor,
                        10.0);
    }

    // Inner ring: 0-100% FS normal measuring range.
    painter.setPen(QPen(QColor(226, 232, 240), 18.0, Qt::SolidLine, Qt::FlatCap));
    painter.drawArc(innerRect, 0, 180 * 16);

    painter.setPen(QPen(QColor(134, 239, 172), 10.0, Qt::SolidLine, Qt::FlatCap));
    painter.drawArc(innerRect, 54 * 16, 126 * 16);       // 0-70% FS
    painter.setPen(QPen(QColor(253, 224, 71), 10.0, Qt::SolidLine, Qt::FlatCap));
    painter.drawArc(innerRect, 18 * 16, 36 * 16);        // 70-90% FS
    painter.setPen(QPen(QColor(251, 146, 60), 10.0, Qt::SolidLine, Qt::FlatCap));
    painter.drawArc(innerRect, 0, 18 * 16);              // 90-100% FS

    drawProgressArc(painter, innerRect, 0.0, qMin(innerPercent, 70.0),
                    QColor(22, 163, 74), 7.0);
    drawProgressArc(painter, innerRect, 70.0, qMin(innerPercent, 90.0),
                    QColor(245, 158, 11), 7.0);
    drawProgressArc(painter, innerRect, 90.0, innerPercent,
                    QColor(234, 88, 12), 7.0);

    // Inner one-percent ticks. Every 10% is longer; every 5% is medium.
    for (int percent = 0; percent <= 100; ++percent) {
        const double angle = 180.0 - percent * 1.8;
        const bool major = percent % 10 == 0;
        const bool medium = !major && percent % 5 == 0;
        const double outerTickRadius = innerRadius + 9.0;
        const double tickLength = major ? 14.0 : (medium ? 9.0 : 5.0);
        const QPointF outerPoint = pointOnDial(center, outerTickRadius, angle);
        const QPointF innerPoint = pointOnDial(center, outerTickRadius - tickLength, angle);
        painter.setPen(QPen(major ? QColor(30, 41, 59) : QColor(100, 116, 139),
                            major ? 1.8 : 0.9,
                            Qt::SolidLine,
                            Qt::RoundCap));
        painter.drawLine(innerPoint, outerPoint);
    }

    // Sparse outer overload ticks: every 10%, with 100/150/200 emphasized.
    for (int overload = 0; overload <= 100; overload += 10) {
        const double angle = 180.0 - overload * 1.8;
        const bool major = overload % 50 == 0;
        const double startRadius = outerRadius + 8.0;
        const double tickLength = major ? 9.0 : 5.0;
        painter.setPen(QPen(major ? QColor(127, 29, 29) : QColor(248, 113, 113),
                            major ? 1.7 : 1.0,
                            Qt::SolidLine,
                            Qt::RoundCap));
        painter.drawLine(pointOnDial(center, startRadius, angle),
                         pointOnDial(center, startRadius + tickLength, angle));
    }

    // Pointer indicates 0-100%. It stays at 100% while the outer ring displays
    // the amount of overload between 100% and 200% FS.
    const double pointerAngle = 180.0 - innerDegrees;
    const QPointF pointerTip = pointOnDial(center, innerRadius - 27.0, pointerAngle);
    const QPointF leftWing = pointOnDial(center, 8.0, pointerAngle + 92.0);
    const QPointF rightWing = pointOnDial(center, 8.0, pointerAngle - 92.0);
    QPainterPath pointer;
    pointer.moveTo(pointerTip);
    pointer.lineTo(leftWing);
    pointer.lineTo(rightWing);
    pointer.closeSubpath();
    painter.setPen(QPen(QColor(51, 65, 85), 1.0));
    painter.setBrush(m_percent > 100.0 ? overloadColor : activeColor());
    painter.drawPath(pointer);
    painter.setBrush(QColor(30, 41, 59));
    painter.drawEllipse(center, 8.0, 8.0);
    painter.setBrush(QColor(248, 250, 252));
    painter.drawEllipse(center, 3.0, 3.0);

    // Inner scale labels requested for normal operation.
    QFont innerFont(QStringLiteral("文泉驿正黑"), 10, QFont::Bold);
    painter.setFont(innerFont);
    const QFontMetrics innerMetrics(innerFont);
    for (int percent = 10; percent <= 90; percent += 20) {
        const double angle = 180.0 - percent * 1.8;
        const QPointF labelCenter = pointOnDial(center, innerRadius - 26.0, angle);
        const QString label = QString::number(percent) + QStringLiteral("%");
        const int labelWidth = qMax(28, innerMetrics.horizontalAdvance(label) + 6);
        const QRectF labelRect(labelCenter.x() - labelWidth / 2.0,
                               labelCenter.y() - innerMetrics.height() / 2.0,
                               labelWidth,
                               innerMetrics.height() + 2.0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(248, 250, 252, 220));
        painter.drawRoundedRect(labelRect, 3.0, 3.0);
        painter.setPen(QColor(15, 23, 42));
        painter.drawText(labelRect, Qt::AlignCenter, label);
    }

    // Only three labels are used on the overload ring to keep the compact
    // 1024x600 interface readable.
    QFont overloadFont(QStringLiteral("文泉驿正黑"), 8, QFont::Bold);
    painter.setFont(overloadFont);
    const QFontMetrics overloadMetrics(overloadFont);
    const int overloadLabels[] = {100, 150, 200};
    for (int value : overloadLabels) {
        const double ringPercent = value - 100.0;
        const double angle = 180.0 - ringPercent * 1.8;
        QPointF labelCenter = pointOnDial(center, outerRadius + 18.0, angle);
        if (value == 100 || value == 200)
            labelCenter.setY(labelCenter.y() - 13.0);
        const QString label = QString::number(value) + QStringLiteral("%");
        const int labelWidth = qMax(32, overloadMetrics.horizontalAdvance(label) + 6);
        const QRectF labelRect(labelCenter.x() - labelWidth / 2.0,
                               labelCenter.y() - overloadMetrics.height() / 2.0,
                               labelWidth,
                               overloadMetrics.height() + 2.0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 247, 247, 225));
        painter.drawRoundedRect(labelRect, 3.0, 3.0);
        painter.setPen(QColor(127, 29, 29));
        painter.drawText(labelRect, Qt::AlignCenter, label);
    }

    painter.setFont(QFont(QStringLiteral("文泉驿正黑"), 9, QFont::Bold));
    painter.setPen(m_percent > 100.0 ? overloadColor : QColor(51, 65, 85));
    painter.drawText(QRectF(center.x() - 80.0, center.y() - 43.0, 160.0, 22.0),
                     Qt::AlignCenter,
                     QStringLiteral("FS"));
}