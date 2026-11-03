#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONRULE_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONRULE_H

#include "QSOValidationContext.h"

class QSOValidationRule
{
public:
    QSOValidationRuleInfo info;
    virtual ~QSOValidationRule() = default;
    virtual void check(const QSqlRecord &record, QSOValidationContext &context) = 0;

protected:
    void report(const QSqlRecord &record,
                QSOValidationContext &context,
                const QString &message,
                const QStringList &fields,
                int group = -1) const;
    void field(LogbookModel::ColumnID column, QSOValidationField::Type type);
};

#endif
