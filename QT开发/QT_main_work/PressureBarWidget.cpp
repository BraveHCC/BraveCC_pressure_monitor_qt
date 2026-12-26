#include "PressureBarWidget.h"

#include <QFont>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QSizePolicy>
#include <QtMath>

PressureBarWidget::PressureBarWidget(QWidget *parent)
    : QWidget(parent),
      m_pressureKPa(0.0),
      m_minimumKPa(0.0),
      m_maximumKPa(600.0),
      m_displayedPercent(0.0),
      m_alertLevel(NormalAlert),
      m_blinkOn(true)
{
    setMinimumSize(560, 54);
    setFixedHeight(54);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void PressureBarWidget::setPressure(double pressureKPa,
                                    double minimumKPa,
                                    double maximumKPa)
{
    m_pressureKPa = qIsFinite(pressureKPa) ? pressureKPa : 0.0;
    if (qIsFinite(minimumKPa) && minimumKPa >= 0.0)
        m_minimumKPa = minimumKPa;
    if (qIsFinite(maximumKPa) && maximumKPa > m_minimumKPa)
        m_maximumKPa = maximumKPa;

    const double spanKPa = m_maximumKPa - m_minimumKPa;
    const double ratio = spanKPa > 0.0
                             ? (m_pressureKPa - m_minimumKPa) / spanKPa
                             : 0.0;
    m_displayedPercent = qBound(0.0, ratio * 100.0, 100.0);
    update();
}

void PressureBarWidget::setAlertLevel(AlertLevel level)
{
    if (m_alertLevel == level)
        return;
    m_alertLevel = level;
    update();
}

void PressureBarWidget::setBlinkOn(bool blinkOn)
{
    if (m_blinkOn == blinkOn)
        return;
    m_blinkOn = blinkOn;
    update();
}

double PressureBarWidget::displayedPercent() const
{
    return m_displayedPercent;
}

void PressureBarWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const int sideMargin = 18;
    const int labelHeight = 20;
    const int barTop = 23;
    const int barHeight = 26; // Half of the previous approximately 50 px track.
    const QRectF outerBar(sideMargin, barTop, width() - sideMargin * 2, barHeight);
    const QRectF innerBar = outerBar.adjusted(3, 3, -3, -3);

    QColor borderColor(71, 85, 105);
    if (m_alertLevel == WarningAlert)
        borderColor = QColor(217, 119, 6);
    else if (m_alertLevel == CriticalAlert || m_alertLevel == InvalidAlert)
        borderColor = QColor(185, 28, 28);

    painter.setPen(QPen(borderColor, m_alertLevel == NormalAlert ? 2 : 3));
    painter.setBrush(QColor(220, 252, 231));
    painter.drawRoundedRect(outerBar, 8, 8);

    const qreal fillLength = innerBar.width() * m_displayedPercent / 100.0;
    QPainterPath clipPath;
    clipPath.addRoundedRect(innerBar, 6, 6);
    painter.save();
    painter.setClipPath(clipPath);

    QLinearGradient fillGradient(innerBar.left(), innerBar.top(), innerBar.right(), innerBar.top());
    if (m_alertLevel == CriticalAlert || m_alertLevel == InvalidAlert) {
        fillGradient.setColorAt(0.0, QColor(248, 113, 113));
        fillGradient.setColorAt(1.0, QColor(127, 29, 29));
    } else if (m_alertLevel == WarningAlert) {
        fillGradient.setColorAt(0.0, QColor(251, 146, 60));
        fillGradient.setColorAt(1.0, QColor(185, 28, 28));
    } else {
        fillGradient.setColorAt(0.0, QColor(74, 222, 128));
        fillGradient.setColorAt(1.0, QColor(22, 163, 74));
    }

    if (fillLength > 0.0 && !(m_alertLevel == CriticalAlert && !m_blinkOn))
        painter.fillRect(QRectF(innerBar.left(), innerBar.top(), fillLength, innerBar.height()),
                         fillGradient);
    painter.restore();

    // Ten-percent divisions; every twenty percent is longer and labelled.
    for (int percent = 0; percent <= 100; percent += 10) {
        const bool major = (percent % 20) == 0;
        const int tickLength = major ? 11 : 6;
        const qreal x = innerBar.left() + innerBar.width() * percent / 100.0;
        painter.setPen(QPen(major ? QColor(30, 41, 59) : QColor(100, 116, 139),
                            major ? 2 : 1));
        painter.drawLine(QPointF(x, innerBar.bottom() - tickLength),
                         QPointF(x, innerBar.bottom()));
    }

    QFont percentageFont(QStringLiteral("Piboto"));
    percentageFont.setPixelSize(14);
    percentageFont.setBold(true);
    painter.setFont(percentageFont);
    painter.setPen(QColor(15, 23, 42));
    const QFontMetrics metrics(percentageFont);

    for (int percent = 0; percent <= 100; percent += 20) {
        const qreal x = innerBar.left() + innerBar.width() * percent / 100.0;
        const QString text = QString::number(percent) + QStringLiteral("%");
        const int textWidth = qMax(36, metrics.horizontalAdvance(text) + 8);
        int left = qRound(x) - textWidth / 2;
        left = qBound(0, left, width() - textWidth);
        painter.drawText(QRect(left, 0, textWidth, labelHeight), Qt::AlignCenter, text);
    }
}