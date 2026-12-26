#ifndef UNITCOMBOBOX_H
#define UNITCOMBOBOX_H

#include <QComboBox>
#include <QPointer>

class QFrame;

class UnitComboBox : public QComboBox
{
    Q_OBJECT

public:
    explicit UnitComboBox(QWidget *parent = nullptr);

    void showPopup() override;
    void hidePopup() override;

private:
    QPointer<QFrame> m_popup;
};

#endif // UNITCOMBOBOX_H
