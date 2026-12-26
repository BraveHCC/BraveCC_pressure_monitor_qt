#include "RecordExporter.h"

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
#include <QVariant>
#include <QUuid>

#include <functional>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace PressureExport {

namespace {

const qint64 kMiB = 1024 * 1024;

bool isExportableState(const QString &state)
{
    return state == QStringLiteral("OCCUPIED")
        || state == QStringLiteral("FULL")
        || state == QStringLiteral("ABNORMAL_END");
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
            *error = QStringLiteral("文件同步到U盘失败。");
        return false;
    }
#endif
    return true;
}

bool writeAll(QFile &file, const QByteArray &data, QString *error)
{
    if (file.write(data) != data.size()) {
        if (error)
            *error = QStringLiteral("写入文件失败：%1").arg(file.errorString());
        return false;
    }
    return true;
}

QString csvEscape(QString value)
{
    const bool needsQuotes = value.contains(QLatin1Char(','))
        || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\r'))
        || value.contains(QLatin1Char('\n'));
    value.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return needsQuotes ? QStringLiteral("\"%1\"").arg(value) : value;
}

QByteArray csvLine(const QStringList &fields)
{
    QStringList escaped;
    escaped.reserve(fields.size());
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

bool pathInside(const QString &child, const QString &parent)
{
    const QString cleanChild = QDir::cleanPath(child);
    QString cleanParent = QDir::cleanPath(parent);
    if (!cleanParent.endsWith(QDir::separator()))
        cleanParent += QDir::separator();
    return cleanChild.startsWith(cleanParent);
}

bool removeTemporaryDirectory(const QString &path, const QString &exportParent)
{
    if (path.isEmpty() || !pathInside(path, exportParent))
        return false;
    QDir dir(path);
    return !dir.exists() || dir.removeRecursively();
}

bool exportCsv(const RecordExportRequest &request,
               const QString &destination,
               QString *sha256,
               qint64 *rowsWritten,
               QString *error,
               const std::function<void(int)> &progress)
{
    QFile csv(destination);
    if (!csv.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法创建CSV文件：%1").arg(csv.errorString());
        return false;
    }

    QCryptographicHash csvHash(QCryptographicHash::Sha256);
    const QByteArray bom("\xEF\xBB\xBF", 3);
    const QByteArray header = csvLine(QStringList()
        << QStringLiteral("timestamp")
        << QStringLiteral("timestamp_ms")
        << QStringLiteral("sequence")
        << QStringLiteral("raw_pressure_kpa")
        << QStringLiteral("pressure_kpa")
        << QStringLiteral("full_scale_kpa")
        << QStringLiteral("percentage_fs")
        << QStringLiteral("tare_offset_kpa")
        << QStringLiteral("display_unit")
        << QStringLiteral("alarm_level")
        << QStringLiteral("data_quality")
        << QStringLiteral("source_type")
        << QStringLiteral("serial_connected")
        << QStringLiteral("overload"));
    if (!writeAll(csv, bom, error) || !writeAll(csv, header, error))
        return false;
    csvHash.addData(bom);
    csvHash.addData(header);

    const QString connectionName = QStringLiteral("record_export_%1")
                                       .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    db.setDatabaseName(request.source.sourceDatabasePath);

    bool ok = true;
    qint64 totalRows = 0;
    qint64 written = 0;
    QString localError;
    if (!db.open()) {
        localError = QStringLiteral("无法只读打开记录数据库：%1").arg(db.lastError().text());
        ok = false;
    }

    if (ok) {
        QSqlQuery countQuery(db);
        if (!countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM samples")) || !countQuery.next()) {
            localError = QStringLiteral("无法统计数据库记录数：%1").arg(countQuery.lastError().text());
            ok = false;
        } else {
            totalRows = countQuery.value(0).toLongLong();
            if (totalRows != request.source.sampleCount) {
                localError = QStringLiteral("记录数据库在导出前发生变化（期望%1条，实际%2条），已停止导出。")
                                 .arg(request.source.sampleCount)
                                 .arg(totalRows);
                ok = false;
            }
        }
    }

    if (ok) {
        QSqlQuery query(db);
        query.setForwardOnly(true);
        const QString sql = QStringLiteral(
            "SELECT timestamp_ms,sequence,raw_pressure_kpa,pressure_kpa,full_scale_kpa,percentage_fs,"
            "tare_offset_kpa,display_unit,alarm_level,data_quality,source_type,serial_connected,overload "
            "FROM samples ORDER BY id");
        if (!query.exec(sql)) {
            localError = QStringLiteral("读取记录数据失败：%1").arg(query.lastError().text());
            ok = false;
        } else {
            while (query.next()) {
                const qint64 timestampMs = query.value(0).toLongLong();
                const QDateTime timestamp = QDateTime::fromMSecsSinceEpoch(timestampMs);
                const QByteArray row = csvLine(QStringList()
                    << timestamp.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))
                    << QString::number(timestampMs)
                    << query.value(1).toString()
                    << preciseDouble(query.value(2))
                    << preciseDouble(query.value(3))
                    << preciseDouble(query.value(4))
                    << preciseDouble(query.value(5))
                    << preciseDouble(query.value(6))
                    << query.value(7).toString()
                    << query.value(8).toString()
                    << query.value(9).toString()
                    << query.value(10).toString()
                    << query.value(11).toString()
                    << query.value(12).toString());
                if (!writeAll(csv, row, &localError)) {
                    ok = false;
                    break;
                }
                csvHash.addData(row);
                ++written;
                if ((written % 250) == 0 || written == totalRows) {
                    const int value = totalRows > 0
                        ? static_cast<int>((written * 100) / totalRows)
                        : 100;
                    progress(value);
                }
            }
        }
    }

    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName);

    if (ok && written != totalRows) {
        localError = QStringLiteral("CSV行数校验失败（数据库%1条，已写入%2条）。")
                         .arg(totalRows)
                         .arg(written);
        ok = false;
    }
    if (ok && !flushFile(csv, &localError))
        ok = false;
    csv.close();

    if (!ok) {
        if (error)
            *error = localError;
        return false;
    }
    if (sha256)
        *sha256 = QString::fromLatin1(csvHash.result().toHex());
    if (rowsWritten)
        *rowsWritten = written;
    return true;
}

