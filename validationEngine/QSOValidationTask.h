#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONTASK_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONTASK_H

#include <QThread>
#include <QAtomicInt>
#include <QSqlDatabase>
#include <QVariant>
#include <QHash>
#include <QSet>
#include <QSharedPointer>
#include "QSOValidationTypes.h"

class QSOValidationContext;
class QSOValidationRule;

class QSOValidationTask : public QThread
{
    Q_OBJECT
public:
    enum Operation
    {
        SCAN,
        REQUEST_PREVIEW,
        RECHECK,
        EDITOR_CHOICES,
        READ_RECORDS
    };
    Operation operation = SCAN;
    QString path;
    QStringList enabled;
    QList<qint64> ids;
    QSOValidationResult result;
    QSOValidationResult previous;
    QSOValidationPreview preview;
    QVector<QSOValidationChange> requested;
    QStringList bands;
    QStringList modes;
    QSOValidationRecords records;
    QAtomicInt cancelled {0};
    void run() override;
    static bool sameRecord(const QSqlRecord &left, const QSqlRecord &right);
signals:
    void progress(qint64 checked, qint64 total);

private:
    void scan(QSqlDatabase database);
    static bool loadRuleBands(QSOValidationContext &context, const QList<QSharedPointer<QSOValidationRule>> &rules);
    bool normalizeValue(QSqlDatabase database, const QHash<QString, QSOValidationField::Type> &fields,
                        const QString &field, QVariant &value);
    void prepareRequests(QSqlDatabase database);
    void buildPreview(QSqlDatabase database, const QSOValidationRecords &records);
    void validatePreview(QSqlDatabase database);
    QSOValidationRecords readRecords(QSqlDatabase database, const QList<qint64> &selected);
    static void addDuplicateKey(const QSqlRecord &record, QSet<QByteArray> &keys, QSet<qint64> &seconds);
    QSOValidationRecords readAffectedRecords(QSqlDatabase database, QSet<qint64> &affected);
    void recheck(QSqlDatabase database);
    void mergeResults(const QSet<qint64> &affected);
    void loadEditorChoices(QSqlDatabase database);
    void loadQSORecords(QSqlDatabase database);
    static bool matchesExpected(const QSqlRecord &expected, const QSqlRecord &current);
};

#endif
