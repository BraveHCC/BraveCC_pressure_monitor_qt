#include "RecordManager.h"

#include <QDir>

namespace PressureRecord {

RecordManager::RecordManager(QObject *parent)
    : QObject(parent),
      m_automaticRecorder(new AutomaticRecorder(this)),
      m_manualRecorder(new ManualRecorder(this)),
      m_recordSimulatorData(false)
{
#ifdef PRESSURE_MONITOR_ENABLE_SIMULATOR
    // Debug-only behavior: allow generated samples to exercise manual recording
    // and replay. Production builds without the simulator keep this disabled.
    m_recordSimulatorData = true;
#endif
    connect(m_automaticRecorder, &AutomaticRecorder::statusChanged, this, &RecordManager::automaticStatusChanged);
    connect(m_automaticRecorder, &AutomaticRecorder::message, this, &RecordManager::message);
    connect(m_manualRecorder, &ManualRecorder::slotsChanged, this, &RecordManager::manualSlotsChanged);
    connect(m_manualRecorder, &ManualRecorder::message, this, &RecordManager::message);
}

QString RecordManager::defaultStoragePath() const
{
    return QDir::home().filePath(QStringLiteral(".local/share/PressureMonitor"));
}

void RecordManager::initialize()
{
    const QString root = defaultStoragePath();
    QDir().mkpath(root);
    QDir().mkpath(root + QStringLiteral("/catalog"));
    QDir().mkpath(root + QStringLiteral("/export_temp"));
    QDir().mkpath(root + QStringLiteral("/config"));
    m_automaticRecorder->initialize(root);
    m_manualRecorder->initialize(root);
    emit message(QStringLiteral("记录系统目录：%1").arg(root));
}

void RecordManager::startMeasurement()
{
    m_automaticRecorder->startMeasurement();
}

void RecordManager::stopMeasurement()
{
    m_automaticRecorder->stopMeasurement();
}

void RecordManager::appendSample(const PressureSample &sample)
{
    if (sample.sourceType == SourceSimulator && !m_recordSimulatorData)
        return;
    m_automaticRecorder->appendSample(sample);
    m_manualRecorder->appendSample(sample);
}

void RecordManager::noteDataGap()
{
    m_automaticRecorder->noteDataGap();
}

bool RecordManager::startManualSlot(int slot, const QString &name, const QString &remark, bool overwrite, QString *error)
{
    return m_manualRecorder->startSlot(slot, name, remark, overwrite, error);
}

void RecordManager::stopManualSlot()
{
    m_manualRecorder->stopCurrent();
}

bool RecordManager::deleteManualSlot(int slot, QString *error)
{
    return m_manualRecorder->deleteSlot(slot, error);
}

bool RecordManager::updateManualSlotMetadata(int slot, const QString &name, const QString &remark, QString *error)
{
    return m_manualRecorder->updateSlotMetadata(slot, name, remark, error);
}

bool RecordManager::loadManualSlotSamples(int slot, QVector<PressureSample> *samples,
                                          QString *error, int maximumPoints) const
{
    return m_manualRecorder->loadSlotSamples(slot, samples, error, maximumPoints);
}

bool RecordManager::manualSlotExportSource(int slot, PressureExport::RecordExportSource *source,
                                           QString *error) const
{
    return m_manualRecorder->exportSlotSource(slot, source, error);
}

AutomaticStatus RecordManager::automaticStatus() const
{
    return m_automaticRecorder->status();
}

QString RecordManager::automaticStorageDirectory() const
{
    return m_automaticRecorder->storageDirectory();
}

QString RecordManager::automaticCurrentFilePath() const
{
    return m_automaticRecorder->isMeasurementActive()
        ? m_automaticRecorder->currentFilePath() : QString();
}

void RecordManager::protectAutomaticExportFiles(const QStringList &paths)
{
    m_automaticRecorder->protectExportFiles(paths);
}

void RecordManager::releaseAutomaticExportFiles(const QStringList &paths)
{
    m_automaticRecorder->releaseExportFiles(paths);
}

QVector<ManualSlotInfo> RecordManager::manualSlots() const
{
    return m_manualRecorder->slotInfos();
}

bool RecordManager::recordSimulatorData() const
{
    return m_recordSimulatorData;
}

void RecordManager::setRecordSimulatorData(bool enabled)
{
    m_recordSimulatorData = enabled;
}

} // namespace PressureRecord
