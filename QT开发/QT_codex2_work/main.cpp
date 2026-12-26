#include "MainWindow.h"
#include "BootSplashWidget.h"

#include <QApplication>
#include <QFont>
#include <QTimer>

#include <memory>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QFont applicationFont(QStringLiteral("文泉驿正黑"));
    applicationFont.setPixelSize(15);
    app.setFont(applicationFont);

    BootSplashWidget splash;
    splash.showFullScreen();
    splash.start(3000);

    std::unique_ptr<MainWindow> window;
    bool splashAnimationFinished = false;
    bool mainWindowRevealRequested = false;
    bool mainWindowRevealed = false;

    auto revealMainWindow = [&]() {
        if (mainWindowRevealed || !window)
            return;

        mainWindowRevealed = true;

        // Put the already-painted main window immediately beneath the
        // always-on-top splash first. Closing the splash is the final action,
        // so the desktop is never the topmost visible surface in between.
        window->raise();
        window->activateWindow();
        splash.close();
    };

    auto ensureMainWindow = [&]() -> MainWindow * {
        if (window)
            return window.get();

        window.reset(new MainWindow);
        QObject::connect(window.get(), &MainWindow::firstFrameReady, &app, [&]() {
            if (!splashAnimationFinished || !mainWindowRevealRequested)
                return;

            // Give X11/the compositor one short event-loop guard after Qt has
            // completed the first paint before uncovering the main window.
            QTimer::singleShot(40, &app, revealMainWindow);
        });
        return window.get();
    };

    // Construct the main window while the splash remains on top. This keeps
    // serial discovery, record initialization and widget construction off the
    // visible transition path. The MainWindow showEvent recalculates the large
    // numeric font after its final full-screen geometry is available.
    QTimer::singleShot(100, &app, [&]() {
        ensureMainWindow();
    });

    QObject::connect(&splash, &BootSplashWidget::finished, &app, [&]() {
        splashAnimationFinished = true;
        MainWindow *mainWindow = ensureMainWindow();
        mainWindowRevealRequested = true;
        mainWindow->showFullScreen();

        // Product-safety fallback: never leave the application permanently on
        // the splash if a platform plugin unexpectedly omits the paint event.
        QTimer::singleShot(1500, &app, revealMainWindow);
    });

    return app.exec();
}
