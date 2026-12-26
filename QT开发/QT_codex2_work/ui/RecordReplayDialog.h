#ifndef RECORDREPLAYDIALOG_H
#define RECORDREPLAYDIALOG_H

#include "../recording/ManualRecorder.h"
#include "../recording/PressureSample.h"

#include <QDialog>
#include <QVector>

class RecordReplayDialog : public QDialog
{
public:
    explicit RecordReplayDialog(const PressureRecord::ManualSlotInfo &slotInfo,
                                const QVector<PressureRecord::PressureSample> &samples,
                                QWidget *parent = nullptr);
};

#endif // RECORDREPLAYDIALOG_H