bool copySqliteWithVerification(const QString &source,
                                const QString &destination,
                                QString *sourceHash,
                                QString *destinationHash,
                                QString *error,
                                const std::function<void(int)> &progress)
{
    QFile input(source);
    QFile output(destination);
    if (!input.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法读取原始SQLite文件：%1").arg(input.errorString());
        return false;
    }
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法创建SQLite副本：%1").arg(output.errorString());
        return false;
    }

    const qint64 total = input.size();
    qint64 copied = 0;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!input.atEnd()) {
        const QByteArray block = input.read(1024 * 1024);
        if (block.isEmpty() && input.error() != QFile::NoError) {
            if (error)
                *error = QStringLiteral("读取原始SQLite文件失败：%1").arg(input.errorString());
            return false;
        }
        if (!writeAll(output, block, error))
            return false;
        hash.addData(block);
        copied += block.size();
        progress(total > 0 ? static_cast<int>((copied * 100) / total) : 100);
    }
    if (!flushFile(output, error))
        return false;
    output.close();
    input.close();

    const QString srcHash = QString::fromLatin1(hash.result().toHex());
    const QString dstHash = sha256File(destination, error);
    if (dstHash.isEmpty())
        return false;
    if (srcHash != dstHash) {
        if (error)
            *error = QStringLiteral("SQLite复制校验失败，源文件与U盘副本不一致。");
        return false;
    }
    if (sourceHash)
        *sourceHash = srcHash;
    if (destinationHash)
        *destinationHash = dstHash;
    return true;
}

