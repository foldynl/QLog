#include "QSOValidationContext.h"
#include "core/debug.h"
#include "data/BandPlan.h"

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationcontext");

void QSOValidationContext::add(const QSqlRecord &record, const QSOValidationFinding &finding)
{
    FCT_IDENTIFICATION;

    const qint64 id = record.value("id").toLongLong();

    auto existing = rows.constFind(id);
    int row;

    if ( existing == rows.constEnd() )
    {
        row = result.items.size();
        rows.insert(id, row);
        QSOValidationItem item;
        item.record = record;
        result.items.append(item);
    }
    else
        row = existing.value();

    result.items[row].findings.append(finding);
}

bool QSOValidationContext::loadBands()
{
    FCT_IDENTIFICATION;

    bool ok = false;
    bands = BandPlan::bandsList(false, false, database, &ok);
    if ( !ok )
        result.error = QObject::tr("Cannot read the frequency bands.");
    return ok;
}
