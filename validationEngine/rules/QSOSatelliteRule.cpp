#include "QSOSatelliteRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsosatelliterule");

QSOSatelliteRule::QSOSatelliteRule()
{
    FCT_IDENTIFICATION;

    info.id = "satellite_consistency";
    info.name = tr("Satellite data");
    info.description = tr("Check that recorded satellite details use satellite propagation. Missing satellite details are allowed.");
    info.severity = QSOValidationRuleInfo::ERROR;
    info.columns = QStringList{"prop_mode", "sat_name", "sat_mode"};
    field(LogbookModel::COLUMN_PROP_MODE, QSOValidationField::TEXT);
    field(LogbookModel::COLUMN_SAT_NAME, QSOValidationField::TEXT);
    field(LogbookModel::COLUMN_SAT_MODE, QSOValidationField::TEXT);
}

void QSOSatelliteRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    if ( record.value("sat_name").toString().trimmed().isEmpty()
         && record.value("sat_mode").toString().trimmed().isEmpty() )
        return;

    const QString propagation = record.value("prop_mode").toString().trimmed();
    if ( propagation.compare(QLatin1String("SAT"), Qt::CaseInsensitive) == 0 )
        return;

    report(record, context,
           tr("Satellite details are recorded without satellite propagation. Review the propagation mode, satellite name and satellite mode."),
           info.columns);
}
