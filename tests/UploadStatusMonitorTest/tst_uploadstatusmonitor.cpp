#include <QtTest>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QTemporaryDir>
#include <QSqlDriver>
#include <sqlite3.h>
#include "core/LogParam.h"
#include "data/StationProfile.h"
#include "service/UploadStatusMonitor.h"

class TimedApplication : public QCoreApplication
{
public:
    TimedApplication(int &argc, char **argv) : QCoreApplication(argc, argv) {}
    bool measure = false;
    qint64 maximumTimerCall = 0;
    bool notify(QObject *receiver, QEvent *event) override
    {
        if ( !measure || event->type() != QEvent::Timer )
            return QCoreApplication::notify(receiver, event);
        QElapsedTimer elapsed;
        elapsed.start();
        const bool result = QCoreApplication::notify(receiver, event);
        maximumTimerCall = qMax(maximumTimerCall, elapsed.nsecsElapsed());
        return result;
    }
};

class UploadStatusMonitorTest : public QObject
{
    Q_OBJECT
    QTemporaryDir directory;
    using M = UploadStatusMonitor;
    using S = UploadSelection;
    enum Mutation { NONE, COMMIT, ROLLBACK, EXTERNAL, SQL_FAILURE };
    Mutation mutation = NONE;
    bool mutationQueued = false;
    bool mutationSucceeded = false;
    int aggregates = 0;

    sqlite3 *connection()
    {
        QVariant handle = QSqlDatabase::database().driver()->handle();
        return *static_cast<sqlite3 **>(handle.data());
    }

    static int trace(unsigned type, void *context, void *statement, void *)
    {
        auto test = static_cast<UploadStatusMonitorTest *>(context);
        if ( type != SQLITE_TRACE_STMT || !QByteArray(sqlite3_sql(static_cast<sqlite3_stmt *>(statement))).startsWith("SELECT COALESCE(SUM(CASE") )
            return 0;
        ++test->aggregates;
        if ( test->mutation == NONE || test->mutationQueued )
            return 0;
        test->mutationQueued = true;
        // Run after the current bounded query is released, before a later batch.
        QTimer::singleShot(0, test, [test]()
        {
            if ( test->mutation == COMMIT )
                test->mutationSucceeded = test->sql("UPDATE contacts SET lotw_qsl_sent='Y'");
            else if ( test->mutation == ROLLBACK )
                test->mutationSucceeded = QSqlDatabase::database().transaction()
                        && test->sql("DELETE FROM contacts") && QSqlDatabase::database().rollback();
            else if ( test->mutation == SQL_FAILURE )
                test->mutationSucceeded = test->sql("ALTER TABLE contacts RENAME TO unavailable_contacts");
            else
            {
                {
                    auto other = QSqlDatabase::addDatabase("QSQLITE", "other-writer");
                    other.setDatabaseName(test->directory.filePath("monitor.sqlite"));
                    QSqlQuery query(other);
                    test->mutationSucceeded = other.open() && query.exec("UPDATE contacts SET lotw_qsl_sent='Y'");
                }
                QSqlDatabase::removeDatabase("other-writer");
            }
        });
        return 0;
    }

    bool sql(const QString &statement)
    {
        QSqlQuery query;
        if ( query.exec(statement) )
            return true;
        qWarning() << query.lastError() << statement;
        return false;
    }

    M::Configuration configuration()
    {
        M::Configuration config;
        config.services = {S::LOTWID, S::EQSLID, S::CLUBLOGID, S::HRDLOGID, S::QRZCOMID, S::WAVELOGID};
        return config;
    }

