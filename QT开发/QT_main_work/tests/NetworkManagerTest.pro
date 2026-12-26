QT += core network
QT -= gui

CONFIG += console c++11
CONFIG -= app_bundle
TEMPLATE = app
TARGET = NetworkManagerTest

INCLUDEPATH += ..

SOURCES += \
    NetworkManagerTest.cpp \
    ../network/NetworkManager.cpp

HEADERS += ../network/NetworkManager.h
