#include "QSOValidationRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationrule");

void QSOValidationRule::field(LogbookModel::ColumnID column, QSOValidationField::Type type)
{
    FCT_IDENTIFICATION;

    QSOValidationField field;
    field.column = column;
    field.type = type;
    info.editableFields.append(field);
}

void QSOValidationRule::report(const QSqlRecord &record,
                               QSOValidationContext &context,
                               const QString &message,
                               const QStringList &fields, int group) const
{
    FCT_IDENTIFICATION;

    QSOValidationFinding finding;
    finding.ruleId = info.id;
    finding.severity = info.severity;
    finding.message = message;
    finding.fields = fields;
    finding.group = group;
    context.add(record, finding, info.snapshotColumns);
}