    bool ready(const M &monitor)
    {
        if ( monitor.snapshot().services.isEmpty() )
            return false;
        for ( const auto &service : monitor.snapshot().services )
            if ( service.state != M::READY )
                return false;
        return true;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(directory.isValid());
        auto db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(directory.filePath("monitor.sqlite"));
        QVERIFY(db.open());
        QVERIFY(sql("CREATE TABLE log_param (name TEXT PRIMARY KEY, value)"));
        QVERIFY(sql("CREATE TABLE contacts (id INTEGER PRIMARY KEY, station_callsign, operator, my_gridsquare, "
                    "lotw_qsl_sent, eqsl_qsl_sent, clublog_qso_upload_status, hrdlog_qso_upload_status, "
                    "qrzcom_qso_upload_status, prop_mode, my_name_intl, my_city_intl, my_iota, my_sota, "
                    "my_sig_intl, my_sig_info_intl, my_vucc_grids, my_wwff_ref, my_pota_ref, my_itu_zone, "
                    "my_cq_zone, my_dxcc, my_cnty, my_darc_dok)"));
        QVERIFY(sql("CREATE TABLE contacts_autovalue (contactid INTEGER PRIMARY KEY, wavelog_qso_upload_status)"));
        QVERIFY(sql("CREATE TABLE station_profiles (profile_name TEXT PRIMARY KEY, callsign, locator, operator_name, "
                    "qth_name, iota, sota, sig, sig_info, vucc, pota, ituz, cqz, dxcc, country, county, "
                    "operator_callsign, darc_dok, wwff, selected)"));
    }

    void init()
    {
        QVERIFY(sql("DELETE FROM contacts"));
        QVERIFY(sql("DELETE FROM contacts_autovalue"));
        QVERIFY(sql("DELETE FROM log_param"));
        QVERIFY(sql("DELETE FROM station_profiles"));
        LogParam::clearCache();
        auto manager = StationProfilesManager::instance();
        for ( const auto &name : manager->profileNameList() )
            manager->removeProfile(name);
        mutation = NONE;
        mutationQueued = false;
        mutationSucceeded = false;
        aggregates = 0;
        QCOMPARE(sqlite3_trace_v2(connection(), SQLITE_TRACE_STMT, &UploadStatusMonitorTest::trace, this), SQLITE_OK);
    }

    void cleanupTestCase()
    {
        QString name;
        {
            auto database = QSqlDatabase::database();
            name = database.connectionName();
            database.close();
        }
        QSqlDatabase::removeDatabase(name);
    }

    void persistence()
    {
        M::Configuration loaded;
        QVERIFY(M::loadConfiguration(loaded));
        QVERIFY(loaded.services.isEmpty());
        M::Configuration config = configuration();
        config.scope = M::CALLSIGN;
        config.callsign = "OK1ABC";
        config.gridsquare = "JO70AA";
        QVERIFY(M::saveConfiguration(config));
        QVariantMap stored;
        QVERIFY(LogParam::getUploadMonitorConfig(stored));
        QVERIFY(!stored.contains("version"));
        config.callsign = "PORTABLE";
        config.services.clear();
        LogParam::clearCache();
        QVERIFY(M::loadConfiguration(loaded));
        QCOMPARE(loaded.callsign, QString("OK1ABC"));
        QCOMPARE(loaded.gridsquare, QString("JO70AA"));
        QCOMPARE(loaded.services.size(), 6);
        // Previously saved settings may still have the now-unused field.
        stored.insert("version", 1);
        QVERIFY(LogParam::setUploadMonitorConfig(stored));
        {
            auto database = QSqlDatabase::database();
            database.close();
            QVERIFY(database.open());
        }
        QVERIFY(M::loadConfiguration(loaded));
        QCOMPARE(loaded.callsign, QString("OK1ABC"));
        QCOMPARE(loaded.services.size(), 6);
        QVERIFY(sql("CREATE TRIGGER reject_config BEFORE INSERT ON log_param BEGIN SELECT RAISE(ABORT, 'test'); END"));
        QVERIFY(!M::saveConfiguration(config));
        QVERIFY(M::loadConfiguration(loaded));
        QCOMPARE(loaded.services.size(), 6);
        QVERIFY(sql("DROP TRIGGER reject_config"));
        QVERIFY(QSqlDatabase::database().transaction());
        QVERIFY(!M::saveConfiguration(config));
        QVERIFY(QSqlDatabase::database().rollback());
        QVERIFY(sql("UPDATE log_param SET value = 'broken'"));
        LogParam::clearCache();
        QVERIFY(!M::loadConfiguration(loaded));
        QVERIFY(loaded.services.isEmpty());
        QVERIFY(loaded.callsign.isEmpty());
        QVERIFY(sql("UPDATE log_param SET value = '{\"services\":[\"unknown\"],\"scope\":{\"kind\":\"unrestricted\"}}'"));
        LogParam::clearCache();
        QVERIFY(!M::loadConfiguration(loaded));
        QVERIFY(loaded.services.isEmpty());
        QVERIFY(sql("ALTER TABLE log_param RENAME TO missing_parameters"));
        LogParam::clearCache();
        QVERIFY(M::loadConfiguration(loaded));
        QVERIFY(loaded.services.isEmpty());
        QVERIFY(sql("ALTER TABLE missing_parameters RENAME TO log_param"));
    }

