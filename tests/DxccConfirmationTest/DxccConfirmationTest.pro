QT += testlib core sql network widgets
CONFIG += console testcase c++11
TEMPLATE = app
TARGET = tst_dxccconfirmation

INCLUDEPATH += $$PWD/../..

SOURCES += \
    tst_dxccconfirmation.cpp \
    ../../3rdparty/bertoldvdb/zonedetect/library/zonedetect.c \
    ../../core/AdifRecovery.cpp \
    ../../core/LogLocale.cpp \
    ../../core/LogParam.cpp \
    ../../data/BandPlan.cpp \
    ../../data/Callsign.cpp \
    ../../data/Data.cpp \
    ../../data/DxccConfirmation.cpp \
    ../../data/DxccLogStatusCondition.cpp \
    ../../data/Gridsquare.cpp \
    ../../data/QSOFieldEnums.cpp \
    ../../data/StationProfile.cpp \
    ../../data/StationRuntimeProvider.cpp \
    ../../mcpbridge/RuntimeProvider.cpp

HEADERS += \
    ../../core/AdifRecovery.h \
    ../../core/LogParam.h \
    ../../core/QuadKeyCache.h \
    ../../data/BandPlan.h \
    ../../data/Callsign.h \
    ../../data/Data.h \
    ../../data/Dxcc.h \
    ../../data/DxccConfirmation.h \
    ../../data/DxccLogStatusCondition.h \
    ../../data/ProfileManager.h \
    ../../data/StationProfile.h \
    ../../mcpbridge/RuntimeProvider.h

RESOURCES += ../../res/res.qrc
