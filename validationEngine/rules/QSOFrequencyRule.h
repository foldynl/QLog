#ifndef QLOG_VALIDATIONENGINE_RULES_QSOFREQUENCYRULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOFREQUENCYRULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOFrequencyRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOFrequencyRule)

public:
    QSOFrequencyRule();
    void check(const QSqlRecord &record, QSOValidationContext &context) override;
};

#endif
