#ifndef QLOG_VALIDATIONENGINE_RULES_QSOINVALIDCHARACTERSRULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOINVALIDCHARACTERSRULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOInvalidCharactersRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOInvalidCharactersRule)

public:
    explicit QSOInvalidCharactersRule(const QSqlRecord &schema);
    void check(const QSqlRecord &record, QSOValidationContext &context) override;

private:
    // A rule instance belongs to one run, whose query projection stays unchanged.
    QVector<int> columns;
};

#endif
