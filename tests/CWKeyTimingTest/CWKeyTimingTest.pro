QT += core testlib serialport network
CONFIG += console testcase c++11
TARGET = tst_cwkeytiming
INCLUDEPATH += ../..
SOURCES += tst_cwkeytiming.cpp ../../cwkey/drivers/CWKey.cpp ../../core/debug.cpp
HEADERS += ../../cwkey/drivers/CWKey.h
