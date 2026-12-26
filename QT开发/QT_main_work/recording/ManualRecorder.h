#ifndef MANUALRECORDER_H
#define MANUALRECORDER_H

#include "PressureSample.h"
#include "../export/ExportTypes.h"

#include <QObject>
#include <QDateTime>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

namespace PressureRecord {

struct ManualSlotInfo
{
    int slot = 0;
    QString state;
    QString name;
    QString remark;
    QString startTime;
    QString endTime;
    QString duration;
    int sampleCount = 0;
    double fileMiB = 0.0;
    QString stopReason;
};

class ManualRecorder : public QObject
{
    Q_OBJECT
public:
    explicit ManualRecorder(QObject *parent = nullptr);
    ~ManualRecorder() override;

    void initialize(const QString &basePath);
    QVector<ManualSlotInfo> slotInfos() const;
    bool startSlot(int slot, const QString &name, const QString &remark, bool overwrite, QString *error = nullptr);
    void stopCurrent(const QString &reason = QStringLiteral("USER_STOP"));
    bool deleteSlot(int slot, QString *error = nullptr);
    bool updateSlotMetadata(int slot, const QString &name, const QString &remark, QString *error = nullptr);
    bool loadSlotSamples(int slot, QVector<PressureSample> *samples, QString *error = nullptr,
                         int maximumPoints = 3000) const;
    bool exportSlotSource(int slot, PressureExport::RecordExportSource *source,
                          QString *error = nullptr) const;
    void appendSample(const PressureSample &sample);
    bool isRecording() const;
    int activeSlot() const;

signals:
    void slotsChanged(const QVector<PressureRecord::ManualSlotInfo> &slots);
    void message(const QString &text);

private:
    QString slotPath(int slot) const;
    bool ensureSlotFile(int slot, QString *error = nullptr);
    bool resetSlotFile(int slot, const QString &state, const QString &name, const QString &remark, QString *error = nullptr);
    bool openActiveDatabase(int slot, QString *error = nullptr);
    void closeActiveDatabase();
    ManualSlotInfo readSlotInfo(int slot) const;
    bool setActiveMetadata(const QString &key, const QString &value);
    bool updateSlotState(int slot, const QString &state, const QString &reason, const QDateTime &endTime, QString *error = nullptr);
    bool insertSample(const PressureSample &sample);
    void emitSlots();
    int sampleCount(QSqlDatabase &db) const;

private:
    QString m_basePath;
    QString m_connectionName;
    QSqlDatabase m_db;
    int m_activeSlot;
    QDateTime m_activeStartTime;
    int m_activeSampleCount;
    bool m_initialized;
};

} // namespace PressureRecord

#endif // MANUALRECORDER_H
