#include "QSOValidationRegistry.h"
#include "rules/QSOTimeRule.h"
#include "rules/QSOFrequencyRule.h"
#include "rules/QSODuplicateRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationregistry");

QList<QSharedPointer<QSOValidationRule>> QSOValidationRegistry::create(const QStringList *enabled)
{
    FCT_IDENTIFICATION;

    // Register built-in rules here. Each invocation owns independent rule state.
    QList<QSharedPointer<QSOValidationRule>> rules =
    {
        QSharedPointer<QSOValidationRule>(new QSOTimeRule),
        QSharedPointer<QSOValidationRule>(new QSOFrequencyRule),
        QSharedPointer<QSOValidationRule>(new QSODuplicateRule)
    };

    if ( enabled )
        for ( int i = rules.size() - 1; i >= 0; --i )
            if ( !enabled->contains(rules.at(i)->info.id) )
                rules.removeAt(i);

    return rules;
}
