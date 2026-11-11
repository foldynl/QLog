#ifndef QLOG_UI_QSOVALIDATIONINSPECTOR_H
#define QLOG_UI_QSOVALIDATIONINSPECTOR_H

#include <QWidget>
#include <QVariantMap>
#include <QSet>
#include <QRegularExpression>
#include "models/QSOValidationModel.h"

namespace Ui
{
class QSOValidationInspector;
}

class QAbstractItemModel;

class QSOValidationInspector : public QWidget
{
    Q_OBJECT
public:
    explicit QSOValidationInspector(const QSqlRecord &schema, const QHash<QString, QString> &labels,
                                    QWidget *parent = nullptr);
    ~QSOValidationInspector();
    void setIssue(const QSqlRecord &record, const QSOValidationIssue &issue, const QVariantMap &draftValues,
                  const QStringList &bands, const QStringList &modes,
                  const QHash<qint64, QSqlRecord> &relatedRecords, bool editable,
                  const QSet<QString> &stationOverrides = QSet<QString>());
    void clear(const QString &message);
    void setIssuePosition(int position, int total);
    void setEditable(bool editable);
    void setDeletionMarks(const QSet<qint64> &ids);
    QList<qint64> comparisonIds() const;
    void setComparisonRecords(const QHash<qint64, QSqlRecord> &records);
    void comparisonFailed();
    QSqlRecord comparisonRecord(qint64 id) const;
    void invalidateComparison();
    void invalidateComparison(const QList<qint64> &ids);

signals:
    void navigationRequested(int offset);
    void valueChanged(const QString &field, const QVariant &value);
    void relatedRequested(qint64 id);
    void deletionRequested(qint64 id, qint64 keeper, bool remove);
    void textRepairRequested(const QVariantMap &values);
    void modeSubmodeChanged(const QString &mode, const QString &submode);
    void stationValuesChanged(const QVariantMap &values, const QSet<QString> &overrides);

private slots:
    void showComparison();
    void prepareTextRepair();

private:
    QWidget *createEditor(const QString &field, const QSOValidationField &metadata, const QVariant &value,
                          const QStringList &bands, const QStringList &modes);
    QString fieldLabel(const QString &field) const;
    QString qsoSummary(const QSqlRecord &record) const;
    void clearEditors();
    QString comparisonValue(const QVariant &value, const QString &field) const;
    static bool comparisonEqual(const QVariant &first, const QVariant &second, const QString &field);
    void updateDeletionButtons();
    void toggleDeletion(qint64 id);
    void changeValue(const QString &field, const QVariant &value);
    void showTextProblems(const QStringList &bands, const QStringList &modes);
    void showModeSubmode();
    void showStationValues();
    void suggestStationValues();
    void editStationValue(const QString &field, const QVariant &value);
    Ui::QSOValidationInspector *ui;
    QHash<int, QAbstractItemModel *> referenceModels;
    QSqlRecord schema;
    QHash<QString, QString> labels;
    LogLocale locale;
    QSqlRecord current;
    QSOValidationIssue issue;
    QVariantMap values;
    QSet<QString> stationOverrides;
    const QRegularExpression stationExpression;
    QSet<qint64> deletions;
    QSet<qint64> comparisonGroup;
    QHash<qint64, QSqlRecord> comparisonRecords;
    bool comparisonUnavailable = false;
    bool editable = false;
};

#endif
