TEMPLATE = app
TARGET = tst_screenshot
QT = core gui
CONFIG += console c++17
CONFIG -= app_bundle
DEFINES += SDL_MAIN_HANDLED
INCLUDEPATH += $$PWD/../../app
SOURCES += $$PWD/tst_screenshot.cpp $$PWD/../../app/streaming/video/screenshot.cpp
HEADERS += $$PWD/../../app/streaming/video/screenshot.h
win32 {
    SOURCES += $$PWD/../../app/streaming/video/ffmpeg-renderers/d3d11screenshot.cpp
    HEADERS += $$PWD/../../app/streaming/video/ffmpeg-renderers/d3d11screenshot.h
    VRR_ARCH = $$QT_ARCH
    contains(QT_ARCH, x86_64): VRR_ARCH = x64
    INCLUDEPATH += $$PWD/../../libs/windows/include/$$VRR_ARCH $$PWD/../../libs/windows/include/$$VRR_ARCH/SDL2
    LIBS += -L$$PWD/../../libs/windows/lib/$$VRR_ARCH -lSDL2 -ld3d11 -lwindowscodecs -lole32
}
macx:!disable-prebuilts {
    INCLUDEPATH += $$PWD/../../libs/mac/include $$PWD/../../libs/mac/include/SDL2
    LIBS += -L$$PWD/../../libs/mac/lib -lSDL2
} else:unix {
    CONFIG += link_pkgconfig
    PKGCONFIG += sdl2
}
