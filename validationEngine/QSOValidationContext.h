#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONCONTEXT_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONCONTEXT_H

#include <QSqlDatabase>
#include <QHash>
#include <QSet>
#include <QSharedPointer>
#include <QAtomicInt>
#include "data/Band.h"
#include "QSOValidationTypes.h"

class QSOValidationRule;

// A context belongs to one invocation. Rule instances never cross threads/runs.
class QSOValidationContext
{
public:
    QSqlDatabase database;
    QList<Band> bands;
    QSet<QString> modes;
    QHash<QString, QString> submodeParents;
    QHash<int, QSet<QString>> enumValues;
    // DXCC -> upper-case secondary subdivision code -> its primary subdivision code.
    QHash<int, QHash<QString, QString>> secondarySubdivisions;
    const QAtomicInt *cancelled = nullptr;
    bool scanning = false;
    QSOValidationResult result;
    QHash<qint64, int> rows;
    void add(const QSqlRecord &record, const QSOValidationFinding &finding, const QStringList &snapshotColumns = QStringList());
    static QSqlRecord summaryRecord(const QSqlRecord &record);
    bool loadBands();
    bool loadModes();
    bool loadSecondarySubdivisions();
    bool loadRuleData(const QList<QSharedPointer<QSOValidationRule>> &rules);
    bool loadEnums(const QSet<int> &domains);
};

#endif
