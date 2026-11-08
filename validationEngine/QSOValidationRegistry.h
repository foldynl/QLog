#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONREGISTRY_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONREGISTRY_H

#include <QSharedPointer>
#include "QSOValidationRule.h"

class QSOValidationRegistry
{
public:
    static QList<QSharedPointer<QSOValidationRule>> create(const QStringList *enabled = nullptr,
                                                         const QSqlRecord &schema = QSqlRecord());
};

#endif
