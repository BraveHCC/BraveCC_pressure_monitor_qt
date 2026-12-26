#ifndef EXPORTTYPES_H
#define EXPORTTYPES_H

#include <QtGlobal>
#include <QString>

namespace PressureExport {

struct UsbVolumeInfo
{
    QString devicePath;
    QString mountPath;
    QString label;
    QString fileSystem;
    qint64 bytesTotal = 0;
    qint64 bytesAvailable = 0;
    bool readOnly = false;
};

struct RecordExportSource
{
    int slot = 0;
    QString state;
    QString name;
    QString remark;
    QString startTimeIso;
    QString endTimeIso;
    QString stopReason;
    qint64 durationMs = 0;
    qint64 sampleCount = 0;
    qint64 sourceFileBytes = 0;
    QString sourceDatabasePath;
    int updateIntervalMs = 500;
    QString baseUnit = QStringLiteral("kPa");
};

struct RecordExportRequest
{
    RecordExportSource source;
    UsbVolumeInfo targetVolume;
    bool includeSqlite = true;
};

} // namespace PressureExport

#endif // EXPORTTYPES_H