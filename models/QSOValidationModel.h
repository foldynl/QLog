#ifndef QLOG_MODELS_QSOVALIDATIONMODEL_H
#define QLOG_MODELS_QSOVALIDATIONMODEL_H

#include <QAbstractTableModel>
#include <QSet>
#include <QSortFilterProxyModel>
#include "core/LogLocale.h"
#include "validationEngine/QSOValidationTypes.h"

struct QSOValidationIssue
{
    QString ruleId;
    QSOValidationRuleInfo::Severity severity = QSOValidationRuleInfo::QLOG_SEVERITY_WARNING;
    QStringList messages;
    QStringList fields;
    QVector<QSOValidationTextProblem> textProblems;
    QList<qint64> relatedIds;
};

class QSOValidationModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        CALL,
        TIME,
        BAND_MODE,
        QLOG_SEVERITY,
        ISSUES,
        COLUMN_COUNT
    };
    enum Role
    {
        QSO_ID_ROLE = Qt::UserRole + 1,
        QLOG_SEVERITY_PRIORITY_ROLE, // Highest severity; resolved drafts sort after INFORMATION.
        DRAFT_ROLE,
        ISSUE_COUNT_ROLE,
        RULE_ROLE
    };

    explicit QSOValidationModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    void setResults(const QSOValidationResult &results);
    void updateResults(const QSOValidationResult &results, const QList<qint64> &ids);
    void setDraft(qint64 id, bool draft);
    int issueCount() const;
    QModelIndex indexForId(qint64 id) const;
    const QSOValidationItem *item(qint64 id) const;
    QList<QSOValidationIssue> issues(qint64 id) const;
    static QString displayValue(const QVariant &value, QSOValidationField::Type type, const LogLocale &locale);
    static QString displayMode(const QSqlRecord &record);
    static QString displayInvalidText(const QString &value, QString::size_type offset = 0);

private:
    struct Row
    {
        QSOValidationItem item;
        QList<QSOValidationIssue> issues;
        bool draft = false;
    };
    static QList<QSOValidationIssue> groupIssues(const QSOValidationItem &item,
                                                const QVector<QList<qint64>> &groups);
    void rebuildRows();
    void removeResolvedRows(const QSet<qint64> &ids);
    QVector<Row> rows;
    QHash<qint64, int> qsoRows;
    int totalIssues = 0;
    LogLocale locale;
};

class QSOValidationFilter : public QSortFilterProxyModel
{
public:
    explicit QSOValidationFilter(QObject *parent = nullptr);
    void setSeverity(int severity);
    void setSearch(const QString &search);
protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
private:
    int severity = -1;
    QString search;
};

#endif