    void readFailureDisablesMonitoring()
    {
        QVERIFY(M::saveConfiguration(configuration()));
        M monitor;
        monitor.reloadConfiguration();
        QVERIFY(!monitor.snapshot().services.isEmpty());
        QVERIFY(sql("ALTER TABLE log_param RENAME TO missing_parameters"));
        LogParam::clearCache();
        monitor.reloadConfiguration();
        QVERIFY(monitor.snapshot().configuration.services.isEmpty());
        QVERIFY(monitor.snapshot().services.isEmpty());
        monitor.requestRefresh();
        QTest::qWait(300);
        QCOMPARE(aggregates, 0);
        QVERIFY(sql("ALTER TABLE missing_parameters RENAME TO log_param"));
        monitor.reloadConfiguration();
        QTRY_VERIFY(ready(monitor));
        QCOMPARE(monitor.snapshot().services.size(), 6);
    }

    void countsAndScope()
    {
        QVERIFY(sql("INSERT INTO contacts (id, station_callsign, operator, my_gridsquare, lotw_qsl_sent, "
                    "eqsl_qsl_sent, clublog_qso_upload_status, hrdlog_qso_upload_status, qrzcom_qso_upload_status) "
                    "VALUES (7, '', 'OK1ABC', 'JO70AA', 'Q', 'M', 'N', 'I', 'Y'), "
                    "(999999, 'OTHER', 'OK1ABC', 'JO70AA', 'Q', 'Q', 'Q', 'Q', 'Q')"));
        QVERIFY(sql("INSERT INTO contacts_autovalue VALUES (7, 'M'), (999999, 'Q')"));
        auto config = configuration();
        config.scope = M::CALLSIGN;
        config.callsign = "OK1ABC";
        QVERIFY(M::saveConfiguration(config));
        M monitor;
        monitor.reloadConfiguration();
        QTRY_VERIFY(ready(monitor));
        const QList<qulonglong> expected = {1, 1, 0, 0, 0, 0};
        for ( int i = 0; i < 6; ++i )
            QCOMPARE(monitor.snapshot().services.at(i).pending, expected.at(i));
        config.gridsquare = "JN00AA";
        QVERIFY(M::saveConfiguration(config));
        monitor.reloadConfiguration();
        QTRY_VERIFY(ready(monitor));
        for ( const auto &service : monitor.snapshot().services )
            QCOMPARE(service.pending, qulonglong(0));
    }

    void sparseFilteredBatches()
    {
        QVERIFY(sql("WITH RECURSIVE n(x) AS (VALUES(1) UNION ALL SELECT x+1 FROM n WHERE x < 5000) "
                    "INSERT INTO contacts (id, station_callsign, lotw_qsl_sent) "
                    "SELECT x * 1000, CASE WHEN x = 5000 THEN 'OK1ABC' ELSE 'OTHER' END, 'Q' FROM n"));
        auto config = configuration();
        config.services = {S::LOTWID};
        config.scope = M::CALLSIGN;
        config.callsign = "OK1ABC";
        QVERIFY(M::saveConfiguration(config));
        M monitor;
        monitor.reloadConfiguration();
        QTRY_VERIFY(ready(monitor));
        QCOMPARE(monitor.snapshot().services.first().pending, qulonglong(1));
        QVERIFY(QSqlDatabase::database().transaction());
        QVERIFY(sql("DELETE FROM contacts"));
        monitor.requestRefresh();
        QTest::qWait(300);
        QVERIFY(!ready(monitor));
        QVERIFY(QSqlDatabase::database().rollback());
        QTRY_VERIFY(ready(monitor));
        QCOMPARE(monitor.snapshot().services.first().pending, qulonglong(1));
    }

