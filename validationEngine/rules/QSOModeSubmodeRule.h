#ifndef QLOG_VALIDATIONENGINE_RULES_QSOMODESUBMODERULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOMODESUBMODERULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOModeSubmodeRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOModeSubmodeRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema = QSqlRecord());
    explicit QSOModeSubmodeRule(const QSOValidationRuleInfo &info = metadata());
    void check(const QSqlRecord &record, QSOValidationContext &context) override;
};

#endif
