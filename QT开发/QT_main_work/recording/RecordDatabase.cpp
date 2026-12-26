#include "RecordDatabase.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace PressureRecord {

namespace {
bool execSql(QSqlDatabase &db, const QString &sql, QString *error)
{
    QSqlQuery query(db);
    if (!query.exec(sql)) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    return true;
}
}

bool RecordDatabase::initializeSchema(QSqlDatabase &db, QString *error)
{
    if (!db.isOpen()) {
        if (error)
            *error = QStringLiteral("database is not open");
        return false;
    }

    if (!execSql(db, QStringLiteral("PRAGMA journal_mode=WAL"), error))
        return false;
    if (!execSql(db, QStringLiteral("PRAGMA synchronous=NORMAL"), error))
        return false;

    if (!execSql(db, QStringLiteral(
            "CREATE TABLE IF NOT EXISTS samples ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "timestamp_ms INTEGER NOT NULL,"
            "sequence INTEGER NOT NULL,"
            "raw_pressure_kpa REAL NOT NULL,"
            "pressure_kpa REAL NOT NULL,"
            "full_scale_kpa REAL NOT NULL,"
            "percentage_fs REAL NOT NULL,"
            "tare_offset_kpa REAL NOT NULL,"
            "display_unit INTEGER NOT NULL,"
            "alarm_level INTEGER NOT NULL,"
            "data_quality INTEGER NOT NULL,"
            "source_type INTEGER NOT NULL,"
            "serial_connected INTEGER NOT NULL,"
            "overload INTEGER NOT NULL)"), error))
        return false;

    if (!execSql(db, QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_samples_timestamp ON samples(timestamp_ms)"), error))
        return false;

    if (!execSql(db, QStringLiteral(
            "CREATE TABLE IF NOT EXISTS events ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "timestamp_ms INTEGER NOT NULL,"
            "event_type INTEGER NOT NULL,"
            "event_level INTEGER NOT NULL,"
            "message TEXT,"
            "related_sequence INTEGER)"), error))
        return false;

    if (!execSql(db, QStringLiteral(
            "CREATE TABLE IF NOT EXISTS metadata ("
            "key TEXT PRIMARY KEY,"
            "value TEXT)"), error))
        return false;

    return true;
}

bool RecordDatabase::setMetadata(QSqlDatabase &db, const QString &key, const QString &value, QString *error)
{
    QSqlQuery query(db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO metadata(key, value) VALUES(?, ?)"));
    query.addBindValue(key);
    query.addBindValue(value);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    return true;
}

QString RecordDatabase::metadata(QSqlDatabase &db, const QString &key, const QString &defaultValue)
{
    QSqlQuery query(db);
    query.prepare(QStringLiteral("SELECT value FROM metadata WHERE key=?"));
    query.addBindValue(key);
    if (query.exec() && query.next())
        return query.value(0).toString();
    return defaultValue;
}

bool RecordDatabase::insertEvent(QSqlDatabase &db, qint64 timestampMs, int eventType, int eventLevel,
                                 const QString &message, quint64 relatedSequence, QString *error)
{
    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "INSERT INTO events(timestamp_ms,event_type,event_level,message,related_sequence) "
        "VALUES(?,?,?,?,?)"));
    query.addBindValue(timestampMs);
    query.addBindValue(eventType);
    query.addBindValue(eventLevel);
    query.addBindValue(message);
    query.addBindValue(QVariant::fromValue<qlonglong>(static_cast<qlonglong>(relatedSequence)));
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    return true;
}

} // namespace PressureRecord
