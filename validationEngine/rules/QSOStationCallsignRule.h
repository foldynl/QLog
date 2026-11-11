#ifndef QLOG_VALIDATIONENGINE_RULES_QSOSTATIONCALLSIGNRULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOSTATIONCALLSIGNRULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>
#include <QRegularExpression>

class QSOStationCallsignRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOStationCallsignRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema = QSqlRecord());
    explicit QSOStationCallsignRule(const QSOValidationRuleInfo &info = metadata());
    void check(const QSqlRecord &record, QSOValidationContext &context) override;

private:
    const QRegularExpression callsignExpression;
};

#endif
