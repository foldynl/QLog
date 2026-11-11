#include "QSOValidationEngine.h"
#include "QSOValidationRegistry.h"
#include "QSOValidationTask.h"
#include "rules/QSODuplicateRule.h"
#include "core/LogParam.h"
#include "core/debug.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlDriver>
#include <QUuid>
#include <QCoreApplication>
#include <QSet>

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationengine");

QSOValidationEngine::QSOValidationEngine(const QString &databasePath, QObject *parent) :
    QObject(parent),
    databasePath(databasePath),
    observerName("QSOValidationObserver-" + QUuid::createUuid().toString(QUuid::WithoutBraces))
{
    FCT_IDENTIFICATION;

    qRegisterMetaType<QVector<QSOValidationChange>>();
    qRegisterMetaType<QList<qint64>>();
    qRegisterMetaType<QSOValidationRecords>();

    versionTimer.setInterval(1000);
    connect(&versionTimer, &QTimer::timeout, this, &QSOValidationEngine::checkDatabaseVersion);
}

QSOValidationEngine::~QSOValidationEngine()
{
    FCT_IDENTIFICATION;

    shutdown();
}

void QSOValidationEngine::shutdown()
{
    FCT_IDENTIFICATION;

    if ( stopping )
        return;

    stopping = true;
    applying = false;
    cancelApply = true;
    versionTimer.stop();

    if ( task )
    {
        disconnect(task, nullptr, this, nullptr);
        task->cancelled.storeRelaxed(1);
        // Terminal application shutdown only: SQLite must outlive its last user.
        task->wait();
        delete task;
        task = nullptr;
    }

    if ( observer.isValid() )
        observer.close();

    observer = QSqlDatabase();
    QSqlDatabase::removeDatabase(observerName);
}

bool QSOValidationEngine::readDatabaseVersion(qint64 &version)
{
    FCT_IDENTIFICATION;

    if ( !observer.isValid() )
    {
        observer = QSqlDatabase::addDatabase("QSQLITE", observerName);
        observer.setDatabaseName(databasePath);
        observer.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=0");
    }
    if ( !observer.isOpen() && !observer.open() )
    {
        qCWarning(runtime) << observer.lastError();
        return false;
    }

    QSqlQuery query(observer);

    if ( !query.exec("PRAGMA data_version") || !query.next() )
    {
        qCWarning(runtime) << query.lastError();
        return false;
    }
    version = query.value(0).toLongLong();
    return true;
}

void QSOValidationEngine::checkDatabaseVersion()
{
    FCT_IDENTIFICATION;

    if ( !resultAvailable )
        return;

    qint64 version;

    if ( !readDatabaseVersion(version) )
    {
        if ( stale )
            return;

        stale = true;
        emit stateChanged();
        return;
    }
    if ( version == observedVersion )
        return;

    observedVersion = version;
    stale = true;
    emit logbookChanged();
    emit stateChanged();
}

void QSOValidationEngine::launch(QSOValidationTask *operation)
{
    FCT_IDENTIFICATION;

    task = operation;
    task->path = databasePath;
    task->enabled = enabledRules();

    connect(task, &QSOValidationTask::progress, this, [this](qint64 done, qint64 count)
    {
        if ( stopping )
            return;

        checked = done;
        total = count;
        emit stateChanged();
    });

    connect(task, &QThread::finished, this, [this, operation]()
    {
        if ( stopping || task != operation )
            return;

        task = nullptr;

        const QString error = operation->result.error;

        if ( operation->operation == QSOValidationTask::SCAN )
        {
            result = operation->result;
            resultAvailable = true;
            checked = result.checked;
            checkDatabaseVersion();
            emit resultsChanged();
        }
        else if ( error.isEmpty() && operation->operation == QSOValidationTask::RECHECK )
        {
            const QString scanError = result.error;
            result = operation->result;
            result.error = scanError;
            emit resultsUpdated(operation->ids);
        }
        else if ( error.isEmpty() && operation->operation == QSOValidationTask::EDITOR_CHOICES )
            emit editorChoicesReady(operation->bands, operation->modes);
        else if ( error.isEmpty() && operation->operation == QSOValidationTask::READ_RECORDS )
            emit recordsReady(operation->records);
        else if ( error.isEmpty() )
        {
            pending = operation->preview;
            emit previewReady();
        }

        if ( !error.isEmpty() )
            emit operationFailed(error);

        operation->deleteLater();
        emit stateChanged();
    });

    emit stateChanged();
    task->start();
}

