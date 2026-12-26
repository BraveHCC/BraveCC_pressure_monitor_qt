#include "QrCodeWidget.h"

#include "../third_party/qrcodegen/qrcodegen.hpp"

#include <QPainter>
#include <QPaintEvent>

#include <exception>

QrCodeWidget::QrCodeWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("mobileAccessQrCode"));
    setMinimumSize(210, 210);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void QrCodeWidget::setText(const QString &text)
{
    if (m_text == text)
        return;
    m_text = text;
    update();
}

QString QrCodeWidget::text() const
{
    return m_text;
}

void QrCodeWidget::clear()
{
    setText(QString());
}

void QrCodeWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(rect(), QColor(QStringLiteral("#ffffff")));
    painter.setPen(QPen(QColor(QStringLiteral("#cbd5e1")), 1));
    painter.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 10, 10);

    if (m_text.isEmpty()) {
        painter.setPen(QColor(QStringLiteral("#64748b")));
        QFont font(QStringLiteral("文泉驿正黑"));
        font.setPixelSize(16);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(rect().adjusted(18, 18, -18, -18),
                         Qt::AlignCenter | Qt::TextWordWrap,
                         QStringLiteral("连接 WiFi 后\n显示访问二维码"));
        return;
    }

    try {
        const QByteArray utf8 = m_text.toUtf8();
        const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(
            utf8.constData(), qrcodegen::QrCode::Ecc::MEDIUM);
        const int quietZone = 4;
        const int moduleCount = qr.getSize() + quietZone * 2;
        const int available = qMax(1, qMin(width(), height()) - 12);
        const int scale = qMax(1, available / moduleCount);
        const int qrPixels = moduleCount * scale;
        const int originX = (width() - qrPixels) / 2;
        const int originY = (height() - qrPixels) / 2;

        painter.fillRect(QRect(originX, originY, qrPixels, qrPixels), Qt::white);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(QStringLiteral("#0f172a")));
        for (int y = 0; y < qr.getSize(); ++y) {
            for (int x = 0; x < qr.getSize(); ++x) {
                if (!qr.getModule(x, y))
                    continue;
                painter.drawRect(originX + (x + quietZone) * scale,
                                 originY + (y + quietZone) * scale,
                                 scale, scale);
            }
        }
    } catch (const std::exception &) {
        painter.setPen(QColor(QStringLiteral("#dc2626")));
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("二维码生成失败"));
    }
}
