#ifndef PRESSURETRENDWIDGET_H
#define PRESSURETRENDWIDGET_H

#include "PressureProtocol.h"

#include <QVector>
#include <QWidget>

class PressureTrendWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PressureTrendWidget(QWidget *parent = nullptr);

    void appendPressureKPa(double pressureKPa);
    void setDisplayUnit(PressureProtocol::Unit unit);
    void setTimeWindowSeconds(int seconds);
    int timeWindowSeconds() const;
    double axisMinimum() const;
    double axisMaximum() const;
    void clear();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void updateAxisRange();

    QVector<double> m_samplesKPa;
    PressureProtocol::Unit m_unit;
    int m_timeWindowSeconds;
    int m_maxSamples;
    double m_axisMinimum;
    double m_axisMaximum;
};

#endif // PRESSURETRENDWIDGET_H
