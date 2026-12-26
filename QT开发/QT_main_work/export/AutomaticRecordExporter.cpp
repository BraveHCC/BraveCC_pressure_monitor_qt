#include "AutomaticRecordExporter.h"

#include "UsbStorageManager.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStorageInfo>
#include <QSet>
#include <QThread>
#include <QUuid>
#include <QVariant>

#include <functional>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace PressureExport {

namespace {

const qint64 kMiB = 1024 * 1024;

QString sqlQuoted(QString value)
{
    value.replace(QLatin1Char('\''), QStringLiteral("''"));
    return QStringLiteral("'%1'").arg(value);
}

bool pathInside(const QString &child, const QString &parent)
{
    const QString cleanChild = QDir::cleanPath(child);
    QString cleanParent = QDir::cleanPath(parent);
    if (!cleanParent.endsWith(QDir::separator()))
        cleanParent += QDir::separator();
    return cleanChild.startsWith(cleanParent);
}

bool removeTemporaryDirectory(const QString &path, const QString &parent)
{
    if (path.isEmpty() || !pathInside(path, parent))
        return false;
    QDir dir(path);
    return !dir.exists() || dir.removeRecursively();
}

bool flushFile(QFile &file, QString *error)
{
    if (!file.flush()) {
        if (error)
            *error = QStringLiteral("文件刷新失败：%1").arg(file.errorString());
        return false;
    }
#ifdef Q_OS_UNIX
    if (file.handle() >= 0 && ::fsync(file.handle()) != 0) {
        if (error)
            *error = QStringLiteral("文件同步到U盘失败");
        return false;
    }
#endif
    return true;
}

bool writeFileAtomically(const QString &finalPath, const QByteArray &data, QString *error)
{
    const QString partPath = finalPath + QStringLiteral(".part");
    QFile::remove(partPath);
    QFile file(partPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法创建文件：%1").arg(file.errorString());
        return false;
    }
    if (file.write(data) != data.size() || !flushFile(file, error)) {
        file.close();
        QFile::remove(partPath);
        return false;
    }
    file.close();
    QFile::remove(finalPath);
    if (!QFile::rename(partPath, finalPath)) {
        if (error)
            *error = QStringLiteral("无法完成文件重命名：%1").arg(QFileInfo(finalPath).fileName());
        QFile::remove(partPath);
        return false;
    }
    return true;
}

QString csvEscape(QString value)
{
    const bool quote = value.contains(QLatin1Char(',')) || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\r')) || value.contains(QLatin1Char('\n'));
    value.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return quote ? QStringLiteral("\"%1\"").arg(value) : value;
}

QByteArray csvLine(const QStringList &fields)
{
    QStringList escaped;
    for (const QString &field : fields)
        escaped.append(csvEscape(field));
    return escaped.join(QLatin1Char(',')).toUtf8() + QByteArray("\r\n");
}

QString preciseDouble(const QVariant &value)
{
    return QString::number(value.toDouble(), 'g', 17);
}

QString sha256File(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法读取校验文件：%1").arg(file.errorString());
        return QString();
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        const QByteArray block = file.read(1024 * 1024);
        if (block.isEmpty() && file.error() != QFile::NoError) {
            if (error)
                *error = QStringLiteral("读取校验文件失败：%1").arg(file.errorString());
            return QString();
        }
        hash.addData(block);
    }
    return QString::fromLatin1(hash.result().toHex());
}

