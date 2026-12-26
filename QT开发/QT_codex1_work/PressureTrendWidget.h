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
    void clear();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<double> m_samplesKPa;
    PressureProtocol::Unit m_unit;
    int m_timeWindowSeconds;
    int m_maxSamples;
};

#endif // PRESSURETRENDWIDGET_H
