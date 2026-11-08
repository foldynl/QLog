#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONCONTEXT_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONCONTEXT_H

#include <QSqlDatabase>
#include <QHash>
#include "data/Band.h"
#include "QSOValidationTypes.h"

// A context belongs to one invocation. Rule instances never cross threads/runs.
class QSOValidationContext
{
public:
    QSqlDatabase database;
    QList<Band> bands;
    bool scanning = false;
    QSOValidationResult result;
    QHash<qint64, int> rows;
    void add(const QSqlRecord &record, const QSOValidationFinding &finding);
    static QSqlRecord summaryRecord(const QSqlRecord &record);
    bool loadBands();
};

#endif
