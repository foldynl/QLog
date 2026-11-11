#ifndef QLOG_VALIDATIONENGINE_RULES_QSOSATELLITERULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOSATELLITERULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>

class QSOSatelliteRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOSatelliteRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema = QSqlRecord());
    explicit QSOSatelliteRule(const QSOValidationRuleInfo &info = metadata());
    void check(const QSqlRecord &record, QSOValidationContext &context) override;
};

#endif
