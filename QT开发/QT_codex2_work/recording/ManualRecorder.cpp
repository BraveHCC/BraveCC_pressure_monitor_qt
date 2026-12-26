#include "ManualRecorder.h"

#include "RecordDatabase.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace PressureRecord {

namespace {
const int kSlotCount = 10;
const int kMaxHours = 8;
const qint64 kMiB = 1024 * 1024;
const qint64 kSlotQuotaBytes = 24 * kMiB;

QString isoNow()
{
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}

QString displayTime(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt.isValid() ? dt.toString(QStringLiteral("MM-dd HH:mm")) : QStringLiteral("--");
}

QString durationText(const QDateTime &start, const QDateTime &end)
{
    if (!start.isValid())
        return QStringLiteral("--");
    const qint64 secs = start.secsTo(end.isValid() ? end : QDateTime::currentDateTime());
    const qint64 h = secs / 3600;
    const qint64 m = (secs % 3600) / 60;
    const qint64 s = secs % 60;
    return QStringLiteral("%1:%2:%3").arg(h, 2, 10, QLatin1Char('0')).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
}
}

ManualRecorder::ManualRecorder(QObject *parent)
    : QObject(parent),
      m_connectionName(QStringLiteral("manual_recorder_%1").arg(reinterpret_cast<quintptr>(this))),
      m_activeSlot(0),
      m_activeSampleCount(0),
      m_initialized(false)
{
}

ManualRecorder::~ManualRecorder()
{
    closeActiveDatabase();
}

void ManualRecorder::initialize(const QString &basePath)
{
    m_basePath = basePath + QStringLiteral("/manual");
    QDir().mkpath(m_basePath);
    QString error;
    for (int slot = 1; slot <= kSlotCount; ++slot) {
        ensureSlotFile(slot, &error);
        ManualSlotInfo info = readSlotInfo(slot);
        if (info.state == QStringLiteral("RECORDING"))
            updateSlotState(slot, QStringLiteral("ABNORMAL_END"), QStringLiteral("UNEXPECTED_SHUTDOWN"), QDateTime::currentDateTime(), nullptr);
    }
    m_initialized = true;
    emitSlots();
}

QVector<ManualSlotInfo> ManualRecorder::slotInfos() const
{
    QVector<ManualSlotInfo> out;
    for (int slot = 1; slot <= kSlotCount; ++slot)
        out.append(readSlotInfo(slot));
    return out;
}

QString ManualRecorder::slotPath(int slot) const
{
    return QDir(m_basePath).filePath(QStringLiteral("manual_slot_%1.sqlite").arg(slot, 2, 10, QLatin1Char('0')));
}

bool ManualRecorder::ensureSlotFile(int slot, QString *error)
{
    if (QFileInfo::exists(slotPath(slot))) {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("manual_check_%1_%2").arg(slot).arg(reinterpret_cast<quintptr>(this)));
        db.setDatabaseName(slotPath(slot));
        const QString conn = db.connectionName();
        if (!db.open()) {
            if (error)
                *error = db.lastError().text();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(conn);
            return false;
        }
        bool ok = RecordDatabase::initializeSchema(db, error);
        if (RecordDatabase::metadata(db, QStringLiteral("state")).isEmpty())
            RecordDatabase::setMetadata(db, QStringLiteral("state"), QStringLiteral("EMPTY"));
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(conn);
        return ok;
    }
    return resetSlotFile(slot, QStringLiteral("EMPTY"), QString(), QString(), error);
}