void QSOValidationEngine::startCheck()
{
    FCT_IDENTIFICATION;

    if ( isBusy() || stopping || !pending.changes.isEmpty() )
        return;

    if ( enabledRules().isEmpty() )
    {
        emit operationFailed(tr("Enable at least one rule before starting the check."));
        return;
    }

    stale = false;
    observedVersion = -1;
    readDatabaseVersion(observedVersion);
    versionTimer.start();
    checked = total = 0;
    launch(new QSOValidationTask);
}

void QSOValidationEngine::stopCheck()
{
    FCT_IDENTIFICATION;

    if ( task )
        task->cancelled.storeRelaxed(1);

    if ( applying )
        cancelApply = true;
}

void QSOValidationEngine::applyChanges()
{
    FCT_IDENTIFICATION;

    if ( isBusy() || stopping || pending.changes.isEmpty() )
        return;

    applying = true;
    cancelApply = false;
    applyOffset = savedCount = 0;
    deletedCount = 0;
    checked = 0;
    total = pending.changes.size();
    emit stateChanged();
    QTimer::singleShot(0, this, &QSOValidationEngine::applyNextBatch);
}

bool QSOValidationEngine::writeFields(QSqlQuery &query, const QSOValidationChange &change, const QStringList &fields)
{
    FCT_IDENTIFICATION;

    if ( fields.isEmpty() )
        return true;
    QStringList assignments;
    for ( const QString &field : fields )
        assignments.append(query.driver()->escapeIdentifier(field, QSqlDriver::FieldName) + "=?");
    if ( !query.prepare("UPDATE contacts SET " + assignments.join(',') + " WHERE id=?") )
        return false;
    for ( const QString &field : fields )
        query.addBindValue(change.after.value(field));
    query.addBindValue(change.before.value("id"));
    return query.exec() && query.numRowsAffected() == 1;
}

