#include "QSOValidationTask.h"
#include "QSOValidationEngine.h"
#include "QSOValidationRegistry.h"
#include "rules/QSODuplicateRule.h"
#include "core/debug.h"
#include "data/BandPlan.h"
#include "data/Callsign.h"
#include "data/Data.h"
#include "data/Gridsquare.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlDriver>
#include <QUuid>
#include <QElapsedTimer>
#include <QSet>
#include <QDataStream>
#include <QTimeZone>
#include <algorithm>

MODULE_IDENTIFICATION("qlog.validationengine.qsovalidationtask");

void QSOValidationTask::run()
{
    FCT_IDENTIFICATION;

    const QString name = "QSOValidation-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", name);
        database.setDatabaseName(path);
        database.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=100");

        if ( !database.open() )
        {
            result.error = tr("Cannot open the logbook for checking.");
            qCWarning(runtime) << database.lastError();
        }
        else if ( operation == SCAN )
            scan(database);
        else if ( operation == REQUEST_PREVIEW )
            prepareRequests(database);
        else if ( operation == RECHECK )
            recheck(database);
        else if ( operation == EDITOR_CHOICES )
            loadEditorChoices(database);
        else if ( operation == READ_RECORDS )
            loadQSORecords(database);
        database.close();
    }
    QSqlDatabase::removeDatabase(name);
}

void QSOValidationTask::scan(QSqlDatabase database)
{
    FCT_IDENTIFICATION;

    QSOValidationContext context;
    context.database = database;
    context.cancelled = &cancelled;
    context.scanning = true;
    const QList<QSharedPointer<QSOValidationRule>> rules = QSOValidationRegistry::create(&enabled, database.record("contacts"));

    if ( rules.isEmpty() )
        return;

    if ( !database.transaction() )
    {
        result.error = tr("Cannot start the logbook check.");
        qCWarning(runtime) << database.lastError();
        return;
    }

    QStringList columns = {"id", "start_time", "callsign", "band", "mode", "submode"};
    for ( const QSharedPointer<QSOValidationRule> &rule : rules )
        columns.append(rule->info.columns);

    columns.removeDuplicates();
    const bool auxiliary = columns.contains("wavelog_qso_upload_status");
    for ( QString &column : columns )
        column = (column.startsWith("wavelog_qso_upload_") ? "a." : "contacts.")
                 + database.driver()->escapeIdentifier(column, QSqlDriver::FieldName);
    const QString from = auxiliary ? " FROM contacts LEFT JOIN contacts_autovalue a ON a.contactid=contacts.id"
                                   : " FROM contacts";

    QSqlQuery query(database);
    qint64 total = 0;

    if ( !query.exec("SELECT COUNT(1) FROM contacts") || !query.next() )
        context.result.error = tr("Cannot count the QSOs.");
    else
        total = query.value(0).toLongLong();

    if ( context.result.error.isEmpty() )
        context.loadRuleData(rules);

    query.finish();
    query.setForwardOnly(true);

    if ( context.result.error.isEmpty() && !query.exec("SELECT " + columns.join(',') + from + " ORDER BY contacts.id") )
        context.result.error = tr("Cannot read the logbook.");

    QElapsedTimer progressTimer;
    progressTimer.start();
    emit progress(0, total);

    while ( context.result.error.isEmpty() && !cancelled.loadRelaxed() && query.next() )
    {
        const QSqlRecord record = query.record();

        for ( const QSharedPointer<QSOValidationRule> &rule : rules )
            rule->check(record, context);

        ++context.result.checked;

        if ( progressTimer.elapsed() >= 100 )
        {
            emit progress(context.result.checked, total);
            progressTimer.restart();
        }
    }

    if ( query.lastError().isValid() )
    {
        context.result.error = tr("Cannot finish reading the logbook.");
        qCWarning(runtime) << query.lastError();
    }

    query.finish();

    if ( !database.rollback() )
    {
        context.result.error = tr("Cannot close the logbook snapshot.");
        qCWarning(runtime) << database.lastError();
    }

    context.result.cancelled = cancelled.loadRelaxed();
    result = context.result;
    emit progress(result.checked, total);
}

