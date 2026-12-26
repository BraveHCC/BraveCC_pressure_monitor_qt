QT += core network
QT -= gui

CONFIG += console c++11
CONFIG -= app_bundle
TEMPLATE = app
TARGET = MobileWebServerTest

INCLUDEPATH += ..

SOURCES += \
    MobileWebServerTest.cpp \
    ../web/MobileWebServer.cpp \
    ../PressureProtocol.cpp

HEADERS += \
    ../web/MobileWebServer.h \
    ../PressureProtocol.h
