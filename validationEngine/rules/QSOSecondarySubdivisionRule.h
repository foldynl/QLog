#ifndef QLOG_VALIDATIONENGINE_RULES_QSOSECONDARYSUBDIVISIONRULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOSECONDARYSUBDIVISIONRULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOSecondarySubdivisionRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOSecondarySubdivisionRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema = QSqlRecord());
    explicit QSOSecondarySubdivisionRule(const QSOValidationRuleInfo &info = metadata());
    void check(const QSqlRecord &record, QSOValidationContext &context) override;
};

#endif