QString QSOValidationEngine::writeChange(QSqlQuery &query, QSOValidationChange &change)
{
    FCT_IDENTIFICATION;

    const QString select = QSOValidationTask::selectRecords(change.before.contains("wavelog_qso_upload_status"));
    const auto readRecord = [&query, &select](qint64 id)
    {
        if ( !query.prepare(select + " WHERE contacts.id=:id") )
            return false;
        query.bindValue(":id", id);
        return query.exec();
    };
    const qint64 id = change.before.value("id").toLongLong();
    if ( !readRecord(id) )
        return tr("Cannot verify the current QSO values.");
    if ( !query.next() || !QSOValidationTask::sameRecord(change.before, query.record()) )
        return tr("A QSO has changed or was removed. This batch was not saved. Discard the affected edits and run another check to reload current values.");
    query.finish();

    if ( change.duplicateOf )
    {
        const QByteArray expectedKey = QSODuplicateRule::duplicateKey(change.before);
        if ( !readRecord(change.duplicateOf) )
            return tr("Cannot verify the QSO to keep.");
        if ( !query.next() || expectedKey.isEmpty() || expectedKey != QSODuplicateRule::duplicateKey(query.record())
             || !QSOValidationTask::sameRecord(change.after, query.record()) )
            return tr("The QSO to keep changed or was removed. The current batch was not saved.");
        change.after = query.record();
        query.finish();
        if ( !query.prepare("DELETE FROM contacts WHERE id=:id") )
            return tr("Cannot prepare the duplicate deletion.");
        query.bindValue(":id", id);
        if ( !query.exec() || query.numRowsAffected() != 1 )
            return tr("Cannot delete the duplicate QSO.");
        return QString();
    }

    QStringList changedFields, contactFields, uploadFields;
    bool auxiliaryChanged = false;
    for ( const QString &field : change.fields )
        if ( change.before.value(field) != change.after.value(field) || change.before.isNull(field) != change.after.isNull(field) )
        {
            changedFields.append(field);
            if ( field == "wavelog_qso_upload_status" )
                auxiliaryChanged = true;
            else
            {
                const QSOFieldEnums::Binding *binding = QSOFieldEnums::binding(static_cast<LogbookModel::ColumnID>(change.before.indexOf(field)));
                if ( binding && binding->domain == QSOFieldEnums::UPLOAD_STATUS )
                    uploadFields.append(field);
                else
                    contactFields.append(field);
            }
        }
    change.fields = changedFields;
    if ( changedFields.isEmpty() )
        return QString();

    // Repair invalid upload codes before the data update: the maintenance trigger uses OLD codes.
    if ( !writeFields(query, change, uploadFields) || !writeFields(query, change, contactFields) )
        return tr("Cannot save the current batch of changes.");
    if ( auxiliaryChanged )
    {
        // A callsign correction can rebuild this row; preserve the date reviewed with the status.
        if ( !query.prepare("UPDATE contacts_autovalue SET wavelog_qso_upload_status=?, wavelog_qso_upload_date=? WHERE contactid=?") )
            return tr("Cannot prepare the Wavelog status update.");
        query.addBindValue(change.after.value("wavelog_qso_upload_status"));
        query.addBindValue(change.after.value("wavelog_qso_upload_date"));
        query.addBindValue(id);
        if ( !query.exec() || query.numRowsAffected() != 1 )
            return tr("Cannot save the Wavelog status. This batch was not saved.");
    }
    if ( !readRecord(id) || !query.next() )
        return tr("Cannot read the updated QSO.");
    QSqlRecord persisted = query.record();
    query.finish();

    QStringList restore;
    for ( const QString &field : static_cast<const QStringList>(uploadFields) )
        if ( persisted.value(field) != change.after.value(field) || persisted.isNull(field) != change.after.isNull(field) )
            restore.append(field);
    // Data edits can mark uploaded records M. Explicit operator choices must win;
    // derived status changes for all other services remain intact.
    if ( !restore.isEmpty() )
    {
        if ( !writeFields(query, change, restore) )
            return tr("Cannot save the selected upload statuses.");
        if ( !readRecord(id) || !query.next() )
            return tr("Cannot read the updated QSO.");
        persisted = query.record();
        query.finish();
    }
    change.after = persisted;
    return QString();
}

void QSOValidationEngine::applyNextBatch()
{
    FCT_IDENTIFICATION;

    if ( !applying )
        return;

    if ( cancelApply || stopping )
    {
        finishApply(tr("The remaining changes were cancelled."));
        return;
    }

    // MainWindow owns the engine; receiver-bound timers run each batch on the
    // GUI thread. Commit before yielding so incoming QSOs stay outside the batch.
    Q_ASSERT(QThread::currentThread() == QCoreApplication::instance()->thread());
    QSqlDatabase database = QSqlDatabase::database();

    QSqlQuery query(database);
    if ( !query.exec("BEGIN IMMEDIATE") )
    {
        qCWarning(runtime) << query.lastError();
        finishApply(tr("The logbook is busy. Try applying the remaining changes again."));
        return;
    }

    const int end = qMin(applyOffset + 100, static_cast<int>(pending.changes.size()));
    QVector<QSOValidationChange> saved;
    QString error;

    for ( int row = applyOffset; row < end; ++row )
    {
        QSOValidationChange change = pending.changes.at(row);
        error = writeChange(query, change);
        if ( !error.isEmpty() )
            break;
        if ( change.duplicateOf || !change.fields.isEmpty() )
            saved.append(change);
    }

    if ( error.isEmpty() && !database.commit() )
    {
        error = tr("Cannot commit the current batch of changes.");
        qCWarning(runtime) << database.lastError();
    }

    if ( !error.isEmpty() )
    {
        qCWarning(runtime) << error << query.lastError();
        if ( !database.rollback() )
            qCWarning(runtime) << database.lastError();
        finishApply(error);
        return;
    }

    applyOffset = end;
    savedCount += saved.size();

    for ( const QSOValidationChange &change : saved )
        if ( change.duplicateOf )
            ++deletedCount;

    checked = applyOffset;

    if ( !saved.isEmpty() )
    {
        stale = resultAvailable;
        emit changesApplied(saved);
    }

    emit stateChanged();

    if ( applyOffset == pending.changes.size() )
        finishApply(QString());
    else
        QTimer::singleShot(0, this, &QSOValidationEngine::applyNextBatch);
}

