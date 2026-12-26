QT += core sql
CONFIG += console c++11
CONFIG -= app_bundle
TEMPLATE = app
TARGET = automatic_exporter_integration_test

SOURCES += \
    AutomaticExporterIntegrationTest.cpp \
    ../recording/AutomaticRecordCatalog.cpp \
    ../export/AutomaticRecordExporter.cpp \
    ../export/UsbStorageManager.cpp

HEADERS += \
    ../recording/AutomaticRecordCatalog.h \
    ../export/AutomaticExportTypes.h \
    ../export/AutomaticRecordExporter.h \
    ../export/ExportTypes.h \
    ../export/UsbStorageManager.h
