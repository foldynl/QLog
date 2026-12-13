#include "QSOValidationRegistry.h"
#include "rules/QSOTimeRule.h"
#include "rules/QSOEnumValuesRule.h"
#include "rules/QSOFrequencyRule.h"
#include "rules/QSOGridsquareRule.h"
#include "rules/QSODuplicateRule.h"
#include "rules/QSOInvalidCharactersRule.h"
#include "rules/QSOModeSubmodeRule.h"
#include "rules/QSOSatelliteRule.h"
#include "rules/QSOSecondarySubdivisionRule.h"
#include "rules/QSOStationCallsignRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationregistry");

const QList<QSOValidationRegistry::Entry> &QSOValidationRegistry::entries()
{
    FCT_IDENTIFICATION;

    // The registry shares factories only; metadata and working state belong to each invocation.
    static const QList<Entry> ENTRIES =
    {
        entry<QSOTimeRule>(),
        entry<QSOFrequencyRule>(),
        entry<QSOGridsquareRule>(),
        entry<QSODuplicateRule>(),
        entry<QSOModeSubmodeRule>(),
        entry<QSOSatelliteRule>(),
        entry<QSOStationCallsignRule>(),
        entry<QSOSecondarySubdivisionRule>(),
        entry<QSOInvalidCharactersRule>(),
        {
            [](const QSqlRecord &schema) { return QSOEnumValuesRule::metadata(schema); },
            [](const QSOValidationRuleInfo &info, const QSqlRecord &schema)
            {
                return QSharedPointer<QSOValidationRule>(new QSOEnumValuesRule(info, schema));
            }
        },
        {
            [](const QSqlRecord &schema) { return QSOEnumValuesRule::metadata(schema, true); },
            [](const QSOValidationRuleInfo &info, const QSqlRecord &schema)
            {
                return QSharedPointer<QSOValidationRule>(new QSOEnumValuesRule(info, schema, true));
            }
        }
    };
    return ENTRIES;
}

QList<QSOValidationRuleInfo> QSOValidationRegistry::metadata(const QSqlRecord &schema, const QString &id)
{
    FCT_IDENTIFICATION;

    QList<QSOValidationRuleInfo> infos;
    for ( const Entry &entry : entries() )
    {
        const QSOValidationRuleInfo info = entry.metadata(schema);
        if ( id.isEmpty() || info.id == id )
            infos.append(info);
    }
    return infos;
}

QList<QSharedPointer<QSOValidationRule>> QSOValidationRegistry::create(const QStringList *enabled, const QSqlRecord &schema)
{
    FCT_IDENTIFICATION;

    QList<QSharedPointer<QSOValidationRule>> rules;
    for ( const Entry &entry : entries() )
    {
        const QSOValidationRuleInfo info = entry.metadata(schema);
        if ( !enabled || enabled->contains(info.id) )
            rules.append(entry.create(info, schema));
    }
    return rules;
}
