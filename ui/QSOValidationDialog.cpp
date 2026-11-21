#include "QSOValidationDialog.h"
#include "ui_QSOValidationDialog.h"
#include "QSOValidationInspector.h"
#include "QSOValidationRulesDialog.h"
#include "QSOValidationChangesDialog.h"
#include "models/QSOValidationModel.h"
#include "models/LogbookModel.h"
#include "data/Data.h"
#include "core/debug.h"
#include <QMessageBox>
#include <QMenu>
#include <QScrollBar>
#include <QTimer>
#include <QStyle>
#include <QApplication>
#include <QEvent>
#include <QScreen>

MODULE_IDENTIFICATION("qlog.ui.qsovalidationdialog");

QHash<QString, QString> QSOValidationDialog::logbookLabels(const QSqlRecord &schema)
{
    FCT_IDENTIFICATION;

    QHash<QString, QString> labels;

    for ( int column = 0; column < schema.count(); ++column )
    {
        const QString label = LogbookModel::getFieldNameTranslation(static_cast<LogbookModel::ColumnID>(column));

        if ( !label.isEmpty() )
            labels.insert(schema.fieldName(column), label);
    }
    labels.insert("wavelog_qso_upload_status", tr("Wavelog Upload Status"));
    labels.insert("wavelog_qso_upload_date", tr("Wavelog Upload Date"));
    return labels;
}

QSOValidationDialog::QSOValidationDialog(QSOValidationEngine *validationEngine, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::QSOValidationDialog),
    engine(validationEngine),
    model(nullptr),
    filter(new QSOValidationFilter(this)),
    inspector(nullptr)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    const QSqlRecord schema = QSqlDatabase::database().record("contacts");
    fieldLabels = logbookLabels(schema);

    model = new QSOValidationModel(this);
    inspector = new QSOValidationInspector(schema, fieldLabels, this);

    ui->inspectorHostLayout->addWidget(inspector);
    connect(inspector, &QSOValidationInspector::textRepairRequested, this, [this](const QVariantMap &repairs)
    {
        for ( QVariantMap::const_iterator value = repairs.constBegin(); value != repairs.constEnd(); ++value )
            editValue(value.key(), value.value());
        model->setDraft(currentId, drafts.contains(currentId));
        showCurrentIssue();
    });
    filter->setSourceModel(model);
    ui->queueView->setModel(filter);
    filter->sort(QSOValidationModel::QLOG_SEVERITY, Qt::AscendingOrder);

    setupAppearance();

    connect(ui->queueView->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex &index)
    {
        const qint64 id = index.data(QSOValidationModel::QSO_ID_ROLE).toLongLong();

        if ( id == currentId )
            return;

        flushEditor();
        ++navigationVersion;
        currentId = id;
        issuePosition = 0;
        showCurrentIssue();
    });
    connect(ui->sortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index)
    {
        const QList<int> columns =
        {
            QSOValidationModel::QLOG_SEVERITY,
            QSOValidationModel::TIME,
            QSOValidationModel::CALL
        };
        filter->sort(columns.at(index), index == 1 ? Qt::DescendingOrder : Qt::AscendingOrder);
    });
    connect(inspector, &QSOValidationInspector::navigationRequested, this, &QSOValidationDialog::changeIssue);
    connect(inspector, &QSOValidationInspector::valueChanged, this, [this](const QString &field, const QVariant &value)
    {
        editValue(field, value);
        model->setDraft(currentId, drafts.contains(currentId));
        updateState();
    });
    connect(inspector, &QSOValidationInspector::modeSubmodeChanged, this, [this](const QString &mode, const QString &submode)
    {
        editValue("mode", mode);
        editValue("submode", submode);
        model->setDraft(currentId, drafts.contains(currentId));
        updateState();
    });
    connect(inspector, &QSOValidationInspector::stationValuesChanged, this, &QSOValidationDialog::editStationValues);
    connect(inspector, &QSOValidationInspector::relatedRequested, this, [this](qint64 id)
    {
        if ( !filter->mapFromSource(model->indexForId(id)).isValid() )
        {
            ui->searchEdit->clear();
            ui->severityCombo->setCurrentIndex(0);
        }
        selectQSO(id);
    });
    connect(inspector, &QSOValidationInspector::deletionRequested, this, &QSOValidationDialog::markDeletion);
    connect(ui->startButton, &QPushButton::clicked, this, [this]()
    {
        if ( drafts.isEmpty() && !engine->isBusy() )
        {
            setMessage(QString());
            engine->startCheck();
        }
    });
    connect(ui->stopButton, &QPushButton::clicked, engine, &QSOValidationEngine::stopCheck);
    connect(engine, &QSOValidationEngine::stateChanged, this, &QSOValidationDialog::updateState);
    connect(engine, &QSOValidationEngine::resultsChanged, this, &QSOValidationDialog::updateResults);
    connect(engine, &QSOValidationEngine::resultsUpdated, this, &QSOValidationDialog::updateQueue);
    connect(engine, &QSOValidationEngine::logbookChanged, this, [this]()
    {
        readingComparisonIds.clear();
        inspector->invalidateComparison();
        updateState();
    });
    connect(engine, &QSOValidationEngine::previewReady, this, &QSOValidationDialog::prepared);
    connect(engine, &QSOValidationEngine::changesApplied, this, [this](const QVector<QSOValidationChange> &changes)
    {
        if ( savePhase != APPLYING )
            return;

        committed += changes;

        for ( const auto &change : changes )
            discardDraft(change.before.value("id").toLongLong());
    });
    connect(engine, &QSOValidationEngine::applyFinished, this, &QSOValidationDialog::applied);
    connect(engine, &QSOValidationEngine::operationFailed, this, &QSOValidationDialog::failOperation);
    connect(engine, &QSOValidationEngine::editorChoicesReady, this, [this](const QStringList &newBands, const QStringList &newModes)
    {
        bands = newBands;
        modes = newModes;
        choicesState = EditorChoices::READY;
        showCurrentIssue();
    });
    connect(engine, &QSOValidationEngine::recordsReady, this, [this](const QSOValidationRecords &records)
    {
        const bool requested = !readingComparisonIds.isEmpty();
        readingComparisonIds.clear();

        if ( requested )
            inspector->setComparisonRecords(records);

        updateState();
    });
    updateResults();
}

