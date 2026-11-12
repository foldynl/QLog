QT += core sql testlib
QT -= gui
CONFIG += console testcase c++11
TEMPLATE = app
TARGET = tst_uploadselection
INCLUDEPATH += $$PWD/../..
SOURCES += tst_uploadselection.cpp ../../service/UploadSelection.cpp
HEADERS += ../../service/UploadSelection.h
