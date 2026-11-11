#include "QSODuplicateRule.h"
#include "validationEngine/QSOValidationEngine.h"
#include "core/debug.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDataStream>

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsoduplicaterule");

QSOValidationRuleInfo QSODuplicateRule::metadata(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.id = "possible_duplicate";
    info.name = tr("Possible duplicates");
    info.description = tr("Find matching callsigns, start times to the second, bands, modes, submodes and satellites. Repeated contacts at different times are allowed.");
    info.columns = identityFields();

    info.addField(LogbookModel::COLUMN_TIME_ON, QSOValidationField::DATE_TIME);
    info.addField(LogbookModel::COLUMN_CALL, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_BAND, QSOValidationField::BAND);
    info.addField(LogbookModel::COLUMN_MODE, QSOValidationField::MODE);
    info.addField(LogbookModel::COLUMN_SAT_NAME, QSOValidationField::TEXT);
    return info;
}

QSODuplicateRule::QSODuplicateRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info)
{
    FCT_IDENTIFICATION;
}

const QStringList &QSODuplicateRule::identityFields()
{
    FCT_IDENTIFICATION;

    static const QStringList fields =
    {
        "callsign",
        "start_time",
        "band",
        "mode",
        "submode",
        "sat_name"
    };
    return fields;
}

QByteArray QSODuplicateRule::duplicateKey(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    const QDateTime start = QSOValidationEngine::qsoTime(record.value("start_time"));
    if ( !start.isValid() )
        return QByteArray();

    // QDataStream prefixes each string with its length, preserving field boundaries.
    // Joining strings with a separator could give different QSOs the same key when
    // imported field values contain that separator, causing false duplicate reports.
    QByteArray key;
    QDataStream stream(&key, QIODevice::WriteOnly);
    stream << start.toString("yyyy-MM-dd HH:mm:ss");

    for ( const QString &field : identityFields() )
    {
        if ( field == "start_time" )
            continue;
        const QString text = record.value(field).toString().toUpper();
        // Satellite and submode are optional; an incomplete basic identity is not a duplicate.
        if ( text.isEmpty() && field != "sat_name" && field != "submode" )
            return QByteArray();

        stream << (text.isEmpty() ? QLatin1String("") : text);
    }
    return key;
}

QList<qint64> QSODuplicateRule::findRelated(const QSqlRecord &record, QSOValidationContext &context, const QByteArray &key) const
{
    FCT_IDENTIFICATION;

    const QDateTime start = QSOValidationEngine::qsoTime(record.value("start_time"));
    const QStringList columns = QStringList{"id"} + info.columns;
    QSqlQuery query(context.database);
    // Both timestamp formats occur in QLog; ranges retain the index and fractional seconds.
    if ( !query.prepare("SELECT " + columns.join(',') + " FROM contacts "
                        "WHERE ((start_time >= :start AND start_time < :end) "
                        "OR (start_time >= :isoStart AND start_time < :isoEnd)) AND id != :id") )
    {
        context.result.error = tr("Cannot check for duplicate QSOs.");
        qCWarning(runtime) << query.lastError();
        return QList<qint64>();
    }

    query.bindValue(":start", start.toString("yyyy-MM-dd HH:mm:ss"));
    query.bindValue(":end", start.addSecs(1).toString("yyyy-MM-dd HH:mm:ss"));
    query.bindValue(":isoStart", start.toString("yyyy-MM-dd'T'HH:mm:ss"));
    query.bindValue(":isoEnd", start.addSecs(1).toString("yyyy-MM-dd'T'HH:mm:ss"));
    query.bindValue(":id", record.value("id"));
    if ( !query.exec() )
    {
        context.result.error = tr("Cannot check for duplicate QSOs.");
        qCWarning(runtime) << query.lastError();
        return QList<qint64>();
    }

    QList<qint64> related;
    while ( query.next() )
        if ( duplicateKey(query.record()) == key )
            related.append(query.value("id").toLongLong());

    if ( query.lastError().isValid() )
    {
        context.result.error = tr("Cannot check for duplicate QSOs.");
        qCWarning(runtime) << query.lastError();
        return QList<qint64>();
    }
    return related;
}

void QSODuplicateRule::reportDuplicate(const QSqlRecord &record, QSOValidationContext &context, int group) const
{
    FCT_IDENTIFICATION;

    report(record, context,
           tr("Another QSO has the same callsign, start time, band, mode, submode and satellite."),
           info.columns, group);
}

void QSODuplicateRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    const QByteArray key = duplicateKey(record);
    if ( key.isEmpty() )
        return;

    const qint64 id = record.value("id").toLongLong();
    int group;
    if ( context.scanning )
    {
        const QHash<QByteArray, QSqlRecord>::const_iterator first = firstSeen.constFind(key);
        if ( first == firstSeen.constEnd() )
        {
            firstSeen.insert(key, QSOValidationContext::summaryRecord(record));
            return;
        }
        group = groups.value(key, -1);
        if ( group < 0 )
        {
            group = context.result.groups.size();
            groups.insert(key, group);
            context.result.groups.append(QList<qint64>{first.value().value("id").toLongLong()});
            reportDuplicate(first.value(), context, group);
        }
        context.result.groups[group].append(id);
    }
    else
    {
        QList<qint64> related = findRelated(record, context, key);
        if ( related.isEmpty() )
            return;
        related.prepend(id);
        group = context.result.groups.size();
        context.result.groups.append(related);
    }
    reportDuplicate(record, context, group);
}
