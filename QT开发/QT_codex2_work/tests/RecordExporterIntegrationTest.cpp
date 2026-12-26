#include "../export/RecordExporter.h"
#include "../export/UsbStorageManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QFileInfo>
#include <QTimer>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() < 4) {
        qCritical() << "usage: test <source.sqlite> <sample_count> <target_mount>";
        return 2;
    }

    const QString sourcePath = app.arguments().at(1);
    const qint64 sampleCount = app.arguments().at(2).toLongLong();
    const QString mountPath = app.arguments().at(3);

    PressureExport::RecordExportRequest request;
    request.source.slot = 1;
    request.source.state = QStringLiteral("OCCUPIED");
    request.source.name = QStringLiteral("integration test");
    request.source.remark = QStringLiteral("CSV comma, quote \" and UTF-8 中文");
    request.source.startTimeIso = QDateTime::currentDateTime().addSecs(-60).toString(Qt::ISODate);
    request.source.endTimeIso = QDateTime::currentDateTime().toString(Qt::ISODate);
    request.source.durationMs = 60000;
    request.source.sampleCount = sampleCount;
    request.source.sourceDatabasePath = sourcePath;
    request.source.sourceFileBytes = QFileInfo(sourcePath).size();
    const QVector<PressureExport::UsbVolumeInfo> volumes =
        PressureExport::UsbStorageManager::mountedUsbVolumes();
    bool detected = false;
    for (const PressureExport::UsbVolumeInfo &volume : volumes) {
        if (volume.mountPath == mountPath) {
            request.targetVolume = volume;
            detected = true;
            break;
        }
    }
    if (!detected) {
        qCritical().noquote() << "Temporary USB mount was not detected:" << mountPath;
        return 3;
    }
    request.includeSqlite = true;

    PressureExport::RecordExporter exporter;
    QObject::connect(&exporter, &PressureExport::RecordExporter::progressChanged,
                     [](int percent, const QString &status) {
                         qInfo().noquote() << percent << status;
                     });
    QObject::connect(&exporter, &PressureExport::RecordExporter::finished,
                     &app, [&app](bool success, const QString &message, const QString &outputPath) {
                         qInfo().noquote() << (success ? "SUCCESS" : "FAILURE") << message;
                         qInfo().noquote() << "OUTPUT" << outputPath;
                         app.exit(success ? 0 : 1);
                     });
    QTimer::singleShot(0, &app, [&exporter, request]() {
        exporter.exportRecord(request);
    });
    return app.exec();
}