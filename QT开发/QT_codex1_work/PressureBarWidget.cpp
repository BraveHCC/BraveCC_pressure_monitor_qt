#include "PressureBarWidget.h"

#include <QFont>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QPainter>
#include <QtMath>

PressureBarWidget::PressureBarWidget(QWidget *parent)
    : QWidget(parent),
      m_percent(0.0),
      m_alertLevel(NormalAlert)
{
    setMinimumSize(105, 360);
}

void PressureBarWidget::setPercent(double percent)
{
    m_percent = qBound(0.0, percent, 100.0);
    update();
}

void PressureBarWidget::setAlertLevel(AlertLevel level)
{
    if (m_alertLevel == level)
        return;
    m_alertLevel = level;
    update();
}

void PressureBarWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    // Scale labels now live inside the bar, so almost the full widget width is available.
    const QRect barRect(7, 14, width() - 14, height() - 30);
    const QRect outer = barRect.adjusted(0, 0, -1, -1);

    QColor borderColor(60, 72, 88);
    if (m_alertLevel == WarningAlert)
        borderColor = QColor(217, 119, 6);
    else if (m_alertLevel == CriticalAlert || m_alertLevel == InvalidAlert)
        borderColor = QColor(220, 38, 38);

    painter.setPen(QPen(borderColor, m_alertLevel == NormalAlert ? 2 : 3));
    painter.setBrush(QColor(235, 241, 247));
    painter.drawRoundedRect(outer, 8, 8);

    const double fillRatio = m_percent / 100.0;
    const int fillHeight = qRound(outer.height() * fillRatio);
    QRect fillRect(outer.left() + 4,
                   outer.bottom() - fillHeight + 1,
                   outer.width() - 7,
                   qMax(0, fillHeight - 4));

    if (fillRect.height() > 0) {
        QLinearGradient gradient(fillRect.topLeft(), fillRect.bottomLeft());
        if (m_alertLevel == CriticalAlert || m_alertLevel == InvalidAlert) {
            gradient.setColorAt(0.0, QColor(220, 38, 38));
            gradient.setColorAt(1.0, QColor(248, 113, 113));
        } else if (m_alertLevel == WarningAlert) {
            gradient.setColorAt(0.0, QColor(245, 158, 11));
            gradient.setColorAt(1.0, QColor(251, 191, 36));
        } else {
            gradient.setColorAt(0.0, QColor(239, 68, 68));
            gradient.setColorAt(0.45, QColor(245, 158, 11));
            gradient.setColorAt(1.0, QColor(34, 197, 94));
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawRoundedRect(fillRect, 6, 6);
    }

    // Draw one minor division for every 1% FS. Multiples of 10% use longer,
    // heavier lines and carry a bold label inside the bar.
    const int tickLeft = outer.left() + 4;
    for (int percent = 0; percent <= 100; ++percent) {
        const int y = outer.bottom() - qRound(outer.height() * percent / 100.0);
        const bool majorTick = (percent % 10) == 0;
        const int tickLength = majorTick ? 24 : 8;
        const QColor tickColor = majorTick ? QColor(30, 41, 59) : QColor(100, 116, 139);
        painter.setPen(QPen(tickColor, majorTick ? 2 : 1));
        painter.drawLine(tickLeft, y, tickLeft + tickLength, y);
    }

    const QFont scaleFont(QStringLiteral("Microsoft YaHei"), 9, QFont::Bold);
    painter.setFont(scaleFont);
    const QFontMetrics metrics(scaleFont);
    const int labelHeight = qMax(17, metrics.height());
    const int labelLeft = tickLeft + 29;
    const int labelWidth = outer.right() - labelLeft - 4;

    for (int percent = 0; percent <= 100; percent += 10) {
        const int y = outer.bottom() - qRound(outer.height() * percent / 100.0);
        const int top = qBound(outer.top() + 2, y - labelHeight / 2,
                               outer.bottom() - labelHeight - 1);
        const QRect textRect(labelLeft, top, labelWidth, labelHeight);
        const QString text = QString::number(percent) + QStringLiteral("%");

        // A subtle light backing keeps the bold scale readable over every fill color.
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 190));
        painter.drawRoundedRect(textRect.adjusted(-2, 0, 2, 0), 3, 3);
        painter.setPen(QColor(15, 23, 42));
        painter.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, text);
    }
}