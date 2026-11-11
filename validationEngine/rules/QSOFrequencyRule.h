#ifndef QLOG_VALIDATIONENGINE_RULES_QSOFREQUENCYRULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOFREQUENCYRULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOFrequencyRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOFrequencyRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema = QSqlRecord());
    explicit QSOFrequencyRule(const QSOValidationRuleInfo &info = metadata());
    void check(const QSqlRecord &record, QSOValidationContext &context) override;
};

#endif
