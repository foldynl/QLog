#include "QSOGridsquareRule.h"
#include "data/Gridsquare.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsogridsquarerule");

QSOGridsquareRule::QSOGridsquareRule()
    : gridExpression(Gridsquare::gridRegEx())
{
    FCT_IDENTIFICATION;

    gridExpression.optimize();

    info.id = "invalid_gridsquare";
    info.name = tr("Gridsquares");
    info.description = tr("Check that station and contacted station locators follow ADIF: 2, 4, 6 or 8 characters. Empty values are allowed.");
    info.severity = QSOValidationRuleInfo::ERROR;
    info.columns = QStringList{"gridsquare", "my_gridsquare"};
    field(LogbookModel::COLUMN_GRID, QSOValidationField::TEXT);
    field(LogbookModel::COLUMN_MY_GRIDSQUARE, QSOValidationField::TEXT);
}

void QSOGridsquareRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    QStringList invalidFields;
    for ( const QString &field : info.columns )
    {
        const QString grid = record.value(field).toString();
        // The pattern's '$' also accepts a final newline; require the entire stored value.
        if ( !grid.isEmpty() && gridExpression.match(grid).capturedLength() != grid.size() )
            invalidFields.append(field);
    }

    if ( !invalidFields.isEmpty() )
        report(record, context,
               tr("Enter a valid Maidenhead locator with 2, 4, 6 or 8 characters, or leave the value empty. For longer locators, the additional characters belong in the separate extended locator field."),
               invalidFields);
}
