#ifndef MEASUREMENTRANGEDIALOG_H
#define MEASUREMENTRANGEDIALOG_H

#include <QDialog>

class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QShowEvent;

class MeasurementRangeDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MeasurementRangeDialog(double minimumKPa,
                                    double maximumKPa,
                                    QWidget *parent = nullptr);

    double minimumKPa() const;
    double maximumKPa() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void positionAtScreenTop();
    void activateSpin(QDoubleSpinBox *spin, bool selectAll = false);
    void sendTextKey(const QString &text, int key);
    void sendBackspace();
    void clearActiveInput();
    void validateAndAccept();
    QLineEdit *editorFor(QDoubleSpinBox *spin) const;

private:
    QDoubleSpinBox *m_minimumSpin;
    QDoubleSpinBox *m_maximumSpin;
    QDoubleSpinBox *m_activeSpin;
    QLabel *m_activeFieldLabel;
    QLabel *m_validationLabel;
};

#endif // MEASUREMENTRANGEDIALOG_H
