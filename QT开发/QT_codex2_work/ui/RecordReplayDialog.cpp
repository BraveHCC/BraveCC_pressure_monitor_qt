#include "RecordReplayDialog.h"

#include "../PressureProtocol.h"
#include "UnitComboBox.h"

#include <QComboBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVariant>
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

QString chartValueText(double value, PressureProtocol::Unit unit)
{
    if (!qIsFinite(value))
        return QStringLiteral("--");

    const double magnitude = qAbs(value);
    if (magnitude >= 1.0e9 || (magnitude > 0.0 && magnitude < 1.0e-5))
        return QString::number(value, 'e', 3);

    const int decimals = qMin(PressureProtocol::displayDecimals(unit), 6);
    QString text = QString::number(value, 'f', decimals);
    if (text.size() > 13)
        text = QString::number(value, 'g', 7);
    return text;
}

class ReplayChartWidget : public QWidget
{
public:
    explicit ReplayChartWidget(const QVector<PressureRecord::PressureSample> &samples, QWidget *parent = nullptr)
        : QWidget(parent), m_samples(samples), m_unit(PressureProtocol::KPa)
    {
        setObjectName(QStringLiteral("replayChartWidget"));
        setMinimumSize(760, 360);
    }

    void setUnit(PressureProtocol::Unit unit)
    {
        if (m_unit == unit)
            return;
        m_unit = unit;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);

        const int left = 106;
        const int right = 20;
        const int top = 34;
        const int bottom = 48;
        const QRect plot(left, top, qMax(20, width() - left - right),
                         qMax(20, height() - top - bottom));
        painter.setPen(QPen(QColor(148, 163, 184), 1));
        painter.setBrush(QColor(248, 250, 252));
        painter.drawRect(plot);

        painter.setFont(QFont(QStringLiteral("文泉驿正黑"), 11, QFont::Bold));
        painter.setPen(QColor(15, 23, 42));
        painter.drawText(QRect(plot.left(), 2, plot.width(), 28), Qt::AlignCenter,
                         QStringLiteral("历史压力曲线（%1）")
                             .arg(PressureProtocol::unitText(m_unit)));

        setProperty("currentUnit", static_cast<int>(m_unit));
        if (m_samples.isEmpty()) {
            setProperty("axisMinimum", QVariant());
            setProperty("axisMaximum", QVariant());
            painter.setFont(QFont(QStringLiteral("文泉驿正黑"), 14));
            painter.setPen(QColor(100, 116, 139));
            painter.drawText(plot, Qt::AlignCenter, QStringLiteral("该分组没有可回放的数据"));
            return;
        }

        QVector<double> values;
        values.reserve(m_samples.size());
        double dataMinimum = 0.0;
        double dataMaximum = 0.0;
        bool initialized = false;
        for (const PressureRecord::PressureSample &sample : m_samples) {
            const double value = PressureProtocol::convertFromKPa(sample.pressureKPa, m_unit);
            if (!qIsFinite(value))
                continue;
            values.append(value);
            if (!initialized) {
                dataMinimum = dataMaximum = value;
                initialized = true;
            } else {
                dataMinimum = qMin(dataMinimum, value);
                dataMaximum = qMax(dataMaximum, value);
            }
        }
        if (values.isEmpty())
            return;

        double axisMinimum = dataMinimum;
        double axisMaximum = dataMaximum;
        const double convertedResolution = qAbs(
            PressureProtocol::convertFromKPa(0.01, m_unit)
            - PressureProtocol::convertFromKPa(0.0, m_unit));
        if (qFuzzyCompare(dataMinimum, dataMaximum)) {
            const double padding = qMax(qMax(convertedResolution * 5.0,
                                             qAbs(dataMaximum) * 0.05), 1.0e-9);
            axisMinimum -= padding;
            axisMaximum += padding;
        } else {
            const double padding = (dataMaximum - dataMinimum) * 0.10;
            axisMinimum -= padding;
            axisMaximum += padding;
        }
        if (dataMinimum >= 0.0 && axisMinimum < 0.0)
            axisMinimum = 0.0;
        if (!(axisMaximum > axisMinimum))
            axisMaximum = axisMinimum + qMax(convertedResolution, 1.0);

        setProperty("axisMinimum", axisMinimum);
        setProperty("axisMaximum", axisMaximum);
        setProperty("dataMinimum", dataMinimum);
        setProperty("dataMaximum", dataMaximum);

        painter.setFont(QFont(QStringLiteral("Piboto Condensed"), 9));
        for (int i = 0; i <= 5; ++i) {
            const int y = plot.bottom() - qRound(plot.height() * i / 5.0);
            const double value = axisMinimum + (axisMaximum - axisMinimum) * i / 5.0;
            painter.setPen(QPen(QColor(226, 232, 240), 1));
            painter.drawLine(plot.left(), y, plot.right(), y);
            painter.setPen(QColor(51, 65, 85));
            painter.drawText(QRect(0, y - 11, left - 8, 22), Qt::AlignRight | Qt::AlignVCenter,
                             chartValueText(value, m_unit));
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
            const double yRatio = (value - axisMinimum) / (axisMaximum - axisMinimum);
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

        painter.setFont(QFont(QStringLiteral("文泉驿正黑"), 10, QFont::Bold));
        painter.setPen(QColor(15, 23, 42));
        painter.drawText(QRect(plot.left(), plot.bottom() + 26, plot.width(), 20), Qt::AlignCenter,
                         QStringLiteral("最小值：%1    最大值：%2    记录时长：%3")
                             .arg(chartValueText(dataMinimum, m_unit))
                             .arg(chartValueText(dataMaximum, m_unit))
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
        "QLabel { color:#1e293b; font:13px '文泉驿正黑'; }"
        "QComboBox { min-height:36px; min-width:120px; background:white; border:1px solid #94a3b8; border-radius:5px; padding:0 8px; font:16px 'Piboto'; }"
        "QPushButton { min-height:38px; min-width:100px; border:0; border-radius:6px; background:#2563eb; color:white; font:bold 14px '文泉驿正黑'; }"
        "QPushButton:pressed { background:#1d4ed8; }"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 10);
    root->setSpacing(6);

    QHBoxLayout *header = new QHBoxLayout;
    QLabel *title = new QLabel(QStringLiteral("第%1组记录回放")
                                   .arg(slotInfo.slot, 2, 10, QLatin1Char('0')), this);
    title->setStyleSheet(QStringLiteral("font:bold 18px '文泉驿正黑'; color:#0f172a;"));
    QLabel *unitLabel = new QLabel(QStringLiteral("单位："), this);
    UnitComboBox *unitCombo = new UnitComboBox(this);
    unitCombo->setObjectName(QStringLiteral("replayUnitCombo"));
    for (PressureProtocol::Unit unit : PressureProtocol::supportedUnits())
        unitCombo->addItem(PressureProtocol::unitText(unit), unit);
    unitCombo->setCurrentIndex(unitCombo->findData(PressureProtocol::KPa));
    QPushButton *closeButton = new QPushButton(QStringLiteral("关闭"), this);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    header->addWidget(title);
    header->addStretch();
    header->addWidget(unitLabel);
    header->addWidget(unitCombo);
    header->addWidget(closeButton);
    root->addLayout(header);

    QLabel *summary = new QLabel(QStringLiteral("名称：%1    开始：%2    时长：%3    原始点数：%4    显示点数：%5")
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
