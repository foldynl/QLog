#include "QSOInvalidCharactersRule.h"
#include "core/debug.h"
#include <QSqlField>

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsoinvalidcharactersrule");

QSOValidationRuleInfo QSOInvalidCharactersRule::metadata(const QSqlRecord &schema)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    // Keep the original ID so saved rule preferences remain valid.
    info.id = "xml_invalid_characters";
    info.name = tr("Invalid characters");
    info.description = tr("Find invalid characters in QSO text fields. Checking never changes the logbook.");
    info.severity = QSOValidationRuleInfo::QLOG_SEVERITY_ERROR;
    // Full-record audits are reviewed in Check Logbook; the detail form cannot edit every field.
    info.checkInDetail = false;
    for ( int index = 0; index < schema.count(); ++index )
    {
        const QSqlField sqlField = schema.field(index);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const bool text = sqlField.metaType().id() == QMetaType::QString;
#else
        const bool text = sqlField.type() == QVariant::String;
#endif
        if ( !text )
            continue;
        info.columns.append(sqlField.name());
        if ( index > LogbookModel::COLUMN_ID && index < LogbookModel::COLUMN_LAST_ELEMENT
             && index != LogbookModel::COLUMN_FIELDS && !sqlField.isReadOnly() )
            info.addField(static_cast<LogbookModel::ColumnID>(index), QSOValidationField::TEXT_REPAIR);
    }
    return info;
}

QSOInvalidCharactersRule::QSOInvalidCharactersRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info)
{
    FCT_IDENTIFICATION;
}

void QSOInvalidCharactersRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    if ( columns.isEmpty() )
        for ( const QString &name : info.columns )
        {
            const int index = record.indexOf(name);
            if ( index >= 0 )
                columns.append(index);
        }

    QSOValidationFinding finding;
    qint64 characterCount = 0;
    for ( int index : columns )
    {
        if ( record.isNull(index) )
            continue;
        const QString value = record.value(index).toString();
        const QVector<XmlText::InvalidCharacter> characters = XmlText::invalidCharacters(value);
        if ( characters.isEmpty() )
            continue;
        QSOValidationTextProblem problem;
        problem.field = record.fieldName(index);
        problem.characters = characters;
        characterCount += characters.size();
        finding.fields.append(problem.field);
        finding.textProblems.append(problem);
    }
    if ( finding.textProblems.isEmpty() )
        return;
    finding.ruleId = info.id;
    finding.severity = info.severity;
    finding.message = tr("Invalid characters: %1. Affected fields: %2.\nReplace the marked characters with spaces, then review or edit the new values before saving. All other text is preserved.")
                          .arg(characterCount).arg(finding.textProblems.size());
    context.add(record, finding);
}
