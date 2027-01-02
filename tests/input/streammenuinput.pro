# The real input code with a stand-in for the session and for what is sent to the host.
TEMPLATE = app
TARGET = tst_streammenuinput
QT = core gui network qml quick
CONFIG += console c++17 link_pkgconfig
CONFIG -= app_bundle
DEFINES += SDL_MAIN_HANDLED
PKGCONFIG += sdl2 openssl opus
APP = $$PWD/../../app
INCLUDEPATH += $$APP $$PWD/../../moonlight-common-c/moonlight-common-c/src \
    $$PWD/../../qmdnsengine/qmdnsengine/src/include $$PWD/../../qmdnsengine
SOURCES += $$PWD/tst_streammenuinput.cpp \
    $$APP/streaming/streamutils.cpp \
    $$files($$APP/streaming/input/*.cpp) \
    $$files($$APP/streaming/input/steamcontroller/*.cpp)
HEADERS += $$APP/streaming/input/input.h