QSOValidationDialog::~QSOValidationDialog()
{
    FCT_IDENTIFICATION;
    delete ui;
}

void QSOValidationDialog::setupAppearance()
{
    FCT_IDENTIFICATION;

    updateLabelPalette();

    for ( QLabel *label : {ui->checkedCount, ui->affectedCount, ui->issueCount} )
    {
        QFont heading = label->font();
        if ( heading.pointSizeF() > 0 )
            heading.setPointSizeF(heading.pointSizeF() * 1.85);

        label->setFont(heading);
    }

    const int line = fontMetrics().height();
    ui->progressBar->setFixedHeight(qMax(3, line / 3));
    ui->messageLabel->hide();
    ui->contentSplitter->setSizes({410, 790});

    if ( ui->rulesButton->icon().isNull() )
        ui->rulesButton->setIcon(style()->standardIcon(QStyle::SP_FileDialogDetailedView));

    if ( ui->startButton->icon().isNull() )
        ui->startButton->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
    if ( ui->stopButton->icon().isNull() )
        ui->stopButton->setIcon(style()->standardIcon(QStyle::SP_BrowserStop));
    if ( ui->discardButton->icon().isNull() )
        ui->discardButton->setIcon(style()->standardIcon(QStyle::SP_DialogResetButton));
    if ( ui->closeButton->icon().isNull() )
        ui->closeButton->setIcon(style()->standardIcon(QStyle::SP_DialogCloseButton));
    if ( ui->saveButton->icon().isNull() )
        ui->saveButton->setIcon(style()->standardIcon(QStyle::SP_DialogSaveButton));

    const QScreen *screen = parentWidget() ? parentWidget()->screen()
                                           : QGuiApplication::primaryScreen();

    if ( screen )
    {
        const int frame = qMax(style()->pixelMetric(QStyle::PM_MdiSubWindowFrameWidth),
                               style()->pixelMetric(QStyle::PM_DefaultFrameWidth));
        const QSize limit = screen->availableGeometry().size() - QSize(frame * 2, frame * 2 + style()->pixelMetric(QStyle::PM_TitleBarHeight));
        setMinimumSize(minimumSize().boundedTo(limit));
        resize(size().boundedTo(limit));
    }
}

void QSOValidationDialog::updateLabelPalette()
{
    FCT_IDENTIFICATION;

    const QColor text = palette().color(QPalette::WindowText);
    const QColor background = palette().color(QPalette::Window);
    const QColor muted((text.red() * 2 + background.red()) / 3, (text.green() * 2 + background.green()) / 3, (text.blue() * 2 + background.blue()) / 3);
    const QStringList names = {"qsoLabel", "severityLabel", "queueStatus", "statusLabel", "issuePosition"};

    for ( QLabel *label : findChildren<QLabel *>() )
        if ( label->objectName().endsWith("Caption") || names.contains(label->objectName()) )
        {
            QPalette colors = label->palette();
            colors.setColor(QPalette::WindowText, muted);
            label->setPalette(colors);
        }
}

