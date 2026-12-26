#ifndef AUTOMATICEXPORTTYPES_H
#define AUTOMATICEXPORTTYPES_H

#include "ExportTypes.h"

#include <QDateTime>
#include <QString>
#include <QVector>

namespace PressureExport {

struct AutomaticHourRecord
{
    QDateTime hourStart;
    QDateTime firstSampleTime;
    QDateTime lastSampleTime;
    QString sourceDatabasePath;
    qint64 sourceFileBytes = 0;
    qint64 sampleCount = 0;
    bool active = false;
    bool valid = false;
    QString warning;
};

struct AutomaticExportRequest
{
    QVector<AutomaticHourRecord> sources;
    UsbVolumeInfo targetVolume;
    bool includeSqlite = true;
    QDateTime exportCutoffTime;
};

} // namespace PressureExport

#endif // AUTOMATICEXPORTTYPES_H
