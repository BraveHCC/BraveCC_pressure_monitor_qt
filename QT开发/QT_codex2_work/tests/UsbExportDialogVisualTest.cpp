#include "../ui/UsbExportDialog.h"

#include <QApplication>
#include <QDateTime>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    PressureExport::RecordExportSource source;
    source.slot = 1;
    source.state = QStringLiteral("OCCUPIED");
    source.name = QStringLiteral("压力测试记录");
    source.remark = QStringLiteral("1024×600界面验证");
    source.startTimeIso = QDateTime::currentDateTime().addSecs(-1800).toString(Qt::ISODate);
    source.endTimeIso = QDateTime::currentDateTime().toString(Qt::ISODate);
    source.durationMs = 1800000;
    source.sampleCount = 3600;
    source.sourceFileBytes = 2 * 1024 * 1024;
    source.sourceDatabasePath = QStringLiteral("/tmp/visual-test.sqlite");

    UsbExportDialog dialog(source);
    dialog.show();
    QTimer::singleShot(12000, &app, &QApplication::quit);
    return app.exec();
}