void QSOValidationDialog::changeEvent(QEvent *event)
{
    FCT_IDENTIFICATION;

    QDialog::changeEvent(event);

    if ( inspector && event->type() == QEvent::PaletteChange )
        updateLabelPalette();
}

void QSOValidationDialog::loadPendingData()
{
    FCT_IDENTIFICATION;

    if ( engine->isBusy() || savePhase != IDLE )
        return;

    if ( choicesState == EditorChoices::UNLOADED )
    {
        choicesState = EditorChoices::LOADING;
        engine->loadEditorChoices();
        return;
    }

    const QList<qint64> ids = inspector->comparisonIds();

    if ( !ids.isEmpty() )
    {
        readingComparisonIds = ids;
        engine->loadQSORecords(ids);
    }
}

void QSOValidationDialog::setMessage(const QString &message)
{
    FCT_IDENTIFICATION;

    ui->messageLabel->setText(message);
    ui->messageLabel->setToolTip(message);
    ui->messageLabel->setVisible(!message.isEmpty());
}

void QSOValidationDialog::updateResults()
{
    FCT_IDENTIFICATION;

    flushEditor();
    const qint64 selected = currentId;
    const int scroll = ui->queueView->verticalScrollBar()->value();
    inspector->clear(tr("Select a QSO to review its findings."));
    model->setResults(engine->results());

    if ( choicesState == EditorChoices::FAILED )
        choicesState = EditorChoices::UNLOADED;

    updateSummary();

    restoreCurrentQSO(selected);
    ui->queueView->verticalScrollBar()->setValue(scroll);
    showCurrentIssue();
}

void QSOValidationDialog::updateQueue(const QList<qint64> &ids, const QSOValidationResult &updates)
{
    FCT_IDENTIFICATION;

    if ( ids.contains(currentId) )
        flushEditor();

    const int scroll = ui->queueView->verticalScrollBar()->value();
    const qint64 selected = currentId;

    inspector->invalidateComparison(ids);
    model->updateResults(updates, ids);
    updateSummary();
    restoreCurrentQSO(selected, savedRow);
    ui->queueView->verticalScrollBar()->setValue(scroll);

    const bool refreshInspector = ids.contains(currentId) || currentId != selected;
    if ( savePhase == RECHECKING )
        finishReview(refreshInspector);
    else if ( refreshInspector )
        showCurrentIssue();
    else
        updateState();
}

void QSOValidationDialog::selectQSO(qint64 id)
{
    FCT_IDENTIFICATION;

    const QModelIndex index = filter->mapFromSource(model->indexForId(id));

    if ( index.isValid() )
        ui->queueView->setCurrentIndex(index);
}

void QSOValidationDialog::updateFilter()
{
    FCT_IDENTIFICATION;

    filter->setSearch(ui->searchEdit->text());
    filter->setSeverity(ui->severityCombo->currentIndex() - 1);

    if ( !ui->queueView->currentIndex().isValid() && filter->rowCount() )
        ui->queueView->setCurrentIndex(filter->index(0, 0));

    showCurrentIssue();
}

