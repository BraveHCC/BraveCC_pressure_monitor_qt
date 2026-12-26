#ifndef RECORDMANAGER_H
#define RECORDMANAGER_H

#include "AutomaticRecorder.h"
#include "ManualRecorder.h"
#include "PressureSample.h"

#include <QObject>
#include <QString>
#include <QStringList>

namespace PressureRecord {

class RecordManager : public QObject
{
    Q_OBJECT
public:
    explicit RecordManager(QObject *parent = nullptr);

    void initialize();
    void startMeasurement();
    void stopMeasurement();
    void appendSample(const PressureSample &sample);
    void noteDataGap();

    bool startManualSlot(int slot, const QString &name, const QString &remark, bool overwrite, QString *error = nullptr);
    void stopManualSlot();
    bool deleteManualSlot(int slot, QString *error = nullptr);
    bool updateManualSlotMetadata(int slot, const QString &name, const QString &remark, QString *error = nullptr);
    bool loadManualSlotSamples(int slot, QVector<PressureSample> *samples, QString *error = nullptr,
                               int maximumPoints = 3000) const;
    bool manualSlotExportSource(int slot, PressureExport::RecordExportSource *source,
                                QString *error = nullptr) const;

    AutomaticStatus automaticStatus() const;
    QString automaticStorageDirectory() const;
    QString automaticCurrentFilePath() const;
    void protectAutomaticExportFiles(const QStringList &paths);
    void releaseAutomaticExportFiles(const QStringList &paths);
    QVector<ManualSlotInfo> manualSlots() const;
    bool recordSimulatorData() const;
    void setRecordSimulatorData(bool enabled);

signals:
    void automaticStatusChanged(const PressureRecord::AutomaticStatus &status);
    void manualSlotsChanged(const QVector<PressureRecord::ManualSlotInfo> &slots);
    void message(const QString &text);

private:
    QString defaultStoragePath() const;

private:
    AutomaticRecorder *m_automaticRecorder;
    ManualRecorder *m_manualRecorder;
    bool m_recordSimulatorData;
};

} // namespace PressureRecord

#endif // RECORDMANAGER_H
