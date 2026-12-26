#ifndef RECORDEXPORTER_H
#define RECORDEXPORTER_H

#include "ExportTypes.h"

#include <QObject>

namespace PressureExport {

class RecordExporter : public QObject
{
    Q_OBJECT
public:
    explicit RecordExporter(QObject *parent = nullptr);

    void exportRecord(const RecordExportRequest &request);

signals:
    void progressChanged(int percent, const QString &status);
    void finished(bool success, const QString &message, const QString &outputPath);
};

} // namespace PressureExport

#endif // RECORDEXPORTER_H