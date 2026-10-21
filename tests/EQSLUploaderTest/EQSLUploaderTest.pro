QT += testlib core sql network
CONFIG += console testcase c++11
TEMPLATE = app
TARGET = tst_eqsluploader

DEFINES += VERSION=\\\"test\\\"
INCLUDEPATH += $$PWD/../..

SOURCES += \
    tst_eqsluploader.cpp \
    EQSLTestStubs.cpp \
    ../AdiFormatTest/test_stubs.cpp \
    ../../core/LogLocale.cpp \
    ../../data/Accents.cpp \
    ../../service/GenericQSOUploader.cpp \
    ../../service/GenericQSLDownloader.cpp \
    ../../service/eqsl/Eqsl.cpp \
    ../../logformat/AdiFormat.cpp

HEADERS += \
    ../../core/LogLocale.h \
    ../../core/CredentialStore.h \
    ../../core/QSLStorage.h \
    ../../data/Data.h \
    ../../logformat/AdiFormat.h \
    ../../logformat/LogFormat.h \
    ../../service/GenericQSOUploader.h \
    ../../service/GenericQSLDownloader.h \
    ../../service/eqsl/Eqsl.h
