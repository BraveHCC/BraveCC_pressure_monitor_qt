#ifndef QRCODEWIDGET_H
#define QRCODEWIDGET_H

#include <QWidget>

class QrCodeWidget : public QWidget
{
    Q_OBJECT

public:
    explicit QrCodeWidget(QWidget *parent = nullptr);

    void setText(const QString &text);
    QString text() const;
    void clear();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_text;
};

#endif // QRCODEWIDGET_H