void QSOValidationDialog::restoreCurrentQSO(qint64 id, int fallbackRow)
{
    FCT_IDENTIFICATION;

    QItemSelectionModel *selection = ui->queueView->selectionModel();
    QModelIndex index = filter->mapFromSource(model->indexForId(id));
    if ( !index.isValid() )
        index = ui->queueView->currentIndex();

    if ( !index.isValid() && filter->rowCount() )
        index = filter->index(qBound(0, fallbackRow, filter->rowCount() - 1), 0);

    if ( !index.isValid() )
    {
        currentId = 0;
        return;
    }

    if ( index != ui->queueView->currentIndex() )
    {
        selection->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        if ( !selection->hasSelection() )
            selection->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}

void QSOValidationDialog::changeIssue(int offset)
{
    FCT_IDENTIFICATION;

    flushEditor();
    ++navigationVersion;
    issuePosition += offset;
    showCurrentIssue();
}

void QSOValidationDialog::showCurrentIssue()
{
    FCT_IDENTIFICATION;

    flushEditor();
    const QSOValidationItem *item = model->item(currentId);
    const QList<QSOValidationIssue> issues = currentIssues();
    issuePosition = qBound(0, issuePosition, qMax(0, issues.size() - 1));

    if ( !item )
    {
        const QSOValidationResult &result = engine->results();
        QString message;
        if ( !engine->hasResults() )
            message = tr("Start a check, then select a QSO to review its findings.");
        else if ( !result.error.isEmpty() )
            message = tr("The check could not finish. Run the check again to review the logbook.");
        else if ( result.cancelled )
            message = tr("The check was stopped. Run it again to review the whole logbook.");
        else if ( model->rowCount() == 0 )
            message = tr("No issues found with the enabled rules.");
        else if ( filter->rowCount() == 0 )
            message = tr("No QSOs to review with this filter.");
        else
            message = tr("Select a QSO to review.");
        inspector->clear(message);
    }
    else if ( issues.isEmpty() )
        inspector->clear(tr("This QSO has no remaining findings. Review or discard its unsaved edits before continuing."));
    else
    {
        const QSOValidationIssue &issue = issues.at(issuePosition);
        QHash<qint64, QSqlRecord> related;

        for ( qint64 id : issue.relatedIds )
            if ( const QSOValidationItem *peer = model->item(id) )
                related.insert(id, peer->record);

        const auto draft = drafts.constFind(currentId);
        const QSqlRecord record = draft == drafts.constEnd() ? item->record : draft->before;
        inspector->setIssue(record,
                            issue,
                            draft == drafts.constEnd() ? QVariantMap()
                                                       : draft->values,
                            bands,
                            modes,
                            related,
                            choicesState == EditorChoices::READY && !savingIds.contains(currentId) && !engine->isChecking(),
                            draft == drafts.constEnd() ? QSet<QString>() : draft->stationOverrides);

        QSet<qint64> deleted;
        for ( auto it = drafts.constBegin(); it != drafts.constEnd(); ++it )
            if ( it->keeper )
                deleted.insert(it.key());
        inspector->setDeletionMarks(deleted);
    }
    ui->saveButton->setVisible(item != nullptr);
    ui->discardButton->setVisible(item != nullptr);
    inspector->setIssuePosition(issuePosition, issues.size());
    updateState();
}

void QSOValidationDialog::editValue(const QString &field, const QVariant &value, bool retain)
{
    FCT_IDENTIFICATION;

    const QSOValidationItem *item = model->item(currentId);
    if ( !item || engine->isChecking() || savingIds.contains(currentId) || drafts.value(currentId).keeper )
        return;

    if ( !drafts.contains(currentId) )
    {
        drafts[currentId].before = item->record;
        drafts[currentId].issues = model->issues(currentId);
    }
    Draft &draft = drafts[currentId];
    if ( !retain && value == draft.before.value(field) )
        draft.values.remove(field);
    else
        draft.values.insert(field, value);

    if ( draft.values.isEmpty() && !draft.keeper )
        drafts.remove(currentId);
}

void QSOValidationDialog::editStationValues(const QVariantMap &values, const QSet<QString> &overrides)
{
    FCT_IDENTIFICATION;

    // Keeping an original value can be an explicit rejection of an automatic suggestion.
    for ( QVariantMap::const_iterator value = values.constBegin(); value != values.constEnd(); ++value )
        editValue(value.key(), value.value(), overrides.contains(value.key()));
    if ( drafts.contains(currentId) )
        drafts[currentId].stationOverrides = overrides;
    model->setDraft(currentId, drafts.contains(currentId));
    updateState();
}

void QSOValidationDialog::markDeletion(qint64 id, qint64 keeper, bool remove)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << id << keeper << remove;

    if ( engine->isChecking() || savingIds.contains(id) || savingIds.contains(keeper) )
        return;

    const QSOValidationItem *item = model->item(id);
    if ( !item )
        return;

    if ( remove )
    {
        if ( drafts.contains(keeper) || (drafts.contains(id) && !drafts.value(id).values.isEmpty()) )
        {
            setMessage(tr("Save or discard edits to these QSOs before marking a duplicate for deletion."));
            return;
        }
        Draft &draft = drafts[id];
        const QSqlRecord before = inspector->comparisonRecord(id);
        const QSqlRecord keeperBefore = inspector->comparisonRecord(keeper);

        if ( before.isEmpty() || keeperBefore.isEmpty() )
        {
            setMessage(tr("Wait for the full comparison before marking a QSO for deletion."));
            drafts.remove(id);
            return;
        }

        draft.before = before;
        draft.issues = model->issues(id);
        draft.keeper = keeper;
        draft.keeperBefore = keeperBefore;

        for ( auto it = drafts.begin(); it != drafts.end(); ++it )
            if ( it->keeper == id )
            {
                it->keeper = keeper;
                it->keeperBefore = keeperBefore;
            }
    }
    else
        drafts.remove(id);
    model->setDraft(id, drafts.contains(id));
    showCurrentIssue();
}

