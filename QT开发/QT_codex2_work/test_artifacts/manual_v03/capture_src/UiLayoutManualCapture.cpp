#include "MainWindow.h"
#include "PressureBarWidget.h"
#include "PressureTrendWidget.h"
#include "ui/VirtualKeyboard.h"
#include "ui/RecordReplayDialog.h"
#include "recording/ManualRecorder.h"
#include "PressureProtocol.h"
#include "input_simulate.h"

#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QTextEdit>
#include <QTextStream>
#include <QTemporaryDir>
#include <QTimer>

int main(int argc, char *argv[])
{
    // UI tests must never claim a real product USB serial device on the test host.
    qputenv("PRESSURE_MONITOR_DISABLE_AUTO_SERIAL", "1");
    QApplication app(argc, argv);

    SerialManager::PortInfo targetPort;
    targetPort.portName = QStringLiteral("ttyUSB0");
    targetPort.hasVendorIdentifier = true;
    targetPort.vendorIdentifier = 0x10C4;
    targetPort.hasProductIdentifier = true;
    targetPort.productIdentifier = 0xEA60;
    if (!SerialManager::isTargetUsbSerial(targetPort)
        || SerialManager::automaticBaudRate() != 115200)
        return 90;

    SerialManager::PortInfo wrongProduct = targetPort;
    wrongProduct.productIdentifier = 0xEA61;
    if (SerialManager::isTargetUsbSerial(wrongProduct))
        return 91;

    SerialManager::PortInfo fallbackTarget;
    fallbackTarget.portName = QStringLiteral("ttyUSB1");
    fallbackTarget.systemLocation = QStringLiteral("/dev/ttyUSB1");
    fallbackTarget.description = QStringLiteral("CP2102N USB to UART Bridge Controller");
    fallbackTarget.manufacturer = QStringLiteral("Silicon Labs");
    if (!SerialManager::isTargetUsbSerial(fallbackTarget))
        return 92;

    SerialManager::PortInfo oldCh340;
    oldCh340.portName = QStringLiteral("ttyUSB0");
    oldCh340.hasVendorIdentifier = true;
    oldCh340.vendorIdentifier = 0x1A86;
    oldCh340.hasProductIdentifier = true;
    oldCh340.productIdentifier = 0x7523;
    if (SerialManager::isTargetUsbSerial(oldCh340))
        return 93;
    MainWindow window;
    // The offscreen platform defaults to 800 x 600. Force the real product
    // resolution so layout assertions match the Raspberry Pi touchscreen.
    window.resize(1024, 600);
    window.show();
    app.processEvents();

    QTextStream out(stdout);

    // Manual slot metadata must be editable for empty, occupied and actively
    // recording slots, and the edits must survive reopening the recorder.
    QTemporaryDir metadataRoot;
    if (!metadataRoot.isValid())
        return 71;
    {
        PressureRecord::ManualRecorder recorder;
        recorder.initialize(metadataRoot.path());
        QString error;
        if (!recorder.updateSlotMetadata(1, QStringLiteral("待测样品A"),
                                         QStringLiteral("空槽位备注"), &error))
            return 72;
        QVector<PressureRecord::ManualSlotInfo> infos = recorder.slotInfos();
        if (infos.isEmpty() || infos.first().name != QStringLiteral("待测样品A")
            || infos.first().remark != QStringLiteral("空槽位备注"))
            return 73;
        if (!recorder.startSlot(1, QStringLiteral("记录中"), QStringLiteral("初始备注"),
                                false, &error))
            return 74;
        if (!recorder.updateSlotMetadata(1, QStringLiteral("记录中已改名"),
                                         QStringLiteral("记录过程中也可修改"), &error))
            return 75;
        infos = recorder.slotInfos();
        if (infos.first().name != QStringLiteral("记录中已改名")
            || infos.first().remark != QStringLiteral("记录过程中也可修改"))
            return 76;
        recorder.stopCurrent();
    }
    {
        PressureRecord::ManualRecorder reopened;
        reopened.initialize(metadataRoot.path());
        const QVector<PressureRecord::ManualSlotInfo> infos = reopened.slotInfos();
        if (infos.isEmpty() || infos.first().name != QStringLiteral("记录中已改名")
            || infos.first().remark != QStringLiteral("记录过程中也可修改"))
            return 77;
    }

    // Replay exposes the same unit list as the live display. Changing units
    // must convert both samples and the automatically calculated Y-axis span.
    PressureRecord::ManualSlotInfo replayInfo;
    replayInfo.slot = 1;
    replayInfo.name = QStringLiteral("单位换算测试");
    replayInfo.sampleCount = 3;
    QVector<PressureRecord::PressureSample> replaySamples;
    for (int i = 0; i < 3; ++i) {
        PressureRecord::PressureSample sample;
        sample.timestampMs = 1000 + i * 500;
        sample.pressureKPa = 1.0 + i;
        sample.percentageFS = sample.pressureKPa / 6.0 * 100.0;
        replaySamples.append(sample);
    }
    RecordReplayDialog replayDialog(replayInfo, replaySamples);
    replayDialog.show();
    app.processEvents();
    QComboBox *replayUnitCombo = replayDialog.findChild<QComboBox *>(
        QStringLiteral("replayUnitCombo"));
    QWidget *replayChart = replayDialog.findChild<QWidget *>(
        QStringLiteral("replayChartWidget"));
    const QVector<PressureProtocol::Unit> supportedUnits = PressureProtocol::supportedUnits();
    if (!replayUnitCombo || !replayChart || replayUnitCombo->count() != supportedUnits.size())
        return 78;
    for (int index = 0; index < supportedUnits.size(); ++index) {
        if (replayUnitCombo->itemData(index).toInt() != static_cast<int>(supportedUnits.at(index)))
            return 79;
    }
    replayChart->repaint();
    app.processEvents();
    const double kPaSpan = replayChart->property("axisMaximum").toDouble()
                           - replayChart->property("axisMinimum").toDouble();
    replayUnitCombo->setCurrentIndex(replayUnitCombo->findData(PressureProtocol::Pa));
    replayChart->repaint();
    app.processEvents();
    const double paSpan = replayChart->property("axisMaximum").toDouble()
                          - replayChart->property("axisMinimum").toDouble();
    if (kPaSpan <= 0.0 || qAbs(paSpan / kPaSpan - 1000.0) > 0.001)
        return 80;
    replayUnitCombo->setCurrentIndex(replayUnitCombo->findData(PressureProtocol::MmH2O));
    replayChart->repaint();
    app.processEvents();
    const double mmH2OSpan = replayChart->property("axisMaximum").toDouble()
                             - replayChart->property("axisMinimum").toDouble();
    const double expectedMmH2ORatio = PressureProtocol::convertFromKPa(1.0, PressureProtocol::MmH2O);
    if (qAbs(mmH2OSpan / kPaSpan - expectedMmH2ORatio) > 0.01)
        return 81;
    replayDialog.close();

    // The debug source must produce a 0/1 kPa step with a complete one-second period.
    InputSimulate stepSource;
    QList<double> stepSamples;
    QObject::connect(&stepSource, &InputSimulate::pressureGenerated,
                     [&stepSamples](double pressureKPa) { stepSamples.append(pressureKPa); });
    QEventLoop stepLoop;
    QTimer::singleShot(1150, &stepLoop, &QEventLoop::quit);
    stepSource.start();
    stepLoop.exec();
    stepSource.stop();
    if (stepSamples.size() < 3
        || qAbs(stepSamples.at(0) - 0.0) > 0.001
        || qAbs(stepSamples.at(1) - 1.0) > 0.001
        || qAbs(stepSamples.at(2) - 0.0) > 0.001)
        return 62;

    QStackedWidget *stack = window.findChild<QStackedWidget *>(QStringLiteral("mainPageStack"));
    QPushButton *displayButton = window.findChild<QPushButton *>(QStringLiteral("displayPageButton"));
    QPushButton *trendButton = window.findChild<QPushButton *>(QStringLiteral("trendPageButton"));
    QPushButton *recordButton = window.findChild<QPushButton *>(QStringLiteral("recordPageButton"));
    QPushButton *networkButton = window.findChild<QPushButton *>(QStringLiteral("networkPageButton"));
    QPushButton *debugButton = window.findChild<QPushButton *>(QStringLiteral("debugPageButton"));
    QPushButton *measureButton = window.findChild<QPushButton *>(QStringLiteral("measureButton"));
    QPushButton *zeroButton = window.findChild<QPushButton *>(QStringLiteral("zeroButton"));
    PressureBarWidget *bar = window.findChild<PressureBarWidget *>(QStringLiteral("pressureBarWidget"));
    QLabel *valueLabel = window.findChild<QLabel *>(QStringLiteral("pressureValueLabel"));
    QLabel *percentLabel = window.findChild<QLabel *>(QStringLiteral("pressurePercentLabel"));
    QLabel *zeroLabel = window.findChild<QLabel *>(QStringLiteral("zeroOffsetLabel"));
    QLabel *alarmLabel = window.findChild<QLabel *>(QStringLiteral("pressureAlarmLabel"));
    QComboBox *unitCombo = window.findChild<QComboBox *>(QStringLiteral("pressureUnitCombo"));
    QPushButton *rangeButton = window.findChild<QPushButton *>(QStringLiteral("measurementRangeButton"));
    PressureTrendWidget *trend = window.findChild<PressureTrendWidget *>(QStringLiteral("pressureTrendWidget"));
    QCheckBox *autoConnectCheck = window.findChild<QCheckBox *>(QStringLiteral("autoConnectCheckBox"));
    QLabel *connectionBadge = window.findChild<QLabel *>(QStringLiteral("serialConnectionBadge"));
    QComboBox *serialPortCombo = window.findChild<QComboBox *>(QStringLiteral("serialPortCombo"));
    QComboBox *serialBaudCombo = window.findChild<QComboBox *>(QStringLiteral("serialBaudCombo"));
    QPushButton *serialRefreshButton = window.findChild<QPushButton *>(QStringLiteral("serialRefreshButton"));
    QPushButton *serialOpenButton = window.findChild<QPushButton *>(QStringLiteral("serialOpenButton"));
    QWidget *networkPage = window.findChild<QWidget *>(QStringLiteral("networkPage"));
    QComboBox *wifiCombo = window.findChild<QComboBox *>(QStringLiteral("wifiNetworkCombo"));
    QPushButton *wifiRefreshButton = window.findChild<QPushButton *>(QStringLiteral("refreshWifiButton"));
    QLineEdit *wifiPasswordEdit = window.findChild<QLineEdit *>(QStringLiteral("wifiPasswordEdit"));
    QPushButton *wifiConnectButton = window.findChild<QPushButton *>(QStringLiteral("connectWifiButton"));
    QLabel *mobileUrlLabel = window.findChild<QLabel *>(QStringLiteral("mobileAccessUrlLabel"));
    QWidget *mobileQrCode = window.findChild<QWidget *>(QStringLiteral("mobileAccessQrCode"));

    if (!stack || !displayButton || !trendButton || !recordButton || !networkButton || !debugButton
        || !measureButton || !zeroButton || !bar || !valueLabel || !percentLabel
        || !zeroLabel || !alarmLabel || !unitCombo || !rangeButton || !trend
        || !autoConnectCheck || !connectionBadge || !serialPortCombo || !serialBaudCombo
        || !serialRefreshButton || !serialOpenButton || !networkPage || !wifiCombo
        || !wifiRefreshButton || !wifiPasswordEdit || !wifiConnectButton
        || !mobileUrlLabel || !mobileQrCode)
        return 10;
    if (autoConnectCheck->isChecked() || serialBaudCombo->findData(115200) < 0
        || connectionBadge->text().isEmpty())
        return 93;
    if (stack->count() != 5 || stack->currentIndex() != 0 || !displayButton->isChecked())
        return 11;
    if (measureButton->width() < 200 || measureButton->height() < 60
        || zeroButton->width() < 200 || zeroButton->height() < 60)
        return 12;
    if (rangeButton->text() != QStringLiteral("0.00\uFF5E600.00 kPa"))
        return 44;
    const int rangeLeft = rangeButton->mapTo(&window, QPoint(0, 0)).x();
    const int rangeRight = rangeButton->mapTo(&window, QPoint(rangeButton->width(), 0)).x();
    const int measureLeft = measureButton->mapTo(&window, QPoint(0, 0)).x();
    const int zeroRight = zeroButton->mapTo(&window, QPoint(zeroButton->width(), 0)).x();
    const int stackLeft = stack->mapTo(&window, QPoint(0, 0)).x();
    const int stackRightForActions = stack->mapTo(&window, QPoint(stack->width(), 0)).x();
    if (rangeLeft - stackLeft > 90 || measureLeft - rangeRight < 80
        || qAbs(stackRightForActions - zeroRight) > 20)
        return 45;

    bool initialRangeDialogVerified = false;
    QTimer::singleShot(0, [&]() {
        QDialog *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        QDoubleSpinBox *minimumSpin = dialog->findChild<QDoubleSpinBox *>(
            QStringLiteral("measurementRangeMinimumSpin"));
        QDoubleSpinBox *maximumSpin = dialog->findChild<QDoubleSpinBox *>(
            QStringLiteral("measurementRangeMaximumSpin"));
        bool keyboardComplete = true;
        const QStringList numericKeys = {
            QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2"),
            QStringLiteral("3"), QStringLiteral("4"), QStringLiteral("5"),
            QStringLiteral("6"), QStringLiteral("7"), QStringLiteral("8"),
            QStringLiteral("9"), QStringLiteral(".")
        };
        for (const QString &key : numericKeys) {
            if (!dialog->findChild<QPushButton *>(QStringLiteral("rangeNumericKey_%1").arg(key)))
                keyboardComplete = false;
        }
        QPushButton *backspace = dialog->findChild<QPushButton *>(
            QStringLiteral("rangeNumericBackspaceButton"));
        QPushButton *clear = dialog->findChild<QPushButton *>(
            QStringLiteral("rangeNumericClearButton"));
        const int inputBottom = maximumSpin
            ? maximumSpin->mapTo(dialog, QPoint(0, maximumSpin->height())).y() : 10000;
        const int keyboardTop = backspace ? backspace->mapTo(dialog, QPoint(0, 0)).y() : -1;
        const QRect screenGeometry = QGuiApplication::primaryScreen()
            ? QGuiApplication::primaryScreen()->geometry() : QRect(0, 0, 1024, 600);
        initialRangeDialogVerified = minimumSpin && maximumSpin
                                     && dialog->geometry().top() == screenGeometry.top()
                                     && minimumSpin->minimum() == 0.0
                                     && minimumSpin->maximum() == 600.0
                                     && minimumSpin->value() == 0.0
                                     && maximumSpin->minimum() == 0.0
                                     && maximumSpin->maximum() == 600.0
                                     && maximumSpin->value() == 600.0
                                     && keyboardComplete && backspace && clear
                                     && keyboardTop > inputBottom;
        dialog->grab().save(QStringLiteral("/tmp/QT_codex2_measurement_range_dialog.png"));
        dialog->reject();
    });
    rangeButton->click();
    app.processEvents();
    if (!initialRangeDialogVerified)
        return 59;

    // The product bar uses the selected 0...600 kPa span. Its track is roughly
    // half the old thickness, and the unit selector shares the same top row.
    if (bar->width() < 650 || bar->height() != 54 || unitCombo->height() != bar->height())
        return 24;
    const QPoint barTopLeft = bar->mapTo(&window, QPoint(0, 0));
    const QPoint comboTopLeft = unitCombo->mapTo(&window, QPoint(0, 0));
    if (qAbs(barTopLeft.y() - comboTopLeft.y()) > 1 || comboTopLeft.x() <= barTopLeft.x())
        return 25;
    if (barTopLeft.y() >= valueLabel->mapTo(&window, QPoint(0, 0)).y())
        return 26;
    const int barCenterX = bar->mapTo(&window, QPoint(bar->width() / 2, 0)).x();
    const int percentCenterX = percentLabel->mapTo(
        &window, QPoint(percentLabel->width() / 2, 0)).x();
    if (qAbs(barCenterX - percentCenterX) > 2)
        return 41;

    // The numeric display is right aligned and reaches close to the page stack's
    // right edge, immediately before the fixed navigation column.
    const int valueRight = valueLabel->mapTo(&window, QPoint(valueLabel->width(), 0)).x();
    const int stackRight = stack->mapTo(&window, QPoint(stack->width(), 0)).x();
    if (qAbs(stackRight - valueRight) > 15 || valueLabel->alignment() != (Qt::AlignRight | Qt::AlignVCenter))
        return 27;
    if (!valueLabel->font().family().contains(QStringLiteral("Piboto"), Qt::CaseInsensitive)
        || valueLabel->font().pixelSize() < 100)
        return 28;

    const QStringList expectedUnits = {
        QStringLiteral("Pa"), QStringLiteral("hPa"), QStringLiteral("kPa"),
        QStringLiteral("MPa"), QStringLiteral("mbar"), QStringLiteral("bar"),
        QStringLiteral("psi"), QStringLiteral("atm"), QStringLiteral("kgf/cm\u00B2"),
        QStringLiteral("mmH\u2082O"), QStringLiteral("cmH\u2082O"), QStringLiteral("inH\u2082O"),
        QStringLiteral("mmHg"), QStringLiteral("inHg"), QStringLiteral("Torr"),
        QStringLiteral("mTorr"), QStringLiteral("\u03BCTorr")
    };
    if (unitCombo->count() != expectedUnits.size())
        return 29;
    QFont unitFont(QStringLiteral("Piboto"));
    unitFont.setPixelSize(30);
    const QFontMetrics unitMetrics(unitFont);
    for (const QString &unit : expectedUnits) {
        if (unitCombo->findText(unit) < 0)
            return 30;
        // Reserve 52 px for borders, padding and the drop-down arrow.
        if (unitMetrics.horizontalAdvance(unit) > unitCombo->width() - 52)
            return 31;
    }
    const int microTorrIndex = unitCombo->findText(QStringLiteral("\u03BCTorr"));
    if (microTorrIndex < 0
        || (unitCombo->model()->flags(unitCombo->model()->index(microTorrIndex, 0))
            & Qt::ItemIsEnabled))
        return 46;
    unitCombo->showPopup();
    app.processEvents();
    QFrame *unitPopup = qobject_cast<QFrame *>(QApplication::activePopupWidget());
    QPushButton *disabledMicroTorrButton = unitPopup
        ? unitPopup->findChild<QPushButton *>(QStringLiteral("unitOptionButton_16")) : nullptr;
    if (!unitPopup || unitPopup->findChildren<QPushButton *>().size() != 17
        || !disabledMicroTorrButton || disabledMicroTorrButton->isEnabled()
        || disabledMicroTorrButton->property("popupColumn").toInt() != 2
        || disabledMicroTorrButton->property("popupRow").toInt() != 4
        || !disabledMicroTorrButton->styleSheet().contains(QStringLiteral("background:#94a3b8")))
        return 65;
    for (int index = 0; index < 17; ++index) {
        QPushButton *button = unitPopup->findChild<QPushButton *>(
            QStringLiteral("unitOptionButton_%1").arg(index));
        const int expectedColumn = index < 6 ? 0 : (index < 12 ? 1 : 2);
        const int expectedRow = index % 6;
        if (!button || button->property("popupColumn").toInt() != expectedColumn
            || button->property("popupRow").toInt() != expectedRow)
            return 66;
    }
    unitCombo->hidePopup();
    app.processEvents();
    if (!zeroLabel->isHidden() || !zeroLabel->text().isEmpty())
        return 32;
    // Inject a valid 600 kPa STM32 frame so the actual numeric label is tested
    // at full scale in every supported display unit.
    const QString pressureFrame = PressureProtocol::buildPressureFrame(600.0, 1, 0x00);
    if (!QMetaObject::invokeMethod(&window, "handleSerialLine", Qt::DirectConnection,
                                   Q_ARG(QString, pressureFrame)))
        return 36;
    app.processEvents();

    const QStringList expectedValues = {
        QStringLiteral("600000"), QStringLiteral("6000.0"), QStringLiteral("600.00"),
        QStringLiteral("0.60000"), QStringLiteral("6000.0"), QStringLiteral("6.0000"),
        QStringLiteral("87.0226"), QStringLiteral("5.9215396"), QStringLiteral("6.11830"),
        QStringLiteral("61182.9728"), QStringLiteral("6118.2973"), QStringLiteral("2408.77846"),
        QStringLiteral("4500.3690"), QStringLiteral("177.17988"), QStringLiteral("4500.3701"),
        QStringLiteral("4500370.1")
    };
    for (int index = 0; index < expectedValues.size(); ++index) {
        unitCombo->setCurrentIndex(index);
        app.processEvents();
        if (valueLabel->text() != expectedValues.at(index))
            return 37;
        const QFontMetrics valueMetrics(valueLabel->font());
        const QRect tightValueBounds = valueMetrics.tightBoundingRect(valueLabel->text());
        if (tightValueBounds.width() > valueLabel->width()
            || tightValueBounds.height() > valueLabel->height())
            return 38;
        if (expectedUnits.at(index) == QStringLiteral("Pa")
            && !window.grab().save(QStringLiteral("/tmp/QT_codex2_display_600kpa_pa.png")))
            return 39;
        if (expectedUnits.at(index) == QStringLiteral("mmH\u2082O")
            && !window.grab().save(QStringLiteral("/tmp/QT_codex2_display_600kpa_mmh2o.png")))
            return 40;
    }

    bool range100Applied = false;
    QTimer::singleShot(0, [&]() {
        QDialog *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        QDoubleSpinBox *minimumSpin = dialog->findChild<QDoubleSpinBox *>(
            QStringLiteral("measurementRangeMinimumSpin"));
        QDoubleSpinBox *maximumSpin = dialog->findChild<QDoubleSpinBox *>(
            QStringLiteral("measurementRangeMaximumSpin"));
        QPushButton *confirmButton = dialog->findChild<QPushButton *>(
            QStringLiteral("confirmMeasurementRangeButton"));
        if (minimumSpin && maximumSpin && confirmButton) {
            minimumSpin->setValue(0.0);
            maximumSpin->setValue(100.0);
            range100Applied = true;
            confirmButton->click();
        } else {
            dialog->reject();
        }
    });
    rangeButton->click();
    app.processEvents();
    if (!range100Applied || rangeButton->text() != QStringLiteral("0.00\uFF5E100.00 kPa"))
        return 60;
    if (!(unitCombo->model()->flags(unitCombo->model()->index(microTorrIndex, 0))
          & Qt::ItemIsEnabled))
        return 47;
    const QString pressure100Frame = PressureProtocol::buildPressureFrame(100.0, 2, 0x00);
    if (!QMetaObject::invokeMethod(&window, "handleSerialLine", Qt::DirectConnection,
                                   Q_ARG(QString, pressure100Frame)))
        return 48;
    unitCombo->setCurrentIndex(microTorrIndex);
    app.processEvents();
    if (valueLabel->text() != QStringLiteral("750061683"))
        return 49;
    const QFontMetrics microMetrics(valueLabel->font());
    if (microMetrics.tightBoundingRect(valueLabel->text()).width() > valueLabel->width())
        return 50;
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex2_display_100kpa_microtorr.png")))
        return 51;

    unitCombo->setCurrentIndex(unitCombo->findText(QStringLiteral("kPa")));
    app.processEvents();

    bar->setPressure(300.0, 0.0, 600.0);
    // Inspect the bar state before processing timers: the window's 500 ms UI
    // timer may otherwise reapply the last injected serial sample.
    if (qAbs(bar->displayedPercent() - 50.0) > 0.01)
        return 13;
    app.processEvents();
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex2_display_600kpa.png")))
        return 14;

    bar->setPressure(-50.0, 0.0, 600.0);
    if (qAbs(bar->displayedPercent()) > 0.01)
        return 15;
    bar->setPressure(100.0, 100.0, 500.0);
    if (qAbs(bar->displayedPercent()) > 0.01)
        return 61;
    bar->setPressure(300.0, 100.0, 500.0);
    if (qAbs(bar->displayedPercent() - 50.0) > 0.01)
        return 63;
    bar->setPressure(500.0, 100.0, 500.0);
    if (qAbs(bar->displayedPercent() - 100.0) > 0.01)
        return 64;
    app.processEvents();

    // Set the desired range explicitly through the left-side range button.
    // Starting measurement itself must not open the range dialog anymore.
    bool measurementRangeApplied = false;
    QTimer::singleShot(0, [&]() {
        QDialog *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        QDoubleSpinBox *minimumSpin = dialog->findChild<QDoubleSpinBox *>(
            QStringLiteral("measurementRangeMinimumSpin"));
        QDoubleSpinBox *maximumSpin = dialog->findChild<QDoubleSpinBox *>(
            QStringLiteral("measurementRangeMaximumSpin"));
        QPushButton *confirmButton = dialog->findChild<QPushButton *>(
            QStringLiteral("confirmMeasurementRangeButton"));
        if (minimumSpin && maximumSpin && confirmButton) {
            minimumSpin->setValue(100.0);
            maximumSpin->setValue(500.0);
            measurementRangeApplied = true;
            confirmButton->click();
        } else {
            dialog->reject();
        }
    });
    rangeButton->click();
    app.processEvents();
    if (!measurementRangeApplied
        || rangeButton->text() != QStringLiteral("100.00\uFF5E500.00 kPa"))
        return 53;

    if (!QMetaObject::invokeMethod(&window, "toggleSimulation", Qt::DirectConnection))
        return 52;
    app.processEvents();
    measureButton->click();
    app.processEvents();
    // The selected range is locked while measuring, zeroing remains active,
    // and no modal range dialog was opened by the measurement button.
    if (QApplication::activeModalWidget() || rangeButton->isEnabled() || !zeroButton->isEnabled())
        return 67;
    zeroButton->click();
    app.processEvents();
    if (zeroButton->text() != QStringLiteral("\u53D6\u6D88\u6E05\u96F6")
        || zeroLabel->isHidden() || zeroLabel->text().isEmpty())
        return 54;
    const int zeroTop = zeroLabel->mapTo(&window, QPoint(0, 0)).y();
    const int alarmTop = alarmLabel->mapTo(&window, QPoint(0, 0)).y();
    if (qAbs(zeroTop - alarmTop) > 1 || zeroLabel->height() != alarmLabel->height())
        return 55;
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex2_display_zero_status_row.png")))
        return 56;
    zeroButton->click();
    measureButton->click();
    app.processEvents();
    if (valueLabel->text() != QStringLiteral("0.00")
        || qAbs(bar->displayedPercent()) > 0.01
        || percentLabel->text() != QStringLiteral("0.0% FS"))
        return 94;
    if (!QMetaObject::invokeMethod(&window, "toggleSimulation", Qt::DirectConnection))
        return 57;
    app.processEvents();
    if (!rangeButton->isEnabled() || zeroButton->isEnabled())
        return 58;
    trendButton->click();
    app.processEvents();
    if (stack->currentIndex() != 1 || !trendButton->isChecked() || trend->width() < 700)
        return 18;
    trend->clear();
    trend->appendPressureKPa(50.0);
    const double firstMaximum = trend->axisMaximum();
    if (qAbs(trend->axisMinimum()) > 1e-9 || firstMaximum < 50.0)
        return 33;
    trend->appendPressureKPa(500.0);
    if (trend->axisMaximum() <= firstMaximum || trend->axisMaximum() < 500.0)
        return 34;
    trend->appendPressureKPa(-50.0);
    if (trend->axisMinimum() > -50.0 || trend->axisMaximum() < 500.0)
        return 35;
    app.processEvents();
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex2_trend_page.png")))
        return 19;
    recordButton->click();
    app.processEvents();
    if (stack->currentIndex() != 2 || !recordButton->isChecked())
        return 20;
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex2_record_page_current.png")))
        return 100;

    QLineEdit *recordNameEdit = window.findChild<QLineEdit *>(QStringLiteral("recordNameEdit"));
    QTextEdit *recordRemarkEdit = window.findChild<QTextEdit *>(QStringLiteral("recordRemarkEdit"));
    VirtualKeyboard *recordKeyboard = window.findChild<VirtualKeyboard *>(
        QStringLiteral("recordVirtualKeyboard"));
    QPushButton *saveMetadataButton = window.findChild<QPushButton *>(
        QStringLiteral("saveRecordMetadataButton"));
    if (!recordNameEdit || !recordRemarkEdit || !recordKeyboard || !saveMetadataButton)
        return 68;

    auto verifyBottomKeyboard = [&](QWidget *inputTarget, const QString &fieldTitle) {
        bool verified = false;
        QTimer::singleShot(100, [&]() {
            const QRect screenGeometry = QGuiApplication::primaryScreen()
                ? QGuiApplication::primaryScreen()->geometry() : QRect(0, 0, 1024, 600);
            QLabel *preview = recordKeyboard->findChild<QLabel *>(
                QStringLiteral("keyboardInputPreviewLabel"));
            QPushButton *numberOne = nullptr;
            QPushButton *finishButton = nullptr;
            const QList<QPushButton *> keyboardButtons = recordKeyboard->findChildren<QPushButton *>();
            for (QPushButton *button : keyboardButtons) {
                if (button->text() == QStringLiteral("1"))
                    numberOne = button;
                else if (button->text() == QStringLiteral("\u5B8C\u6210"))
                    finishButton = button;
            }
            if (numberOne)
                numberOne->click();
            verified = recordKeyboard->isVisible()
                       && recordKeyboard->geometry().bottom() == screenGeometry.bottom()
                       && preview
                       && preview->property("fullInputText").toString().endsWith(QStringLiteral("1"));
            if (finishButton)
                finishButton->click();
            else
                recordKeyboard->done(QDialog::Accepted);
        });
        // Call the same public entry point used by RecordPage. Direct invocation
        // avoids duplicate synthetic popup events produced by Qt's offscreen plugin.
        recordKeyboard->openFor(inputTarget, fieldTitle);
        app.processEvents();
        return verified;
    };

    if (!verifyBottomKeyboard(recordNameEdit, QStringLiteral("\u8BB0\u5F55\u540D\u79F0")))
        return 69;
    if (!verifyBottomKeyboard(recordRemarkEdit, QStringLiteral("\u5907\u6CE8")))
        return 70;
    networkButton->click();
    app.processEvents();
    if (stack->currentIndex() != 3 || !networkButton->isChecked()
        || networkPage->width() < 700 || mobileQrCode->width() < 200)
        return 98;
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex2_network_page.png")))
        return 99;
    debugButton->click();
    app.processEvents();
    if (stack->currentIndex() != 4 || !debugButton->isChecked())
        return 21;
    QWidget *debugPage = stack->currentWidget();
    if (!debugPage || debugPage->findChildren<QDoubleSpinBox *>().size() != 0)
        return 22;
    if (!window.grab().save(QStringLiteral("/tmp/QT_codex2_debug_page.png")))
        return 23;
    out << "SUCCESS CP2102N automatic identification, CH340 rejection, 115200 product defaults and stop-to-zero live indicators, metadata editing persistence, replay 17-unit conversion/scaling, left-side 0...600 kPa touch range dialog, three-column unit popup, grey disabled units, no start-time dialog, range locking, zeroing, precision, display capacity, trend scaling, popup edge docking, live keyboard preview and page navigation verified\n";
    return 0;
}
