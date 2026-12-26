#include "../export/AutomaticRecordExporter.h"
#include "../recording/AutomaticRecordCatalog.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUuid>
#include <QDebug>

namespace {

bool createDatabase(const QString &path, const QDateTime &hour, int rows,
                    bool keepOpen, QString *connectionName)
{
    const QString name = QStringLiteral("test_writer_%1")
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    db.setDatabaseName(path);
    if (!db.open()) {
        qCritical() << db.lastError().text();
        return false;
    }
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("PRAGMA journal_mode=WAL"))
        || !q.exec(QStringLiteral(
            "CREATE TABLE samples (id INTEGER PRIMARY KEY AUTOINCREMENT, timestamp_ms INTEGER NOT NULL,"
            "sequence INTEGER NOT NULL, raw_pressure_kpa REAL NOT NULL, pressure_kpa REAL NOT NULL,"
            "full_scale_kpa REAL NOT NULL, percentage_fs REAL NOT NULL, tare_offset_kpa REAL NOT NULL,"
            "display_unit INTEGER NOT NULL, alarm_level INTEGER NOT NULL, data_quality INTEGER NOT NULL,"
            "source_type INTEGER NOT NULL, serial_connected INTEGER NOT NULL, overload INTEGER NOT NULL)"))
        || !q.exec(QStringLiteral("CREATE TABLE metadata(key TEXT PRIMARY KEY,value TEXT)"))) {
        qCritical() << q.lastError().text();
        return false;
    }
    q.prepare(QStringLiteral(
        "INSERT INTO samples(timestamp_ms,sequence,raw_pressure_kpa,pressure_kpa,full_scale_kpa,"
        "percentage_fs,tare_offset_kpa,display_unit,alarm_level,data_quality,source_type,serial_connected,overload)"
        "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)"));
    for (int i = 0; i < rows; ++i) {
        q.addBindValue(hour.toMSecsSinceEpoch() + i * 500);
        q.addBindValue(i + 1);
        q.addBindValue(100.0 + i);
        q.addBindValue(100.0 + i);
        q.addBindValue(1000.0);
        q.addBindValue((100.0 + i) / 10.0);
        q.addBindValue(0.0);
        q.addBindValue(1);
        q.addBindValue(0);
        q.addBindValue(0);
        q.addBindValue(0);
        q.addBindValue(1);
        q.addBindValue(0);
        if (!q.exec()) {
            qCritical() << q.lastError().text();
            return false;
        }
    }
    if (keepOpen) {
        *connectionName = name;
    } else {
        q.finish();
        q = QSqlQuery();
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    }
    return true;
}

int csvRows(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return -1;
    int lines = 0;
    while (!file.atEnd()) {
        file.readLine();
        ++lines;
    }
    return qMax(0, lines - 1);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir sourceDir;
    QTemporaryDir usbDir;
    if (!sourceDir.isValid() || !usbDir.isValid())
        return 1;

    const QDateTime hour1(QDate(2026, 7, 16), QTime(10, 0));
    const QDateTime hour2(QDate(2026, 7, 16), QTime(11, 0));
    const QString file1 = QDir(sourceDir.path()).filePath(QStringLiteral("auto_20260716_10.sqlite"));
    const QString file2 = QDir(sourceDir.path()).filePath(QStringLiteral("auto_20260716_11.sqlite"));
    QString activeConnection;
    QString unused;
    if (!createDatabase(file1, hour1, 17, false, &unused)
        || !createDatabase(file2, hour2, 23, true, &activeConnection)) {
        return 2;
    }

    const QVector<PressureExport::AutomaticHourRecord> records =
        PressureRecord::AutomaticRecordCatalog::scan(sourceDir.path(), file2);
    if (records.size() != 2 || !records.at(0).active || records.at(0).sampleCount != 23
        || records.at(1).sampleCount != 17) {
        qCritical() << "catalog mismatch" << records.size();
        return 3;
    }

    PressureExport::AutomaticExportRequest request;
    request.sources = records;
    request.targetVolume.mountPath = usbDir.path();
    request.targetVolume.devicePath = QStringLiteral("/dev/test");
    request.targetVolume.label = QStringLiteral("TEST_USB");
    request.includeSqlite = true;
    request.exportCutoffTime = QDateTime(QDate(2026, 7, 17), QTime(9, 30, 15));

    PressureExport::AutomaticRecordExporter exporter;
    bool success = false;
    QString message;
    QString outputPath;
    QObject::connect(&exporter, &PressureExport::AutomaticRecordExporter::finished,
                     [&](bool ok, const QString &text, const QString &path) {
        success = ok;
        message = text;
        outputPath = path;
    });
    exporter.exportRecords(request);
    if (!success) {
        qCritical() << message;
        return 4;
    }

    const QString csv1 = QDir(outputPath).filePath(QStringLiteral("20260716/10/pressure_data.csv"));
    const QString csv2 = QDir(outputPath).filePath(QStringLiteral("20260716/11/pressure_data.csv"));
    const QString db1 = QDir(outputPath).filePath(QStringLiteral("20260716/10/pressure_record.sqlite"));
    const QString db2 = QDir(outputPath).filePath(QStringLiteral("20260716/11/pressure_record.sqlite"));
    if (csvRows(csv1) != 17 || csvRows(csv2) != 23 || !QFileInfo::exists(db1) || !QFileInfo::exists(db2)) {
        qCritical() << "output mismatch" << csvRows(csv1) << csvRows(csv2);
        return 5;
    }

    QFile manifestFile(QDir(outputPath).filePath(QStringLiteral("manifest.json")));
    if (!manifestFile.open(QIODevice::ReadOnly))
        return 6;
    const QJsonObject manifest = QJsonDocument::fromJson(manifestFile.readAll()).object();
    if (manifest.value(QStringLiteral("selected_hour_count")).toInt() != 2
        || manifest.value(QStringLiteral("total_sample_count")).toInt() != 40) {
        qCritical() << "manifest mismatch" << manifest;
        return 7;
    }

    qInfo().noquote() << QStringLiteral("SUCCESS %1").arg(message);
    qInfo().noquote() << QStringLiteral("OUTPUT=%1").arg(outputPath);
    qInfo() << "VERIFIED_ROWS=40";

    {
        QSqlDatabase activeDb = QSqlDatabase::database(activeConnection);
        activeDb.close();
    }
    QSqlDatabase::removeDatabase(activeConnection);
    return 0;
}
