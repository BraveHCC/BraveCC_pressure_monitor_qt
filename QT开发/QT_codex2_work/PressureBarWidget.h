#ifndef PRESSUREBARWIDGET_H
#define PRESSUREBARWIDGET_H

#include <QWidget>

class PressureBarWidget : public QWidget
{
    Q_OBJECT

public:
    enum AlertLevel {
        NormalAlert,
        WarningAlert,
        CriticalAlert,
        InvalidAlert
    };

    explicit PressureBarWidget(QWidget *parent = nullptr);

    void setPressure(double pressureKPa, double minimumKPa, double maximumKPa);
    void setAlertLevel(AlertLevel level);
    void setBlinkOn(bool blinkOn);

    double displayedPercent() const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    double m_pressureKPa;
    double m_minimumKPa;
    double m_maximumKPa;
    double m_displayedPercent;
    AlertLevel m_alertLevel;
    bool m_blinkOn;
};

#endif // PRESSUREBARWIDGET_H