    void profilePresentation()
    {
        StationProfile profile;
        profile.callsign = "OK1ABC";
        profile.operatorName = "A&B <operator>";
        profile.darcDOK = "A01";
        profile.pota = "CZ-0001";
        profile.ituz = 28;
        const QString html = profile.toHTMLString();
        QVERIFY(html.contains("A&amp;B &lt;operator&gt;"));
        QVERIFY(html.contains("CZ-0001<br/>"));
        QVERIFY(html.contains("A01<br/>"));
        profile.pota.clear();
        QVERIFY(profile.toHTMLString().contains("A01"));

        auto config = configuration();
        QCOMPARE(M::describeScope(config), QString("All QSOs without filter"));
        config.scope = M::CALLSIGN;
        config.callsign = "TEST<&>";
        const QString scope = M::describeScope(config);
        QVERIFY(scope.startsWith("Filter: "));
        QVERIFY(scope.contains("TEST&lt;&amp;&gt;"));
        QVERIFY(scope.contains("All gridsquares"));
        QVERIFY(!scope.contains("<br/>"));
    }

    void profileAndFailures()
    {
        StationProfile profile;
        profile.profileName = "Home <&'";
        profile.callsign = "OK1ABC";
        profile.locator = "JO70AA";
        profile.operatorCallsign = "OK1OP";
        StationProfilesManager::instance()->addProfile(profile.profileName, profile);
        QSqlQuery insert;
        QVERIFY(insert.prepare("INSERT INTO station_profiles (profile_name,callsign,locator,operator_callsign) VALUES (?,?,?,?)"));
        insert.addBindValue(profile.profileName);
        insert.addBindValue(profile.callsign);
        insert.addBindValue(profile.locator);
        insert.addBindValue(profile.operatorCallsign);
        QVERIFY(insert.exec());
        QVERIFY(sql("INSERT INTO contacts(id,station_callsign,my_gridsquare,operator) VALUES "
                    "(1,'OK1ABC','JO70AA','OK1OP'), (2,'OK1ABC','JO70AA','OTHER'), (3,'','JO70AA','OK1ABC')"));
        auto config = configuration();
        config.services = {S::LOTWID, S::WAVELOGID};
        config.scope = M::PROFILE;
        config.profileName = profile.profileName;
        QVERIFY(M::saveConfiguration(config));
        // Settings edits the manager before persisting it. Monitoring must use
        // the complete saved profile, including optional matching fields.
        const QString savedProfileHtml = profile.toHTMLString();
        profile.operatorCallsign.clear();
        StationProfilesManager::instance()->addProfile(profile.profileName, profile);
        M monitor;
        monitor.reloadConfiguration();
        QTRY_COMPARE(monitor.snapshot().services.first().state, M::READY);
        QCOMPARE(monitor.snapshot().services.first().pending, qulonglong(1));
        QVERIFY(monitor.snapshot().scopeDescription.startsWith("Filter: "));
        QVERIFY(monitor.snapshot().scopeDescription.contains(profile.profileName.toHtmlEscaped()));
        const QString summary = monitor.snapshot().scopeDescription.section("<br/>", 0, 0);
        QVERIFY(summary.contains("OK1ABC"));
        QVERIFY(summary.contains("JO70AA"));
        QCOMPARE(monitor.snapshot().scopeDescription.mid(monitor.snapshot().scopeDescription.indexOf("<br/>") + 5),
                 savedProfileHtml);
        QCOMPARE(monitor.snapshot().services.last().state, M::UNAVAILABLE);
        QVERIFY(sql("UPDATE station_profiles SET operator_callsign=NULL"));
        monitor.requestRefresh();
        QTRY_COMPARE(monitor.snapshot().services.first().state, M::READY);
        QCOMPARE(monitor.snapshot().services.first().pending, qulonglong(2));
        QVERIFY(sql("UPDATE station_profiles SET callsign='OK1XYZ', locator='JO80AA'"));
        monitor.requestRefresh();
        QTRY_COMPARE(monitor.snapshot().services.first().state, M::READY);
        QCOMPARE(monitor.snapshot().services.first().pending, qulonglong(0));
        QVERIFY(monitor.snapshot().scopeDescription.section("<br/>", 0, 0).contains("OK1XYZ"));
        QVERIFY(monitor.snapshot().scopeDescription.section("<br/>", 0, 0).contains("JO80AA"));
        QVERIFY(sql("DELETE FROM station_profiles"));
        monitor.requestRefresh();
        QTRY_COMPARE(monitor.snapshot().services.first().state, M::UNAVAILABLE);
        QVERIFY(!monitor.snapshot().scopeDescription.isEmpty());
        QVERIFY(sql("UPDATE log_param SET value='not JSON'"));
        LogParam::clearCache();
        monitor.reloadConfiguration();
        QVERIFY(monitor.snapshot().services.isEmpty());
        const int before = aggregates;
        monitor.requestRefresh();
        QTest::qWait(300);
        QCOMPARE(aggregates, before);
    }

