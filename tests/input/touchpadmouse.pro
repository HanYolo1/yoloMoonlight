QT -= gui core
TEMPLATE = app
TARGET = tst_touchpadmouse
CONFIG += console testcase c++17
CONFIG -= app_bundle
SOURCES += $$PWD/tst_touchpadmouse.cpp
HEADERS += $$PWD/../../app/streaming/input/touchpadmouse.h
