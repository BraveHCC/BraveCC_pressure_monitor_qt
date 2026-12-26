#include "MainWindow.h"
#include "PressureTrendWidget.h"
#include "input_simulate.h"

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QMetaObject>
#include <QPixmap>
#include <QTextStream>
#include <QTimer>
#include <QVector>

namespace {
bool sendPressure(MainWindow &window, double pressureKPa)
{
    return QMetaObject::invokeMethod(&window, "handleSerialLine", Qt::DirectConnection,
                                     Q_ARG(QString, QStringLiteral("P:%1 kPa").arg(pressureKPa, 0, 'f', 4)))
        && QMetaObject::invokeMethod(&window, "appendTrendSample", Qt::DirectConnection);
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    MainWindow window;
    QTextStream out(stdout);
    QLabel *valueLabel = window.findChild<QLabel *>(QStringLiteral("pressureValueLabel"));
    QLabel *alarmLabel = window.findChild<QLabel *>(QStringLiteral("pressureAlarmLabel"));
    QComboBox *unitCombo = window.findChild<QComboBox *>(QStringLiteral("pressureUnitCombo"));
    QTimer *blinkTimer = window.findChild<QTimer *>(QStringLiteral("overloadBlinkTimer"));
    PressureTrendWidget *trend = window.findChild<PressureTrendWidget *>();
    if (!valueLabel || !alarmLabel || !unitCombo || !blinkTimer || !trend)
        return 10;

    if (valueLabel->width() != 256 || unitCombo->width() != 81)
        return 12;

    sendPressure(window, 25.1234);
    if (valueLabel->text() != QStringLiteral("25.1234") || !valueLabel->styleSheet().contains(QStringLiteral("#2563eb")))
        return 1;

    QMetaObject::invokeMethod(&window, "setZeroOffset", Qt::DirectConnection);
    sendPressure(window, 27.1234);
    if (valueLabel->text() != QStringLiteral("2.0000"))
        return 2;

    QMetaObject::invokeMethod(&window, "cancelZeroOffset", Qt::DirectConnection);
    sendPressure(window, 1200.0);
    if (valueLabel->text() != QStringLiteral("1200.0000") || !alarmLabel->text().contains(QStringLiteral("100% - 200% FS")))
        return 3;

    sendPressure(window, 2000.0);
    if (valueLabel->text() != QStringLiteral("2000.0000") || !blinkTimer->isActive()
        || !alarmLabel->text().contains(QStringLiteral("200% FS"))
        || alarmLabel->text().contains(QStringLiteral("\u6570\u663e\u6b63\u5728\u95ea\u70c1")))
        return 4;

    sendPressure(window, 5000.0);
    if (!alarmLabel->text().contains(QStringLiteral("500% FS")))
        return 5;

    sendPressure(window, -100.0);
    if (blinkTimer->isActive() || alarmLabel->text() != QStringLiteral("\u6d4b\u91cf\u6b63\u5e38"))
        return 6;

    sendPressure(window, -150.0);
    if (!alarmLabel->text().contains(QStringLiteral("100% - 200% FS")))
        return 7;

    const QList<QComboBox *> combos = window.findChildren<QComboBox *>();
    QComboBox *timeCombo = nullptr;
    for (QComboBox *combo : combos) {
        if (combo->findData(30) >= 0 && combo->findData(300) >= 0) {
            timeCombo = combo;
            break;
        }
    }
    if (!timeCombo)
        return 8;
    timeCombo->setCurrentIndex(timeCombo->findData(30));
    if (trend->timeWindowSeconds() != 30)
        return 9;


    InputSimulate simulator;
    QVector<double> simulatedPressures;
    QObject::connect(&simulator, &InputSimulate::pressureGenerated,
                     [&simulatedPressures](double pressureKPa) { simulatedPressures.append(pressureKPa); });
    simulator.setRangeKPa(-100.0, 1000.0);
    simulator.start();
    simulator.stop();
    for (int i = 0; i < 50; ++i)
        QMetaObject::invokeMethod(&simulator, "generateOneSample", Qt::DirectConnection);

    bool sawOverrange = false;
    bool sawOverload = false;
    bool sawBurst = false;
    bool restartedAfterBurst = false;
    for (int i = 0; i < simulatedPressures.size(); ++i) {
        const double pressure = simulatedPressures.at(i);
        sawOverrange = sawOverrange || qFuzzyCompare(pressure + 1.0, 1101.0);
        sawOverload = sawOverload || qFuzzyCompare(pressure + 1.0, 2001.0);
        if (qFuzzyCompare(pressure + 1.0, 5001.0))
            sawBurst = true;
        else if (sawBurst && qFuzzyCompare(pressure + 1.0, 801.0))
            restartedAfterBurst = true;
    }
    if (simulatedPressures.isEmpty() || !qFuzzyCompare(simulatedPressures.first() + 1.0, 801.0)
        || !sawOverrange || !sawOverload || !sawBurst || !restartedAfterBurst)
        return 11;
    if (qEnvironmentVariableIsSet("PRESSURE_MONITOR_CAPTURE_4700")) {
        sendPressure(window, 4700.0);
        window.show();
        app.processEvents();
        window.grab().save(QStringLiteral("/tmp/pressure_monitor_4700_offscreen.png"));
    }
    out << "PASS sensor range, color gradient, overload blink, burst warning, tare, and time-window tests\n";
    out.flush();
    return 0;
}
