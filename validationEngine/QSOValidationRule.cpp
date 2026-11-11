#include "QSOValidationRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationrule");

QSOValidationRule::QSOValidationRule(const QSOValidationRuleInfo &info) : info(info)
{
    FCT_IDENTIFICATION;
}

void QSOValidationRuleInfo::addField(LogbookModel::ColumnID column, QSOValidationField::Type type)
{
    FCT_IDENTIFICATION;

    QSOValidationField field;
    field.column = column;
    field.enumeration = QSOFieldEnums::binding(column);
    field.type = field.enumeration ? (QSOFieldEnums::definition(field.enumeration->domain).reference
                                     ? QSOValidationField::REFERENCE : QSOValidationField::ENUM) : type;
    editableFields.append(field);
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
