#include "../../BootSplashWidget.h"
#include <QApplication>
#include <QTimer>
#include <QTextStream>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    BootSplashWidget splash;
    splash.resize(1024, 600);
    splash.show();
    splash.start(3000);
    QTimer::singleShot(1550, [&]() {
        const bool ok = splash.grab().save(QStringLiteral("/tmp/QT_codex2_boot_splash.png"));
        QTextStream(stdout) << (ok ? "SUCCESS" : "FAILED") << Qt::endl;
        app.exit(ok ? 0 : 1);
    });
    return app.exec();
}