QList<QSOValidationIssue> QSOValidationDialog::currentIssues() const
{
    FCT_IDENTIFICATION;

    const QList<QSOValidationIssue> issues = model->issues(currentId);
    return issues.isEmpty() ? drafts.value(currentId).issues : issues;
}

QSet<qint64> QSOValidationDialog::currentDraftIds() const
{
    FCT_IDENTIFICATION;

    QSet<qint64> ids;
    if ( drafts.contains(currentId) )
        ids.insert(currentId);
    const QList<QSOValidationIssue> issues = currentIssues();
    if ( issuePosition >= 0 && issuePosition < issues.size() )
        for ( qint64 id : issues.at(issuePosition).relatedIds )
            if ( drafts.value(id).keeper )
                ids.insert(id);
    return ids;
}

QVector<QSOValidationChange> QSOValidationDialog::draftRequests(const QSet<qint64> &ids) const
{
    FCT_IDENTIFICATION;

    QVector<QSOValidationChange> requests;

    for ( qint64 id : ids )
    {
        const auto it = drafts.constFind(id);

        if ( it == drafts.constEnd() )
            continue;

        QSOValidationChange change;
        change.before = it->before;
        change.after = it->keeper ? it->keeperBefore : it->before;
        change.fields = it->values.keys();
        change.duplicateOf = it->keeper;
        if ( !it->keeper )
            for ( auto value = it->values.constBegin(); value != it->values.constEnd(); ++value )
                change.after.setValue(value.key(), value.value());

        requests.append(change);
    }
    return requests;
}

void QSOValidationDialog::discardCurrent()
{
    FCT_IDENTIFICATION;

    if ( savingIds.contains(currentId) )
        return;

    for ( qint64 id : static_cast<const QSet<qint64>>(currentDraftIds()) )
        discardDraft(id);
    showCurrentIssue();
}

void QSOValidationDialog::saveCurrent()
{
    FCT_IDENTIFICATION;

    flushEditor();
    prepareSave(draftRequests(currentDraftIds()));
}

void QSOValidationDialog::discardDraft(const qint64 id)
{
    FCT_IDENTIFICATION;

    drafts.remove(id);
    model->setDraft(id, false);
}

void QSOValidationDialog::prepareSave(const QVector<QSOValidationChange> &requests, bool batch)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << requests.size() << batch;

    if ( requests.isEmpty() || engine->isBusy() || savePhase != IDLE )
        return;

    setMessage(QString());
    savedSelection = currentId;
    savedNavigation = navigationVersion;
    savedRow = ui->queueView->currentIndex().row();
    const QList<QSOValidationIssue> issues = currentIssues();
    savedRule = issuePosition >= 0 && issuePosition < issues.size() ? issues.at(issuePosition).ruleId : QString();
    savingIds.clear();
    requestedIds.clear();

    for ( const QSOValidationChange &request : requests )
    {
        const qint64 id = request.before.value("id").toLongLong();
        requestedIds.insert(id);
        savingIds.insert(id);
        if ( request.duplicateOf )
            savingIds.insert(request.duplicateOf);
    }
    committed.clear();
    batchSave = batch;
    inspector->setEditable(!savingIds.contains(currentId));
    engine->discardPreview();
    savePhase = PREPARING;
    engine->prepareChanges(requests);
    updateState();
}