bool writeJsonFile(const QString &path, const QJsonObject &object, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法创建manifest.json：%1").arg(file.errorString());
        return false;
    }
    if (!writeAll(file, QJsonDocument(object).toJson(QJsonDocument::Indented), error))
        return false;
    return flushFile(file, error);
}

bool writeReadme(const QString &path, const RecordExportRequest &request, QString *error)
{
    const RecordExportSource &source = request.source;
    QString text;
    text += QStringLiteral("PressureMonitor 压力记录导出说明\r\n");
    text += QStringLiteral("================================\r\n\r\n");
    text += QStringLiteral("分组：第%1组\r\n").arg(source.slot, 2, 10, QLatin1Char('0'));
    text += QStringLiteral("状态：%1\r\n").arg(source.state);
    text += QStringLiteral("名称：%1\r\n").arg(source.name.isEmpty() ? QStringLiteral("--") : source.name);
    text += QStringLiteral("备注：%1\r\n").arg(source.remark.isEmpty() ? QStringLiteral("--") : source.remark);
    text += QStringLiteral("开始时间：%1\r\n").arg(source.startTimeIso);
    text += QStringLiteral("结束时间：%1\r\n").arg(source.endTimeIso);
    text += QStringLiteral("采样间隔：%1 ms\r\n").arg(source.updateIntervalMs);
    text += QStringLiteral("数据点数：%1\r\n\r\n").arg(source.sampleCount);
    text += QStringLiteral("pressure_data.csv：完整压力数据，UTF-8 BOM编码，可使用Excel或分析软件打开。\r\n");
    if (request.includeSqlite)
        text += QStringLiteral("pressure_record.sqlite：树莓派保存的完整原始SQLite记录数据库副本。\r\n");
    text += QStringLiteral("manifest.json：导出元数据与SHA-256校验值。\r\n");
    text += QStringLiteral("README.txt：本说明文件。\r\n\r\n");
    text += QStringLiteral("Base unit: kPa. CSV values retain database precision.\r\n");

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法创建README.txt：%1").arg(file.errorString());
        return false;
    }
    if (!writeAll(file, text.toUtf8(), error))
        return false;
    return flushFile(file, error);
}

} // namespace

RecordExporter::RecordExporter(QObject *parent)
    : QObject(parent)
{
}

