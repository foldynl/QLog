#include "QSOValidationContext.h"
#include "core/debug.h"
#include "data/BandPlan.h"
#include <QSqlField>

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationcontext");

void QSOValidationContext::add(const QSqlRecord &record, const QSOValidationFinding &finding)
{
    FCT_IDENTIFICATION;

    const qint64 id = record.value("id").toLongLong();

    const QHash<qint64, int>::const_iterator existing = rows.constFind(id);
    int row;

    if ( existing == rows.constEnd() )
    {
        row = result.items.size();
        rows.insert(id, row);
        QSOValidationItem item;
        item.record = summaryRecord(record);
        result.items.append(item);
    }
    else
        row = existing.value();

    QSOValidationItem &item = result.items[row];
    // Later rules may add fields absent from the first finding's snapshot.
    for ( const QString &name : finding.fields )
        if ( !item.record.contains(name) )
        {
            const int index = record.indexOf(name);
            if ( index >= 0 )
                item.record.append(record.field(index));
        }
    item.findings.append(finding);
}

QSqlRecord QSOValidationContext::summaryRecord(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    // Keep exact identity values, not the much wider projection needed by the text audit.
    static const QStringList names = {"id", "start_time", "callsign", "band", "mode", "submode", "sat_name"};
    QSqlRecord result;
    for ( const QString &name : names )
    {
        const int index = record.indexOf(name);
        if ( index >= 0 )
            result.append(record.field(index));
    }
    return result;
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
