#include "BootSplashWidget.h"

#include <QColor>
#include <QFont>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QtMath>

#include <cmath>

namespace {
const int kDesignWidth = 1024;
const int kDesignHeight = 600;

QColor colorWithAlpha(const QColor &color, int alpha)
{
    QColor result(color);
    result.setAlpha(alpha);
    return result;
}

QPixmap centerCroppedPixmap(const QPixmap &source, const QSize &targetSize)
{
    if (source.isNull() || targetSize.isEmpty())
        return QPixmap();

    const QPixmap scaled = source.scaled(targetSize,
                                         Qt::KeepAspectRatioByExpanding,
                                         Qt::SmoothTransformation);
    const int x = qMax(0, (scaled.width() - targetSize.width()) / 2);
    const int y = qMax(0, (scaled.height() - targetSize.height()) / 2);
    return scaled.copy(x, y, targetSize.width(), targetSize.height());
}

void drawSplashPhoto(QPainter &painter, const QRectF &rect, const QPixmap &source)
{
    const QRectF shadowRect = rect.translated(0.0, 4.0);
    QPainterPath shadowPath;
    shadowPath.addRoundedRect(shadowRect, 10.0, 10.0);
    painter.fillPath(shadowPath, colorWithAlpha(QColor(15, 23, 42), 38));

    QPainterPath clipPath;
    clipPath.addRoundedRect(rect, 9.0, 9.0);

    painter.save();
    painter.setClipPath(clipPath);
    const QPixmap cropped = centerCroppedPixmap(source, rect.size().toSize());
    if (!cropped.isNull())
        painter.drawPixmap(rect.toRect(), cropped);
    else
        painter.fillRect(rect, QColor(30, 58, 92));

    QLinearGradient glass(rect.topLeft(), rect.bottomLeft());
    glass.setColorAt(0.0, colorWithAlpha(Qt::white, 24));
    glass.setColorAt(0.45, colorWithAlpha(Qt::white, 0));
    glass.setColorAt(1.0, colorWithAlpha(QColor(3, 12, 30), 36));
    painter.fillRect(rect, glass);
    painter.restore();

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(colorWithAlpha(QColor(148, 163, 184), 225), 1.4));
    painter.drawPath(clipPath);
}
}

BootSplashWidget::BootSplashWidget(QWidget *parent)
    : QWidget(parent),
      m_durationMs(3000),
      m_progress(0.0),
      m_phase(0.0),
      m_finished(false),
      m_imageH(QStringLiteral(":/splash/H.jpg")),
      m_imageL(QStringLiteral(":/splash/L.jpg")),
      m_imageS(QStringLiteral(":/splash/s.jpg"))
{
    setWindowTitle(QStringLiteral("压力传感器上位机启动中"));
    setObjectName(QStringLiteral("bootSplashWidget"));
    setWindowFlags(Qt::SplashScreen | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);

    m_frameTimer.setInterval(16);
    connect(&m_frameTimer, &QTimer::timeout, this, &BootSplashWidget::advanceFrame);
}

void BootSplashWidget::start(int durationMs)
{
    m_durationMs = qMax(600, durationMs);
    m_progress = 0.0;
    m_phase = 0.0;
    m_finished = false;
    m_elapsedTimer.restart();
    m_frameTimer.start();
    activateWindow();
    setFocus(Qt::OtherFocusReason);
    update();
}

void BootSplashWidget::advanceFrame()
{
    if (!m_elapsedTimer.isValid())
        m_elapsedTimer.restart();

    m_phase += 0.055;
    m_progress = qMin(1.0, static_cast<double>(m_elapsedTimer.elapsed()) / m_durationMs);
    update();

    if (m_progress >= 1.0)
        finishNow();
}

void BootSplashWidget::finishNow()
{
    if (m_finished)
        return;

    m_finished = true;
    m_progress = 1.0;
    m_frameTimer.stop();
    update();
    emit finished();
}

void BootSplashWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const double sx = width() / static_cast<double>(kDesignWidth);
    const double sy = height() / static_cast<double>(kDesignHeight);
    painter.scale(sx, sy);

    const QRectF screen(0.0, 0.0, kDesignWidth, kDesignHeight);

    QLinearGradient background(0.0, 0.0, kDesignWidth, kDesignHeight);
    background.setColorAt(0.0, QColor(248, 250, 252));
    background.setColorAt(0.48, QColor(238, 242, 246));
    background.setColorAt(1.0, QColor(226, 232, 240));
    painter.fillRect(screen, background);

    QRadialGradient upperGlow(QPointF(512.0, 115.0), 440.0);
    upperGlow.setColorAt(0.0, colorWithAlpha(QColor(255, 255, 255), 175));
    upperGlow.setColorAt(0.48, colorWithAlpha(QColor(186, 230, 253), 46));
    upperGlow.setColorAt(1.0, colorWithAlpha(QColor(148, 163, 184), 0));
    painter.fillRect(screen, upperGlow);

    QRadialGradient lowerGlow(QPointF(512.0, 535.0), 390.0);
    lowerGlow.setColorAt(0.0, colorWithAlpha(QColor(125, 211, 252), 34));
    lowerGlow.setColorAt(1.0, colorWithAlpha(QColor(148, 163, 184), 0));
    painter.fillRect(screen, lowerGlow);

    painter.setPen(QPen(colorWithAlpha(QColor(203, 213, 225), 62), 1.0));
    const double gridOffset = std::fmod(m_phase * 7.0, 40.0);
    for (double x = -40.0 + gridOffset; x < kDesignWidth + 40.0; x += 40.0)
        painter.drawLine(QPointF(x, 0.0), QPointF(x, kDesignHeight));
    for (double y = 0.0; y < kDesignHeight; y += 40.0)
        painter.drawLine(QPointF(0.0, y), QPointF(kDesignWidth, y));

    painter.setPen(colorWithAlpha(QColor(30, 41, 59), 248));
    QFont titleFont(QStringLiteral("文泉驿正黑"), 46, QFont::Bold);
    titleFont.setLetterSpacing(QFont::AbsoluteSpacing, 5.0);
    painter.setFont(titleFont);
    painter.drawText(QRectF(0.0, 58.0, kDesignWidth, 66.0),
                     Qt::AlignHCenter | Qt::AlignVCenter,
                     QStringLiteral("牛牛速通"));

    painter.setPen(colorWithAlpha(QColor(100, 116, 139), 238));
    QFont subtitleFont(QStringLiteral("文泉驿正黑"), 21, QFont::Medium);
    subtitleFont.setLetterSpacing(QFont::AbsoluteSpacing, 2.0);
    painter.setFont(subtitleFont);
    painter.drawText(QRectF(0.0, 126.0, kDesignWidth, 34.0),
                     Qt::AlignHCenter | Qt::AlignVCenter,
                     QStringLiteral("精密压力测量仪表"));

    const QPointF visualCenter(512.0, 276.0);
    for (int i = 0; i < 3; ++i) {
        const double pulse = qSin(m_phase * 1.4 - i * 0.7) * 3.0;
        const double radius = 50.0 + i * 34.0 + pulse;
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(colorWithAlpha(QColor(56, 189, 248), 58 - i * 9), 1.2));
        painter.drawEllipse(visualCenter, radius, radius);
    }

    QPainterPath waveform;
    const double pi = 3.14159265358979323846;
    for (int i = 0; i <= 520; ++i) {
        const double x = 252.0 + i;
        const double normalized = i / 520.0;
        const double envelope = qSin(normalized * pi);
        const double y = visualCenter.y()
                + qSin(i * 0.055 + m_phase * 2.6) * 18.0 * envelope
                + qSin(i * 0.019 - m_phase) * 5.0 * envelope;
        if (i == 0)
            waveform.moveTo(x, y);
        else
            waveform.lineTo(x, y);
    }
    painter.setPen(QPen(colorWithAlpha(QColor(14, 165, 233), 132), 2.0));
    painter.drawPath(waveform);

    const double centerPulse = 4.5 + qSin(m_phase * 2.2) * 1.2;
    painter.setPen(Qt::NoPen);
    painter.setBrush(colorWithAlpha(QColor(14, 165, 233), 46));
    painter.drawEllipse(visualCenter, centerPulse + 8.0, centerPulse + 8.0);
    painter.setBrush(QColor(8, 145, 178));
    painter.drawEllipse(visualCenter, centerPulse, centerPulse);

    const QRectF barBack(205.0, 397.0, 614.0, 16.0);
    QPainterPath barBackPath;
    barBackPath.addRoundedRect(barBack, 8.0, 8.0);
    painter.fillPath(barBackPath, colorWithAlpha(QColor(214, 222, 231), 248));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(colorWithAlpha(QColor(148, 163, 184), 165), 1.0));
    painter.drawPath(barBackPath);

    const double easedProgress = m_progress * m_progress * (3.0 - 2.0 * m_progress);
    if (easedProgress > 0.0001) {
        const QRectF barFill(barBack.left(),
                             barBack.top(),
                             qMax(4.0, barBack.width() * easedProgress),
                             barBack.height());
        QPainterPath barFillPath;
        barFillPath.addRoundedRect(barFill, 8.0, 8.0);

        QLinearGradient barGradient(barBack.topLeft(), barBack.topRight());
        barGradient.setColorAt(0.0, QColor(14, 165, 233));
        barGradient.setColorAt(0.55, QColor(34, 211, 238));
        barGradient.setColorAt(1.0, QColor(45, 212, 191));
        painter.fillPath(barFillPath, barGradient);

        if (easedProgress < 0.99) {
            const double shineX = barFill.right() - 26.0;
            QLinearGradient shine(shineX, barBack.top(), shineX + 34.0, barBack.top());
            shine.setColorAt(0.0, colorWithAlpha(Qt::white, 0));
            shine.setColorAt(0.5, colorWithAlpha(Qt::white, 125));
            shine.setColorAt(1.0, colorWithAlpha(Qt::white, 0));
            painter.save();
            painter.setClipPath(barFillPath);
            painter.fillRect(QRectF(shineX, barBack.top(), 34.0, barBack.height()), shine);
            painter.restore();
        }
    }

    const double imageY = 451.0;
    const double imageSize = 68.0;
    const double imageGap = 26.0;
    const double imageStartX = (kDesignWidth - imageSize * 3.0 - imageGap * 2.0) / 2.0;
    drawSplashPhoto(painter, QRectF(imageStartX, imageY, imageSize, imageSize), m_imageH);
    drawSplashPhoto(painter, QRectF(imageStartX + imageSize + imageGap, imageY, imageSize, imageSize), m_imageL);
    drawSplashPhoto(painter, QRectF(imageStartX + (imageSize + imageGap) * 2.0, imageY, imageSize, imageSize), m_imageS);

    painter.setPen(colorWithAlpha(QColor(100, 116, 139), 205));
    painter.setFont(QFont(QStringLiteral("文泉驿正黑"), 12));
    painter.drawText(QRectF(0.0, 535.0, 1000.0, 23.0),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("Design: CC"));
    painter.drawText(QRectF(0.0, 558.0, 1000.0, 23.0),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("V0.1"));
}

void BootSplashWidget::keyPressEvent(QKeyEvent *event)
{
    Q_UNUSED(event)
    finishNow();
}

void BootSplashWidget::mousePressEvent(QMouseEvent *event)
{
    Q_UNUSED(event)
    finishNow();
}