bool ManualRecorder::resetSlotFile(int slot, const QString &state, const QString &name, const QString &remark, QString *error)
{
    const QString target = slotPath(slot);
    const QString temp = target + QStringLiteral(".tmp");
    QFile::remove(temp);

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("manual_reset_%1_%2").arg(slot).arg(reinterpret_cast<quintptr>(this)));
    db.setDatabaseName(temp);
    const QString conn = db.connectionName();
    if (!db.open()) {
        if (error)
            *error = db.lastError().text();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(conn);
        return false;
    }

    bool ok = RecordDatabase::initializeSchema(db, error);
    if (ok) {
        RecordDatabase::setMetadata(db, QStringLiteral("file_role"), QStringLiteral("manual"));
        RecordDatabase::setMetadata(db, QStringLiteral("slot"), QString::number(slot));
        RecordDatabase::setMetadata(db, QStringLiteral("state"), state);
        RecordDatabase::setMetadata(db, QStringLiteral("name"), name);
        RecordDatabase::setMetadata(db, QStringLiteral("remark"), remark);
        RecordDatabase::setMetadata(db, QStringLiteral("sample_count"), QStringLiteral("0"));
        RecordDatabase::setMetadata(db, QStringLiteral("version"), QStringLiteral("1"));
        if (state == QStringLiteral("RECORDING")) {
            RecordDatabase::setMetadata(db, QStringLiteral("start_time"), isoNow());
            RecordDatabase::insertEvent(db, QDateTime::currentMSecsSinceEpoch(), 20, 0, QStringLiteral("MANUAL_RECORD_STARTED"));
        }
    }
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(conn);
    if (!ok) {
        QFile::remove(temp);
        return false;
    }

    const QString backup = target + QStringLiteral(".bak");
    QFile::remove(backup);
    if (QFileInfo::exists(target) && !QFile::rename(target, backup)) {
        QFile::remove(temp);
        if (error)
            *error = QStringLiteral("无法备份原分组文件");
        return false;
    }
    if (!QFile::rename(temp, target)) {
        if (QFileInfo::exists(backup))
            QFile::rename(backup, target);
        if (error)
            *error = QStringLiteral("无法替换分组文件");
        return false;
    }
    QFile::remove(backup);
    QFile::remove(target + QStringLiteral("-wal"));
    QFile::remove(target + QStringLiteral("-shm"));
    return true;
}

bool ManualRecorder::startSlot(int slot, const QString &name, const QString &remark, bool overwrite, QString *error)
{
    if (!m_initialized) {
        if (error) *error = QStringLiteral("记录模块尚未初始化");
        return false;
    }
    if (m_activeSlot != 0) {
        if (error) *error = QStringLiteral("已有手动分组正在记录");
        return false;
    }
    if (slot < 1 || slot > kSlotCount) {
        if (error) *error = QStringLiteral("分组编号无效");
        return false;
    }

    ManualSlotInfo info = readSlotInfo(slot);
    if (info.state != QStringLiteral("EMPTY") && !overwrite) {
        if (error) *error = QStringLiteral("分组已有数据，需要确认覆盖");
        return false;
    }

    if (!resetSlotFile(slot, QStringLiteral("RECORDING"), name, remark, error))
        return false;
    if (!openActiveDatabase(slot, error))
        return false;

    m_activeSlot = slot;
    m_activeStartTime = QDateTime::currentDateTime();
    m_activeSampleCount = 0;
    emit message(QStringLiteral("第%1组开始手动记录。").arg(slot, 2, 10, QLatin1Char('0')));
    emitSlots();
    return true;
}

void ManualRecorder::stopCurrent(const QString &reason)
{
    if (m_activeSlot == 0)
        return;
    const int slot = m_activeSlot;
    if (m_db.isOpen()) {
        RecordDatabase::insertEvent(m_db, QDateTime::currentMSecsSinceEpoch(), 21, 0, QStringLiteral("MANUAL_RECORD_STOPPED: ") + reason);
        setActiveMetadata(QStringLiteral("sample_count"), QString::number(m_activeSampleCount));
    }
    closeActiveDatabase();
    updateSlotState(slot, reason == QStringLiteral("USER_STOP") ? QStringLiteral("OCCUPIED") : QStringLiteral("FULL"), reason, QDateTime::currentDateTime(), nullptr);
    emit message(QStringLiteral("第%1组手动记录已停止：%2").arg(slot, 2, 10, QLatin1Char('0')).arg(reason));
    emitSlots();
}