void QSOValidationEngine::finishApply(const QString &error)
{
    FCT_IDENTIFICATION;

    pending.changes.remove(0, applyOffset);
    applying = false;

    const QString message = error.isEmpty() ? tr("%1 QSO(s) updated; %2 deleted.").arg(savedCount - deletedCount).arg(deletedCount)
                                            : tr("%1 QSO(s) updated; %2 deleted; %3 remain unsaved. %4").arg(savedCount - deletedCount).arg(deletedCount).arg(pending.changes.size()).arg(error);
    emit previewReady();
    emit stateChanged();
    emit applyFinished(savedCount, message);

    if ( !error.isEmpty() )
        emit operationFailed(message);
}

void QSOValidationEngine::discardPreview()
{
    FCT_IDENTIFICATION;

    if ( isBusy() )
        return;

    pending = QSOValidationPreview();
    emit previewReady();
}

const QSOValidationResult &QSOValidationEngine::results() const
{
    FCT_IDENTIFICATION;
    return result;
}

const QSOValidationPreview &QSOValidationEngine::preview() const
{
    FCT_IDENTIFICATION;
    return pending;
}

bool QSOValidationEngine::isBusy() const
{
    FCT_IDENTIFICATION;
    return task != nullptr || applying;
}

bool QSOValidationEngine::isChecking() const
{
    FCT_IDENTIFICATION;
    return task && task->operation == QSOValidationTask::SCAN;
}

bool QSOValidationEngine::hasResults() const
{
    FCT_IDENTIFICATION;
    return resultAvailable;
}

bool QSOValidationEngine::isStale() const
{
    FCT_IDENTIFICATION;
    return stale;
}

qint64 QSOValidationEngine::checkedCount() const
{
    FCT_IDENTIFICATION;
    return checked;
}

qint64 QSOValidationEngine::totalCount() const
{
    FCT_IDENTIFICATION;
    return total;
}

QDateTime QSOValidationEngine::qsoTime(const QVariant &value)
{
    FCT_IDENTIFICATION;

    QString text = value.toString().trimmed();

    // Stored timestamps without an offset are UTC, including during local DST gaps.
    // Attach the zone before parsing: constructing a local QDateTime can lose them.
    if ( text.size() >= 19 )
    {
        if ( text.at(10) == ' ' )
            text[10] = 'T';
        const QString suffix = text.mid(19);
        if ( !text.endsWith('Z', Qt::CaseInsensitive) && !suffix.contains('+') && !suffix.contains('-') )
            text += 'Z';
    }
    QDateTime parsed = QDateTime::fromString(text, Qt::ISODateWithMs);

    if ( !parsed.isValid() )
        parsed = QDateTime::fromString(text, Qt::ISODate);

    return parsed.toUTC();
}

const QList<QSOValidationRuleInfo> QSOValidationEngine::rules()
{
    FCT_IDENTIFICATION;

    QList<QSOValidationRuleInfo> infos;

    for ( const QSharedPointer<QSOValidationRule> &rule : static_cast<const QList<QSharedPointer<QSOValidationRule>>>(QSOValidationRegistry::create()) )
        infos.append(rule->info);

    return infos;
}

QStringList QSOValidationEngine::enabledRules()
{
    FCT_IDENTIFICATION;

    QStringList enabled;

    for ( const QSOValidationRuleInfo &rule : rules() )
        if ( LogParam::qsoValidationRuleEnabled(rule.id, rule.enabledByDefault) )
            enabled << rule.id;

    return enabled;
}

