#include "MainWindow.h"

#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTextStream>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    MainWindow window;
    window.show();
    app.processEvents();

    QTextStream out(stdout);
    QStackedWidget *stack = window.findChild<QStackedWidget *>(QStringLiteral("mainPageStack"));
    QPushButton *debugButton = window.findChild<QPushButton *>(QStringLiteral("debugPageButton"));
    QPushButton *displayButton = window.findChild<QPushButton *>(QStringLiteral("displayPageButton"));
    if (!stack || !debugButton || !displayButton)
        return 10;
    if (stack->count() != 2 || stack->currentIndex() != 1 || !displayButton->isChecked())
        return 11;

    debugButton->click();
    app.processEvents();
    if (stack->currentIndex() != 0 || !debugButton->isChecked())
        return 12;

    QWidget *debugPage = stack->currentWidget();
    if (!debugPage || debugPage->findChildren<QComboBox *>().size() < 2
        || debugPage->findChildren<QDoubleSpinBox *>().size() != 1)
        return 13;
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex1_debug_page_offscreen.png")))
        return 14;

    displayButton->click();
    app.processEvents();
    if (stack->currentIndex() != 1 || !displayButton->isChecked())
        return 15;
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex1_display_page_offscreen.png")))
        return 16;

    out << "PASS two-page navigation, default display page, and debug controls\n";
    return 0;
}