bool ManualRecorder::deleteSlot(int slot, QString *error)
{
    if (slot == m_activeSlot) {
        if (error) *error = QStringLiteral("正在记录的分组不能删除");
        return false;
    }
    if (slot < 1 || slot > kSlotCount) {
        if (error) *error = QStringLiteral("分组编号无效");
        return false;
    }
    if (!resetSlotFile(slot, QStringLiteral("EMPTY"), QString(), QString(), error))
        return false;
    emit message(QStringLiteral("第%1组已清空。由于采用固定槽位设计，该分组仍保留在列表中。").arg(slot, 2, 10, QLatin1Char('0')));
    emitSlots();
    return true;
}

bool ManualRecorder::updateSlotMetadata(int slot, const QString &name, const QString &remark, QString *error)
{
    if (!m_initialized) {
        if (error)
            *error = QStringLiteral("记录模块尚未初始化");
        return false;
    }
    if (slot < 1 || slot > kSlotCount) {
        if (error)
            *error = QStringLiteral("分组编号无效");
        return false;
    }

    const QString savedName = name.trimmed().left(24);
    const QString savedRemark = remark.trimmed();
    bool ok = false;

    if (slot == m_activeSlot && m_db.isOpen()) {
        const bool transactionStarted = m_db.transaction();
        ok = RecordDatabase::setMetadata(m_db, QStringLiteral("name"), savedName, error)
             && RecordDatabase::setMetadata(m_db, QStringLiteral("remark"), savedRemark, error)
             && RecordDatabase::insertEvent(m_db, QDateTime::currentMSecsSinceEpoch(), 22, 0,
                                            QStringLiteral("MANUAL_METADATA_UPDATED"), 0, error);
        if (transactionStarted) {
            if (ok)
                ok = m_db.commit();
            else
                m_db.rollback();
            if (!ok && error && error->isEmpty())
                *error = m_db.lastError().text();
        }
    } else {
        if (!ensureSlotFile(slot, error))
            return false;
        const QString connectionName = QStringLiteral("manual_metadata_%1_%2")
                                           .arg(slot).arg(reinterpret_cast<quintptr>(this));
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setDatabaseName(slotPath(slot));
        if (!db.open()) {
            if (error)
                *error = db.lastError().text();
        } else {
            ok = RecordDatabase::initializeSchema(db, error);
            const bool transactionStarted = ok && db.transaction();
            ok = ok
                 && RecordDatabase::setMetadata(db, QStringLiteral("name"), savedName, error)
                 && RecordDatabase::setMetadata(db, QStringLiteral("remark"), savedRemark, error)
                 && RecordDatabase::insertEvent(db, QDateTime::currentMSecsSinceEpoch(), 22, 0,
                                                QStringLiteral("MANUAL_METADATA_UPDATED"), 0, error);
            if (transactionStarted) {
                if (ok)
                    ok = db.commit();
                else
                    db.rollback();
                if (!ok && error && error->isEmpty())
                    *error = db.lastError().text();
            }
            db.close();
        }
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
    }

    if (!ok)
        return false;

    emit message(QStringLiteral("第%1组的记录名称和备注已保存。")
                     .arg(slot, 2, 10, QLatin1Char('0')));
    emitSlots();
    return true;
}

bool ManualRecorder::openActiveDatabase(int slot, QString *error)
{
    closeActiveDatabase();
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(slotPath(slot));
    if (!m_db.open()) {
        if (error) *error = m_db.lastError().text();
        closeActiveDatabase();
        return false;
    }
    if (!RecordDatabase::initializeSchema(m_db, error)) {
        closeActiveDatabase();
        return false;
    }
    return true;
}

