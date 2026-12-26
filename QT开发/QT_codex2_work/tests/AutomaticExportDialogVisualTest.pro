QT += core gui widgets sql
CONFIG += console c++11
CONFIG -= app_bundle
TEMPLATE = app
TARGET = automatic_export_dialog_visual_test

SOURCES += \
    AutomaticExportDialogVisualTest.cpp \
    ../ui/AutomaticExportDialog.cpp \
    ../ui/DateHourSelector.cpp \
    ../recording/AutomaticRecordCatalog.cpp \
    ../export/AutomaticRecordExporter.cpp \
    ../export/UsbStorageManager.cpp

HEADERS += \
    ../ui/AutomaticExportDialog.h \
    ../ui/DateHourSelector.h \
    ../recording/AutomaticRecordCatalog.h \
    ../export/AutomaticExportTypes.h \
    ../export/AutomaticRecordExporter.h \
    ../export/ExportTypes.h \
    ../export/UsbStorageManager.h
