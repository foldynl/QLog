#include "QSOValidationContext.h"
#include "QSOValidationRule.h"
#include "core/debug.h"
#include "data/BandPlan.h"
#include <QSqlField>
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonParseError>

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationcontext");

void QSOValidationContext::add(const QSqlRecord &record, const QSOValidationFinding &finding, const QStringList &snapshotColumns)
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
    for ( const QString &name : finding.fields + snapshotColumns )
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

bool QSOValidationContext::loadRuleData(const QList<QSharedPointer<QSOValidationRule>> &rules)
{
    FCT_IDENTIFICATION;

    bool needBands = false;
    bool needModes = false;
    for ( const QSharedPointer<QSOValidationRule> &rule : rules )
    {
        needBands |= rule->info.requiresBands;
        needModes |= rule->info.requiresModes;
    }
    return (!needBands || loadBands()) && (!needModes || loadModes());
}

bool QSOValidationContext::loadModes()
{
    FCT_IDENTIFICATION;

    QSqlQuery query(database);
    query.setForwardOnly(true);
    bool valid = query.exec("SELECT name, submodes FROM modes");
    while ( valid && query.next() )
    {
        const QString name = query.value(0).toString().toUpper();
        if ( name.isEmpty() || name.trimmed() != name || modes.contains(name) )
        {
            qCWarning(runtime) << "Invalid or duplicate mode name" << name;
            valid = false;
            break;
        }
        modes.insert(name);
        const QByteArray json = query.value(1).toByteArray();
        if ( json.isEmpty() )
            continue;

        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(json, &error);
        if ( error.error != QJsonParseError::NoError || !document.isArray() )
        {
            qCWarning(runtime) << "Invalid submode list" << name << error.errorString();
            valid = false;
            break;
        }
        for ( const QJsonValue &value : document.array() )
        {
            const QString submode = value.toString().toUpper();
            if ( !value.isString() || submode.isEmpty() || submode.trimmed() != submode
                 || (submodeParents.contains(submode) && submodeParents.value(submode) != name) )
            {
                qCWarning(runtime) << "Invalid or conflicting submode" << name << submode;
                valid = false;
                break;
            }
            submodeParents.insert(submode, name);
        }
    }
    if ( !valid || query.lastError().isValid() || modes.isEmpty() )
    {
        qCWarning(runtime) << "Cannot read the mode catalog" << query.lastError();
        modes.clear();
        submodeParents.clear();
        result.error = QObject::tr("Cannot read the modes and submodes.");
        return false;
    }
    return true;
}
