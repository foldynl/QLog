QT += core sql testlib widgets
CONFIG += console testcase c++11
TEMPLATE = app
TARGET = tst_qsovalidation
INCLUDEPATH += $$PWD/../..
SOURCES += tst_qsovalidation.cpp \
           ../../core/LogLocale.cpp \
           ../../data/Accents.cpp \
           ../../data/QSOFieldEnums.cpp \
           ../../data/BandPlan.cpp \
           ../../data/Callsign.cpp \
           ../../data/Gridsquare.cpp \
           ../../models/QSOValidationChangesModel.cpp \
           ../../models/QSOValidationModel.cpp \
           ../../validationEngine/QSOValidationContext.cpp \
           ../../validationEngine/QSOValidationEngine.cpp \
           ../../validationEngine/QSOValidationRegistry.cpp \
           ../../validationEngine/QSOValidationRule.cpp \
           ../../validationEngine/QSOValidationTask.cpp \
           ../../validationEngine/rules/QSODuplicateRule.cpp \
           ../../validationEngine/rules/QSOEnumValuesRule.cpp \
           ../../validationEngine/rules/QSOFrequencyRule.cpp \
           ../../validationEngine/rules/QSOGridsquareRule.cpp \
           ../../validationEngine/rules/QSOInvalidCharactersRule.cpp \
           ../../validationEngine/rules/QSOModeSubmodeRule.cpp \
           ../../validationEngine/rules/QSOSatelliteRule.cpp \
           ../../validationEngine/rules/QSOSecondarySubdivisionRule.cpp \
           ../../validationEngine/rules/QSOStationCallsignRule.cpp \
           ../../validationEngine/rules/QSOTimeRule.cpp
HEADERS += ../../core/LogLocale.h \
           ../../core/XmlText.h \
           ../../data/BandPlan.h \
           ../../data/Callsign.h \
           ../../data/QSOFieldEnums.h \
           ../../data/Gridsquare.h \
           ../../models/QSOValidationChangesModel.h \
           ../../models/QSOValidationModel.h \
           ../../validationEngine/QSOValidationContext.h \
           ../../validationEngine/QSOValidationEngine.h \
           ../../validationEngine/QSOValidationRegistry.h \
           ../../validationEngine/QSOValidationRule.h \
           ../../validationEngine/QSOValidationTask.h \
           ../../validationEngine/QSOValidationTypes.h \
           ../../validationEngine/rules/QSODuplicateRule.h \
           ../../validationEngine/rules/QSOEnumValuesRule.h \
           ../../validationEngine/rules/QSOFrequencyRule.h \
           ../../validationEngine/rules/QSOGridsquareRule.h \
           ../../validationEngine/rules/QSOInvalidCharactersRule.h \
           ../../validationEngine/rules/QSOModeSubmodeRule.h \
           ../../validationEngine/rules/QSOSatelliteRule.h \
           ../../validationEngine/rules/QSOSecondarySubdivisionRule.h \
           ../../validationEngine/rules/QSOStationCallsignRule.h \
           ../../validationEngine/rules/QSOTimeRule.h

RESOURCES += enum_catalogs.qrc
