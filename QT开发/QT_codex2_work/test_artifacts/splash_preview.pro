QT += core gui widgets
CONFIG += c++11
TEMPLATE = app
TARGET = splash_preview
INCLUDEPATH += /home/pi/code_cc/test_project/QT_codex2
SOURCES += main.cpp \
    /home/pi/code_cc/test_project/QT_codex2/BootSplashWidget.cpp
HEADERS += /home/pi/code_cc/test_project/QT_codex2/BootSplashWidget.h
RESOURCES += /home/pi/code_cc/test_project/QT_codex2/resources/PressureMonitorResources.qrc