void RecordExporter::exportRecord(const RecordExportRequest &request)
{
    QString tempPath;
    QString exportParent;
    auto fail = [this, &tempPath, &exportParent](const QString &message) {
        if (!tempPath.isEmpty() && !exportParent.isEmpty())
            removeTemporaryDirectory(tempPath, exportParent);
        emit finished(false, message, QString());
    };

    emit progressChanged(2, QStringLiteral("正在检查记录与U盘..."));
    if (!isExportableState(request.source.state)) {
        fail(QStringLiteral("仅可导出已停止且包含记录的分组。"));
        return;
    }
    if (request.source.slot < 1 || request.source.slot > 10
        || request.source.sourceDatabasePath.isEmpty()
        || !QFileInfo::exists(request.source.sourceDatabasePath)) {
        fail(QStringLiteral("记录源文件无效或不存在。"));
        return;
    }

    QStorageInfo storage(request.targetVolume.mountPath);
    storage.refresh();
    if (!storage.isValid() || !storage.isReady()) {
        fail(QStringLiteral("U盘已断开或尚未挂载。"));
        return;
    }
    if (storage.isReadOnly()) {
        fail(QStringLiteral("U盘为只读状态，无法导出。"));
        return;
    }
    const QString mountRoot = QDir::cleanPath(storage.rootPath());
    if (mountRoot != QDir::cleanPath(request.targetVolume.mountPath)) {
        fail(QStringLiteral("U盘挂载位置已变化，请刷新后重新选择。"));
        return;
    }

    const qint64 requiredBytes = request.source.sourceFileBytes * 3 + 10 * kMiB;
    if (storage.bytesAvailable() < requiredBytes) {
        fail(QStringLiteral("U盘剩余空间不足。至少需要%1 MB，当前可用%2 MB。")
                 .arg(QString::number(requiredBytes / static_cast<double>(kMiB), 'f', 1))
                 .arg(QString::number(storage.bytesAvailable() / static_cast<double>(kMiB), 'f', 1)));
        return;
    }

    const QString exportRoot = QDir(mountRoot).filePath(QStringLiteral("PressureMonitorExport"));
    const QFileInfo exportRootInfo(exportRoot);
    if (exportRootInfo.exists() && !exportRootInfo.isDir()) {
        fail(QStringLiteral("U盘根目录中存在名为 PressureMonitorExport 的普通文件，请更名后重试。"));
        return;
    }
    if (!QDir().mkpath(exportRoot)) {
        fail(QStringLiteral("无法在U盘中创建 PressureMonitorExport 文件夹。"));
        return;
    }

    const QDateTime exportTime = QDateTime::currentDateTime();
    const QString dateName = exportTime.toString(QStringLiteral("yyyyMMdd"));
    exportParent = QDir(exportRoot).filePath(dateName);
    if (!QDir().mkpath(exportParent)) {
        fail(QStringLiteral("无法创建导出日期文件夹。"));
        return;
    }

    const QString baseName = QStringLiteral("slot_%1_%2")
                                 .arg(request.source.slot, 2, 10, QLatin1Char('0'))
                                 .arg(exportTime.toString(QStringLiteral("yyyyMMdd_HHmmss")));
    QString finalName = baseName;
    int suffix = 2;
    while (QFileInfo::exists(QDir(exportParent).filePath(finalName)))
        finalName = QStringLiteral("%1_%2").arg(baseName).arg(suffix++, 2, 10, QLatin1Char('0'));

    QString tempName = QStringLiteral(".%1.exporting").arg(finalName);
    while (QFileInfo::exists(QDir(exportParent).filePath(tempName)))
        tempName = QStringLiteral(".%1.exporting_%2").arg(finalName).arg(suffix++, 2, 10, QLatin1Char('0'));
    tempPath = QDir(exportParent).filePath(tempName);
    if (!pathInside(tempPath, exportParent) || !QDir().mkpath(tempPath)) {
        fail(QStringLiteral("无法创建安全导出临时目录。"));
        return;
    }

    const QString csvPart = QDir(tempPath).filePath(QStringLiteral("pressure_data.csv.part"));
    QString csvHash;
    qint64 csvRows = 0;
    QString error;
    emit progressChanged(8, QStringLiteral("正在生成完整CSV数据..."));
    if (!exportCsv(request, csvPart, &csvHash, &csvRows, &error,
                   [this](int value) {
                       emit progressChanged(8 + value * 47 / 100,
                                            QStringLiteral("正在生成完整CSV数据... %1%").arg(value));
                   })) {
        fail(error);
        return;
    }

    const QString csvFinal = QDir(tempPath).filePath(QStringLiteral("pressure_data.csv"));
    if (!QFile::rename(csvPart, csvFinal)) {
        fail(QStringLiteral("无法完成CSV临时文件重命名。"));
        return;
    }

    QString sqliteSourceHash;
    QString sqliteDestinationHash;
    QString sqliteFinal;
    if (request.includeSqlite) {
        emit progressChanged(56, QStringLiteral("正在复制完整SQLite数据库..."));
        const QString sqlitePart = QDir(tempPath).filePath(QStringLiteral("pressure_record.sqlite.part"));
        if (!copySqliteWithVerification(request.source.sourceDatabasePath,
                                        sqlitePart,
                                        &sqliteSourceHash,
                                        &sqliteDestinationHash,
                                        &error,
                                        [this](int value) {
                                            emit progressChanged(56 + value * 19 / 100,
                                                                 QStringLiteral("正在复制SQLite数据库... %1%").arg(value));
                                        })) {
            fail(error);
            return;
        }
        sqliteFinal = QDir(tempPath).filePath(QStringLiteral("pressure_record.sqlite"));
        if (!QFile::rename(sqlitePart, sqliteFinal)) {
            fail(QStringLiteral("无法完成SQLite临时文件重命名。"));
            return;
        }
    }

    emit progressChanged(80, QStringLiteral("正在生成导出清单并校验..."));
    QJsonObject manifest;
    manifest.insert(QStringLiteral("product"), QStringLiteral("PressureMonitor"));
    manifest.insert(QStringLiteral("export_version"), QStringLiteral("1.0"));
    manifest.insert(QStringLiteral("export_time"), exportTime.toString(Qt::ISODateWithMs));
    manifest.insert(QStringLiteral("slot"), request.source.slot);
    manifest.insert(QStringLiteral("state"), request.source.state);
    manifest.insert(QStringLiteral("name"), request.source.name);
    manifest.insert(QStringLiteral("remark"), request.source.remark);
    manifest.insert(QStringLiteral("start_time"), request.source.startTimeIso);
    manifest.insert(QStringLiteral("end_time"), request.source.endTimeIso);
    manifest.insert(QStringLiteral("duration_ms"), static_cast<double>(request.source.durationMs));
    manifest.insert(QStringLiteral("sample_count"), static_cast<double>(csvRows));
    manifest.insert(QStringLiteral("update_interval_ms"), request.source.updateIntervalMs);
    manifest.insert(QStringLiteral("base_unit"), request.source.baseUnit);
    manifest.insert(QStringLiteral("stop_reason"), request.source.stopReason);

    QJsonArray files;
    QJsonObject csvEntry;
    csvEntry.insert(QStringLiteral("name"), QStringLiteral("pressure_data.csv"));
    csvEntry.insert(QStringLiteral("sha256"), csvHash);
    csvEntry.insert(QStringLiteral("data_rows"), static_cast<double>(csvRows));
    files.append(csvEntry);
    if (request.includeSqlite) {
        QJsonObject sqliteEntry;
        sqliteEntry.insert(QStringLiteral("name"), QStringLiteral("pressure_record.sqlite"));
        sqliteEntry.insert(QStringLiteral("sha256"), sqliteDestinationHash);
        sqliteEntry.insert(QStringLiteral("source_sha256"), sqliteSourceHash);
        sqliteEntry.insert(QStringLiteral("bytes"), static_cast<double>(QFileInfo(sqliteFinal).size()));
        files.append(sqliteEntry);
    }
    manifest.insert(QStringLiteral("files"), files);

    const QString manifestPart = QDir(tempPath).filePath(QStringLiteral("manifest.json.part"));
    if (!writeJsonFile(manifestPart, manifest, &error)) {
        fail(error);
        return;
    }
    if (!QFile::rename(manifestPart, QDir(tempPath).filePath(QStringLiteral("manifest.json")))) {
        fail(QStringLiteral("无法完成manifest.json临时文件重命名。"));
        return;
    }

    const QString readmePart = QDir(tempPath).filePath(QStringLiteral("README.txt.part"));
    if (!writeReadme(readmePart, request, &error)) {
        fail(error);
        return;
    }
    if (!QFile::rename(readmePart, QDir(tempPath).filePath(QStringLiteral("README.txt")))) {
        fail(QStringLiteral("无法完成README.txt临时文件重命名。"));
        return;
    }

    emit progressChanged(95, QStringLiteral("正在同步U盘，请勿拔出..."));
    QProcess::execute(QStringLiteral("sync"), QStringList());

    const QString finalPath = QDir(exportParent).filePath(finalName);
    if (QFileInfo::exists(finalPath) || !QDir(exportParent).rename(tempName, finalName)) {
        fail(QStringLiteral("无法将临时导出目录提交为最终目录。"));
        return;
    }
    tempPath.clear();
    QProcess::execute(QStringLiteral("sync"), QStringList());

    emit progressChanged(100, QStringLiteral("导出完成"));
    emit finished(true,
                  QStringLiteral("第%1组已成功导出，共%2条数据。")
                      .arg(request.source.slot, 2, 10, QLatin1Char('0'))
                      .arg(csvRows),
                  finalPath);
}

} // namespace PressureExport