    void signedIds()
    {
        QVERIFY(sql("INSERT INTO contacts(id) VALUES(-9223372036854775808),(0),(9223372036854775807)"));
        auto config = configuration();
        config.services = {S::LOTWID};
        QVERIFY(M::saveConfiguration(config));
        M monitor;
        monitor.reloadConfiguration();
        QTRY_VERIFY(ready(monitor));
        QCOMPARE(monitor.snapshot().services.first().pending, qulonglong(3));
    }

    void changesBetweenBatches_data()
    {
        QTest::addColumn<int>("change");
        QTest::newRow("commit") << int(COMMIT);
        QTest::newRow("rollback") << int(ROLLBACK);
        QTest::newRow("external commit") << int(EXTERNAL);
        QTest::newRow("late SQL failure") << int(SQL_FAILURE);
    }

    void changesBetweenBatches()
    {
        QFETCH(int, change);
        mutation = static_cast<Mutation>(change);
        QVERIFY(sql("WITH RECURSIVE n(x) AS (VALUES(1) UNION ALL SELECT x+1 FROM n WHERE x < 5000) "
                    "INSERT INTO contacts(id,lotw_qsl_sent) SELECT x,'Q' FROM n"));
        auto config = configuration();
        config.services = {S::LOTWID};
        QVERIFY(M::saveConfiguration(config));
        M monitor;
        bool mixed = false;
        connect(&monitor, &M::snapshotChanged, this, [&](const M::Snapshot &snapshot)
        {
            if ( snapshot.services.isEmpty() || snapshot.services.first().state != M::READY )
                return;
            const qulonglong expected = mutation == ROLLBACK ? 5000 : 0;
            mixed = mixed || snapshot.services.first().pending != expected;
        });
        monitor.reloadConfiguration();
        if ( mutation == SQL_FAILURE )
        {
            QTRY_COMPARE(monitor.snapshot().services.first().state, M::UNAVAILABLE);
            QVERIFY(sql("ALTER TABLE unavailable_contacts RENAME TO contacts"));
        }
        else
        {
            QTRY_VERIFY(ready(monitor));
            QCOMPARE(monitor.snapshot().services.first().pending, qulonglong(mutation == ROLLBACK ? 5000 : 0));
        }
        QVERIFY(mutationSucceeded);
        QVERIFY(!mixed);
        QVERIFY(aggregates >= 1);
    }

    void disabledAndCoalescing()
    {
        M monitor;
        monitor.reloadConfiguration();
        for ( int i = 0; i < 20; ++i )
            monitor.requestRefresh();
        QTest::qWait(300);
        QCOMPARE(aggregates, 0);
        QVERIFY(monitor.snapshot().services.isEmpty());
        auto config = configuration();
        config.services = {S::LOTWID};
        QVERIFY(sql("INSERT INTO contacts(id) VALUES(1)"));
        QVERIFY(M::saveConfiguration(config));
        monitor.reloadConfiguration();
        for ( int i = 0; i < 20; ++i )
            monitor.requestRefresh();
        QTRY_VERIFY(ready(monitor));
        QCOMPARE(aggregates, 1);
        config.services.clear();
        QVERIFY(M::saveConfiguration(config));
        monitor.reloadConfiguration();
        QTest::qWait(300);
        QCOMPARE(aggregates, 1);
        QVERIFY(monitor.snapshot().services.isEmpty());
    }

