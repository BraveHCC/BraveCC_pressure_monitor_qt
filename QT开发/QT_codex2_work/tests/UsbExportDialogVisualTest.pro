QT += core gui widgets sql
CONFIG += c++11
TARGET = usb_export_dialog_visual_test
TEMPLATE = app
SOURCES += UsbExportDialogVisualTest.cpp \
           ../ui/UsbExportDialog.cpp \
           ../export/UsbStorageManager.cpp \
           ../export/RecordExporter.cpp
HEADERS += ../ui/UsbExportDialog.h \
           ../export/ExportTypes.h \
           ../export/UsbStorageManager.h \
           ../export/RecordExporter.h