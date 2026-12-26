QT += core
CONFIG += c++11 console
CONFIG -= app_bundle
TEMPLATE = app
TARGET = pressure_protocol_control_test
SOURCES += PressureProtocolControlTest.cpp \
           ../PressureProtocol.cpp
HEADERS += ../PressureProtocol.h
