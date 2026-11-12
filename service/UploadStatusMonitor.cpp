#include <QJsonArray>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlDriver>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <limits>
#include <sqlite3.h>
#include "UploadStatusMonitor.h"
#include "core/LogParam.h"
#include "core/debug.h"
#include "data/StationProfile.h"

MODULE_IDENTIFICATION("qlog.service.uploadstatusmonitor");

UploadStatusMonitor::UploadStatusMonitor(QObject *parent) : QObject(parent)
{
    FCT_IDENTIFICATION;

    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, &UploadStatusMonitor::countBatch);
}

const UploadStatusMonitor::Snapshot &UploadStatusMonitor::snapshot() const
{
    FCT_IDENTIFICATION;
    return current;
}

bool UploadStatusMonitor::decodeConfiguration(const QVariantMap &stored, Configuration &configuration)
{
    FCT_IDENTIFICATION;

    Configuration decoded;

    if ( stored.isEmpty() )
    {
        configuration = decoded;
        return true;
    }

    const QJsonObject object = QJsonObject::fromVariantMap(stored);
    if ( !object.value("services").isArray() || !object.value("scope").isObject() )
        return false;

    const QJsonArray services = object.value("services").toArray();
    for ( const QJsonValue &value : services )
    {
        ServiceID service = UploadSelection::UNKNOWN;
        for ( int id = UploadSelection::LOTWID; id <= UploadSelection::WAVELOGID; ++id )
            if ( value.isString() && value.toString() == UploadSelection::serviceKey(static_cast<ServiceID>(id)) )
                service = static_cast<ServiceID>(id);

        if ( service == UploadSelection::UNKNOWN || decoded.services.contains(service) )
            return false;

        decoded.services.insert(service);
    }

    const QJsonObject scope = object.value("scope").toObject();
    const QString kind = scope.value("kind").toString();
    if ( kind == "profile" )
    {
        decoded.scope = PROFILE;
        decoded.profileName = scope.value("profile_name").toString();
        if ( decoded.profileName.isEmpty() )
            return false;
    }
    else if ( kind == "callsign" )
    {
        decoded.scope = CALLSIGN;
        decoded.callsign = scope.value("callsign").toString();
        if ( decoded.callsign.trimmed().isEmpty() || decoded.callsign != decoded.callsign.trimmed()
             || (scope.contains("gridsquare") && !scope.value("gridsquare").isString()) )
            return false;
        decoded.gridsquare = scope.value("gridsquare").toString();
        if ( decoded.gridsquare != decoded.gridsquare.trimmed() )
            return false;
    }
    else if ( kind != "unrestricted" )
        return false;
    configuration = decoded;
    return true;
}

bool UploadStatusMonitor::loadConfiguration(Configuration &configuration)
{
    FCT_IDENTIFICATION;

    // Read or validation failure intentionally leaves monitoring disabled.
    configuration = Configuration();
    QVariantMap stored;
    return LogParam::getUploadMonitorConfig(stored) && decodeConfiguration(stored, configuration);
}

bool UploadStatusMonitor::saveConfiguration(const Configuration &configuration)
{
    FCT_IDENTIFICATION;

    bool transactionActive;
    int changes;
    // Watch must be durable independently of an enclosing operation's rollback.
    if ( !readState(transactionActive, changes) || transactionActive )
        return false;

    QVariantMap scope;
    switch ( configuration.scope )
    {
    case PROFILE:
        scope = {{"kind", "profile"}, {"profile_name", configuration.profileName}};
        break;
    case CALLSIGN:
        scope = {{"kind", "callsign"}, {"callsign", configuration.callsign},
                 {"gridsquare", configuration.gridsquare}};
        break;
    case UNRESTRICTED:
        scope = {{"kind", "unrestricted"}};
        break;
    default: return false;
    }

    QStringList services;
    for ( int id = UploadSelection::LOTWID; id <= UploadSelection::WAVELOGID; ++id )
        if ( configuration.services.contains(static_cast<ServiceID>(id)) )
            services << UploadSelection::serviceKey(static_cast<ServiceID>(id));

    if ( services.size() != configuration.services.size() )
        return false;

    const QVariantMap stored = {{"services", services}, {"scope", scope}};
    Configuration validated;
    if ( !decodeConfiguration(stored, validated) )
        return false;

    QString description, from, condition;
    QVariantMap bindings;
    if ( !configuration.services.isEmpty() && !resolveScope(configuration, description, from, condition, bindings) )
        return false;

    if ( !LogParam::setUploadMonitorConfig(stored) )
    {
        qCWarning(runtime) << "Cannot save upload monitoring configuration";
        return false;
    }
    return true;
}

