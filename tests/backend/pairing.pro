TEMPLATE = app
TARGET = tst_pairing
QT = core gui network testlib
CONFIG += console testcase c++17 link_pkgconfig
CONFIG -= app_bundle
PKGCONFIG += openssl
INCLUDEPATH += $$PWD/../../app $$PWD/../../moonlight-common-c/moonlight-common-c/src
SOURCES += \
    $$PWD/tst_pairing.cpp \
    $$PWD/../../app/backend/nvpairingmanager.cpp \
    $$PWD/../../app/backend/nvhttp.cpp \
    $$PWD/../../app/backend/nvaddress.cpp \
    $$PWD/../../app/backend/identitymanager.cpp \
    $$PWD/../../app/backend/pyrowaveudpprobe.cpp
HEADERS += \
    $$PWD/../../app/backend/nvpairingmanager.h \
    $$PWD/../../app/backend/nvhttp.h \
    $$PWD/../power/tlsfixture.h
