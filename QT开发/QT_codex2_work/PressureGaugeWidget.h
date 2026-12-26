#ifndef PRESSUREGAUGEWIDGET_H
#define PRESSUREGAUGEWIDGET_H

#include <QColor>
#include <QWidget>

class PressureGaugeWidget : public QWidget
{
    Q_OBJECT

public:
    enum AlertLevel {
        NormalAlert,
        WarningAlert,
        CriticalAlert,
        InvalidAlert
    };

    explicit PressureGaugeWidget(QWidget *parent = nullptr);

    // The real percentage is retained so overload colours can continue changing
    // between 100% and 200% FS. The pointer itself is limited to the dial range.
    void setPercent(double percent);
    void setAlertLevel(AlertLevel level);
    void setBlinkOn(bool on);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor activeColor() const;

    double m_percent;
    AlertLevel m_alertLevel;
    bool m_blinkOn;
};

#endif // PRESSUREGAUGEWIDGET_H