bool UploadStatusMonitor::resolveScope(const Configuration &configuration, QString &description,
                                      QString &from, QString &condition, QVariantMap &bindings)
{
    FCT_IDENTIFICATION;

    from = "contacts";
    condition = "1";
    bindings.clear();
    if ( configuration.scope == UNRESTRICTED )
    {
        description = tr("All QSOs without filter").toHtmlEscaped();
        return true;
    }

    if ( configuration.scope == CALLSIGN )
    {
        description = tr("Filter: %1 · %2").arg("<b>" + configuration.callsign.toHtmlEscaped() + "</b>",
                          configuration.gridsquare.isEmpty() ? tr("All gridsquares").toHtmlEscaped()
                                                             : configuration.gridsquare.toHtmlEscaped());
        condition = UploadSelection::callsignCondition();
        bindings.insert(":station_callsign", configuration.callsign);
        if ( !configuration.gridsquare.isEmpty() )
        {
            condition += " AND my_gridsquare = :my_gridsquare";
            bindings.insert(":my_gridsquare", configuration.gridsquare);
        }
        return true;
    }

    description = tr("Filter: %1").arg(tr("Profile %1 (missing or unavailable)")
                     .arg(configuration.profileName)).toHtmlEscaped();
    QSqlQuery query;
    if ( !query.prepare("SELECT * FROM station_profiles WHERE profile_name = :profile_name") )
    {
        qCWarning(runtime) << query.lastError();
        return false;
    }

    query.bindValue(":profile_name", configuration.profileName);
    if ( !query.exec() )
    {
        qCWarning(runtime) << query.lastError();
        return false;
    }

    if ( !query.next() )
    {
        if ( query.lastError().isValid() )
            qCWarning(runtime) << query.lastError();
        return false;
    }
    // Settings may already have edited the manager without saving. Match the
    // committed profile row, including the optional-field presence rules.
    const StationProfile profile = StationProfile::fromRecord(query.record());
    query.finish();
    from += " INNER JOIN station_profiles ON " + profile.getContactInnerJoin();
    condition = "station_profiles.profile_name = :profile_name";
    bindings.insert(":profile_name", configuration.profileName);
    QStringList summary = {"<b>" + profile.profileName.toHtmlEscaped() + "</b>"};
    if ( !profile.callsign.isEmpty() )
        summary.append(profile.callsign.toHtmlEscaped());

    if ( !profile.locator.isEmpty() )
        summary.append(profile.locator.toHtmlEscaped());
    description = tr("Filter: %1").arg(summary.join(QString::fromUtf8(" · ")))
                  + "<br/>" + profile.toHTMLString();
    return true;
}

QString UploadStatusMonitor::describeScope(const Configuration &configuration)
{
    FCT_IDENTIFICATION;

    if ( configuration.services.isEmpty() )
        return tr("Disabled");

    QString description, from, condition;
    QVariantMap bindings;
    resolveScope(configuration, description, from, condition, bindings);
    return description;
}

void UploadStatusMonitor::reloadConfiguration()
{
    FCT_IDENTIFICATION;

    timer.stop();
    counting = false;
    counts.clear();
    current = Snapshot();
    loadConfiguration(current.configuration);
    for ( int id = UploadSelection::LOTWID; id <= UploadSelection::WAVELOGID; ++id )
    {
        const ServiceID service = static_cast<ServiceID>(id);
        if ( !current.configuration.services.contains(service) )
            continue;
        ServiceStatus status;
        status.service = service;
        current.services.append(status);
    }
    current.scopeDescription = describeScope(current.configuration);
    if ( current.services.isEmpty() )
        emit snapshotChanged(current);
    else
        requestRefresh();
}

void UploadStatusMonitor::requestRefresh()
{
    FCT_IDENTIFICATION;

    if ( current.services.isEmpty() )
        return;

    if ( timer.isActive() && !counting )
    {
        timer.start(250);
        return;
    }
    timer.stop();
    counting = false;
    counts.clear();
    for ( ServiceStatus &status : current.services )
    {
        status.pending = 0;
        status.state = UPDATING;
        status.reason.clear();
    }
    emit snapshotChanged(current);
    timer.start(250);
}

void UploadStatusMonitor::fail(const QString &reason)
{
    FCT_IDENTIFICATION;

    timer.stop();
    counting = false;

    for ( ServiceStatus &status : current.services )
    {
        status.state = UNAVAILABLE;
        status.pending = 0;
        status.reason = reason;
    }
    emit snapshotChanged(current);
}

bool UploadStatusMonitor::readState(bool &transactionActive, int &changeCounter)
{
    FCT_IDENTIFICATION;

    // A passive observer must not reopen a closed application connection.
    const QSqlDatabase database = QSqlDatabase::database(QLatin1String("qt_sql_default_connection"), false);

    if ( !database.isOpen() || !database.driver() )
        return false;

    QVariant handle = database.driver()->handle();

    if ( !handle.isValid() || qstrcmp(handle.typeName(), "sqlite3*") != 0 )
    {
        qCWarning(runtime) << "Cannot read SQLite connection state";
        return false;
    }

    sqlite3 *connection = *static_cast<sqlite3 **>(handle.data());

    if ( !connection )
        return false;

    transactionActive = sqlite3_get_autocommit(connection) == 0;
    changeCounter = sqlite3_total_changes(connection);

    return true;
}

