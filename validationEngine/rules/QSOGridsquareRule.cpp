#include "QSOGridsquareRule.h"
#include "data/Gridsquare.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsogridsquarerule");

QSOValidationRuleInfo QSOGridsquareRule::metadata(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.id = "invalid_gridsquare";
    info.name = tr("Gridsquares");
    info.description = tr("Check Grids (2, 4, 6 or 8 characters) and VUCC lists (two or four grids, each with 4 or 6 characters). Empty values are allowed.");
    info.severity = QSOValidationRuleInfo::QLOG_SEVERITY_ERROR;
    info.columns = QStringList{"gridsquare", "my_gridsquare", "vucc_grids", "my_vucc_grids"};
    info.addField(LogbookModel::COLUMN_GRID, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_MY_GRIDSQUARE, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_VUCC_GRIDS, QSOValidationField::TEXT);
    info.addField(LogbookModel::COLUMN_MY_VUCC_GRIDS, QSOValidationField::TEXT);
    return info;
}

QSOGridsquareRule::QSOGridsquareRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info),
      gridExpression(Gridsquare::gridRegEx()),
      vuccExpression(Gridsquare::gridVUCCRegEx())
{
    FCT_IDENTIFICATION;

    gridExpression.optimize();
    vuccExpression.optimize();
}

void QSOGridsquareRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    if ( fields.isEmpty() )
        for ( const QString &name : static_cast<const QStringList>(info.columns) )
            fields.append({record.indexOf(name), name.endsWith(QLatin1String("vucc_grids"))});

    QStringList invalidFields;
    bool invalidGrid = false;
    bool invalidVucc = false;
    for ( const CheckedField &field : static_cast<const QVector<CheckedField>>(fields) )
    {
        if ( field.index < 0 || record.isNull(field.index) )
            continue;

        const QString grid = record.value(field.index).toString();
        const QRegularExpression &expression = field.vucc ? vuccExpression : gridExpression;

        // The pattern's '$' also accepts a final newline; require the entire stored value.
        if ( grid.isEmpty() || expression.match(grid).capturedLength() == grid.size() )
            continue;

        invalidFields.append(record.fieldName(field.index));

        if ( field.vucc )
            invalidVucc = true;
        else
            invalidGrid = true;
    }

    if ( invalidFields.isEmpty() )
        return;

    QStringList messages;
    if ( invalidGrid )
        messages.append(tr("Enter a valid grid with 2, 4, 6 or 8 characters, or leave the value empty. For longer grids, the additional characters belong in the separate extended locator field."));

    if ( invalidVucc )
        messages.append(tr("Enter two or four comma-separated VUCC grids, each with 4 or 6 characters, or leave the value empty."));

    report(record, context, messages.join('\n'), invalidFields);
}
