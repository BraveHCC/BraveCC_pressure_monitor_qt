#include "BootSplashWidget.h"
#include <QApplication>
#include <QTimer>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    BootSplashWidget splash;
    splash.resize(1024, 600);
    splash.show();
    splash.start(10000);
    QTimer::singleShot(1800, [&]() {
        splash.grab().save(QStringLiteral("/tmp/QT_codex2_boot_splash.png"));
        app.quit();
    });
    return app.exec();
}