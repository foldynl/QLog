#ifndef QLOG_VALIDATIONENGINE_RULES_QSODUPLICATERULE_H
#define QLOG_VALIDATIONENGINE_RULES_QSODUPLICATERULE_H

#include "validationEngine/QSOValidationRule.h"
#include <QCoreApplication>
#include <QHash>

class QSODuplicateRule : public QSOValidationRule
{
    Q_DECLARE_TR_FUNCTIONS(QSODuplicateRule)

public:
    static QSOValidationRuleInfo metadata(const QSqlRecord &schema = QSqlRecord());
    explicit QSODuplicateRule(const QSOValidationRuleInfo &info = metadata());
    static QByteArray duplicateKey(const QSqlRecord &record);
    void check(const QSqlRecord &record, QSOValidationContext &context) override;
private:
    static const QStringList &identityFields();
    QList<qint64> findRelated(const QSqlRecord &record, QSOValidationContext &context, const QByteArray &key) const;
    void reportDuplicate(const QSqlRecord &record, QSOValidationContext &context, int group) const;
    QHash<QByteArray, QSqlRecord> firstSeen;
    QHash<QByteArray, int> groups;
};

#endif
