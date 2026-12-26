QT += core gui widgets serialport
CONFIG += c++11 console
CONFIG -= app_bundle
DEFINES += PRESSURE_MONITOR_ENABLE_SIMULATOR
TEMPLATE = app
TARGET = pressure_logic_test

SOURCES += \
    pressure_logic_test.cpp \
    MainWindow.cpp \
    SerialManager.cpp \
    PressureProtocol.cpp \
    PressureBarWidget.cpp \
    PressureTrendWidget.cpp \
    input_simulate.cpp

HEADERS += \
    MainWindow.h \
    SerialManager.h \
    PressureProtocol.h \
    PressureBarWidget.h \
    PressureTrendWidget.h \
    input_simulate.h
