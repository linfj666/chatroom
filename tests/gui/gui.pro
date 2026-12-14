QT += core gui widgets network
CONFIG += c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = guitest

INCLUDEPATH += ../../common ../../server ../../client

SOURCES += \
    main.cpp \
    ../../server/chatserver.cpp \
    ../../server/messageworker.cpp \
    ../../server/logthread.cpp \
    ../../client/clientwindow.cpp

HEADERS += \
    ../../server/chatserver.h \
    ../../server/messageworker.h \
    ../../server/logthread.h \
    ../../client/clientwindow.h

FORMS += ../../client/clientwindow.ui
