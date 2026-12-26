QT += core gui widgets serialport
CONFIG += c++11 console
CONFIG -= app_bundle
DEFINES += PRESSURE_MONITOR_ENABLE_SIMULATOR
INCLUDEPATH += /home/pi/code_cc/test_project/QT_codex1
TARGET = page_navigation_test
TEMPLATE = app
SOURCES += \
    page_navigation_test.cpp \
    /home/pi/code_cc/test_project/QT_codex1/MainWindow.cpp \
    /home/pi/code_cc/test_project/QT_codex1/SerialManager.cpp \
    /home/pi/code_cc/test_project/QT_codex1/PressureProtocol.cpp \
    /home/pi/code_cc/test_project/QT_codex1/PressureBarWidget.cpp \
    /home/pi/code_cc/test_project/QT_codex1/PressureTrendWidget.cpp \
    /home/pi/code_cc/test_project/QT_codex1/input_simulate.cpp
HEADERS += \
    /home/pi/code_cc/test_project/QT_codex1/MainWindow.h \
    /home/pi/code_cc/test_project/QT_codex1/SerialManager.h \
    /home/pi/code_cc/test_project/QT_codex1/PressureProtocol.h \
    /home/pi/code_cc/test_project/QT_codex1/PressureBarWidget.h \
    /home/pi/code_cc/test_project/QT_codex1/PressureTrendWidget.h \
    /home/pi/code_cc/test_project/QT_codex1/input_simulate.h
