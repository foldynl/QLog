#include "QSOEnumValuesRule.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsoenumvaluesrule");

QSOValidationRuleInfo QSOEnumValuesRule::metadata(const QSqlRecord &schema, bool references)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.id = references ? "unknown_reference" : "invalid_enum_values";
    info.name = references ? tr("Unknown references") : tr("Invalid field values");
    info.description = references ? tr("Check POTA, SOTA, WWFF and IOTA references against the local catalogs. Historical references may be missing.")
                                  : tr("Check that QSO field values belong to their supported lists, including historical values.");
    info.severity = references ? QSOValidationRuleInfo::QLOG_SEVERITY_WARNING : QSOValidationRuleInfo::QLOG_SEVERITY_ERROR;
    info.checkInDetail = false;

    for ( const QSOFieldEnums::Binding &binding : QSOFieldEnums::bindings() )
    {
        if ( QSOFieldEnums::definition(binding.domain).reference != references )
            continue;

        const QString name = binding.name(schema);
        if ( name.isEmpty() )
            continue;

        const QStringList related = binding.relatedNames(schema);
        info.columns.append(name);
        info.columns.append(related);
        info.enumDomains.insert(binding.domain);
        QSOValidationField field;
        field.column = binding.column;
        field.enumeration = &binding;
        field.type = references ? QSOValidationField::REFERENCE : QSOValidationField::ENUM;
        info.editableFields.append(field);

        if ( binding.domain == QSOFieldEnums::QSL_SENT || binding.domain == QSOFieldEnums::QSL_RCVD )
            info.addField(binding.related, QSOValidationField::DATE);
    }
    if ( !references )
    {
        info.addField(LogbookModel::COLUMN_SAT_NAME, QSOValidationField::TEXT);
        info.addField(LogbookModel::COLUMN_SAT_MODE, QSOValidationField::TEXT);
    }
    info.columns.removeDuplicates();
    return info;
}

QSOEnumValuesRule::QSOEnumValuesRule(const QSOValidationRuleInfo &info, const QSqlRecord &schema, bool checkReferences)
    : QSOValidationRule(info),
      references(checkReferences)
{
    FCT_IDENTIFICATION;

    for ( const QSOValidationField &field : info.editableFields )
        if ( field.enumeration )
            fields.append({field.enumeration, field.name(schema), field.enumeration->relatedNames(schema), -1});
}

void QSOEnumValuesRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    if ( !bound )
    {
        // Bind to this invocation's projection and skip unavailable reference catalogs once.
        for ( CheckedField &field : fields )
            if ( !references || !context.enumValues.value(field.binding->domain).isEmpty() )
                field.index = record.indexOf(field.name);
        bound = true;
    }
    QStringList invalid;
    QStringList missing;
    QStringList snapshot;
    for ( const CheckedField &field : static_cast<const QVector<CheckedField>>(fields) )
    {
        if ( field.index < 0 )
            continue;

        const QSOFieldEnums::Binding &binding = *field.binding;
        const QString value = record.value(field.index).toString().trimmed().toUpper();

        if ( value.isEmpty() && binding.allowEmpty )
            continue;

        const QSet<QString> &allowed = context.enumValues[binding.domain];
        bool invalidValue = !references && !allowed.contains(value);

        if ( references )
        {
            const QStringList entries = binding.domain == QSOFieldEnums::POTA ? value.split(',') : QStringList{value};
            for ( const QString &entry : entries )
            {
                const QString reference = binding.domain == QSOFieldEnums::POTA ? entry.section('@', 0, 0).trimmed() : entry;
                if ( !allowed.contains(reference) )
                {
                    invalidValue = true;
                    missing.append(tr("%1: %2").arg(field.name.toUpper(), entry));
                }
            }
        }
        if ( invalidValue )
        {
            invalid.append(field.name);
            snapshot.append(field.related);
        }
    }
    if ( !invalid.isEmpty() )
    {
        QSOValidationFinding finding;
        finding.ruleId = info.id;
        finding.severity = info.severity;
        finding.fields = invalid;
        finding.message = references ? tr("These references were not found in the local catalogs. A historical reference may still be correct. Review the values before changing them.\n%1").arg(missing.join('\n'))
                                     : tr("The marked fields contain unsupported values. Choose the correct values from the lists. Review any related dates or satellite details before saving.");
        context.add(record, finding, snapshot);
    }
}
