#ifndef RECORDPAGE_H
#define RECORDPAGE_H

#include "../recording/AutomaticRecorder.h"
#include "../recording/ManualRecorder.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTextEdit;
class QEvent;
class QTimer;
class VirtualKeyboard;

class RecordPage : public QWidget
{
    Q_OBJECT
public:
    explicit RecordPage(QWidget *parent = nullptr);

    void setAutomaticStatus(const PressureRecord::AutomaticStatus &status);
    void setManualSlots(const QVector<PressureRecord::ManualSlotInfo> &slotInfos);
    int selectedSlot() const;

signals:
    void startManualRequested(int slot, const QString &name, const QString &remark, bool overwrite);
    void updateSlotMetadataRequested(int slot, const QString &name, const QString &remark);
    void stopManualRequested();
    void deleteSlotRequested(int slot);
    void replayRequested(int slot);
    void exportRequested(int slot);
    void automaticExportRequested();
    void infoMessageRequested(const QString &text);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void handleSelectionChanged();
    void handleStartClicked();
    void handleSaveMetadataClicked();
    void handleStopClicked();
    void handleDeleteClicked();
    void handleReplayClicked();
    void handleExportClicked();

private:
    PressureRecord::ManualSlotInfo currentInfo() const;
    QString stateText(const QString &state) const;
    QString stateStyle(const QString &state) const;
    bool currentSlotOccupied() const;
    void updateDetailPanel();
    void updateButtons();

private:
    QLabel *m_autoStateLabel;
    QLabel *m_autoUsageLabel;
    QLabel *m_autoTimeLabel;
    QLabel *m_autoFileLabel;
    QLabel *m_slotTitleLabel;
    QLabel *m_slotStateLabel;
    QLabel *m_slotTimeLabel;
    QLabel *m_slotCountLabel;
    QLabel *m_slotReasonLabel;
    QLineEdit *m_nameEdit;
    QTextEdit *m_remarkEdit;
    QTableWidget *m_slotTable;
    QPushButton *m_startButton;
    QPushButton *m_saveMetadataButton;
    QPushButton *m_stopButton;
    QPushButton *m_replayButton;
    QPushButton *m_exportButton;
    QPushButton *m_deleteButton;
    QPushButton *m_autoExportButton;
    VirtualKeyboard *m_virtualKeyboard;
    QVector<PressureRecord::ManualSlotInfo> m_slots;
};

#endif // RECORDPAGE_H