void ManualRecorder::closeActiveDatabase()
{
    if (m_db.isValid()) {
        if (m_db.isOpen()) {
            QSqlQuery checkpoint(m_db);
            checkpoint.exec(QStringLiteral("PRAGMA wal_checkpoint(TRUNCATE)"));
            m_db.close();
        }
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }
    m_activeSlot = 0;
    m_activeStartTime = QDateTime();
    m_activeSampleCount = 0;
}

ManualSlotInfo ManualRecorder::readSlotInfo(int slot) const
{
    ManualSlotInfo info;
    info.slot = slot;
    info.state = QStringLiteral("EMPTY");
    const QString path = slotPath(slot);
    info.fileMiB = QFileInfo(path).exists() ? QFileInfo(path).size() / static_cast<double>(kMiB) : 0.0;

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("manual_read_%1_%2").arg(slot).arg(reinterpret_cast<quintptr>(this)));
    db.setDatabaseName(path);
    const QString conn = db.connectionName();
    if (db.open()) {
        RecordDatabase::initializeSchema(db, nullptr);
        info.state = RecordDatabase::metadata(db, QStringLiteral("state"), QStringLiteral("EMPTY"));
        info.name = RecordDatabase::metadata(db, QStringLiteral("name"));
        info.remark = RecordDatabase::metadata(db, QStringLiteral("remark"));
        const QString startIso = RecordDatabase::metadata(db, QStringLiteral("start_time"));
        const QString endIso = RecordDatabase::metadata(db, QStringLiteral("end_time"));
        info.startTime = displayTime(startIso);
        info.endTime = displayTime(endIso);
        info.stopReason = RecordDatabase::metadata(db, QStringLiteral("stop_reason"));
        info.sampleCount = sampleCount(db);
        const QDateTime start = QDateTime::fromString(startIso, Qt::ISODate);
        QDateTime end = QDateTime::fromString(endIso, Qt::ISODate);
        if (slot == m_activeSlot)
            end = QDateTime::currentDateTime();
        info.duration = durationText(start, end);
    }
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(conn);
    return info;
}

int ManualRecorder::sampleCount(QSqlDatabase &db) const
{
    QSqlQuery query(db);
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM samples")) && query.next())
        return query.value(0).toInt();
    return 0;
}

bool ManualRecorder::setActiveMetadata(const QString &key, const QString &value)
{
    if (!m_db.isOpen())
        return false;
    return RecordDatabase::setMetadata(m_db, key, value);
}

bool ManualRecorder::updateSlotState(int slot, const QString &state, const QString &reason, const QDateTime &endTime, QString *error)
{
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("manual_state_%1_%2").arg(slot).arg(reinterpret_cast<quintptr>(this)));
    db.setDatabaseName(slotPath(slot));
    const QString conn = db.connectionName();
    if (!db.open()) {
        if (error) *error = db.lastError().text();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(conn);
        return false;
    }
    bool ok = RecordDatabase::initializeSchema(db, error)
              && RecordDatabase::setMetadata(db, QStringLiteral("state"), state, error)
              && RecordDatabase::setMetadata(db, QStringLiteral("stop_reason"), reason, error)
              && RecordDatabase::setMetadata(db, QStringLiteral("end_time"), endTime.toString(Qt::ISODate), error)
              && RecordDatabase::setMetadata(db, QStringLiteral("sample_count"), QString::number(sampleCount(db)), error);
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(conn);
    return ok;
}

