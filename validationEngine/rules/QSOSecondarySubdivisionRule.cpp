#include "QSOSecondarySubdivisionRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsosecondarysubdivisionrule");

QSOValidationRuleInfo QSOSecondarySubdivisionRule::metadata(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.id = "invalid_secondary_subdivision";
    info.name = tr("Secondary subdivisions");
    info.description = tr("Check that the county (secondary subdivision) belongs to the ADIF list of the QSO's DXCC entity and agrees with the state. Entities without a list are not checked.");
    info.severity = QSOValidationRuleInfo::QLOG_SEVERITY_WARNING;
    info.requiresSecondarySubdivisions = true;
    // Like the other catalog checks, avoid loading the whole catalog on every QSO detail edit.
    info.checkInDetail = false;
    info.columns = QStringList{"cnty", "state", "dxcc", "country"};
    info.snapshotColumns = info.columns;
    info.addField(LogbookModel::COLUMN_COUNTY, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_STATE, QSOValidationField::TEXT);
    return info;
}

QSOSecondarySubdivisionRule::QSOSecondarySubdivisionRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info)
{
    FCT_IDENTIFICATION;
}

void QSOSecondarySubdivisionRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    const QString county = record.value("cnty").toString().trimmed().toUpper();
    if ( county.isEmpty() )
        return;

    // ADIF enumerates CNTY only for some entities; elsewhere it remains free text.
    const QHash<int, QHash<QString, QString>>::const_iterator entity
        = context.secondarySubdivisions.constFind(record.value("dxcc").toInt());
    if ( entity == context.secondarySubdivisions.constEnd() )
        return;

    const QHash<QString, QString>::const_iterator subdivision = entity->constFind(county);
    if ( subdivision == entity->constEnd() )
    {
        report(record, context,
               tr("The county is not in the ADIF list of secondary subdivisions for this DXCC entity. Review the county code and the DXCC entity."),
               {"cnty"});
        return;
    }

    const QString state = record.value("state").toString().trimmed().toUpper();
    if ( state.isEmpty() || subdivision->isEmpty() || state == subdivision.value() )
        return;

    report(record, context,
           tr("The county belongs to the primary subdivision %1, but the state is %2. Review the state and the county.")
               .arg(subdivision.value(), state),
           {"cnty", "state"});
}
