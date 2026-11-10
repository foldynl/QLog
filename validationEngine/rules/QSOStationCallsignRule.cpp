#include "QSOStationCallsignRule.h"
#include "data/Callsign.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsostationcallsignrule");

QSOStationCallsignRule::QSOStationCallsignRule()
    : callsignExpression(QRegularExpression::anchoredPattern(Callsign::callsignRegExString()),
                         QRegularExpression::CaseInsensitiveOption)
{
    FCT_IDENTIFICATION;

    info.id = "missing_station_callsign";
    info.name = tr("Station identification");
    info.description = tr("Check that the station callsign or the operator's callsign is recorded and that all supplied callsigns have a valid format.");
    info.severity = QSOValidationRuleInfo::WARNING;
    info.columns = QStringList{"station_callsign", "operator"};
    field(LogbookModel::COLUMN_STATION_CALLSIGN, QSOValidationField::TEXT);
    field(LogbookModel::COLUMN_OPERATOR, QSOValidationField::TEXT);
}

void QSOStationCallsignRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    bool present = false;
    QStringList invalidFields;
    for ( const QString &field : info.columns )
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
               info.columns);
    else if ( !invalidFields.isEmpty() )
        report(record, context, tr("The affected fields do not contain valid callsigns."), invalidFields);
}
