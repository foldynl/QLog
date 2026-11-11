#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONTASK_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONTASK_H

#include <QThread>
#include <QAtomicInt>
#include <QSqlDatabase>
#include <QVariant>
#include <QHash>
#include <QSet>
#include "QSOValidationTypes.h"

class QSqlQuery;
class QSOValidationContext;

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
    QSOValidationResult updates;
    QSOValidationPreview preview;
    QVector<QSOValidationChange> requested;
    QStringList bands;
    QStringList modes;
    QSOValidationRecords records;
    QAtomicInt cancelled {0};
    void run() override;
    static QString selectRecords(bool auxiliary);
    static bool sameRecord(const QSqlRecord &left, const QSqlRecord &right);
signals:
    void progress(qint64 checked, qint64 total);

private:
    void scan(QSqlDatabase database);
    bool normalizeValue(QSOValidationContext &context, const QSOValidationField &metadata,
                        const QString &field, QVariant &value);
    bool normalizeStationCountry(QSOValidationChange &change, QSqlQuery &query, QHash<int, QString> &names);
    bool normalizeSotaAltitude(QSOValidationChange &change, const QSOFieldEnums::Binding &binding,
                               QSqlQuery &query, QHash<QString, QVariant> &altitudes);
    void prepareRequests(QSqlDatabase database);
    void buildPreview(QSqlDatabase database, const QSOValidationRecords &records);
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
