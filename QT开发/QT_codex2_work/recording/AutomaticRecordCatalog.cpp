#include "AutomaticRecordCatalog.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include <algorithm>

namespace PressureRecord {

QVector<PressureExport::AutomaticHourRecord> AutomaticRecordCatalog::scan(
    const QString &directory, const QString &activeFilePath)
{
    QVector<PressureExport::AutomaticHourRecord> records;
    QDir dir(directory);
    const QFileInfoList files = dir.entryInfoList(QStringList() << QStringLiteral("auto_*.sqlite"),
                                                   QDir::Files, QDir::Name);
    const QRegularExpression pattern(QStringLiteral("^auto_(\\d{8})_(\\d{2})\\.sqlite$"));
    const QString cleanActivePath = QFileInfo(activeFilePath).canonicalFilePath();

    for (const QFileInfo &info : files) {
        const QRegularExpressionMatch match = pattern.match(info.fileName());
        if (!match.hasMatch())
            continue;

        PressureExport::AutomaticHourRecord record;
        record.hourStart = QDateTime::fromString(match.captured(1) + match.captured(2),
                                                 QStringLiteral("yyyyMMddHH"));
        record.sourceDatabasePath = info.absoluteFilePath();
        record.sourceFileBytes = info.size();
        const QString canonicalPath = info.canonicalFilePath();
        record.active = !cleanActivePath.isEmpty() && canonicalPath == cleanActivePath;

        if (!record.hourStart.isValid()) {
            record.warning = QStringLiteral("文件名中的日期或小时无效");
            records.append(record);
            continue;
        }

        const QString connectionName = QStringLiteral("auto_catalog_%1")
            .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
            db.setDatabaseName(record.sourceDatabasePath);
            if (!db.open()) {
                record.warning = QStringLiteral("数据库无法打开：%1").arg(db.lastError().text());
            } else {
                QSqlQuery query(db);
                if (query.exec(QStringLiteral(
                        "SELECT COUNT(*), MIN(timestamp_ms), MAX(timestamp_ms) FROM samples"))
                    && query.next()) {
                    record.sampleCount = query.value(0).toLongLong();
                    const qint64 firstMs = query.value(1).toLongLong();
                    const qint64 lastMs = query.value(2).toLongLong();
                    if (record.sampleCount > 0) {
                        record.firstSampleTime = QDateTime::fromMSecsSinceEpoch(firstMs);
                        record.lastSampleTime = QDateTime::fromMSecsSinceEpoch(lastMs);
                        record.valid = true;
                    } else {
                        record.warning = QStringLiteral("该小时文件中没有压力数据");
                    }
                } else {
                    record.warning = QStringLiteral("无法读取样本表：%1").arg(query.lastError().text());
                }
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(connectionName);
        records.append(record);
    }

    std::sort(records.begin(), records.end(), [](const PressureExport::AutomaticHourRecord &a,
                                                  const PressureExport::AutomaticHourRecord &b) {
        return a.hourStart > b.hourStart;
    });
    return records;
}

} // namespace PressureRecord
