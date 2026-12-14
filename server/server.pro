QT += core gui widgets network
CONFIG += c++17
TEMPLATE = app
TARGET = server

INCLUDEPATH += ../common

SOURCES += \
    main.cpp \
    serverwindow.cpp \
    chatserver.cpp \
    messageworker.cpp \
    logthread.cpp

HEADERS += \
    serverwindow.h \
    chatserver.h \
    messageworker.h \
    logthread.h

FORMS += serverwindow.ui
