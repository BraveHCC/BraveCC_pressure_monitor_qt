#ifndef AUTOMATICRECORDEXPORTER_H
#define AUTOMATICRECORDEXPORTER_H

#include "AutomaticExportTypes.h"

#include <QObject>

namespace PressureExport {

class AutomaticRecordExporter : public QObject
{
    Q_OBJECT
public:
    explicit AutomaticRecordExporter(QObject *parent = nullptr);

public slots:
    void exportRecords(const PressureExport::AutomaticExportRequest &request);

signals:
    void progressChanged(int percent, const QString &status);
    void finished(bool success, const QString &message, const QString &outputPath);
};

} // namespace PressureExport

#endif // AUTOMATICRECORDEXPORTER_H