void QSOValidationDialog::prepared()
{
    FCT_IDENTIFICATION;

    if ( savePhase != PREPARING )
        return;

    const QSOValidationPreview &preview = engine->preview();
    const int deletions = preview.deletionCount();
    bool accepted = true;
    if ( batchSave && !preview.changes.isEmpty() )
        accepted = QSOValidationChangesDialog(preview, fieldLabels, this).exec() == QDialog::Accepted;
    else if ( deletions )
        accepted = QMessageBox::question(this, tr("Save changes"),
                                        tr("Permanently delete %1 selected QSO(s)? Any QSL cards stored with these QSOs will also be deleted. "
                                           "At least one QSO in each duplicate group will be kept.").arg(deletions),
                                        QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Save;
    if ( !accepted )
    {
        savePhase = IDLE;
        savingIds.clear();
        requestedIds.clear();
        engine->discardPreview();
        showCurrentIssue();
        return;
    }

    const QSet<QString> sharedOverrides = drafts.value(savedSelection).stationOverrides;
    QSet<qint64> preparedIds;

    for ( const QSOValidationChange &change : preview.changes )
        preparedIds.insert(change.before.value("id").toLongLong());

    QVector<QSOValidationChange> unchanged;

    for ( qint64 id : requestedIds )
    {
        if ( preparedIds.contains(id) )
            continue;

        if ( const QSOValidationItem *item = model->item(id) )
        {
            QSOValidationChange snapshot;
            snapshot.before = snapshot.after = item->record;
            unchanged.append(snapshot);
        }
        discardDraft(id);
    }

    requestedIds.clear();

    if ( preview.changes.isEmpty() )
    {
        saveMessage = tr("The values already match the logbook; no changes were needed.");
        if ( unchanged.isEmpty() )
        {
            savePhase = IDLE;
            savingIds.clear();
            showCurrentIssue();
        }
        else
        {
            savePhase = RECHECKING;
            engine->recheckQSOs(unchanged);
        }
        return;
    }

    if ( batchSave )
        for ( const QSOValidationChange &change : preview.changes )
        {
            const qint64 id = change.before.value("id").toLongLong();
            if ( !drafts.contains(id) )
            {
                drafts[id].before = change.before;
                drafts[id].issues = model->issues(id);
                // Retain manual choices even when normalization removed their no-op edits.
                drafts[id].stationOverrides = sharedOverrides;
                for ( const QString &field : sharedOverrides )
                    drafts[id].values.insert(field, change.after.value(field));
            }

            for ( const QString &field : change.fields )
                drafts[id].values.insert(field, change.after.value(field));

            model->setDraft(id, true);
        }
    savePhase = APPLYING;
    engine->applyChanges();
}

void QSOValidationDialog::applied(int saved, const QString &message)
{
    FCT_IDENTIFICATION;

    if ( savePhase != APPLYING )
        return;

    Q_UNUSED(saved)

    saveMessage = message;
    setMessage(message);
    engine->discardPreview();

    if ( committed.isEmpty() )
    {
        savePhase = IDLE;
        savingIds.clear();
        showCurrentIssue();
        return;
    }

    savePhase = RECHECKING;
    engine->recheckQSOs(committed);
}

void QSOValidationDialog::finishReview(bool refreshInspector)
{
    FCT_IDENTIFICATION;

    savePhase = IDLE;
    savingIds.clear();

    if ( currentId == savedSelection && navigationVersion == savedNavigation )
    {
        const QList<QSOValidationIssue> issues = model->issues(currentId);
        int position = -1;

        for ( int index = 0; index < issues.size(); ++index )
            if ( issues.at(index).ruleId == savedRule )
                position = index;

        if ( position >= 0 )
            issuePosition = position;
    }
    setMessage(saveMessage);
    committed.clear();

    if ( refreshInspector )
        showCurrentIssue();
    else
        updateState();
}

void QSOValidationDialog::failOperation(const QString &message)
{
    FCT_IDENTIFICATION;

    if ( savePhase == RECHECKING && engine->isBusy() )
    {
        setMessage(message);
        return;
    }

    // A failed local recheck must leave saved records visible as a stale snapshot.
    savePhase = IDLE;
    savingIds.clear();
    requestedIds.clear();

    if ( choicesState == EditorChoices::LOADING )
        choicesState = EditorChoices::FAILED;

    if ( !readingComparisonIds.isEmpty() )
    {
        const bool current = inspector->comparisonIds() == readingComparisonIds;
        readingComparisonIds.clear();
        if ( !current )
        {
            updateState();
            return;
        }
        inspector->comparisonFailed();
    }
    setMessage(message);
    updateState();
}

void QSOValidationDialog::flushEditor()
{
    FCT_IDENTIFICATION;

    QWidget *focus = QApplication::focusWidget();
    if ( focus && inspector->isAncestorOf(focus) )
        focus->clearFocus();
}

void QSOValidationDialog::updateState()
{
    FCT_IDENTIFICATION;

    const bool busy = engine->isBusy();
    const bool checking = engine->isChecking();
    const bool available = engine->hasResults();
    inspector->setEditable(choicesState == EditorChoices::READY && !checking && !savingIds.contains(currentId));
    ui->progressBar->setVisible(busy);

    QString status;
    if ( busy )
    {
        ui->progressBar->setRange(0, engine->totalCount() > 0 ? 1000 : 0);
        if ( engine->totalCount() > 0 )
            ui->progressBar->setValue(static_cast<int>(engine->checkedCount() * 1000 / engine->totalCount()));

        status = checking ? tr("%1 of %2 QSOs checked. You can close this window; the check will continue.").arg(engine->checkedCount()).arg(engine->totalCount())
                          : tr("Preparing, saving or checking your changes…");
    }
    else if ( available )
    {
        const QSOValidationResult &result = engine->results();
        status = !result.error.isEmpty() ? result.error
                                        : result.cancelled ? tr("Check stopped · %1 QSOs checked. Results are incomplete.").arg(result.checked)
                                                           : result.notices.join('\n');
    }
    else
        status = tr("Start a check to find records that need your attention.");

    if ( engine->isStale() )
        status = status.isEmpty() ? tr("Logbook changed") : tr("%1 · Logbook changed").arg(status);

    ui->statusLabel->setText(status);
    ui->statusLabel->setVisible(!status.isEmpty());

    ui->checkActions->setCurrentWidget(busy ? ui->stopPage : ui->startPage);
    ui->startButton->setText(available ? tr("Check Again") : tr("Start Check"));
    ui->startButton->setEnabled(!busy && savePhase == IDLE && drafts.isEmpty() && !QSOValidationEngine::enabledRules().isEmpty());
    ui->startButton->setToolTip(drafts.isEmpty() ? QString() : tr("Save or discard all edits before starting another check."));
    ui->closeButton->setEnabled(!busy || checking);
    ui->rulesButton->setEnabled(savePhase == IDLE);
    const bool hasEdits = !currentDraftIds().isEmpty();
    ui->saveButton->setEnabled(!busy && savePhase == IDLE && hasEdits);
    ui->discardButton->setEnabled(!savingIds.contains(currentId) && hasEdits);
    ui->queueStatus->setText(drafts.isEmpty() ? tr("%1 of %2 QSOs").arg(filter->rowCount()).arg(model->rowCount())
                                              : tr("%1 of %2 QSOs · %3 unsaved").arg(filter->rowCount()).arg(model->rowCount()).arg(drafts.size()));
    ui->affectedCount->setText(locale().toString(model->rowCount()));
    ui->checkedCount->setText(locale().toString(checking ? engine->checkedCount() : engine->results().checked));

    if ( !busy && savePhase == IDLE
         && (choicesState == EditorChoices::UNLOADED || !inspector->comparisonIds().isEmpty()) )
        QTimer::singleShot(0, this, &QSOValidationDialog::loadPendingData);
}

void QSOValidationDialog::updateSummary()
{
    FCT_IDENTIFICATION;

    ui->issueCount->setText(locale().toString(model->issueCount()));
}

void QSOValidationDialog::showRules()
{
    FCT_IDENTIFICATION;

    QSOValidationRulesDialog dialog(!drafts.isEmpty() || engine->isBusy(), this);
    const bool accepted = dialog.exec() == QDialog::Accepted;

    if ( (accepted || dialog.settingsChanged()) && drafts.isEmpty() && !engine->isBusy() )
        engine->startCheck();
}

void QSOValidationDialog::showContextMenu(const QPoint &position)
{
    FCT_IDENTIFICATION;

    if ( engine->isBusy() || savePhase != IDLE )
        return;

    const QModelIndexList selected = ui->queueView->selectionModel()->selectedRows();

    if ( selected.size() < 2 )
        return;

    QSet<qint64> draftIds;

    for ( const QModelIndex &index : selected )
        draftIds.insert(index.data(QSOValidationModel::QSO_ID_ROLE).toLongLong());

    const QVector<QSOValidationChange> selectedDrafts = draftRequests(draftIds);
    bool hasDeletions = false;

    for ( const QSOValidationChange &request : selectedDrafts )
        hasDeletions |= request.duplicateOf != 0;

    const QVector<QSOValidationChange> requests = draftRequests(currentDraftIds());
    QMenu menu(this);
    QAction *save = nullptr;
    QAction *discard = nullptr;
    QAction *share = nullptr;
    if ( !selectedDrafts.isEmpty() )
    {
        if ( !hasDeletions )
            save = menu.addAction(tr("Save && Validate selected edits"));
        discard = menu.addAction(tr("Discard selected edits"));
    }
    if ( requests.size() == 1 && !requests.first().duplicateOf && !requests.first().fields.isEmpty() )
        share = menu.addAction(tr("Use these edits for selected QSOs"));
    if ( menu.isEmpty() )
        return;

    const auto chosen = menu.exec(ui->queueView->viewport()->mapToGlobal(position));

    if ( !chosen )
        return;

    if ( chosen == save )
        prepareSave(selectedDrafts, true);
    else if ( chosen == discard )
    {
        for ( qint64 id : static_cast<const QSet<qint64>>(draftIds) )
            discardDraft(id);
        showCurrentIssue();
    }
    else if ( chosen == share )
        prepareSharedEdits(selected, requests.first());
}

void QSOValidationDialog::prepareSharedEdits(const QModelIndexList &selected, const QSOValidationChange &source)
{
    FCT_IDENTIFICATION;

    QVector<QSOValidationChange> changes;
    const QSet<QString> manual = drafts.value(currentId).stationOverrides;
    const QSet<QString> stationFields = {"my_dxcc", "my_country", "my_country_intl", "my_cq_zone", "my_itu_zone"};
    const bool needsSuggestion = !(stationFields - manual).isEmpty();
    QString suggestedCall;
    QVariantMap proposed;

    for ( const QModelIndex &index : selected )
    {
        const qint64 id = index.data(QSOValidationModel::QSO_ID_ROLE).toLongLong();
        const QSOValidationItem *item = model->item(id);

        if ( !item || (id != currentId && drafts.contains(id)) )
        {
            setMessage(tr("Save or discard other selected QSO edits before applying a shared value."));
            return;
        }

        QStringList affected;

        bool stationIssue = false;
        for ( const QSOValidationIssue &issue : static_cast<const QList<QSOValidationIssue>>(model->issues(id)) )
        {
            affected += issue.fields;
            stationIssue |= issue.ruleId == "missing_station_callsign";
        }
        if ( stationIssue )
            affected += QStringList{"station_callsign", "operator", "my_dxcc", "my_country", "my_country_intl", "my_cq_zone", "my_itu_zone"};

        for ( const QString &field : source.fields )
            if ( !affected.contains(field) )
            {
                setMessage(tr("The selected QSOs do not all have the same affected fields."));
                return;
            }
        QSOValidationChange change;
        change.before = id == currentId ? source.before : item->record;
        change.after = change.before;
        for ( const QString &field : source.fields )
            if ( !stationIssue || !stationFields.contains(field) || manual.contains(field) )
            {
                change.fields.append(field);
                change.after.setValue(field, source.after.value(field));
            }
        if ( stationIssue )
        {
            const QString before = Data::stationCallsign(change.before.value("station_callsign").toString(), change.before.value("operator").toString());
            const QString after = Data::stationCallsign(change.after.value("station_callsign").toString(), change.after.value("operator").toString());
            if ( before != after && needsSuggestion )
            {
                if ( !proposed.isEmpty() && suggestedCall != after )
                {
                    setMessage(tr("Review station details individually when the selected QSOs use different resulting station callsigns."));
                    return;
                }
                if ( proposed.isEmpty() )
                {
                    const DxccEntity entity = Data::instance()->lookupDxcc(after);
                    if ( !entity.dxcc )
                    {
                        setMessage(tr("Review this station's country and zones individually; they could not be determined automatically."));
                        return;
                    }
                    suggestedCall = after;
                    proposed = Data::stationFields(entity);
                }
                for ( QVariantMap::const_iterator field = proposed.constBegin(); field != proposed.constEnd(); ++field )
                    if ( !manual.contains(field.key()) )
                    {
                        change.after.setValue(field.key(), field.value());
                        if ( !change.fields.contains(field.key()) )
                            change.fields.append(field.key());
                    }
            }
        }
        changes.append(change);
    }
    prepareSave(changes, true);
}

void QSOValidationDialog::reject()
{
    FCT_IDENTIFICATION;

    if ( engine->isBusy() && !engine->isChecking() )
        return;

    flushEditor();

    if ( !drafts.isEmpty() )
    {
        if ( QMessageBox::warning(this, tr("Unsaved changes"),
                                  tr("Discard unsaved edits and deletion marks for %1 QSO(s) and close?").arg(drafts.size()),
                                  QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Discard )
            return;

        const QList<qint64> ids = drafts.keys();
        drafts.clear();

        for ( qint64 id : ids )
            model->setDraft(id, false);

        engine->discardPreview();
        showCurrentIssue();
    }
    QDialog::reject();
}
