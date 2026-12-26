#ifndef AUTOMATICRECORDCATALOG_H
#define AUTOMATICRECORDCATALOG_H

#include "../export/AutomaticExportTypes.h"

#include <QString>
#include <QVector>

namespace PressureRecord {

class AutomaticRecordCatalog
{
public:
    static QVector<PressureExport::AutomaticHourRecord> scan(const QString &directory,
                                                              const QString &activeFilePath = QString());
};

} // namespace PressureRecord

#endif // AUTOMATICRECORDCATALOG_H
