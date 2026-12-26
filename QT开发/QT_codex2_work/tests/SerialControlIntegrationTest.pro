QT += core serialport
CONFIG += c++11 console
CONFIG -= app_bundle
TEMPLATE = app
TARGET = serial_control_integration_test
SOURCES += SerialControlIntegrationTest.cpp \
           ../SerialManager.cpp \
           ../PressureProtocol.cpp
HEADERS += ../SerialManager.h \
           ../PressureProtocol.h
