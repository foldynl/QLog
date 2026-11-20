#include "QSOModeSubmodeRule.h"
#include "data/Data.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsomodesubmoderule");

QSOValidationRuleInfo QSOModeSubmodeRule::metadata(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.id = "invalid_mode_submode";
    info.name = tr("Mode and submode");
    info.description = tr("Check that the mode and optional submode form a valid pair according to ADIF. Historical import-only mode names need conversion to their mode/submode pair.");
    info.severity = QSOValidationRuleInfo::QLOG_SEVERITY_ERROR;
    info.requiresModes = true;
    info.columns = QStringList{"mode", "submode"};
    info.addField(LogbookModel::COLUMN_MODE, QSOValidationField::MODE);
    info.addField(LogbookModel::COLUMN_SUBMODE, QSOValidationField::SUBMODE);
    return info;
}

QSOModeSubmodeRule::QSOModeSubmodeRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info)
{
    FCT_IDENTIFICATION;
}

void QSOModeSubmodeRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    const QString mode = record.value("mode").toString().toUpper();
    const QString submode = record.value("submode").toString().toUpper();
    const bool knownMode = context.modes.contains(mode);
    if ( knownMode && Data::isSubmodeForMode(mode, submode, context.submodeParents) )
        return;

    QStringList reasons;
    if ( !knownMode )
    {
        // Import-only MODE names are submodes in the canonical catalog, never selectable modes.
        const QString expectedMode = context.submodeParents.value(mode);
        if ( !expectedMode.isEmpty() )
            reasons << tr("%1 is a submode of %2. Choose the mode and submode separately.").arg(mode, expectedMode);
        else
            reasons << (mode.isEmpty() ? tr("Choose a mode.") : tr("The mode %1 is not recognized.").arg(mode));
    }

    if ( !submode.isEmpty() )
    {
        const QString expectedMode = context.submodeParents.value(submode);
        if ( expectedMode.isEmpty() )
            reasons << tr("The submode %1 is not recognized.").arg(submode);
        else if ( knownMode && expectedMode != mode )
            reasons << tr("The submode %1 belongs to %2, not %3.").arg(submode, expectedMode, mode);
    }

    report(record, context, reasons.join('\n'), info.columns);
}
