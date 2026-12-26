#ifndef AUTOMATICRECORDER_H
#define AUTOMATICRECORDER_H

#include "PressureSample.h"

#include <QObject>
#include <QDateTime>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QSet>

namespace PressureRecord {

struct AutomaticStatus
{
    QString stateText;
    QString currentFile;
    QString earliestTime;
    QString latestTime;
    QString lastGapTime;
    double usedMiB = 0.0;
    double quotaMiB = 512.0;
};

class AutomaticRecorder : public QObject
{
    Q_OBJECT
public:
    explicit AutomaticRecorder(QObject *parent = nullptr);
    ~AutomaticRecorder() override;

    void initialize(const QString &basePath);
    void startMeasurement();
    void stopMeasurement();
    void appendSample(const PressureSample &sample);
    void noteDataGap();
    bool isMeasurementActive() const;
    AutomaticStatus status() const;
    QString storageDirectory() const;
    QString currentFilePath() const;
    void protectExportFiles(const QStringList &paths);
    void releaseExportFiles(const QStringList &paths);

signals:
    void statusChanged(const PressureRecord::AutomaticStatus &status);
    void message(const QString &text);

private:
    enum State { Idle, WaitingForData, Recording, DataGap, Stopped, StorageError };

    QString stateText() const;
    QString filePathForHour(const QDateTime &dt) const;
    bool openHourFile(const QDateTime &dt);
    void closeDatabase();
    bool insertSample(const PressureSample &sample);
    void cleanupExpiredFiles();
    void updateStatus();
    qint64 directorySizeBytes() const;

private:
    QString m_basePath;
    QString m_currentPath;
    QString m_connectionName;
    QSqlDatabase m_db;
    State m_state;
    QDateTime m_currentHour;
    QDateTime m_earliestTime;
    QDateTime m_latestTime;
    QDateTime m_lastGapTime;
    bool m_initialized;
    QSet<QString> m_exportProtectedPaths;
};

} // namespace PressureRecord

#endif // AUTOMATICRECORDER_H
