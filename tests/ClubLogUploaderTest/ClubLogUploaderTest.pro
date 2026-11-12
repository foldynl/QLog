QT += testlib core sql network
CONFIG += console testcase c++11
TEMPLATE = app
TARGET = tst_clubloguploader
DEFINES += VERSION=\\\"test\\\"
INCLUDEPATH += $$PWD/../..
SOURCES += tst_clubloguploader.cpp \
           ClubLogTestStubs.cpp \
           ../AdiFormatTest/test_stubs.cpp \
           ../../core/LogLocale.cpp \
           ../../data/Accents.cpp \
           ../../service/GenericQSOUploader.cpp \
           ../../service/clublog/ClubLog.cpp \
           ../../logformat/AdiFormat.cpp
HEADERS += ../../core/CredentialStore.h \
           ../../data/Data.h \
           ../../logformat/LogFormat.h \
           ../../service/GenericQSOUploader.h \
           ../../service/clublog/ClubLog.h
