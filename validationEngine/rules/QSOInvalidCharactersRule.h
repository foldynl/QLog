#ifndef QLOG_VALIDATIONENGINE_RULES_QSOINVALIDCHARACTERSRULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOINVALIDCHARACTERSRULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOInvalidCharactersRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOInvalidCharactersRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema);
    explicit QSOInvalidCharactersRule(const QSOValidationRuleInfo &info);
    void check(const QSqlRecord &record, QSOValidationContext &context) override;

private:
    // A rule instance belongs to one run, whose query projection stays unchanged.
    QVector<int> columns;
};

#endif
