QT += core gui widgets serialport sql network
CONFIG += c++11 console
CONFIG -= app_bundle
DEFINES += PRESSURE_MONITOR_ENABLE_SIMULATOR
INCLUDEPATH += ..
TARGET = UiDocumentationScreenshot
TEMPLATE = app

SOURCES += \
    UiDocumentationScreenshot.cpp \
    ../MainWindow.cpp \
    ../SerialManager.cpp \
    ../PressureProtocol.cpp \
    ../PressureGaugeWidget.cpp \
    ../PressureBarWidget.cpp \
    ../PressureTrendWidget.cpp \
    ../network/NetworkManager.cpp \
    ../web/MobileWebServer.cpp \
    ../third_party/qrcodegen/qrcodegen.cpp \
    ../recording/RecordDatabase.cpp \
    ../recording/AutomaticRecorder.cpp \
    ../recording/AutomaticRecordCatalog.cpp \
    ../recording/ManualRecorder.cpp \
    ../recording/RecordManager.cpp \
    ../export/UsbStorageManager.cpp \
    ../export/RecordExporter.cpp \
    ../export/AutomaticRecordExporter.cpp \
    ../ui/RecordPage.cpp \
    ../ui/VirtualKeyboard.cpp \
    ../ui/RecordReplayDialog.cpp \
    ../ui/UsbExportDialog.cpp \
    ../ui/DateHourSelector.cpp \
    ../ui/AutomaticExportDialog.cpp \
    ../ui/MeasurementRangeDialog.cpp \
    ../ui/UnitComboBox.cpp \
    ../ui/QrCodeWidget.cpp \
    ../ui/NetworkPage.cpp \
    ../input_simulate.cpp

HEADERS += \
    ../MainWindow.h \
    ../SerialManager.h \
    ../PressureProtocol.h \
    ../PressureGaugeWidget.h \
    ../PressureBarWidget.h \
    ../PressureTrendWidget.h \
    ../network/NetworkManager.h \
    ../web/MobileWebServer.h \
    ../third_party/qrcodegen/qrcodegen.hpp \
    ../recording/PressureSample.h \
    ../recording/RecordDatabase.h \
    ../recording/AutomaticRecorder.h \
    ../recording/AutomaticRecordCatalog.h \
    ../recording/ManualRecorder.h \
    ../recording/RecordManager.h \
    ../export/ExportTypes.h \
    ../export/AutomaticExportTypes.h \
    ../export/UsbStorageManager.h \
    ../export/RecordExporter.h \
    ../export/AutomaticRecordExporter.h \
    ../ui/RecordPage.h \
    ../ui/VirtualKeyboard.h \
    ../ui/RecordReplayDialog.h \
    ../ui/UsbExportDialog.h \
    ../ui/DateHourSelector.h \
    ../ui/AutomaticExportDialog.h \
    ../ui/MeasurementRangeDialog.h \
    ../ui/UnitComboBox.h \
    ../ui/QrCodeWidget.h \
    ../ui/NetworkPage.h \
    ../input_simulate.h
