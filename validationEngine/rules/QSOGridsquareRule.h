#ifndef QLOG_VALIDATIONENGINE_RULES_QSOGRIDSQUARERULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSOGRIDSQUARERULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>
#include <QRegularExpression>

class QSOGridsquareRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSOGridsquareRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema = QSqlRecord());
    explicit QSOGridsquareRule(const QSOValidationRuleInfo &info = metadata());
    void check(const QSqlRecord &record, QSOValidationContext &context) override;

private:
    struct CheckedField
    {
        int index;
        bool vucc;
    };
    // Each rule instance checks a single query projection throughout its run.
    QVector<CheckedField> fields;
    const QRegularExpression gridExpression;
    const QRegularExpression vuccExpression;
};

#endif
