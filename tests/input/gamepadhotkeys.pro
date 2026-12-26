QT -= gui core
TEMPLATE = app
TARGET = tst_gamepadhotkeys
CONFIG += console testcase c++17
CONFIG -= app_bundle
SOURCES += $$PWD/tst_gamepadhotkeys.cpp
HEADERS += $$PWD/../../app/streaming/input/gamepadhotkeys.h