QString QSOValidationTask::selectRecords(bool auxiliary)
{
    FCT_IDENTIFICATION;

    // Appending auxiliary fields preserves contacts ColumnID positions for all consumers.
    return auxiliary ? QStringLiteral("SELECT contacts.*, a.wavelog_qso_upload_status, a.wavelog_qso_upload_date "
                                      "FROM contacts LEFT JOIN contacts_autovalue a ON a.contactid=contacts.id")
                     : QStringLiteral("SELECT * FROM contacts");
}

bool QSOValidationTask::sameRecord(const QSqlRecord &left, const QSqlRecord &right)
{
    FCT_IDENTIFICATION;

    if ( left.count() != right.count() )
        return false;

    for ( int i = 0; i < left.count(); ++i )
        if ( left.value(i).isNull() != right.value(i).isNull() || left.value(i) != right.value(i) )
            return false;

    return true;
}

bool QSOValidationTask::normalizeValue(QSOValidationContext &context, const QSOValidationField &metadata,
                                      const QString &field, QVariant &value)
{
    FCT_IDENTIFICATION;

    const QSOValidationField::Type type = metadata.type;
    if ( metadata.enumeration )
    {
        const QSOFieldEnums::Binding &binding = *metadata.enumeration;
        const QString code = value.toString().trimmed().toUpper();
        if ( code.isEmpty() && !binding.allowEmpty )
        {
            result.error = tr("This value must not be empty.");
            return false;
        }
        if ( type == QSOValidationField::ENUM && !code.isEmpty() )
        {
            if ( !context.loadEnums({binding.domain}) )
            {
                result.error = context.result.error;
                return false;
            }
            if ( !context.enumValues.value(binding.domain).contains(code) )
            {
                result.error = tr("Choose a value from the list.");
                return false;
            }
        }
        value = code.isEmpty() ? QVariant() : QVariant(code);
        return true;
    }
    if ( type == QSOValidationField::DATE )
    {
        const QDate date = value.userType() == QMetaType::QDate ? value.toDate() : QDate::fromString(value.toString(), Qt::ISODate);
        if ( !value.toString().isEmpty() && !date.isValid() )
        {
            result.error = tr("Enter a valid date, or leave the value empty.");
            return false;
        }
        value = date.isValid() ? QVariant(date.toString(Qt::ISODate)) : QVariant();
        return true;
    }

    if ( field == "my_dxcc" || field == "my_cq_zone" || field == "my_itu_zone" )
    {
        const QString text = value.toString().trimmed();
        if ( text.isEmpty() )
        {
            value = QVariant();
            return true;
        }
        bool ok;
        const int number = text.toInt(&ok);
        const int minimum = field == "my_dxcc" ? 0 : field == "my_cq_zone" ? Data::getCQZMin() : Data::getITUZMin();
        const int maximum = field == "my_cq_zone" ? Data::getCQZMax() : Data::getITUZMax();
        if ( !ok || number < minimum || (field != "my_dxcc" && number > maximum) )
        {
            result.error = tr("Enter a valid DXCC entity or zone, or leave the value empty.");
            return false;
        }
        value = number;
        return true;
    }

    if ( type == QSOValidationField::DATE_TIME )
    {
        if ( !value.toString().isEmpty() )
        {
            const QDateTime time = QSOValidationEngine::qsoTime(value);
            if ( !time.isValid() )
            {
                result.error = tr("Enter a valid UTC date and time.");
                return false;
            }
            value = time;
        }
        else if ( field == "start_time" )
        {
            result.error = tr("The start time must not be empty.");
            return false;
        }
        else
            value = QVariant();
    }
    else if ( type == QSOValidationField::FREQUENCY )
    {
        bool ok;
        const double frequency = value.toDouble(&ok);
        if ( !ok || !qIsFinite(frequency) || frequency < 0 || frequency > 1e9 )
        {
            result.error = tr("Enter a valid frequency in MHz.");
            return false;
        }
        value = frequency == 0.0 ? QVariant() : QVariant(frequency);
    }
    else
    {
        value = value.toString();
        const bool gridField = field == "gridsquare" || field == "my_gridsquare";
        const bool vuccField = metadata.column == LogbookModel::COLUMN_VUCC_GRIDS
                               || metadata.column == LogbookModel::COLUMN_MY_VUCC_GRIDS;
        if ( type != QSOValidationField::TEXT || field == "callsign" || field == "sat_name"
             || field == "prop_mode"
             || field == "station_callsign" || field == "operator" || gridField || vuccField )
            value = value.toString().trimmed().toUpper();

        if ( gridField && !value.toString().isEmpty() && !Gridsquare(value.toString()).isValid() )
        {
            result.error = tr("Enter a valid Maidenhead locator with 2, 4, 6 or 8 characters, or leave the value empty.");
            return false;
        }

        if ( vuccField && !value.toString().isEmpty()
             && Gridsquare::gridVUCCRegEx().match(value.toString()).capturedLength() != value.toString().size() )
        {
            result.error = tr("Enter two or four comma-separated VUCC locators, each with 4 or 6 characters, or leave the value empty.");
            return false;
        }

        if ( field == "callsign" )
        {
            const QRegularExpression expression(QRegularExpression::anchoredPattern(Callsign::callsignRegExString()), QRegularExpression::CaseInsensitiveOption);
            if ( !expression.match(value.toString()).hasMatch() )
            {
                result.error = tr("Enter a valid callsign.");
                return false;
            }
        }

        if ( (field == "callsign" || type == QSOValidationField::MODE) && value.toString().isEmpty() )
        {
            result.error = tr("This value must not be empty.");
            return false;
        }

        if ( type == QSOValidationField::BAND )
        {
            QSqlQuery choice(context.database);
            if ( !choice.prepare("SELECT name FROM bands WHERE upper(name)=:value") )
            {
                result.error = tr("Cannot validate the selected value.");
                qCWarning(runtime) << choice.lastError();
                return false;
            }
            choice.bindValue(":value", value);
            if ( !choice.exec() )
            {
                result.error = tr("Cannot validate the selected value.");
                qCWarning(runtime) << choice.lastError();
                return false;
            }
            if ( !value.toString().isEmpty() )
            {
                if ( !choice.next() )
                {
                    result.error = tr("Choose a value from the list.");
                    return false;
                }
                value = choice.value(0);
            }
        }

        if ( value.toString().isEmpty() )
            value = QVariant();
    }

    return true;
}