    void benchmark()
    {
        if ( qEnvironmentVariableIsEmpty("QLOG_UPLOAD_BENCHMARK") )
            QSKIP("Opt-in synthetic Qt SQL performance probe");
        sqlite3_trace_v2(connection(), 0, nullptr, nullptr);
        const int rows = qEnvironmentVariableIntValue("QLOG_UPLOAD_BENCHMARK");
        QVERIFY(rows > 0);
        QVERIFY(sql(QString("WITH RECURSIVE n(x) AS (VALUES(1) UNION ALL SELECT x+1 FROM n WHERE x < %1) "
                            "INSERT INTO contacts(id,station_callsign,my_gridsquare,lotw_qsl_sent,operator) "
                            "SELECT x*1000,CASE WHEN x%2=0 THEN 'OK1ABC' ELSE 'OTHER' END,'JO70AA','Q','OK1OP' FROM n").arg(rows)));
        QVERIFY(sql("INSERT INTO contacts_autovalue SELECT id,'Q' FROM contacts"));
        auto config = configuration();
        config.scope = M::CALLSIGN;
        config.callsign = "OK1ABC";
        config.gridsquare = "JO70AA";
        if ( !qEnvironmentVariableIsEmpty("QLOG_UPLOAD_BENCHMARK_PROFILE") )
        {
            config.scope = M::PROFILE;
            config.profileName = "Benchmark";
            QVERIFY(sql("INSERT INTO station_profiles(profile_name,callsign,locator,operator_callsign) "
                        "VALUES ('Benchmark','OK1ABC','JO70AA','OK1OP')"));
        }
        QVERIFY(M::saveConfiguration(config));
        for ( int pass = 0; pass < 3; ++pass )
        {
            M monitor;
            QEventLoop loop;
            QElapsedTimer total;
            auto app = static_cast<TimedApplication *>(QCoreApplication::instance());
            app->maximumTimerCall = 0;
            app->measure = true;
            connect(&monitor, &M::snapshotChanged, &loop, [&]() { if ( ready(monitor) ) loop.quit(); });
            total.start();
            monitor.reloadConfiguration();
            QTimer::singleShot(10000, &loop, &QEventLoop::quit);
            loop.exec();
            app->measure = false;
            QVERIFY(ready(monitor));
            for ( const auto &service : monitor.snapshot().services )
                QCOMPARE(service.pending, qulonglong(rows/2));
            qInfo() << "scope" << config.scope << "rows" << rows << "pass" << pass << "elapsed ms incl debounce" << total.elapsed()
                    << "max timer callback ms" << app->maximumTimerCall / 1000000.0;
        }
    }

    void selectedServicesNeedNoConfiguration()
    {
        QVERIFY(M::saveConfiguration(configuration()));
        M monitor;
        monitor.reloadConfiguration();
        QTRY_VERIFY_WITH_TIMEOUT(ready(monitor), 1000);
        QCOMPARE(monitor.snapshot().services.size(), 6);
        for ( const auto &service : monitor.snapshot().services )
            QCOMPARE(service.pending, qulonglong(0));
    }

    void legacyParameterReads()
    {
        QVERIFY(LogParam::getDxccConfirmedByLotwState());
        QVERIFY(sql("INSERT INTO log_param VALUES('others/dxccconfirmedbylotw','')"));
        QVERIFY(!LogParam::getDxccConfirmedByLotwState());
        QVERIFY(sql("UPDATE log_param SET value=NULL WHERE name='others/dxccconfirmedbylotw'"));
        QVERIFY(!LogParam::getDxccConfirmedByLotwState()); // Cached empty value remains valid.
        LogParam::clearCache();
        QVERIFY(LogParam::getDxccConfirmedByLotwState()); // SQL NULL uses the default.
        LogParam::setDxccConfirmedByLotwState(false);
        QVERIFY(!LogParam::getDxccConfirmedByLotwState());
        QVERIFY(sql("ALTER TABLE log_param RENAME TO missing_parameters"));
        QVERIFY(!LogParam::getDxccConfirmedByLotwState()); // A cached read still works.
        LogParam::clearCache();
        QVERIFY(LogParam::getDxccConfirmedByLotwState()); // Legacy failure fallback.
        QVERIFY(sql("ALTER TABLE missing_parameters RENAME TO log_param"));
        QVERIFY(!LogParam::getDxccConfirmedByLotwState());
    }


};

int main(int argc, char **argv)
{
    TimedApplication application(argc, argv);
    UploadStatusMonitorTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_uploadstatusmonitor.moc"
