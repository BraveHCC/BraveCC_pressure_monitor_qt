QT += core gui widgets
CONFIG += c++11
TARGET = BootSplashCapture
TEMPLATE = app
SOURCES += BootSplashCapture.cpp \
           ../../BootSplashWidget.cpp
HEADERS += ../../BootSplashWidget.h
RESOURCES += ../../resources/PressureMonitorResources.qrc
INCLUDEPATH += ../..