bool QSOValidationTask::matchesExpected(const QSqlRecord &expected, const QSqlRecord &current)
{
    FCT_IDENTIFICATION;

    for ( int i = 0; i < expected.count(); ++i )
    {
        const QString name = expected.fieldName(i);
        const int column = i < current.count() && current.fieldName(i) == name ? i : current.indexOf(name);
        if ( column < 0 || expected.isNull(i) != current.isNull(column) || expected.value(i) != current.value(column) )
            return false;
    }
    return true;
}

void QSOValidationTask::loadEditorChoices(QSqlDatabase database)
{
    FCT_IDENTIFICATION;

    bool ok = false;
    const QList<Band> availableBands = BandPlan::bandsList(false, false, database, &ok);
    if ( !ok )
    {
        result.error = tr("Cannot read the available bands and modes.");
        return;
    }

    for ( const Band &band : availableBands )
        bands.append(band.name);

    QSqlQuery query(database);

    if ( !query.exec("SELECT name FROM modes ORDER BY name") )
    {
        result.error = tr("Cannot read the available bands and modes.");
        qCWarning(runtime) << query.lastError();
        return;
    }

    while ( query.next() && !cancelled.loadRelaxed() )
        modes.append(query.value(0).toString());

    if ( query.lastError().isValid() )
    {
        result.error = tr("Cannot read the available bands and modes.");
        qCWarning(runtime) << query.lastError();
        return;
    }

    if ( cancelled.loadRelaxed() )
        result.error = tr("Loading the available values was cancelled.");
}

void QSOValidationTask::loadQSORecords(QSqlDatabase database)
{
    FCT_IDENTIFICATION;

    if ( !database.transaction() )
    {
        result.error = tr("Cannot start reading the selected QSOs.");
        qCWarning(runtime) << database.lastError();
        return;
    }

    const QSet<qint64> selected(ids.begin(), ids.end());
    records = readRecords(database, selected.values());

    if ( !database.rollback() )
    {
        result.error = tr("Cannot close the logbook snapshot.");
        qCWarning(runtime) << database.lastError();
    }
    if ( result.error.isEmpty() )
    {
        if ( cancelled.loadRelaxed() )
            result.error = tr("Loading the selected QSOs was cancelled.");
        else if ( records.size() != selected.size() )
            result.error = tr("A selected QSO was removed. Refresh the check before comparing these QSOs.");
    }
    if ( !result.error.isEmpty() )
        records.clear();
}

