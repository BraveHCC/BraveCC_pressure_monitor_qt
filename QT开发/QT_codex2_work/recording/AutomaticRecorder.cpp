#include "AutomaticRecorder.h"

#include "RecordDatabase.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace PressureRecord {

namespace {
const int kRetentionHours = 168;
const qint64 kMiB = 1024 * 1024;

QDateTime hourStart(const QDateTime &dt)
{
    const QDate d = dt.date();
    const QTime t(dt.time().hour(), 0, 0, 0);
    return QDateTime(d, t, dt.timeSpec());
}

QString compactTime(const QDateTime &dt)
{
    return dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QStringLiteral("--");
}
}

AutomaticRecorder::AutomaticRecorder(QObject *parent)
    : QObject(parent),
      m_connectionName(QStringLiteral("automatic_recorder_%1").arg(reinterpret_cast<quintptr>(this))),
      m_state(Idle),
      m_initialized(false)
{
}

AutomaticRecorder::~AutomaticRecorder()
{
    closeDatabase();
}

void AutomaticRecorder::initialize(const QString &basePath)
{
    m_basePath = basePath + QStringLiteral("/automatic");
    QDir().mkpath(m_basePath);
    m_initialized = true;
    cleanupExpiredFiles();
    updateStatus();
}

void AutomaticRecorder::startMeasurement()
{
    if (!m_initialized)
        return;
    if (m_state == Recording || m_state == WaitingForData)
        return;
    m_state = WaitingForData;
    m_latestTime = QDateTime();
    emit message(QStringLiteral("已按下开始测量，自动回溯记录正在等待第一条有效数据。"));
    updateStatus();
}

void AutomaticRecorder::stopMeasurement()
{
    if (m_state == Idle || m_state == Stopped)
        return;
    if (m_db.isOpen()) {
        RecordDatabase::insertEvent(m_db, QDateTime::currentMSecsSinceEpoch(), 2, 0,
                                    QStringLiteral("MEASUREMENT_STOPPED"));
    }
    closeDatabase();
    m_state = Stopped;
    emit message(QStringLiteral("自动回溯记录已停止。"));
    updateStatus();
}

bool AutomaticRecorder::isMeasurementActive() const
{
    return m_state == WaitingForData || m_state == Recording || m_state == DataGap;
}

void AutomaticRecorder::appendSample(const PressureSample &sample)
{
    if (!isMeasurementActive())
        return;

    const QDateTime sampleTime = QDateTime::fromMSecsSinceEpoch(sample.timestampMs);
    if (m_state == WaitingForData || !m_db.isOpen() || hourStart(sampleTime) != m_currentHour) {
        if (!openHourFile(sampleTime)) {
            m_state = StorageError;
            updateStatus();
            return;
        }
        if (m_state == WaitingForData) {
            RecordDatabase::insertEvent(m_db, sample.timestampMs, 1, 0, QStringLiteral("MEASUREMENT_STARTED"), sample.sequence);
        }
    }

    if (!insertSample(sample)) {
        m_state = StorageError;
        updateStatus();
        return;
    }

    m_state = Recording;
    m_latestTime = sampleTime;
    if (!m_earliestTime.isValid() || sampleTime < m_earliestTime)
        m_earliestTime = sampleTime;
    cleanupExpiredFiles();
    updateStatus();
}

void AutomaticRecorder::noteDataGap()
{
    if (!isMeasurementActive())
        return;
    m_lastGapTime = QDateTime::currentDateTime();
    if (m_db.isOpen())
        RecordDatabase::insertEvent(m_db, m_lastGapTime.toMSecsSinceEpoch(), 10, 1, QStringLiteral("DATA_GAP"));
    m_state = DataGap;
    updateStatus();
}

QString AutomaticRecorder::filePathForHour(const QDateTime &dt) const
{
    return QDir(m_basePath).filePath(QStringLiteral("auto_%1.sqlite").arg(hourStart(dt).toString(QStringLiteral("yyyyMMdd_HH"))));
}

