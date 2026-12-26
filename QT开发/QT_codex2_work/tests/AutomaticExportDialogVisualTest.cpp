#include "../ui/AutomaticExportDialog.h"

#include <QApplication>
#include <QDir>
#include <QPainter>
#include <QPixmap>
#include <QTimer>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    AutomaticExportDialog dialog(QDir::home().filePath(QStringLiteral(".local/share/PressureMonitor/automatic")),
                                 QString());
    dialog.show();
    QTimer::singleShot(500, &app, [&]() {
        QPixmap pixmap(dialog.size());
        dialog.render(&pixmap);
        pixmap.save(QDir::home().filePath(QStringLiteral("QT_codex2_auto_export_dialog.png")));
        app.quit();
    });
    return app.exec();
}