void QSOValidationTask::addDuplicateKey(const QSqlRecord &record, QSet<QByteArray> &keys, QSet<qint64> &seconds)
{
    FCT_IDENTIFICATION;

    const QByteArray key = QSODuplicateRule::duplicateKey(record);
    if ( key.isEmpty() || keys.contains(key) )
        return;

    keys.insert(key);
    seconds.insert(QSOValidationEngine::qsoTime(record.value("start_time")).toSecsSinceEpoch());
}

QSOValidationRecords QSOValidationTask::readAffectedRecords(QSqlDatabase database, QSet<qint64> &affected)
{
    FCT_IDENTIFICATION;

    const QSOValidationResult &prior = previous;

    for ( const QList<qint64> &group : prior.groups )
        if ( std::any_of(group.cbegin(), group.cend(), [&affected](qint64 id) { return affected.contains(id); }) )
            for ( qint64 id : group )
                affected.insert(id);

    QSet<QByteArray> keys;
    QSet<qint64> seconds;

    const QVector<QSOValidationChange> &changes = requested;
    for ( const QSOValidationChange &change : changes )
    {
        affected.insert(change.before.value("id").toLongLong());
        affected.insert(change.after.value("id").toLongLong());
        addDuplicateKey(change.before, keys, seconds);
        addDuplicateKey(change.after, keys, seconds);
    }

    affected.remove(0);
    QSOValidationRecords records = readRecords(database, affected.values());
    const QSOValidationRecords &current = records;

    for ( const QSqlRecord &record : current )
        addDuplicateKey(record, keys, seconds);

    if ( seconds.isEmpty() || !result.error.isEmpty() || cancelled.loadRelaxed() )
        return records;

    // Read each affected second once, covering both old and new duplicate identities.
    QSqlQuery query(database);
    const QString select = selectRecords(enabled.contains("invalid_enum_values"));
    if ( !query.prepare(select + " WHERE "
                        "(start_time >= :start AND start_time < :end) "
                        "OR (start_time >= :isoStart AND start_time < :isoEnd)") )
    {
        result.error = tr("Cannot check for related duplicate QSOs.");
        qCWarning(runtime) << query.lastError();
        return records;
    }

    for ( qint64 second : static_cast<const QSet<qint64>>(seconds) )
    {
        if ( !result.error.isEmpty() || cancelled.loadRelaxed() )
            break;

        const QDateTime time = QDateTime::fromSecsSinceEpoch(second, QTimeZone::utc());
        query.bindValue(":start", time.toString("yyyy-MM-dd HH:mm:ss"));  // QLOG can contain both formats
        query.bindValue(":end", time.addSecs(1).toString("yyyy-MM-dd HH:mm:ss"));
        query.bindValue(":isoStart", time.toString("yyyy-MM-dd'T'HH:mm:ss"));
        query.bindValue(":isoEnd", time.addSecs(1).toString("yyyy-MM-dd'T'HH:mm:ss"));

        if ( !query.exec() )
        {
            result.error = tr("Cannot check for related duplicate QSOs.");
            qCWarning(runtime) << query.lastError();
            break;
        }

        while ( query.next() && !cancelled.loadRelaxed() )
        {
            const QSqlRecord record = query.record();
            if ( keys.contains(QSODuplicateRule::duplicateKey(record)) )
            {
                const qint64 id = record.value("id").toLongLong();
                affected.insert(id);
                records.insert(id, record);
            }
        }

        if ( query.lastError().isValid() )
        {
            result.error = tr("Cannot check for related duplicate QSOs.");
            qCWarning(runtime) << query.lastError();
        }
    }
    return records;
}

