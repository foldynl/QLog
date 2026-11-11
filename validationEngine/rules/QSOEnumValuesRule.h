#ifndef QLOG_VALIDATIONENGINE_RULES_QSOENUMVALUESRULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOENUMVALUESRULE_H

#include "validationEngine/QSOValidationRule.h"

class QSOEnumValuesRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOEnumValuesRule)
public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema, bool references = false);
    QSOEnumValuesRule(const QSOValidationRuleInfo &info, const QSqlRecord &schema, bool references = false);
    void check(const QSqlRecord &record, QSOValidationContext &context) override;

private:
    struct CheckedField
    {
        const QSOFieldEnums::Binding *binding;
        QString name;
        QStringList related;
        int index;
    };
    QVector<CheckedField> fields;
    bool bound = false;
    bool references;
};

#endif
