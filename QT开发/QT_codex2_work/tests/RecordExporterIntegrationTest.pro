QT += core sql
CONFIG += console c++11
CONFIG -= app_bundle
TARGET = record_exporter_integration_test
TEMPLATE = app
SOURCES += RecordExporterIntegrationTest.cpp \
           ../export/RecordExporter.cpp \
           ../export/UsbStorageManager.cpp
HEADERS += ../export/RecordExporter.h \
           ../export/ExportTypes.h \
           ../export/UsbStorageManager.h
