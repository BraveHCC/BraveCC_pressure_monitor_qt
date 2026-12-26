#include "RecordReplayDialog.h"

#include "../PressureProtocol.h"

#include <QComboBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtMath>

namespace {

QString elapsedText(qint64 milliseconds)
{
    qint64 seconds = qMax<qint64>(0, milliseconds / 1000);
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    const qint64 secs = seconds % 60;
    if (hours > 0)
        return QStringLiteral("%1:%2:%3").arg(hours, 2, 10, QLatin1Char('0'))
            .arg(minutes, 2, 10, QLatin1Char('0')).arg(secs, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

class ReplayChartWidget : public QWidget
{
public:
    explicit ReplayChartWidget(const QVector<PressureRecord::PressureSample> &samples, QWidget *parent = nullptr)
        : QWidget(parent), m_samples(samples), m_unit(PressureProtocol::KPa)
    {
        setMinimumSize(760, 360);
    }

    void setUnit(PressureProtocol::Unit unit)
    {
        m_unit = unit;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);

        const int left = 82;
        const int right = 20;
        const int top = 34;
        const int bottom = 48;
        const QRect plot(left, top, width() - left - right, height() - top - bottom);
        painter.setPen(QPen(QColor(148, 163, 184), 1));
        painter.setBrush(QColor(248, 250, 252));
        painter.drawRect(plot);

        painter.setFont(QFont(QStringLiteral("Microsoft YaHei"), 11, QFont::Bold));
        painter.setPen(QColor(15, 23, 42));
        painter.drawText(QRect(plot.left(), 2, plot.width(), 28), Qt::AlignCenter,
                         QStringLiteral("\u5386\u53F2\u538B\u529B\u66F2\u7EBF\uFF08%1\uFF09")
                             .arg(PressureProtocol::unitText(m_unit)));

        if (m_samples.isEmpty()) {
            painter.setFont(QFont(QStringLiteral("Microsoft YaHei"), 14));
            painter.setPen(QColor(100, 116, 139));
            painter.drawText(plot, Qt::AlignCenter, QStringLiteral("\u8BE5\u5206\u7EC4\u6CA1\u6709\u53EF\u56DE\u653E\u7684\u6570\u636E"));
            return;
        }

        QVector<double> values;
        values.reserve(m_samples.size());
        double minimum = 0.0;
        double maximum = 0.0;
        bool initialized = false;
        for (const PressureRecord::PressureSample &sample : m_samples) {
            const double value = PressureProtocol::convertFromKPa(sample.pressureKPa, m_unit);
            if (!qIsFinite(value))
                continue;
            values.append(value);
            if (!initialized) {
                minimum = maximum = value;
                initialized = true;
            } else {
                minimum = qMin(minimum, value);
                maximum = qMax(maximum, value);
            }
        }
        if (values.isEmpty())
            return;

        if (qFuzzyCompare(minimum, maximum)) {
            const double padding = qMax(0.0001, qAbs(maximum) * 0.1);
            minimum -= padding;
            maximum += padding;
        } else {
            const double padding = (maximum - minimum) * 0.10;
            minimum -= padding;
            maximum += padding;
        }

        painter.setFont(QFont(QStringLiteral("Consolas"), 9));
        for (int i = 0; i <= 5; ++i) {
            const int y = plot.bottom() - qRound(plot.height() * i / 5.0);
            const double value = minimum + (maximum - minimum) * i / 5.0;
            painter.setPen(QPen(QColor(226, 232, 240), 1));
            painter.drawLine(plot.left(), y, plot.right(), y);
            painter.setPen(QColor(51, 65, 85));
            painter.drawText(QRect(0, y - 11, left - 8, 22), Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(value, 'f', 4));
        }

        const qint64 firstTime = m_samples.first().timestampMs;
        const qint64 lastTime = m_samples.last().timestampMs;
        const qint64 span = qMax<qint64>(1, lastTime - firstTime);
        for (int i = 0; i <= 5; ++i) {
            const int x = plot.left() + qRound(plot.width() * i / 5.0);
            painter.setPen(QPen(QColor(241, 245, 249), 1));
            painter.drawLine(x, plot.top(), x, plot.bottom());
            painter.setPen(QColor(71, 85, 105));
            painter.drawText(QRect(x - 36, plot.bottom() + 4, 72, 22), Qt::AlignCenter,
                             elapsedText(span * i / 5));
        }

        QPainterPath normalPath;
        QPainterPath overloadPath;
        QPointF previousPoint;
        bool havePrevious = false;
        bool previousOverload = false;
        for (const PressureRecord::PressureSample &sample : m_samples) {
            const double value = PressureProtocol::convertFromKPa(sample.pressureKPa, m_unit);
            if (!qIsFinite(value))
                continue;
            const double xRatio = static_cast<double>(sample.timestampMs - firstTime) / span;
            const double yRatio = (value - minimum) / (maximum - minimum);
            const QPointF point(plot.left() + plot.width() * xRatio,
                                plot.bottom() - plot.height() * yRatio);
            const bool overloaded = sample.overload != 0 || sample.percentageFS > 100.0;
            if (!havePrevious) {
                normalPath.moveTo(point);
                overloadPath.moveTo(point);
            } else if (overloaded || previousOverload) {
                overloadPath.moveTo(previousPoint);
                overloadPath.lineTo(point);
            } else {
                normalPath.moveTo(previousPoint);
                normalPath.lineTo(point);
            }
            previousPoint = point;
            previousOverload = overloaded;
            havePrevious = true;
        }

        painter.setClipRect(plot.adjusted(1, 1, -1, -1));
        painter.setPen(QPen(QColor(37, 99, 235), 2.2));
        painter.drawPath(normalPath);
        painter.setPen(QPen(QColor(220, 38, 38), 2.5));
        painter.drawPath(overloadPath);
        painter.setClipping(false);

        painter.setFont(QFont(QStringLiteral("Microsoft YaHei"), 10, QFont::Bold));
        painter.setPen(QColor(15, 23, 42));
        painter.drawText(QRect(plot.left(), plot.bottom() + 26, plot.width(), 20), Qt::AlignCenter,
                         QStringLiteral("\u6700\u5C0F\u503C\uFF1A%1    \u6700\u5927\u503C\uFF1A%2    \u8BB0\u5F55\u65F6\u957F\uFF1A%3")
                             .arg(QString::number(minimum, 'f', 4))
                             .arg(QString::number(maximum, 'f', 4))
                             .arg(elapsedText(span)));
    }

private:
    QVector<PressureRecord::PressureSample> m_samples;
    PressureProtocol::Unit m_unit;
};

} // namespace

RecordReplayDialog::RecordReplayDialog(const PressureRecord::ManualSlotInfo &slotInfo,
                                       const QVector<PressureRecord::PressureSample> &samples,
                                       QWidget *parent)
    : QDialog(parent)
{
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setModal(true);
    setFixedSize(930, 540);
    setStyleSheet(QStringLiteral(
        "QDialog { background:#f8fafc; border:2px solid #64748b; border-radius:10px; }"
        "QLabel { color:#1e293b; font:13px 'Microsoft YaHei'; }"
        "QComboBox { min-height:36px; min-width:110px; background:white; border:1px solid #94a3b8; border-radius:5px; padding:0 8px; font:16px 'Times New Roman'; }"
        "QPushButton { min-height:38px; min-width:100px; border:0; border-radius:6px; background:#2563eb; color:white; font:bold 14px 'Microsoft YaHei'; }"
        "QPushButton:pressed { background:#1d4ed8; }"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 10);
    root->setSpacing(6);

    QHBoxLayout *header = new QHBoxLayout;
    QLabel *title = new QLabel(QStringLiteral("\u7B2C%1\u7EC4\u8BB0\u5F55\u56DE\u653E")
                                   .arg(slotInfo.slot, 2, 10, QLatin1Char('0')), this);
    title->setStyleSheet(QStringLiteral("font:bold 18px 'Microsoft YaHei'; color:#0f172a;"));
    QLabel *unitLabel = new QLabel(QStringLiteral("\u5355\u4F4D\uFF1A"), this);
    QComboBox *unitCombo = new QComboBox(this);
    unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::Pa), PressureProtocol::Pa);
    unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::KPa), PressureProtocol::KPa);
    unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::MPa), PressureProtocol::MPa);
    unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::Bar), PressureProtocol::Bar);
    unitCombo->addItem(PressureProtocol::unitText(PressureProtocol::Psi), PressureProtocol::Psi);
    unitCombo->setCurrentIndex(unitCombo->findData(PressureProtocol::KPa));
    QPushButton *closeButton = new QPushButton(QStringLiteral("\u5173\u95ED"), this);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    header->addWidget(title);
    header->addStretch();
    header->addWidget(unitLabel);
    header->addWidget(unitCombo);
    header->addWidget(closeButton);
    root->addLayout(header);

    QLabel *summary = new QLabel(QStringLiteral("\u540D\u79F0\uFF1A%1    \u5F00\u59CB\uFF1A%2    \u65F6\u957F\uFF1A%3    \u539F\u59CB\u70B9\u6570\uFF1A%4    \u663E\u793A\u70B9\u6570\uFF1A%5")
                                     .arg(slotInfo.name.isEmpty() ? QStringLiteral("--") : slotInfo.name)
                                     .arg(slotInfo.startTime)
                                     .arg(slotInfo.duration)
                                     .arg(slotInfo.sampleCount)
                                     .arg(samples.size()), this);
    summary->setStyleSheet(QStringLiteral("background:#eaf1fb; border:1px solid #cbd5e1; border-radius:5px; padding:5px 8px;"));
    root->addWidget(summary);

    ReplayChartWidget *chart = new ReplayChartWidget(samples, this);
    connect(unitCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [chart, unitCombo](int) {
                chart->setUnit(static_cast<PressureProtocol::Unit>(unitCombo->currentData().toInt()));
            });
    root->addWidget(chart, 1);
}
