QT += core gui widgets serialport

CONFIG += c++11

# Debug data source. Remove the next line for a production build without simulation.
CONFIG += pressure_simulator
contains(CONFIG, pressure_simulator) {
    DEFINES += PRESSURE_MONITOR_ENABLE_SIMULATOR
}

TARGET = PressureMonitor
TEMPLATE = app

SOURCES += \
    main.cpp \
    MainWindow.cpp \
    SerialManager.cpp \
    PressureProtocol.cpp \
    PressureBarWidget.cpp \
    PressureTrendWidget.cpp

HEADERS += \
    MainWindow.h \
    SerialManager.h \
    PressureProtocol.h \
    PressureBarWidget.h \
    PressureTrendWidget.h


contains(CONFIG, pressure_simulator) {
    SOURCES += input_simulate.cpp
    HEADERS += input_simulate.h
}
