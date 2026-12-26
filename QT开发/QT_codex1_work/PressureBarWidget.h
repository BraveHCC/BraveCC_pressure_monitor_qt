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
    void setPercent(double percent);
    void setAlertLevel(AlertLevel level);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    double m_percent;
    AlertLevel m_alertLevel;
};

#endif // PRESSUREBARWIDGET_H