bool ManualRecorder::loadSlotSamples(int slot, QVector<PressureSample> *samples,
                                     QString *error, int maximumPoints) const
{
    if (!samples) {
        if (error)
            *error = QStringLiteral("invalid sample output");
        return false;
    }
    samples->clear();
    if (slot < 1 || slot > kSlotCount) {
        if (error)
            *error = QStringLiteral("\u5206\u7EC4\u7F16\u53F7\u65E0\u6548");
        return false;
    }

    const QString path = slotPath(slot);
    if (!QFileInfo::exists(path)) {
        if (error)
            *error = QStringLiteral("\u8BB0\u5F55\u6587\u4EF6\u4E0D\u5B58\u5728");
        return false;
    }

    const QString connectionName = QStringLiteral("manual_replay_%1_%2_%3")
        .arg(slot)
        .arg(reinterpret_cast<quintptr>(this))
        .arg(QDateTime::currentMSecsSinceEpoch());
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    db.setDatabaseName(path);
    if (!db.open()) {
        if (error)
            *error = db.lastError().text();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    int total = 0;
    QSqlQuery countQuery(db);
    if (countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM samples")) && countQuery.next())
        total = countQuery.value(0).toInt();
    if (total <= 0) {
        if (error)
            *error = QStringLiteral("\u8BE5\u5206\u7EC4\u6CA1\u6709\u53EF\u56DE\u653E\u7684\u538B\u529B\u6570\u636E");
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    maximumPoints = qMax(100, maximumPoints);
    const int stride = qMax(1, (total + maximumPoints - 1) / maximumPoints);
    samples->reserve(qMin(total, maximumPoints + 1));

    QSqlQuery query(db);
    const bool queryOk = query.exec(QStringLiteral(
        "SELECT timestamp_ms,sequence,raw_pressure_kpa,pressure_kpa,full_scale_kpa,percentage_fs,"
        "tare_offset_kpa,display_unit,alarm_level,data_quality,source_type,serial_connected,overload "
        "FROM samples ORDER BY id"));
    if (!queryOk) {
        if (error)
            *error = query.lastError().text();
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    int row = 0;
    while (query.next()) {
        const bool keep = (row % stride == 0) || (row == total - 1);
        if (keep) {
            PressureSample sample;
            sample.timestampMs = query.value(0).toLongLong();
            sample.sequence = query.value(1).toULongLong();
            sample.rawPressureKPa = query.value(2).toDouble();
            sample.pressureKPa = query.value(3).toDouble();
            sample.fullScaleKPa = query.value(4).toDouble();
            sample.percentageFS = query.value(5).toDouble();
            sample.tareOffsetKPa = query.value(6).toDouble();
            sample.displayUnit = query.value(7).toInt();
            sample.alarmLevel = query.value(8).toInt();
            sample.dataQuality = query.value(9).toInt();
            sample.sourceType = query.value(10).toInt();
            sample.serialConnected = query.value(11).toInt();
            sample.overload = query.value(12).toInt();
            samples->append(sample);
        }
        ++row;
    }

    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName);
    return !samples->isEmpty();
}

bool ManualRecorder::exportSlotSource(int slot, PressureExport::RecordExportSource *source,
                                      QString *error) const
{
    if (!source) {
        if (error)
            *error = QStringLiteral("???????????");
        return false;
    }
    *source = PressureExport::RecordExportSource();
    if (!m_initialized) {
        if (error)
            *error = QStringLiteral("??????????");
        return false;
    }
    if (slot < 1 || slot > kSlotCount) {
        if (error)
            *error = QStringLiteral("???????");
        return false;
    }
    if (slot == m_activeSlot) {
        if (error)
            *error = QStringLiteral("???????????????????");
        return false;
    }

    const QString path = slotPath(slot);
    const QFileInfo fileInfo(path);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        if (error)
            *error = QStringLiteral("???????????");
        return false;
    }

    const QString connectionName = QStringLiteral("manual_export_info_%1_%2_%3")
                                       .arg(slot)
                                       .arg(reinterpret_cast<quintptr>(this))
                                       .arg(QDateTime::currentMSecsSinceEpoch());
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    db.setDatabaseName(path);
    if (!db.open()) {
        if (error)
            *error = QStringLiteral("??????????%1").arg(db.lastError().text());
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    PressureExport::RecordExportSource result;
    result.slot = slot;
    result.state = RecordDatabase::metadata(db, QStringLiteral("state"), QStringLiteral("EMPTY"));
    result.name = RecordDatabase::metadata(db, QStringLiteral("name"));
    result.remark = RecordDatabase::metadata(db, QStringLiteral("remark"));
    result.startTimeIso = RecordDatabase::metadata(db, QStringLiteral("start_time"));
    result.endTimeIso = RecordDatabase::metadata(db, QStringLiteral("end_time"));
    result.stopReason = RecordDatabase::metadata(db, QStringLiteral("stop_reason"));
    result.sampleCount = sampleCount(db);
    result.sourceFileBytes = fileInfo.size();
    result.sourceDatabasePath = fileInfo.absoluteFilePath();
    result.updateIntervalMs = 500;
    result.baseUnit = QStringLiteral("kPa");

    const QDateTime start = QDateTime::fromString(result.startTimeIso, Qt::ISODate);
    const QDateTime end = QDateTime::fromString(result.endTimeIso, Qt::ISODate);
    if (start.isValid() && end.isValid())
        result.durationMs = qMax<qint64>(0, start.msecsTo(end));

    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName);

    const bool exportable = result.state == QStringLiteral("OCCUPIED")
        || result.state == QStringLiteral("FULL")
        || result.state == QStringLiteral("ABNORMAL_END");
    if (!exportable) {
        if (error) {
            *error = result.state == QStringLiteral("RECORDING")
                ? QStringLiteral("???????????????????")
                : QStringLiteral("??????????????");
        }
        return false;
    }

    *source = result;
    return true;
}

void ManualRecorder::appendSample(const PressureSample &sample)
{
    if (m_activeSlot == 0 || !m_db.isOpen())
        return;
    if (!insertSample(sample)) {
        emit message(QStringLiteral("手动记录写入失败，当前分组将标记为异常结束。"));
        const int slot = m_activeSlot;
        closeActiveDatabase();
        updateSlotState(slot, QStringLiteral("ABNORMAL_END"), QStringLiteral("STORAGE_ERROR"), QDateTime::currentDateTime(), nullptr);
        emitSlots();
        return;
    }
    ++m_activeSampleCount;
    setActiveMetadata(QStringLiteral("sample_count"), QString::number(m_activeSampleCount));

    const qint64 elapsed = m_activeStartTime.secsTo(QDateTime::currentDateTime());
    if (elapsed >= kMaxHours * 3600) {
        stopCurrent(QStringLiteral("MAX_DURATION"));
        return;
    }
    if (QFileInfo(slotPath(m_activeSlot)).size() >= kSlotQuotaBytes) {
        stopCurrent(QStringLiteral("MAX_FILE_SIZE"));
        return;
    }
    emitSlots();
}

bool ManualRecorder::insertSample(const PressureSample &sample)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO samples(timestamp_ms,sequence,raw_pressure_kpa,pressure_kpa,full_scale_kpa,percentage_fs,"
        "tare_offset_kpa,display_unit,alarm_level,data_quality,source_type,serial_connected,overload) "
        "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)"));
    query.addBindValue(sample.timestampMs);
    query.addBindValue(QVariant::fromValue<qlonglong>(static_cast<qlonglong>(sample.sequence)));
    query.addBindValue(sample.rawPressureKPa);
    query.addBindValue(sample.pressureKPa);
    query.addBindValue(sample.fullScaleKPa);
    query.addBindValue(sample.percentageFS);
    query.addBindValue(sample.tareOffsetKPa);
    query.addBindValue(sample.displayUnit);
    query.addBindValue(sample.alarmLevel);
    query.addBindValue(sample.dataQuality);
    query.addBindValue(sample.sourceType);
    query.addBindValue(sample.serialConnected);
    query.addBindValue(sample.overload);
    return query.exec();
}

bool ManualRecorder::isRecording() const
{
    return m_activeSlot != 0;
}

int ManualRecorder::activeSlot() const
{
    return m_activeSlot;
}

void ManualRecorder::emitSlots()
{
    emit slotsChanged(slotInfos());
}

} // namespace PressureRecord
