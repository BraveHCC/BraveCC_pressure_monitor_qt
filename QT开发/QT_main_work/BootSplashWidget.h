#ifndef BOOTSPLASHWIDGET_H
#define BOOTSPLASHWIDGET_H

#include <QElapsedTimer>
#include <QPixmap>
#include <QTimer>
#include <QWidget>

class BootSplashWidget : public QWidget
{
    Q_OBJECT

public:
    explicit BootSplashWidget(QWidget *parent = nullptr);

    void start(int durationMs = 3000);

signals:
    void finished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void advanceFrame();

private:
    void finishNow();

private:
    QTimer m_frameTimer;
    QElapsedTimer m_elapsedTimer;
    int m_durationMs;
    double m_progress;
    double m_phase;
    bool m_finished;
    QPixmap m_imageH;
    QPixmap m_imageL;
    QPixmap m_imageS;
};

#endif // BOOTSPLASHWIDGET_H
