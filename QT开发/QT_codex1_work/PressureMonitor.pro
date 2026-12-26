QT += core gui widgets serialport sql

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
    PressureTrendWidget.cpp \
    recording/RecordDatabase.cpp \
    recording/AutomaticRecorder.cpp \
    recording/ManualRecorder.cpp \
    recording/RecordManager.cpp \
    ui/RecordPage.cpp \
    ui/VirtualKeyboard.cpp \
    ui/RecordReplayDialog.cpp

HEADERS += \
    MainWindow.h \
    SerialManager.h \
    PressureProtocol.h \
    PressureBarWidget.h \
    PressureTrendWidget.h \
    recording/PressureSample.h \
    recording/RecordDatabase.h \
    recording/AutomaticRecorder.h \
    recording/ManualRecorder.h \
    recording/RecordManager.h \
    ui/RecordPage.h \
    ui/VirtualKeyboard.h \
    ui/RecordReplayDialog.h


contains(CONFIG, pressure_simulator) {
    SOURCES += input_simulate.cpp
    HEADERS += input_simulate.h
}
