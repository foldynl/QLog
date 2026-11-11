#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONREGISTRY_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONREGISTRY_H

#include <QSharedPointer>
#include "QSOValidationRule.h"

class QSOValidationRegistry
{
public:
    static QList<QSOValidationRuleInfo> metadata(const QSqlRecord &schema = QSqlRecord(),
                                                const QString &id = QString());
    static QList<QSharedPointer<QSOValidationRule>> create(const QStringList *enabled = nullptr,
                                                         const QSqlRecord &schema = QSqlRecord());

private:
    struct Entry
    {
        QSOValidationRuleInfo (*metadata)(const QSqlRecord &schema);
        QSharedPointer<QSOValidationRule> (*create)(const QSOValidationRuleInfo &info, const QSqlRecord &schema);
    };
    template<class Rule> static Entry entry()
    {
        return {
            [](const QSqlRecord &schema) { return Rule::metadata(schema); },
            [](const QSOValidationRuleInfo &info, const QSqlRecord &)
            {
                return QSharedPointer<QSOValidationRule>(new Rule(info));
            }
        };
    }
    static const QList<Entry> &entries();
};

#endif