bool createSnapshot(const QString &sourcePath, const QString &snapshotPath, QString *error)
{
    QFile::remove(snapshotPath);
    const QString connectionName = QStringLiteral("auto_snapshot_%1")
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=10000"));
        db.setDatabaseName(sourcePath);
        if (!db.open()) {
            if (error)
                *error = QStringLiteral("无法打开自动记录文件：%1").arg(db.lastError().text());
        } else {
            QSqlQuery query(db);
            const QString command = QStringLiteral("VACUUM INTO %1").arg(sqlQuoted(snapshotPath));
            if (!query.exec(command)) {
                if (error)
                    *error = QStringLiteral("创建一致性快照失败：%1").arg(query.lastError().text());
            } else {
                ok = QFileInfo(snapshotPath).exists() && QFileInfo(snapshotPath).size() > 0;
                if (!ok && error)
                    *error = QStringLiteral("快照文件没有成功生成");
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connectionName);
    if (!ok)
        QFile::remove(snapshotPath);
    return ok;
}

bool snapshotStats(const QString &path, qint64 *count, QDateTime *first, QDateTime *last,
                   QString *error)
{
    const QString connectionName = QStringLiteral("auto_stats_%1")
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        db.setDatabaseName(path);
        if (!db.open()) {
            if (error)
                *error = db.lastError().text();
        } else {
            QSqlQuery query(db);
            if (query.exec(QStringLiteral("SELECT COUNT(*), MIN(timestamp_ms), MAX(timestamp_ms) FROM samples"))
                && query.next()) {
                *count = query.value(0).toLongLong();
                if (*count > 0) {
                    *first = QDateTime::fromMSecsSinceEpoch(query.value(1).toLongLong());
                    *last = QDateTime::fromMSecsSinceEpoch(query.value(2).toLongLong());
                }
                ok = true;
            } else if (error) {
                *error = query.lastError().text();
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connectionName);
    return ok;
}

bool exportCsv(const QString &databasePath, const QString &destination, qint64 expectedRows,
               QString *sha256, qint64 *rowsWritten, QString *error,
               const std::function<void(int)> &progress)
{
    const QString partPath = destination + QStringLiteral(".part");
    QFile::remove(partPath);
    QFile csv(partPath);
    if (!csv.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法创建CSV文件：%1").arg(csv.errorString());
        return false;
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    const QByteArray bom("ï»¿", 3);
    const QByteArray header = csvLine(QStringList()
        << QStringLiteral("timestamp") << QStringLiteral("timestamp_ms")
        << QStringLiteral("sequence") << QStringLiteral("raw_pressure_kpa")
        << QStringLiteral("pressure_kpa") << QStringLiteral("full_scale_kpa")
        << QStringLiteral("percentage_fs") << QStringLiteral("tare_offset_kpa")
        << QStringLiteral("display_unit") << QStringLiteral("alarm_level")
        << QStringLiteral("data_quality") << QStringLiteral("source_type")
        << QStringLiteral("serial_connected") << QStringLiteral("overload"));
    if (csv.write(bom) != bom.size() || csv.write(header) != header.size()) {
        if (error)
            *error = QStringLiteral("写入CSV表头失败：%1").arg(csv.errorString());
        return false;
    }
    hash.addData(bom);
    hash.addData(header);

    const QString connectionName = QStringLiteral("auto_csv_%1")
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    bool ok = false;
    qint64 rows = 0;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        db.setDatabaseName(databasePath);
        if (!db.open()) {
            if (error)
                *error = QStringLiteral("无法读取快照数据库：%1").arg(db.lastError().text());
        } else {
            QSqlQuery query(db);
            query.setForwardOnly(true);
            if (!query.exec(QStringLiteral(
                    "SELECT timestamp_ms,sequence,raw_pressure_kpa,pressure_kpa,full_scale_kpa,"
                    "percentage_fs,tare_offset_kpa,display_unit,alarm_level,data_quality,source_type,"
                    "serial_connected,overload FROM samples ORDER BY id"))) {
                if (error)
                    *error = QStringLiteral("读取自动记录数据失败：%1").arg(query.lastError().text());
            } else {
                ok = true;
                while (query.next()) {
                    if (QThread::currentThread()->isInterruptionRequested()) {
                        if (error)
                            *error = QStringLiteral("导出已取消");
                        ok = false;
                        break;
                    }
                    const qint64 timestampMs = query.value(0).toLongLong();
                    const QByteArray line = csvLine(QStringList()
                        << QDateTime::fromMSecsSinceEpoch(timestampMs).toString(Qt::ISODateWithMs)
                        << QString::number(timestampMs)
                        << query.value(1).toString()
                        << preciseDouble(query.value(2)) << preciseDouble(query.value(3))
                        << preciseDouble(query.value(4)) << preciseDouble(query.value(5))
                        << preciseDouble(query.value(6)) << query.value(7).toString()
                        << query.value(8).toString() << query.value(9).toString()
                        << query.value(10).toString() << query.value(11).toString()
                        << query.value(12).toString());
                    if (csv.write(line) != line.size()) {
                        if (error)
                            *error = QStringLiteral("写入CSV失败：%1").arg(csv.errorString());
                        ok = false;
                        break;
                    }
                    hash.addData(line);
                    ++rows;
                    if (rows % 500 == 0 && expectedRows > 0)
                        progress(qMin(100, static_cast<int>(rows * 100 / expectedRows)));
                }
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connectionName);

    if (ok && rows != expectedRows) {
        if (error)
            *error = QStringLiteral("CSV行数校验失败：数据库%1条，CSV%2条").arg(expectedRows).arg(rows);
        ok = false;
    }
    if (ok)
        ok = flushFile(csv, error);
    csv.close();
    if (!ok) {
        QFile::remove(partPath);
        return false;
    }
    QFile::remove(destination);
    if (!QFile::rename(partPath, destination)) {
        if (error)
            *error = QStringLiteral("无法完成CSV文件重命名");
        QFile::remove(partPath);
        return false;
    }
    *sha256 = QString::fromLatin1(hash.result().toHex());
    *rowsWritten = rows;
    progress(100);
    return true;
}

QString uniqueExportName(const QString &parent, const QDateTime &time)
{
    const QString base = QStringLiteral("export_%1").arg(time.toString(QStringLiteral("yyyyMMdd_HHmmss")));
    if (!QDir(parent).exists(base))
        return base;
    for (int i = 2; i < 1000; ++i) {
        const QString candidate = QStringLiteral("%1_%2").arg(base).arg(i, 2, 10, QLatin1Char('0'));
        if (!QDir(parent).exists(candidate))
            return candidate;
    }
    return base + QStringLiteral("_") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
}

} // namespace

AutomaticRecordExporter::AutomaticRecordExporter(QObject *parent)
    : QObject(parent)
{
}

void AutomaticRecordExporter::exportRecords(const AutomaticExportRequest &request)
{
    if (request.sources.isEmpty()) {
        emit finished(false, QStringLiteral("没有选择自动记录时间段"), QString());
        return;
    }
    if (request.targetVolume.mountPath.isEmpty() || request.targetVolume.readOnly) {
        emit finished(false, QStringLiteral("目标U盘不可写"), QString());
        return;
    }

    qint64 sourceBytes = 0;
    for (const AutomaticHourRecord &source : request.sources) {
        if (!source.valid || !QFileInfo::exists(source.sourceDatabasePath)) {
            emit finished(false, QStringLiteral("自动记录文件无效或已不存在：%1")
                          .arg(QFileInfo(source.sourceDatabasePath).fileName()), QString());
            return;
        }
        sourceBytes += source.sourceFileBytes;
    }
    const qint64 requiredBytes = sourceBytes * 3 + 20 * kMiB;
    QStorageInfo storage(request.targetVolume.mountPath);
    storage.refresh();
    if (!storage.isValid() || !storage.isReady()) {
        emit finished(false, QStringLiteral("U盘已断开或未就绪"), QString());
        return;
    }
    if (storage.bytesAvailable() < requiredBytes) {
        emit finished(false, QStringLiteral("U盘空间不足，保守估算需要%1，可用%2")
                      .arg(UsbStorageManager::formatBytes(requiredBytes),
                           UsbStorageManager::formatBytes(storage.bytesAvailable())), QString());
        return;
    }

    const QString exportRoot = QDir(request.targetVolume.mountPath)
        .filePath(QStringLiteral("PressureMonitorExport/Automatic"));
    if (!QDir().mkpath(exportRoot)) {
        emit finished(false, QStringLiteral("无法在U盘中创建自动记录导出目录"), QString());
        return;
    }

    const QDateTime exportTime = request.exportCutoffTime.isValid()
        ? request.exportCutoffTime : QDateTime::currentDateTime();
    const QString finalName = uniqueExportName(exportRoot, exportTime);
    const QString tempName = QStringLiteral(".%1_%2.exporting")
        .arg(finalName, QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    const QString tempPath = QDir(exportRoot).filePath(tempName);
    if (!QDir().mkpath(tempPath)) {
        emit finished(false, QStringLiteral("无法创建导出临时目录"), QString());
        return;
    }

    QJsonArray rootRecords;
    qint64 totalRows = 0;
    QString error;
    bool success = true;

    for (int index = 0; index < request.sources.size() && success; ++index) {
        if (QThread::currentThread()->isInterruptionRequested()) {
            error = QStringLiteral("导出已取消");
            success = false;
            break;
        }
        const AutomaticHourRecord &source = request.sources.at(index);
        const QString timeText = source.hourStart.toString(QStringLiteral("yyyy-MM-dd HH:00"));
        emit progressChanged(index * 100 / request.sources.size(),
                             QStringLiteral("正在创建快照：%1（%2/%3小时）")
                             .arg(timeText).arg(index + 1).arg(request.sources.size()));

        const QString dateDir = QDir(tempPath).filePath(source.hourStart.toString(QStringLiteral("yyyyMMdd")));
        const QString hourDir = QDir(dateDir).filePath(source.hourStart.toString(QStringLiteral("HH")));
        if (!QDir().mkpath(hourDir)) {
            error = QStringLiteral("无法创建%1的导出目录").arg(timeText);
            success = false;
            break;
        }

        const QString snapshotPart = QDir(hourDir).filePath(QStringLiteral("pressure_record.sqlite.part"));
        if (!createSnapshot(source.sourceDatabasePath, snapshotPart, &error)) {
            error = QStringLiteral("%1：%2").arg(timeText, error);
            success = false;
            break;
        }

        qint64 snapshotRows = 0;
        QDateTime firstTime;
        QDateTime lastTime;
        if (!snapshotStats(snapshotPart, &snapshotRows, &firstTime, &lastTime, &error)) {
            error = QStringLiteral("%1快照校验失败：%2").arg(timeText, error);
            success = false;
            break;
        }

        QString csvHash;
        qint64 csvRows = 0;
        const QString csvPath = QDir(hourDir).filePath(QStringLiteral("pressure_data.csv"));
        if (!exportCsv(snapshotPart, csvPath, snapshotRows, &csvHash, &csvRows, &error,
                       [this, index, &request, timeText](int localPercent) {
            const int total = (index * 100 + localPercent) / request.sources.size();
            emit progressChanged(total, QStringLiteral("正在导出：%1（%2/%3小时）")
                                 .arg(timeText).arg(index + 1).arg(request.sources.size()));
        })) {
            error = QStringLiteral("%1：%2").arg(timeText, error);
            success = false;
            break;
        }

        QString sqliteHash;
        QString sqliteFileName;
        if (request.includeSqlite) {
            const QString sqlitePath = QDir(hourDir).filePath(QStringLiteral("pressure_record.sqlite"));
            QFile::remove(sqlitePath);
            if (!QFile::rename(snapshotPart, sqlitePath)) {
                error = QStringLiteral("%1：无法完成SQLite快照文件重命名").arg(timeText);
                success = false;
                break;
            }
            sqliteHash = sha256File(sqlitePath, &error);
            if (sqliteHash.isEmpty()) {
                success = false;
                break;
            }
            sqliteFileName = QStringLiteral("pressure_record.sqlite");
        } else {
            QFile::remove(snapshotPart);
        }

        QJsonObject item;
        item.insert(QStringLiteral("hour_start"), source.hourStart.toString(Qt::ISODate));
        item.insert(QStringLiteral("first_sample_time"), firstTime.toString(Qt::ISODateWithMs));
        item.insert(QStringLiteral("last_sample_time"), lastTime.toString(Qt::ISODateWithMs));
        item.insert(QStringLiteral("sample_count"), static_cast<double>(snapshotRows));
        item.insert(QStringLiteral("source_state"), source.active
                    ? QStringLiteral("active_snapshot") : QStringLiteral("completed_hour"));
        if (source.active)
            item.insert(QStringLiteral("snapshot_cutoff_time"), exportTime.toString(Qt::ISODateWithMs));
        item.insert(QStringLiteral("csv_file"), QStringLiteral("pressure_data.csv"));
        item.insert(QStringLiteral("csv_sha256"), csvHash);
        if (request.includeSqlite) {
            item.insert(QStringLiteral("sqlite_file"), sqliteFileName);
            item.insert(QStringLiteral("sqlite_sha256"), sqliteHash);
        }
        item.insert(QStringLiteral("relative_path"), QStringLiteral("%1/%2")
                    .arg(source.hourStart.toString(QStringLiteral("yyyyMMdd")),
                         source.hourStart.toString(QStringLiteral("HH"))));

        const QByteArray hourManifest = QJsonDocument(item).toJson(QJsonDocument::Indented);
        if (!writeFileAtomically(QDir(hourDir).filePath(QStringLiteral("manifest.json")),
                                 hourManifest, &error)) {
            success = false;
            break;
        }
        rootRecords.append(item);
        totalRows += snapshotRows;
    }

    if (success) {
        QJsonObject manifest;
        manifest.insert(QStringLiteral("product"), QStringLiteral("PressureMonitor"));
        manifest.insert(QStringLiteral("record_type"), QStringLiteral("automatic"));
        manifest.insert(QStringLiteral("export_version"), 1);
        manifest.insert(QStringLiteral("export_time"), exportTime.toString(Qt::ISODateWithMs));
        QSet<QDate> selectedDates;
        QDateTime rangeStart;
        QDateTime rangeEnd;
        for (const AutomaticHourRecord &source : request.sources) {
            selectedDates.insert(source.hourStart.date());
            if (!rangeStart.isValid() || source.hourStart < rangeStart)
                rangeStart = source.hourStart;
            const QDateTime hourEnd = source.hourStart.addSecs(3599);
            if (!rangeEnd.isValid() || hourEnd > rangeEnd)
                rangeEnd = hourEnd;
        }
        manifest.insert(QStringLiteral("selected_day_count"), selectedDates.size());
        manifest.insert(QStringLiteral("selected_hour_count"), request.sources.size());
        manifest.insert(QStringLiteral("range_start"), rangeStart.toString(Qt::ISODate));
        manifest.insert(QStringLiteral("range_end"), rangeEnd.toString(Qt::ISODate));
        manifest.insert(QStringLiteral("update_interval_ms"), 500);
        manifest.insert(QStringLiteral("base_unit"), QStringLiteral("kPa"));
        manifest.insert(QStringLiteral("total_sample_count"), static_cast<double>(totalRows));
        manifest.insert(QStringLiteral("include_sqlite"), request.includeSqlite);
        manifest.insert(QStringLiteral("records"), rootRecords);
        success = writeFileAtomically(QDir(tempPath).filePath(QStringLiteral("manifest.json")),
                                      QJsonDocument(manifest).toJson(QJsonDocument::Indented), &error);
    }

    if (success) {
        const QByteArray readme = QStringLiteral(
            "PressureMonitor 自动记录导出\r\n"
            "数据按照日期/小时保存。pressure_data.csv可用于Excel、MATLAB、Python或Origin分析。\r\n"
            "manifest.json包含导出范围、样本数量和SHA-256校验值。\r\n").toUtf8();
        success = writeFileAtomically(QDir(tempPath).filePath(QStringLiteral("README.txt")), readme, &error);
    }

    if (success)
        QProcess::execute(QStringLiteral("sync"), QStringList());

    const QString finalPath = QDir(exportRoot).filePath(finalName);
    if (success && !QDir(exportRoot).rename(tempName, finalName)) {
        error = QStringLiteral("无法将临时目录转换为正式导出目录");
        success = false;
    }

    if (!success) {
        removeTemporaryDirectory(tempPath, exportRoot);
        emit finished(false, error.isEmpty() ? QStringLiteral("自动记录导出失败") : error, QString());
        return;
    }

    emit progressChanged(100, QStringLiteral("自动记录导出完成"));
    emit finished(true, QStringLiteral("已成功导出%1个小时，共%2条数据")
                  .arg(request.sources.size()).arg(totalRows), finalPath);
}

} // namespace PressureExport
