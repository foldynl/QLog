#ifndef QLOG_UI_QSOVALIDATIONDIALOG_H
#define QLOG_UI_QSOVALIDATIONDIALOG_H

#include <QDialog>
#include <QHash>
#include <QVariantMap>
#include "validationEngine/QSOValidationEngine.h"
#include "models/QSOValidationModel.h"

namespace Ui
{
class QSOValidationDialog;
}
class QSOValidationInspector;

class QSOValidationDialog : public QDialog
{
    Q_OBJECT
public:
    explicit QSOValidationDialog(QSOValidationEngine *validationEngine, QWidget *parent = nullptr);
    ~QSOValidationDialog();
    void reject() override;

protected:
    void changeEvent(QEvent *event) override;

private slots:
    void updateFilter();
    void discardCurrent();
    void saveCurrent();
    void showContextMenu(const QPoint &position);
    void showRules();

private:
    struct Draft
    {
        QSqlRecord before;
        QVariantMap values;
        QSet<QString> stationOverrides;
        QList<QSOValidationIssue> issues;
        qint64 keeper = 0;
        QSqlRecord keeperBefore;
    };
    enum SavePhase
    {
        IDLE,
        PREPARING,
        APPLYING,
        RECHECKING
    };
    enum class EditorChoices
    {
        UNLOADED,
        LOADING,
        READY,
        FAILED
    };
    static QHash<QString, QString> logbookLabels(const QSqlRecord &schema);
    void updateState();
    void setupAppearance();
    void updateLabelPalette();
    void loadPendingData();
    void flushEditor();
    void updateResults();
    void updateQueue(const QList<qint64> &ids, const QSOValidationResult &updates);
    void updateSummary();
    void showCurrentIssue();
    void selectQSO(qint64 id);
    void restoreCurrentQSO(qint64 id, int fallbackRow = 0);
    void changeIssue(int offset);
    void editValue(const QString &field, const QVariant &value, bool retain = false);
    void editStationValues(const QVariantMap &values, const QSet<QString> &overrides);
    void discardDraft(const qint64 id);
    void markDeletion(qint64 id, qint64 keeper, bool remove);
    void prepareSharedEdits(const QModelIndexList &selected, const QSOValidationChange &source);
    void prepareSave(const QVector<QSOValidationChange> &requests, bool batch = false);
    void prepared();
    void applied(int saved, const QString &message);
    void finishReview(bool refreshInspector);
    void failOperation(const QString &message);
    QList<QSOValidationIssue> currentIssues() const;
    QVector<QSOValidationChange> draftRequests(const QSet<qint64> &ids) const;
    QSet<qint64> currentDraftIds() const;
    void setMessage(const QString &message);
    Ui::QSOValidationDialog *ui;
    QSOValidationEngine *engine;
    QSOValidationModel *model;
    QSOValidationFilter *filter;
    QSOValidationInspector *inspector;
    QHash<qint64, Draft> drafts;
    QHash<QString, QString> fieldLabels;
    QStringList bands;
    QStringList modes;
    EditorChoices choicesState = EditorChoices::UNLOADED;
    qint64 currentId = 0;
    int issuePosition = 0;
    SavePhase savePhase = IDLE;
    bool batchSave = false;
    QList<qint64> readingComparisonIds;
    // Keepers are locked too; only requested targets may lose normalized no-op drafts.
    QSet<qint64> savingIds;
    QSet<qint64> requestedIds;
    QVector<QSOValidationChange> committed;
    qint64 savedSelection = 0;
    QString savedRule;
    QString saveMessage;
    int savedRow = 0;
    quint64 navigationVersion = 0;
    quint64 savedNavigation = 0;
};
#endif