void QSOValidationTask::recheck(QSqlDatabase database)
{
    FCT_IDENTIFICATION;

    if ( !database.transaction() )
    {
        result.error = tr("Cannot start checking the updated QSOs.");
        qCWarning(runtime) << database.lastError();
        return;
    }

    QSet<qint64> affected(ids.begin(), ids.end());
    const QSOValidationRecords records = readAffectedRecords(database, affected);
    QSOValidationContext context;
    context.database = database;
    context.cancelled = &cancelled;
    context.scanning = true;
    const QList<QSharedPointer<QSOValidationRule>> rules = QSOValidationRegistry::create(&enabled, database.record("contacts"));

    if ( result.error.isEmpty() && !context.loadRuleData(rules) )
        result.error = context.result.error;

    if ( result.error.isEmpty() )
        for ( const QSqlRecord &record : records )
        {
            if ( cancelled.loadRelaxed() )
                break;

            for ( const QSharedPointer<QSOValidationRule> &rule : rules )
                rule->check(record, context);
        }

    if ( result.error.isEmpty() )
        result = context.result;

    if ( !database.rollback() )
    {
        result.error = tr("Cannot close the updated QSO snapshot.");
        qCWarning(runtime) << database.lastError();
    }

    if ( cancelled.loadRelaxed() )
        result.error = tr("Checking the updated QSOs was cancelled.");

    if ( result.error.isEmpty() )
        mergeResults(affected);
}

QSOValidationRecords QSOValidationTask::readRecords(QSqlDatabase database, const QList<qint64> &selected)
{
    FCT_IDENTIFICATION;

    QSOValidationRecords records;
    bool auxiliary = operation == RECHECK && enabled.contains("invalid_enum_values");
    if ( operation == REQUEST_PREVIEW )
    {
        auxiliary = false;
        for ( const QSOValidationChange &change : static_cast<const QVector<QSOValidationChange>>(requested) )
            auxiliary |= change.before.contains("wavelog_qso_upload_status") || change.after.contains("wavelog_qso_upload_status");
    }
    const QString select = operation == READ_RECORDS
        ? QStringLiteral("SELECT contacts.*, EXISTS (SELECT 1 FROM contacts_qsl_cards "
                         "WHERE contactid=contacts.id) AS has_qsl_cards FROM contacts")
        : selectRecords(auxiliary);

    for ( int offset = 0; offset < selected.size() && result.error.isEmpty() && !cancelled.loadRelaxed(); offset += 400 )
    {
        const int count = qMin(400, static_cast<int>(selected.size()) - offset);
        QString placeholders = QString("?,").repeated(count);
        placeholders.chop(1);

        QSqlQuery query(database);
        if ( !query.prepare(select + " WHERE contacts.id IN (" + placeholders + ")") )
        {
            result.error = tr("Cannot read the selected QSOs.");
            qCWarning(runtime) << query.lastError();
            break;
        }

        for ( int i = 0; i < count; ++i )
            query.addBindValue(selected.at(offset + i));

        if ( !query.exec() )
        {
            result.error = tr("Cannot read the selected QSOs.");
            qCWarning(runtime) << query.lastError();
            break;
        }

        while ( query.next() && !cancelled.loadRelaxed() )
            records.insert(query.value("id").toLongLong(), query.record());

        if ( query.lastError().isValid() )
        {
            result.error = tr("Cannot read the selected QSOs.");
            qCWarning(runtime) << query.lastError();
        }
    }
    return records;
}

void QSOValidationTask::prepareRequests(QSqlDatabase database)
{
    FCT_IDENTIFICATION;

    QHash<qint64, bool> targets;
    QSet<qint64> keepers;

    const QVector<QSOValidationChange> &changes = requested;
    for ( const QSOValidationChange &change : changes )
    {
        const qint64 id = change.before.value("id").toLongLong();
        if ( id <= 0 || targets.contains(id) )
        {
            result.error = tr("The selected QSOs could not be identified.");
            return;
        }

        targets.insert(id, change.duplicateOf || !change.fields.isEmpty());
        if ( change.duplicateOf )
            keepers.insert(change.duplicateOf);
    }

    QList<qint64> selected = targets.keys();
    for ( qint64 keeper : keepers )
    {
        if ( targets.value(keeper) )
        {
            result.error = tr("Keep at least one unchanged QSO in this duplicate group.");
            return;
        }
        if ( !targets.contains(keeper) )
            selected.append(keeper);
    }

    if ( !database.transaction() )
    {
        result.error = tr("Cannot prepare the changes.");
        qCWarning(runtime) << database.lastError();
        return;
    }

    const QSOValidationRecords records = readRecords(database, selected);
    if ( result.error.isEmpty() )
        buildPreview(database, records);

    if ( !database.rollback() )
    {
        result.error = tr("Cannot close the preview snapshot.");
        qCWarning(runtime) << database.lastError();
    }
    if ( cancelled.loadRelaxed() )
        result.error = tr("Preparing the changes was cancelled.");
}

