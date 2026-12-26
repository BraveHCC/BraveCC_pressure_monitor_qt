#ifndef RECORDDATABASE_H
#define RECORDDATABASE_H

#include <QSqlDatabase>
#include <QString>

namespace PressureRecord {

class RecordDatabase
{
public:
    static bool initializeSchema(QSqlDatabase &db, QString *error = nullptr);
    static bool setMetadata(QSqlDatabase &db, const QString &key, const QString &value, QString *error = nullptr);
    static QString metadata(QSqlDatabase &db, const QString &key, const QString &defaultValue = QString());
    static bool insertEvent(QSqlDatabase &db, qint64 timestampMs, int eventType, int eventLevel,
                            const QString &message, quint64 relatedSequence = 0, QString *error = nullptr);
};

} // namespace PressureRecord

#endif // RECORDDATABASE_H
