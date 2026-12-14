QT += core gui widgets network
CONFIG += c++17
TEMPLATE = app
TARGET = client

INCLUDEPATH += ../common

SOURCES += \
    main.cpp \
    clientwindow.cpp

HEADERS += \
    clientwindow.h

FORMS += clientwindow.ui
