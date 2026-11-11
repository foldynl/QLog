#include "QSOValidationRegistry.h"
#include "rules/QSOTimeRule.h"
#include "rules/QSOEnumValuesRule.h"
#include "rules/QSOFrequencyRule.h"
#include "rules/QSOGridsquareRule.h"
#include "rules/QSODuplicateRule.h"
#include "rules/QSOInvalidCharactersRule.h"
#include "rules/QSOModeSubmodeRule.h"
#include "rules/QSOSatelliteRule.h"
#include "rules/QSOStationCallsignRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationregistry");

QList<QSharedPointer<QSOValidationRule>> QSOValidationRegistry::create(const QStringList *enabled, const QSqlRecord &schema)
{
    FCT_IDENTIFICATION;

    // Register built-in rules here. Each invocation owns independent rule state.
    QList<QSharedPointer<QSOValidationRule>> rules =
    {
        QSharedPointer<QSOValidationRule>(new QSOTimeRule),
        QSharedPointer<QSOValidationRule>(new QSOFrequencyRule),
        QSharedPointer<QSOValidationRule>(new QSOGridsquareRule),
        QSharedPointer<QSOValidationRule>(new QSODuplicateRule),
        QSharedPointer<QSOValidationRule>(new QSOModeSubmodeRule),
        QSharedPointer<QSOValidationRule>(new QSOSatelliteRule),
        QSharedPointer<QSOValidationRule>(new QSOStationCallsignRule),
        QSharedPointer<QSOValidationRule>(new QSOInvalidCharactersRule(schema)),
        QSharedPointer<QSOValidationRule>(new QSOEnumValuesRule(schema)),
        QSharedPointer<QSOValidationRule>(new QSOEnumValuesRule(schema, true))
    };

    if ( enabled )
        for ( int i = rules.size() - 1; i >= 0; --i )
            if ( !enabled->contains(rules.at(i)->info.id) )
                rules.removeAt(i);

    return rules;
}
