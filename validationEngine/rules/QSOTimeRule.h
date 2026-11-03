#ifndef QLOG_VALIDATIONENGINE_RULES_QSOTIMERULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOTIMERULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOTimeRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOTimeRule)

public:
    QSOTimeRule();
    void check(const QSqlRecord &record, QSOValidationContext &context) override;
};

#endif