bool AutomaticRecorder::openHourFile(const QDateTime &dt)
{
    const QDateTime h = hourStart(dt);
    const QString path = filePathForHour(dt);
    if (m_db.isOpen() && path == m_currentPath)
        return true;

    closeDatabase();

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(path);
    if (!m_db.open()) {
        emit message(QStringLiteral("自动记录数据库打开失败：%1").arg(m_db.lastError().text()));
        closeDatabase();
        return false;
    }

    QString error;
    if (!RecordDatabase::initializeSchema(m_db, &error)) {
        emit message(QStringLiteral("自动记录数据库初始化失败：%1").arg(error));
        closeDatabase();
        return false;
    }

    RecordDatabase::setMetadata(m_db, QStringLiteral("file_role"), QStringLiteral("automatic"));
    RecordDatabase::setMetadata(m_db, QStringLiteral("hour_start"), h.toString(Qt::ISODate));
    RecordDatabase::setMetadata(m_db, QStringLiteral("version"), QStringLiteral("1"));

    m_currentPath = path;
    m_currentHour = h;
    emit message(QStringLiteral("自动记录文件：%1").arg(QFileInfo(path).fileName()));
    return true;
}

void AutomaticRecorder::closeDatabase()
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
    m_currentPath.clear();
    m_currentHour = QDateTime();
}

bool AutomaticRecorder::insertSample(const PressureSample &sample)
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
    if (!query.exec()) {
        emit message(QStringLiteral("自动记录写入失败：%1").arg(query.lastError().text()));
        return false;
    }
    return true;
}

QString AutomaticRecorder::storageDirectory() const
{
    return m_basePath;
}

QString AutomaticRecorder::currentFilePath() const
{
    return m_db.isOpen() ? m_currentPath : QString();
}

void AutomaticRecorder::protectExportFiles(const QStringList &paths)
{
    for (const QString &path : paths)
        m_exportProtectedPaths.insert(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
}

void AutomaticRecorder::releaseExportFiles(const QStringList &paths)
{
    for (const QString &path : paths)
        m_exportProtectedPaths.remove(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    cleanupExpiredFiles();
    updateStatus();
}

void AutomaticRecorder::cleanupExpiredFiles()
{
    if (m_basePath.isEmpty())
        return;
    const QDateTime threshold = QDateTime::currentDateTime().addSecs(-kRetentionHours * 3600);
    QDir dir(m_basePath);
    const QFileInfoList files = dir.entryInfoList(QStringList() << QStringLiteral("auto_*.sqlite"), QDir::Files, QDir::Name);
    for (const QFileInfo &info : files) {
        const QString base = info.completeBaseName(); // auto_yyyyMMdd_HH
        const QString stamp = base.mid(QStringLiteral("auto_").size());
        const QDateTime fileHour = QDateTime::fromString(stamp, QStringLiteral("yyyyMMdd_HH"));
        const QString absolutePath = QDir::cleanPath(info.absoluteFilePath());
        if (m_exportProtectedPaths.contains(absolutePath))
            continue;
        if (fileHour.isValid() && fileHour.addSecs(3600) < threshold) {
            QFile::remove(info.absoluteFilePath());
            QFile::remove(info.absoluteFilePath() + QStringLiteral("-wal"));
            QFile::remove(info.absoluteFilePath() + QStringLiteral("-shm"));
        }
    }
}

qint64 AutomaticRecorder::directorySizeBytes() const
{
    qint64 total = 0;
    QDir dir(m_basePath);
    const QFileInfoList files = dir.entryInfoList(QStringList() << QStringLiteral("auto_*.sqlite") << QStringLiteral("auto_*.sqlite-wal") << QStringLiteral("auto_*.sqlite-shm"), QDir::Files);
    for (const QFileInfo &info : files)
        total += info.size();
    return total;
}

QString AutomaticRecorder::stateText() const
{
    switch (m_state) {
    case Idle: return QStringLiteral("未开始测量");
    case WaitingForData: return QStringLiteral("等待有效数据");
    case Recording: return QStringLiteral("正在自动记录");
    case DataGap: return QStringLiteral("数据中断");
    case Stopped: return QStringLiteral("测量已停止");
    case StorageError: return QStringLiteral("自动记录异常");
    }
    return QStringLiteral("未知");
}

AutomaticStatus AutomaticRecorder::status() const
{
    AutomaticStatus s;
    s.stateText = stateText();
    s.currentFile = m_currentPath.isEmpty() ? QStringLiteral("--") : QFileInfo(m_currentPath).fileName();
    s.earliestTime = compactTime(m_earliestTime);
    s.latestTime = compactTime(m_latestTime);
    s.lastGapTime = compactTime(m_lastGapTime);
    s.usedMiB = static_cast<double>(directorySizeBytes()) / static_cast<double>(kMiB);
    s.quotaMiB = 512.0;
    return s;
}

void AutomaticRecorder::updateStatus()
{
    emit statusChanged(status());
}

} // namespace PressureRecord
