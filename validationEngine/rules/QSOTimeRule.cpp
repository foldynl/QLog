#include "QSOTimeRule.h"
#include "validationEngine/QSOValidationEngine.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsotimerule");

QSOValidationRuleInfo QSOTimeRule::metadata(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.id = "time_consistency";
    info.name = tr("Time order");
    info.description = tr("Check that the QSO has a valid start and does not end before it starts. An empty end time is allowed.");
    info.severity = QSOValidationRuleInfo::QLOG_SEVERITY_ERROR;
    info.columns = QStringList{"start_time", "end_time"};

    info.addField(LogbookModel::COLUMN_TIME_ON, QSOValidationField::DATE_TIME);
    info.addField(LogbookModel::COLUMN_TIME_OFF, QSOValidationField::DATE_TIME);
    return info;
}

QSOTimeRule::QSOTimeRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info)
{
    FCT_IDENTIFICATION;
}

void QSOTimeRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    const QDateTime start = QSOValidationEngine::qsoTime(record.value("start_time"));
    const QVariant endValue = record.value("end_time");
    const QDateTime end = QSOValidationEngine::qsoTime(endValue);

    if ( !start.isValid() )
        report(record, context, tr("The start time is missing or invalid."), {"start_time"});

    if ( !endValue.toString().isEmpty() && !end.isValid() )
        report(record, context, tr("The end time is invalid."), {"end_time"});
    else if ( start.isValid() && end.isValid() && end < start )
        report(record, context, tr("The QSO ends before it starts."), {"start_time", "end_time"});
}
