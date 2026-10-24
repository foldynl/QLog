QT += core testlib
QT -= gui
CONFIG += console testcase c++11
TEMPLATE = app
TARGET = tst_bandmaplabellayout

INCLUDEPATH += $$PWD/../..

SOURCES += tst_bandmaplabellayout.cpp \
           ../../ui/component/BandmapLabelLayout.cpp
HEADERS += ../../ui/component/BandmapLabelLayout.h