bool QSOValidationEngine::setRuleEnabled(const QString &id, bool enabled)
{
    FCT_IDENTIFICATION;

    for ( const QSOValidationRuleInfo &rule : rules() )
        if ( rule.id == id )
            return LogParam::setQSOValidationRuleEnabled(id, enabled);

    return false;
}

QString QSOValidationEngine::severityName(QSOValidationRuleInfo::Severity severity)
{
    FCT_IDENTIFICATION;

    switch ( severity )
    {
    case QSOValidationRuleInfo::ERROR: return tr("Error");
    case QSOValidationRuleInfo::WARNING: return tr("Warning");
    case QSOValidationRuleInfo::INFORMATION: return tr("Information");
    }
    return QString();
}

const QList<QSOValidationField> QSOValidationEngine::editableFields(const QString &ruleId, const QSqlRecord &schema)
{
    FCT_IDENTIFICATION;

    QList<QSOValidationField> fields;
    QHash<QString, int> positions;

    for ( const QSharedPointer<QSOValidationRule> &rule : QSOValidationRegistry::create(nullptr, schema) )
        if ( ruleId.isEmpty() || rule->info.id == ruleId )
            for ( const QSOValidationField &field : rule->info.editableFields )
            {
                const QString name = field.name(schema);
                const QHash<QString, int>::const_iterator position = positions.constFind(name);
                if ( position == positions.constEnd() )
                {
                    positions.insert(name, fields.size());
                    fields.append(field);
                }
                else if ( fields.at(position.value()).type == QSOValidationField::TEXT_REPAIR )
                    fields[position.value()] = field;
            }
    return fields;
}

QSOValidationResult QSOValidationEngine::validateQSO(const QSqlRecord &record, QSqlDatabase database, const QStringList &enabled)
{
    FCT_IDENTIFICATION;

    QSOValidationContext context;
    context.database = database;
    const QList<QSharedPointer<QSOValidationRule>> registryRules = QSOValidationRegistry::create(&enabled, database.record("contacts"));
    if ( !context.loadRuleData(registryRules) )
        return context.result;

    for ( const QSharedPointer<QSOValidationRule> &rule : registryRules )
        rule->check(record, context);

    return context.result;
}

void QSOValidationEngine::prepareChanges(const QVector<QSOValidationChange> &requested)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << requested.size();

    if ( isBusy() || stopping || requested.isEmpty() )
        return;

    QSOValidationTask *operation = new QSOValidationTask;
    operation->operation = QSOValidationTask::REQUEST_PREVIEW;
    operation->requested = requested;
    launch(operation);
}

void QSOValidationEngine::recheckQSOs(const QVector<QSOValidationChange> &committed)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << committed.size();

    if ( isBusy() || stopping || committed.isEmpty() )
        return;

    QSOValidationTask *operation = new QSOValidationTask;
    operation->operation = QSOValidationTask::RECHECK;
    operation->requested = committed;
    operation->previous = result;
    QSet<qint64> affected;

    for ( const QSOValidationChange &change : committed )
    {
        affected.insert(change.before.value("id").toLongLong());
        affected.insert(change.after.value("id").toLongLong());
    }

    operation->ids = affected.values();
    launch(operation);
}

void QSOValidationEngine::loadEditorChoices()
{
    FCT_IDENTIFICATION;

    if ( isBusy() || stopping )
        return;
    QSOValidationTask *operation = new QSOValidationTask;
    operation->operation = QSOValidationTask::EDITOR_CHOICES;
    launch(operation);
}

void QSOValidationEngine::loadQSORecords(const QList<qint64> &ids)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << ids.size();

    if ( isBusy() || stopping || ids.isEmpty() )
        return;
    QSOValidationTask *operation = new QSOValidationTask;
    operation->operation = QSOValidationTask::READ_RECORDS;
    operation->ids = ids;
    launch(operation);
}
