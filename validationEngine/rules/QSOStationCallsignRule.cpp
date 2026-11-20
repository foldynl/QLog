#include "QSOStationCallsignRule.h"
#include "data/Callsign.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsostationcallsignrule");

QSOValidationRuleInfo QSOStationCallsignRule::metadata(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.id = "missing_station_callsign";
    info.name = tr("Station identification");
    info.description = tr("Check that the station callsign or the operator's callsign is recorded and that all supplied callsigns have a valid format.");
    info.severity = QSOValidationRuleInfo::QLOG_SEVERITY_WARNING;
    info.columns = QStringList{"station_callsign", "operator", "my_dxcc", "my_cq_zone", "my_itu_zone", "my_country", "my_country_intl"};
    info.snapshotColumns = info.columns;
    info.addField(LogbookModel::COLUMN_STATION_CALLSIGN, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_OPERATOR, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_MY_DXCC, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_MY_CQ_ZONE, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_MY_ITU_ZONE, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_MY_COUNTRY, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_MY_COUNTRY_INTL, QSOValidationField::TEXT);
    return info;
}

QSOStationCallsignRule::QSOStationCallsignRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info),
      callsignExpression(QRegularExpression::anchoredPattern(Callsign::callsignRegExString()),
                         QRegularExpression::CaseInsensitiveOption)
{
    FCT_IDENTIFICATION;
}

void QSOStationCallsignRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    static const QStringList CALLSIGN_FIELDS = {"station_callsign", "operator"};
    bool present = false;
    QStringList invalidFields;
    for ( const QString &field : CALLSIGN_FIELDS )
    {
        const QString callsign = record.value(field).toString();
        if ( callsign.trimmed().isEmpty() )
            continue;

        present = true;
        if ( !callsignExpression.match(callsign).hasMatch() )
            invalidFields.append(field);
    }

    // ADIF uses OPERATOR as the station callsign when STATION_CALLSIGN is absent.
    if ( !present )
        report(record, context,
               tr("Enter the station callsign or the operator's callsign. When the station callsign is missing, ADIF uses the operator's callsign for the station."),
               CALLSIGN_FIELDS);
    else if ( !invalidFields.isEmpty() )
        report(record, context, tr("The affected fields do not contain valid callsigns."), invalidFields);
}