bool QSOValidationTask::normalizeStationCountry(QSOValidationChange &change, QSqlQuery &query, QHash<int, QString> &names)
{
    FCT_IDENTIFICATION;

    const QVariant dxcc = change.after.value("my_dxcc");
    const int id = dxcc.toInt();
    if ( !dxcc.isNull() && !names.contains(id) )
    {
        if ( query.lastQuery().isEmpty() && !query.prepare("SELECT name FROM dxcc_entities_clublog WHERE id=?") )
        {
            result.error = tr("Cannot read the DXCC country.");
            qCWarning(runtime) << query.lastError();
            return false;
        }
        query.bindValue(0, id);
        if ( !query.exec() || !query.next() )
        {
            result.error = query.lastError().isValid() ? tr("Cannot read the DXCC country.")
                                                      : tr("Choose a DXCC country from the list, or leave it empty.");
            if ( query.lastError().isValid() )
                qCWarning(runtime) << query.lastError();
            return false;
        }
        names.insert(id, query.value(0).toString());
        query.finish();
    }
    const QVariantMap country = Data::stationCountryFields(dxcc, names.value(id));
    for ( QVariantMap::const_iterator field = country.constBegin(); field != country.constEnd(); ++field )
    {
        change.after.setValue(field.key(), field.value());
        // Canonical country names can undo an earlier requested text change.
        change.fields.removeAll(field.key());
        if ( change.before.value(field.key()) != field.value() || change.before.isNull(field.key()) != field.value().isNull() )
            change.fields.append(field.key());
    }
    return true;
}

bool QSOValidationTask::normalizeSotaAltitude(QSOValidationChange &change, const QSOFieldEnums::Binding &binding,
                                            QSqlQuery &query, QHash<QString, QVariant> &altitudes)
{
    FCT_IDENTIFICATION;

    const QString reference = change.after.value(binding.name(change.after)).toString().toUpper();
    if ( !altitudes.contains(reference) )
    {
        SOTAEntity summit;
        if ( !reference.isEmpty() )
        {
            bool ok = !query.lastQuery().isEmpty()
                      || query.prepare("SELECT summit_code,summit_name,altm FROM sota_summits WHERE summit_code=?");
            if ( ok )
            {
                query.bindValue(0, reference);
                ok = query.exec();
            }
            if ( ok && query.next() )
            {
                summit.summitCode = query.value(0).toString();
                summit.summitName = query.value(1).toString();
                summit.altm = query.value(2).toInt();
            }
            if ( !ok || query.lastError().isValid() )
            {
                result.error = tr("Cannot read the SOTA summit.");
                qCWarning(runtime) << query.lastError();
                return false;
            }
            query.finish();
        }
        altitudes.insert(reference, summit.altitudeFor(reference));
    }
    const QString field = change.after.fieldName(binding.related);
    const QVariant altitude = altitudes.value(reference);
    change.after.setValue(field, altitude);
    if ( change.before.value(field) != altitude || change.before.isNull(field) != altitude.isNull() )
        change.fields.append(field);
    return true;
}

