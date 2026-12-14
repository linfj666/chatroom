QT += core network
CONFIG += c++17 console
CONFIG -= app_bundle
TEMPLATE = app
TARGET = chattest

INCLUDEPATH += ../common ../server

SOURCES += \
    main.cpp \
    ../server/chatserver.cpp \
    ../server/messageworker.cpp \
    ../server/logthread.cpp

HEADERS += \
    ../server/chatserver.h \
    ../server/messageworker.h \
    ../server/logthread.h
