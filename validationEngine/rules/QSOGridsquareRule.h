#ifndef QLOG_VALIDATIONENGINE_RULES_QSOGRIDSQUARERULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOGRIDSQUARERULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>
#include <QRegularExpression>

class QSOGridsquareRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOGridsquareRule)

public:
    QSOGridsquareRule();
    void check(const QSqlRecord &record, QSOValidationContext &context) override;

private:
    const QRegularExpression gridExpression;
};

#endif