void QSOValidationTask::buildPreview(QSqlDatabase database, const QSOValidationRecords &records)
{
    FCT_IDENTIFICATION;

    QHash<QString, QSOValidationField> fields;
    if ( !records.isEmpty() )
    {
        const QSOValidationRecords::const_iterator first = records.constBegin();
        const QSqlRecord &schema = first.value();
        for ( const QSOValidationField &field : QSOValidationEngine::editableFields(QString(), schema) )
            fields.insert(field.name(schema), field);
    }
    QSOValidationContext validation;
    validation.database = database;
    validation.cancelled = &cancelled;
    QHash<QByteArray, QVariant> normalized;
    QHash<int, QString> countryNames;
    QSqlQuery countryQuery(database);
    QHash<QString, QVariant> sotaAltitudes;
    QSqlQuery sotaQuery(database);

    preview.changes.reserve(requested.size());
    const QVector<QSOValidationChange> &requests = requested;
    for ( const QSOValidationChange &request : requests )
    {
        if ( !result.error.isEmpty() || cancelled.loadRelaxed() )
            break;

        const QSqlRecord record = records.value(request.before.value("id").toLongLong());
        if ( record.isEmpty() || !matchesExpected(request.before, record) )
        {
            result.error = tr("A selected QSO has changed or was removed. Your edits were kept; review the current values before saving.");
            break;
        }

        QSOValidationChange change;
        change.before = change.after = record;
        change.duplicateOf = request.duplicateOf;

        if ( change.duplicateOf )
        {
            const QSqlRecord kept = records.value(change.duplicateOf);
            const QByteArray key = QSODuplicateRule::duplicateKey(record);
            if ( key.isEmpty() || key != QSODuplicateRule::duplicateKey(kept)
                 || !sameRecord(request.after, kept) )
            {
                result.error = tr("The duplicate comparison has changed. Review both QSOs before deleting one.");
                break;
            }
            change.after = kept;
        }
        else
            for ( const QString &name : request.fields )
            {
                // Retried drafts include derived altitudes; recalculate them from the final reference.
                if ( (name == "altitude" && request.fields.contains("sota_ref"))
                     || (name == "my_altitude" && request.fields.contains("my_sota_ref")) )
                    continue;
                QVariant value = request.after.value(name);
                const QHash<QString, QSOValidationField>::const_iterator metadata = fields.constFind(name);
                if ( metadata == fields.constEnd() )
                {
                    result.error = tr("This field cannot be changed here.");
                    break;
                }
                const QSOValidationField::Type type = metadata->type;
                const QVariant original = record.value(name);
                if ( type == QSOValidationField::TEXT_REPAIR )
                {
                    if ( !XmlText::hasInvalidCharacters(original.toString()) )
                    {
                        result.error = tr("This field has no invalid characters to correct.");
                        break;
                    }
                    if ( value.userType() != QMetaType::QString || XmlText::hasInvalidCharacters(value.toString()) )
                    {
                        result.error = tr("Correct invalid characters before saving this text.");
                        break;
                    }
                }
                else
                {
                    // Preserve exact text repairs where the field has no special storage requirements.
                    const bool exactTextRepair = type != QSOValidationField::FREQUENCY
                        && type != QSOValidationField::ENUM && type != QSOValidationField::DATE_TIME
                        && original != value && original.userType() == QMetaType::QString && value.userType() == QMetaType::QString
                        && XmlText::safeText(original.toString(), QChar(' ')) == value.toString();
                    if ( !exactTextRepair )
                    {
                        // Keep QVariant types and field boundaries in cache keys for shared batch edits.
                        QByteArray key;
                        QDataStream stream(&key, QIODevice::WriteOnly);
                        stream << name << value;
                        const QHash<QByteArray, QVariant>::const_iterator cached = normalized.constFind(key);

                        if ( cached != normalized.constEnd() )
                            value = cached.value();
                        else
                        {
                            if ( !normalizeValue(validation, metadata.value(), name, value) )
                                break;
                            normalized.insert(key, value);
                        }
                    }
                }
                // An equivalent timestamp only needs saving if it also repairs invalid text.
                if ( type == QSOValidationField::DATE_TIME && value.isValid()
                     && QSOValidationEngine::qsoTime(original) == value.toDateTime()
                     && !XmlText::hasInvalidCharacters(original.toString()) )
                    continue;

                change.after.setValue(name, value);
                if ( !change.fields.contains(name)
                     && (record.value(name) != value || record.isNull(name) != value.isNull()) )
                    change.fields.append(name);
            }
        if ( !result.error.isEmpty() )
            break;
        if ( !change.duplicateOf && request.fields.contains("my_dxcc")
             && !normalizeStationCountry(change, countryQuery, countryNames) )
            break;
        if ( !change.duplicateOf )
            for ( const QSOFieldEnums::Binding &binding : QSOFieldEnums::bindings() )
            {
                if ( binding.domain == QSOFieldEnums::SOTA )
                {
                    if ( change.fields.contains(binding.name(record))
                         && !normalizeSotaAltitude(change, binding, sotaQuery, sotaAltitudes) )
                        break;
                    continue;
                }
                if ( binding.domain != QSOFieldEnums::QSL_SENT && binding.domain != QSOFieldEnums::QSL_RCVD )
                    continue;
                const QString statusField = binding.name(record);
                const QString dateField = record.fieldName(binding.related);
                if ( !change.fields.contains(statusField) && !change.fields.contains(dateField) )
                    continue;
                const QString status = change.after.value(statusField).toString().trimmed().toUpper();
                const bool permitsDate = status == "Y" || status == "I"
                    || status == (binding.domain == QSOFieldEnums::QSL_SENT ? "Q" : "V");
                if ( !permitsDate && !change.after.value(dateField).toString().isEmpty() )
                {
                    result.error = tr("%1 does not permit a confirmation date with this status. Review or clear %2 before saving.")
                                   .arg(statusField.toUpper(), dateField.toUpper());
                    break;
                }
            }
        if ( !result.error.isEmpty() )
            break;
        if ( change.fields.contains("mode") || change.fields.contains("submode") )
        {
            if ( validation.modes.isEmpty() && !validation.loadModes() )
            {
                result.error = validation.result.error;
                break;
            }
            const QString mode = change.after.value("mode").toString().toUpper();
            const QString submode = change.after.value("submode").toString().toUpper();
            if ( !validation.modes.contains(mode) || !Data::isSubmodeForMode(mode, submode, validation.submodeParents) )
            {
                result.error = tr("Choose a valid mode and a matching submode, or leave the submode empty.");
                break;
            }
        }
        // Use the final pair when both locators are edited together.
        if ( change.fields.contains("gridsquare") || change.fields.contains("my_gridsquare") )
        {
            const Gridsquare grid(change.after.value("gridsquare").toString());
            const Gridsquare myGrid(change.after.value("my_gridsquare").toString());
            double distance;
            const QVariant value = myGrid.distanceTo(grid, distance) ? QVariant(distance) : QVariant();
            if ( record.value("distance") != value || record.isNull("distance") != value.isNull() )
            {
                change.after.setValue("distance", value);
                change.fields.append("distance");
            }
        }
        if ( !change.fields.isEmpty() || change.duplicateOf )
            preview.changes.append(change);
    }
}