bool UploadStatusMonitor::readVersion(int &version) const
{
    FCT_IDENTIFICATION;

    QSqlQuery query;
    if ( !query.exec("PRAGMA data_version") || !query.next() )
    {
        qCWarning(runtime) << query.lastError();
        return false;
    }
    version = query.value(0).toInt();
    return true;
}

void UploadStatusMonitor::countBatch()
{
    FCT_IDENTIFICATION;

    const bool withWavelog = current.configuration.services.contains(UploadSelection::WAVELOGID);
    bool transactionActive;
    int changes, version;

    if ( !readState(transactionActive, changes) || !readVersion(version) )
    {
        fail(tr("Upload counts are unavailable."));
        return;
    }
    // Existing import/delete progress dialogs can run nested event loops before
    // commit. Never publish their uncommitted data or hold a read transaction.
    if ( transactionActive )
    {
        counting = false;
        counts.clear();
        timer.start(250);
        return;
    }

    if ( counting && (changes != changeCounter || version != dataVersion) )
    {
        requestRefresh();
        return;
    }

    if ( !counting )
    {
        if ( !resolveScope(current.configuration, current.scopeDescription, fromClause, scopeCondition, scopeBindings) )
        {
            fail(tr("The monitored station filter is unavailable."));
            return;
        }
        if ( withWavelog )
            fromClause += " LEFT JOIN contacts_autovalue ON contacts.id = contacts_autovalue.contactid";

        QSqlQuery upper;
        if ( !upper.exec("SELECT MAX(id) FROM contacts") || !upper.next() )
        {
            qCWarning(runtime) << upper.lastError();
            fail(tr("Upload counts are unavailable."));
            return;
        }
        upperId = upper.value(0).toLongLong();
        upper.finish();
        cursor = std::numeric_limits<qlonglong>::min();
        missingWavelogStatus = false;
        changeCounter = changes;
        dataVersion = version;
        counting = true;
    }

    // Advance over existing IDs before applying the station predicate: an empty
    // filtered batch is not end-of-log. PK bounds also handle large gaps cheaply.
    QSqlQuery boundary;
    if ( !boundary.prepare("SELECT MAX(id) FROM (SELECT id FROM contacts WHERE id >= :cursor "
                           "AND id <= :upper ORDER BY id LIMIT 2048)") )
    {
        qCWarning(runtime) << boundary.lastError();
        fail(tr("Upload counts are unavailable."));
        return;
    }

    boundary.bindValue(":cursor", cursor);
    boundary.bindValue(":upper", upperId);
    if ( !boundary.exec() || !boundary.next() )
    {
        qCWarning(runtime) << boundary.lastError();
        fail(tr("Upload counts are unavailable."));
        return;
    }

    const bool finished = boundary.isNull(0);
    const qlonglong next = boundary.value(0).toLongLong();
    boundary.finish();

    if ( !finished )
    {
        QStringList columns;
        for ( const ServiceStatus &status : current.services )
            columns << "COALESCE(SUM(CASE WHEN " + UploadSelection::ownCondition(status.service)
                       + " THEN 1 ELSE 0 END), 0)";
        if ( withWavelog )
            columns << "COALESCE(SUM(CASE WHEN contacts_autovalue.contactid IS NULL THEN 1 ELSE 0 END), 0)";

        QSqlQuery query;
        if ( !query.prepare("SELECT " + columns.join(", ") + " FROM " + fromClause
                            + " WHERE contacts.id >= :cursor AND contacts.id <= :next AND (" + scopeCondition + ")") )
        {
            qCWarning(runtime) << query.lastError();
            fail(tr("Upload counts are unavailable."));
            return;
        }

        query.bindValue(":cursor", cursor);
        query.bindValue(":next", next);
        for ( auto it = scopeBindings.cbegin(); it != scopeBindings.cend(); ++it )
            query.bindValue(it.key(), it.value());

        if ( !query.exec() || !query.next() )
        {
            qCWarning(runtime) << query.lastError();
            fail(tr("Upload counts are unavailable."));
            return;
        }
        int column = 0;
        for ( const ServiceStatus &status : current.services )
            counts[status.service] += query.value(column++).toULongLong();

        if ( withWavelog && query.value(column).toULongLong() )
            missingWavelogStatus = true;

        query.finish();

        if ( next < upperId )
        {
            cursor = next + 1;
            timer.start(0);
            return;
        }
    }

    if ( !readState(transactionActive, changes) || !readVersion(version) )
    {
        fail(tr("Upload counts are unavailable."));
        return;
    }

    if ( transactionActive || changes != changeCounter || version != dataVersion )
    {
        requestRefresh();
        return;
    }

    counting = false;
    for ( ServiceStatus &status : current.services )
        if ( status.state == UPDATING )
        {
            if ( status.service == UploadSelection::WAVELOGID && missingWavelogStatus )
            {
                status.state = UNAVAILABLE;
                status.reason = tr("Some QSOs have no upload status record.");
            }
            else
            {
                status.pending = counts.value(status.service);
                status.state = READY;
            }
        }
    emit snapshotChanged(current);
}
