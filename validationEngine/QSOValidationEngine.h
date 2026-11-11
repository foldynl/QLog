#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONENGINE_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONENGINE_H

#include <QObject>
#include <QSqlDatabase>
#include <QTimer>
#include <QDateTime>
#include <QSet>
#include "QSOValidationTypes.h"

class QSqlQuery;
class QSOValidationTask;
class QSOValidationEngine : public QObject
{
    Q_OBJECT
public:
    explicit QSOValidationEngine(const QString &databasePath, QObject *parent = nullptr);
    ~QSOValidationEngine();
    static QDateTime qsoTime(const QVariant &value);
    static const QList<QSOValidationRuleInfo> rules();
    static QStringList enabledRules();
    static bool setRuleEnabled(const QString &id, bool enabled);
    static QString severityName(QSOValidationRuleInfo::Severity severity);
    static const QList<QSOValidationField> editableFields(const QString &ruleId = QString(),
                                                        const QSqlRecord &schema = QSqlRecord());
    static QSOValidationResult validateQSO(const QSqlRecord &record, QSqlDatabase database,
        const QStringList &enabled = enabledRules());
    const QSOValidationResult &results() const;
    const QSOValidationPreview &preview() const;
    bool isBusy() const;
    bool isChecking() const;
    bool hasResults() const;
    bool isStale() const;
    qint64 checkedCount() const;
    qint64 totalCount() const;
    void discardPreview();
    void shutdown();

public slots:
    void startCheck();
    void stopCheck();
    void prepareChanges(const QVector<QSOValidationChange> &requested);
    void recheckQSOs(const QVector<QSOValidationChange> &committed);
    void loadEditorChoices();
    void loadQSORecords(const QList<qint64> &ids);
    void applyChanges();

signals:
    void stateChanged();
    void logbookChanged();
    void resultsChanged();
    // IDs absent from updates.items no longer have findings.
    void resultsUpdated(const QList<qint64> &ids, const QSOValidationResult &updates);
    void editorChoicesReady(const QStringList &bands, const QStringList &modes);
    void recordsReady(const QSOValidationRecords &records);
    void previewReady();
    void changesApplied(const QVector<QSOValidationChange> &changes);
    void operationFailed(const QString &message);
    void applyFinished(int saved, const QString &message);

private:
    bool writeFields(QSqlQuery &query, const QSOValidationChange &change, const QStringList &fields);
    QString writeChange(QSqlQuery &query, QSOValidationChange &change);
    void applyNextBatch();
    void finishApply(const QString &error);
    void launch(QSOValidationTask *operation);
    void checkDatabaseVersion();
    bool readDatabaseVersion(qint64 &version);
    QString databasePath;
    QString observerName;
    QSqlDatabase observer;
    QTimer versionTimer;
    QSOValidationTask *task = nullptr;
    QSOValidationResult result;
    QSOValidationPreview pending;
    bool resultAvailable = false;
    bool stale = false;
    bool stopping = false;
    bool applying = false;
    bool cancelApply = false;
    int applyOffset = 0;
    int savedCount = 0;
    int deletedCount = 0;
    qint64 observedVersion = -1;
    qint64 checked = 0;
    qint64 total = 0;
};

#endif