void QSOValidationTask::mergeResults(const QSet<qint64> &affected)
{
    FCT_IDENTIFICATION;

    updates = QSOValidationResult();
    QSet<qint64> changed = affected;
    QSOValidationResult updated;
    updated.checked = previous.checked;
    updated.cancelled = previous.cancelled;
    updated.notices = result.notices;
    const QSOValidationResult &prior = previous;
    const QSOValidationResult &local = result;
    QVector<int> groupMap(prior.groups.size(), -1);

    for ( int index = 0; index < prior.groups.size(); ++index )
    {
        QList<qint64> retained;
        for ( qint64 id : prior.groups.at(index) )
            if ( !affected.contains(id) )
                retained.append(id);

        if ( retained.size() != prior.groups.at(index).size() )
            for ( qint64 id : retained )
                changed.insert(id);

        if ( retained.size() >= 2 )
        {
            groupMap[index] = updated.groups.size();
            updated.groups.append(retained);
        }
    }

    updated.items.reserve(prior.items.size() + result.items.size());

    for ( const QSOValidationItem &source : prior.items )
    {
        const qint64 id = source.record.value("id").toLongLong();
        if ( affected.contains(id) )
            continue;

        QSOValidationItem item = source;
        for ( int index = item.findings.size() - 1; index >= 0; --index )
        {
            QSOValidationFinding &finding = item.findings[index];
            if ( finding.group < 0 )
                continue;

            const int group = groupMap.value(finding.group, -1);
            if ( group < 0 )
            {
                changed.insert(id);
                item.findings.removeAt(index);
            }
            else
                finding.group = group;
        }
        if ( !item.findings.isEmpty() )
        {
            updated.items.append(item);
            if ( changed.contains(id) )
                updates.items.append(item);
        }
    }

    const int groupOffset = updated.groups.size();
    updated.groups += local.groups;

    for ( const QSOValidationItem &source : local.items )
    {
        updated.items.append(source);
        QSOValidationItem &item = updated.items.last();
        for ( QSOValidationFinding &finding : item.findings )
            if ( finding.group >= 0 )
                finding.group += groupOffset;
        updates.items.append(item);
    }
    result = updated;
    // Changed findings use the same duplicate group indices as the full snapshot.
    updates.groups = result.groups;
    ids = changed.values();
}
