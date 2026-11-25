#include <QtTest>
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QFile>
#include <QTextStream>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonObject>


#include "core/Migration.h"
#include "core/LogDatabase.h"
#include "core/LogParam.h"

class MigrationSqlTest_FriendAccessor
{
public:
    static int latestVersion() { return DBSchemaMigration::latestVersion; }
    static bool migrate(DBSchemaMigration &migration, int version) { return migration.migrate(version); }
    static bool runSqlFile(DBSchemaMigration &migration, const QString &path) { return migration.runSqlFile(path); }
    static bool setForeignKeysEnabled(DBSchemaMigration &migration, bool enabled) { return migration.setForeignKeysEnabled(enabled); }
};

class MigrationSqlTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void migrateVersion_data();
    void migrateVersion();
    void upgradesLegacyDatabase_data();
    void upgradesLegacyDatabase();
    void canonicalModeCatalog();
    void cwTimingDefaults();
    void rejectsForeignKeyViolation();
    void migrationFailureRestoresForeignKeys();
    void cppMigrationFailureReportsSqlCause();
    void sqlFunctionsRejectActiveReplacement();
    void foreignKeyModeRejectsActiveTransaction();
    void missingMigrationSqlFails();
    void clubLogStationChanges_data();
    void clubLogStationChanges();
    void eqslDownloadDatesPreserveOnlyCompatibleScopes();
    void lotwDownloadDatesAreScopedByAccount();

private:
    QScopedPointer<QTemporaryDir> tempDir;
    QString dbPath;

    bool executeSqlFile(int version);
    int currentVersion() const;
    void createDatabase(int version);
};

void MigrationSqlTest::initTestCase()
{
    Q_INIT_RESOURCE(res);

    tempDir.reset(new QTemporaryDir);
    QVERIFY(tempDir->isValid());
    QLoggingCategory::setFilterRules(QStringLiteral("*.debug=false"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tempDir->path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, tempDir->path());
#ifdef Q_OS_LINUX
    qputenv("XDG_DATA_HOME", tempDir->path().toUtf8());
#else
    QStandardPaths::setTestModeEnabled(true);
#endif
    dbPath = tempDir->filePath(QStringLiteral("migration_sql_test.sqlite"));

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));
    db.setDatabaseName(dbPath);
    db.setConnectOptions("QSQLITE_ENABLE_REGEXP");
    QVERIFY2(db.open(), qPrintable(db.lastError().text()));

    QSqlQuery query(QStringLiteral("CREATE TABLE schema_versions (version INTEGER PRIMARY KEY, updated TEXT NOT NULL)"));
    QVERIFY2(query.isActive(), qPrintable(query.lastError().text()));

    QSqlQuery insert(QStringLiteral("INSERT INTO schema_versions (version, updated) VALUES (0, datetime('now'))"));
    QVERIFY2(insert.isActive(), qPrintable(insert.lastError().text()));
}

void MigrationSqlTest::cleanupTestCase()
{
    {
        QSqlDatabase db = QSqlDatabase::database();
        if (db.isValid())
            db.close();
    }
    QSqlDatabase::removeDatabase(QSqlDatabase::defaultConnection);
}

bool MigrationSqlTest::executeSqlFile(int version)
{
    const QString resourceName = QStringLiteral(":/res/sql/migration_%1.sql")
                                     .arg(version, 3, 10, QChar('0'));
    QFile sqlFile(resourceName);
    if (!sqlFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QWARN(qPrintable(QStringLiteral("Cannot open %1").arg(resourceName)));
        return false;
    }

    const QString sqlContent = QTextStream(&sqlFile).readAll();
    sqlFile.close();

    const QStringList statements = sqlContent.split('\n').join(QStringLiteral(" ")).split(';');

    QSqlDatabase db = QSqlDatabase::database();
    QSqlQuery query(db);

    if (!db.transaction())
        return false;

    for (const QString &statement : statements)
    {
        const QString trimmed = statement.trimmed();
        if (trimmed.isEmpty())
            continue;

        if (!query.exec(trimmed))
        {
            qWarning() << "SQL execution failed for version" << version
                       << ":" << trimmed << query.lastError();
            db.rollback();
            return false;
        }
    }

    QSqlQuery versionInsert(db);
    if (!versionInsert.prepare(QStringLiteral("INSERT INTO schema_versions (version, updated) VALUES (:version, datetime('now'))")))
    {
        db.rollback();
        return false;
    }
    versionInsert.bindValue(QStringLiteral(":version"), version);
    if (!versionInsert.exec())
    {
        db.rollback();
        return false;
    }

    return db.commit();
}

int MigrationSqlTest::currentVersion() const
{
    QSqlQuery query(QStringLiteral("SELECT MAX(version) FROM schema_versions"));
    if (!query.first())
        return -1;
    return query.value(0).toInt();
}

void MigrationSqlTest::migrateVersion_data()
{
    QTest::addColumn<int>("targetVersion");

    const int latestVersion = MigrationSqlTest_FriendAccessor::latestVersion();
    for (int version = 1; version <= latestVersion; ++version)
    {
        QTest::newRow(QStringLiteral("migration_%1").arg(version, 3, 10, QChar('0')).toUtf8().constData())
            << version;
    }
}

void MigrationSqlTest::migrateVersion()
{
    QFETCH(int, targetVersion);

    const int expectedCurrent = targetVersion - 1;
    QCOMPARE(currentVersion(), expectedCurrent);

    const QList<int> legacyAlertStatuses = {1, 6, 31, 127};
    int existingSubdivisionCount = 0;
    if ( targetVersion == 42 )
    {
        QSqlQuery subdivisions(QStringLiteral("SELECT COUNT(*) FROM adif_enum_secondary_subdivision"));
        QVERIFY(subdivisions.next());
        existingSubdivisionCount = subdivisions.value(0).toInt();

        QSqlQuery insert;
        QVERIFY(insert.prepare(QStringLiteral(
            "INSERT INTO alert_rules(rule_name, dx_logstatus) VALUES (:name, :status)")));

        for ( int status : legacyAlertStatuses )
        {
            insert.bindValue(QStringLiteral(":name"), QStringLiteral("legacy_%1").arg(status));
            insert.bindValue(QStringLiteral(":status"), status);
            QVERIFY2(insert.exec(), qPrintable(insert.lastError().text()));
        }

        QVERIFY(insert.exec(QStringLiteral(
            "INSERT INTO log_param(name, value) VALUES ('mainwindow/alertbeep', 0)")));
    }

    QVERIFY2(executeSqlFile(targetVersion),
             qPrintable(QStringLiteral("Migration SQL file %1 failed").arg(targetVersion, 3, 10, QChar('0'))));
    QCOMPARE(currentVersion(), targetVersion);

    if ( targetVersion == 42 )
    {
        QSqlQuery query(QStringLiteral(
            "SELECT dx_logstatus, dx_alert_goal, dx_alert_context, "
            "notification_enabled, notification_repeat_minutes "
            "FROM alert_rules ORDER BY dx_logstatus"));
        QVERIFY2(query.isActive(), qPrintable(query.lastError().text()));

        int row = 0;
        while ( query.next() )
        {
            QCOMPARE(query.value(0).toInt(), legacyAlertStatuses.at(row));
            QVERIFY(query.value(1).isNull());
            QVERIFY(query.value(2).isNull());
            QCOMPARE(query.value(3).toInt(), 1);
            QCOMPARE(query.value(4).toInt(), 5);
            ++row;
        }
        QCOMPARE(row, legacyAlertStatuses.size());

        QVERIFY(query.exec(QStringLiteral(
            "SELECT value FROM log_param WHERE name = 'alert/notification/enabled'")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toBool(), false);
        QVERIFY(!query.next());

        QVERIFY(query.exec(QStringLiteral(
            "SELECT COUNT(*) FROM log_param "
            "WHERE name = 'mainwindow/alertbeep'")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 0);

        QVERIFY(query.exec(QStringLiteral(
            "SELECT COUNT(*) FROM adif_enum_secondary_subdivision WHERE dxcc <> 269")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), existingSubdivisionCount);

        QVERIFY(query.exec(QStringLiteral(
            "SELECT COUNT(*), SUM(aux = 'suspended') "
            "FROM adif_enum_secondary_subdivision WHERE dxcc = 269")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 2482);
        QCOMPARE(query.value(1).toInt(), 3);

        QVERIFY(query.exec(QStringLiteral(
            "SELECT code, subdivision_name, primary_code "
            "FROM adif_enum_secondary_subdivision "
            "WHERE dxcc = 269 AND code IN ('KQ04', 'WA01') ORDER BY code")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toString(), QStringLiteral("KQ04"));
        QCOMPARE(query.value(1).toString(), QStringLiteral("Marciszów"));
        QCOMPARE(query.value(2).toString(), QStringLiteral("D"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toString(), QStringLiteral("WA01"));
        QCOMPARE(query.value(1).toString(), QStringLiteral("Andrychów"));
        QCOMPARE(query.value(2).toString(), QStringLiteral("M"));
        QVERIFY(!query.next());
    }
}

void MigrationSqlTest::createDatabase(int version)
{
    QSqlDatabase::database().close();
    QSqlDatabase::removeDatabase(QSqlDatabase::defaultConnection);
    QCoreApplication::setApplicationName(QUuid::createUuid().toString(QUuid::WithoutBraces));
    QVERIFY(QDir().mkpath(LogDatabase::dbDirectory().absolutePath()));
    QVERIFY(LogDatabase::instance()->openDatabase());

    QSqlQuery query;
    QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_keys=OFF")));
    QVERIFY(query.exec(QStringLiteral("CREATE TABLE schema_versions (version INTEGER PRIMARY KEY, updated TEXT NOT NULL)")));
    QVERIFY(query.exec(QStringLiteral("INSERT INTO schema_versions VALUES (0, datetime('now'))")));
    query.finish();
    DBSchemaMigration migration;
    for ( int targetVersion = 1; targetVersion <= version; ++targetVersion )
        QVERIFY2(MigrationSqlTest_FriendAccessor::migrate(migration, targetVersion), qPrintable(QString::number(targetVersion)));
}

void MigrationSqlTest::upgradesLegacyDatabase_data()
{
    QTest::addColumn<int>("startVersion");
    QTest::newRow("new") << 0;
    QTest::newRow("version14") << 14;
    QTest::newRow("version15") << 15;
    QTest::newRow("version41") << 41;
    QTest::newRow("version42") << 42;
}

void MigrationSqlTest::upgradesLegacyDatabase()
{
    QFETCH(int, startVersion);
    createDatabase(startVersion);
    if ( QTest::currentTestFailed() )
        return;

    if ( startVersion > 0 )
    {
        QSqlQuery query;
        QVERIFY(query.exec(QStringLiteral(
            "INSERT INTO contacts(id, callsign, hrdlog_qso_upload_status, hrdlog_qso_upload_date) "
            "VALUES (1, 'OK1TEST', 'R', '2000-01-01'), (2, 'OK2TEST', 'I', '2000-01-02'), "
            "(3, 'OK3TEST', 'Y', '2000-01-03'), (4, 'OK4TEST', 'N', '2000-01-04'), "
            "(5, 'OK5TEST', NULL, NULL)")));
        if ( startVersion >= 16 )
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO contacts(id, callsign, hrdlog_qso_upload_status, hrdlog_qso_upload_date) "
                "VALUES (6, 'OK6TEST', 'M', '2000-01-06')")));
    }
    {
        QSqlQuery query;
        QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_keys=ON")));
    }

    QString snapshot;
    DBSchemaMigration migration;
    QVERIFY(migration.run(&snapshot));
    QCOMPARE(currentVersion(), MigrationSqlTest_FriendAccessor::latestVersion());
    if ( startVersion > 0 )
        QVERIFY(QFileInfo::exists(LogDatabase::dbDirectory().filePath(snapshot)));

    QSqlQuery query;
    QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_keys")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
    QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_key_check")));
    QVERIFY(!query.next());
    QVERIFY(query.exec(QStringLiteral("SELECT translate_to_locale('OK1TEST') COLLATE LOCALEAWARE")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QStringLiteral("OK1TEST"));

    if ( startVersion > 0 )
    {
        QVERIFY(query.exec(QStringLiteral("SELECT hrdlog_qso_upload_status, hrdlog_qso_upload_date FROM contacts ORDER BY id")));
        const int contactCount = startVersion >= 16 ? 6 : 5;
        for ( int id = 1; id <= contactCount; ++id )
        {
            QVERIFY(query.next());
            if ( id == 1 || id == 2 || id == 5 )
                QVERIFY(query.value(0).isNull());
            else if ( id == 6 )
                QCOMPARE(query.value(0).toString(), QStringLiteral("M"));
            else
                QCOMPARE(query.value(0).toString(), id == 3 ? QStringLiteral("Y") : QStringLiteral("N"));
            if ( id != 5 )
                QCOMPARE(query.value(1).toString(), QStringLiteral("2000-01-0%1").arg(id));
        }
        QVERIFY(!query.next());
        QVERIFY(query.exec(QStringLiteral("UPDATE contacts SET comment = 'Edited after migration' WHERE id = 1")));
    }
    else
        QVERIFY(query.exec(QStringLiteral("INSERT INTO contacts(id, callsign) VALUES (1, 'OK1TEST')")));

    QVERIFY(query.exec(QStringLiteral("INSERT INTO contacts_qsl_cards(contactid, source, name, data) VALUES (1, 'test', 'test', 'test')")));
    QVERIFY(query.exec(QStringLiteral("DELETE FROM contacts WHERE id = 1")));
    QVERIFY(query.exec(QStringLiteral("SELECT COUNT(*) FROM contacts_qsl_cards")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 0);
    query.finish();

    // The no-migration path must keep enforcement and registered functions too.
    QVERIFY(migration.run());
    QVERIFY(!query.exec(QStringLiteral("INSERT INTO contacts_qsl_cards(contactid) VALUES (999)")));
}

void MigrationSqlTest::rejectsForeignKeyViolation()
{
    const int version = DBSchemaMigration::latestVersion - 1;
    createDatabase(version);
    if ( QTest::currentTestFailed() )
        return;
    {
        QSqlQuery query;
        QVERIFY(query.exec(QStringLiteral("INSERT INTO contacts(id, callsign) VALUES (1, 'OK1TEST')")));
        // Known legacy orphans are repaired; an unrelated violation must still prevent the upgrade.
        QVERIFY(query.exec(QStringLiteral("CREATE TABLE test_references(contactid INTEGER REFERENCES contacts(id))")));
        QVERIFY(query.exec(QStringLiteral("INSERT INTO test_references VALUES (999)")));
        QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_keys=ON")));
    }
    DBSchemaMigration migration;
    QVERIFY(!migration.run());
    QVERIFY2(migration.errorString().contains("test_references"), qPrintable(migration.errorString()));
    QCOMPARE(currentVersion(), version);
    QSqlQuery query;
    QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_keys")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
    QVERIFY(query.exec(QStringLiteral("SELECT callsign FROM contacts WHERE id=1")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QStringLiteral("OK1TEST"));
    QVERIFY(query.exec(QStringLiteral("SELECT contactid FROM test_references")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 999);
}

void MigrationSqlTest::migrationFailureRestoresForeignKeys()
{
    createDatabase(41);
    if ( QTest::currentTestFailed() )
        return;
    {
        QSqlQuery query;
        QVERIFY(query.exec(QStringLiteral("ALTER TABLE alert_rules ADD dx_alert_goal INTEGER")));
        QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_keys=ON")));
    }
    DBSchemaMigration migration;
    const QString filename = QSqlDatabase::database().databaseName();
    QVERIFY(!migration.run());
    QVERIFY2(migration.errorString().contains("dx_alert_goal"), qPrintable(migration.errorString()));
    QVERIFY2(migration.errorString().contains(filename), qPrintable(migration.errorString()));
    QCOMPARE(currentVersion(), 41);
    QSqlQuery query;
    QVERIFY(query.exec(QStringLiteral("PRAGMA foreign_keys")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
    QVERIFY(query.exec(QStringLiteral("SELECT COUNT(*) FROM pragma_table_info('rig_profiles') WHERE name='cwkey_output'")));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 0);
}

void MigrationSqlTest::cppMigrationFailureReportsSqlCause()
{
    createDatabase(16);
    if ( QTest::currentTestFailed() )
        return;
    {
        QSqlQuery query;
        QVERIFY(query.exec("CREATE TRIGGER update_callsign_contacts_autovalue AFTER UPDATE ON contacts BEGIN SELECT 1; END"));
        QVERIFY(query.exec("PRAGMA foreign_keys=ON"));
    }
    const QString filename = QSqlDatabase::database().databaseName();
    DBSchemaMigration migration;
    QVERIFY(!migration.run());
    QVERIFY2(migration.errorString().contains("update_callsign_contacts_autovalue"), qPrintable(migration.errorString()));
    QVERIFY2(migration.errorString().contains(filename), qPrintable(migration.errorString()));
    QCOMPARE(currentVersion(), 16);
    QSqlQuery query("PRAGMA foreign_keys");
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
}

void MigrationSqlTest::sqlFunctionsRejectActiveReplacement()
{
    createDatabase(42);
    if ( QTest::currentTestFailed() )
        return;
    QSqlQuery query;
    QVERIFY(query.exec(QStringLiteral("SELECT translate_to_locale('one') UNION ALL SELECT translate_to_locale('two')")));
    QVERIFY(query.next());
    QVERIFY(!LogDatabase::instance()->createSQLFunctions());
    query.finish();
    QVERIFY(LogDatabase::instance()->createSQLFunctions());
}

void MigrationSqlTest::foreignKeyModeRejectsActiveTransaction()
{
    createDatabase(0);
    if ( QTest::currentTestFailed() )
        return;
    DBSchemaMigration migration;
    QVERIFY(MigrationSqlTest_FriendAccessor::setForeignKeysEnabled(migration, true));
    QVERIFY(QSqlDatabase::database().transaction());
    QVERIFY(!MigrationSqlTest_FriendAccessor::setForeignKeysEnabled(migration, false));
    QVERIFY(QSqlDatabase::database().rollback());
    QVERIFY(MigrationSqlTest_FriendAccessor::setForeignKeysEnabled(migration, false));
    QVERIFY(MigrationSqlTest_FriendAccessor::setForeignKeysEnabled(migration, true));
}

void MigrationSqlTest::missingMigrationSqlFails()
{
    createDatabase(42);
    if ( QTest::currentTestFailed() )
        return;
    DBSchemaMigration migration;
    QVERIFY(!MigrationSqlTest_FriendAccessor::runSqlFile(migration, QStringLiteral(":/res/sql/missing_migration.sql")));
    QVERIFY2(migration.errorString().contains("missing_migration.sql"), qPrintable(migration.errorString()));
    QCOMPARE(currentVersion(), 42);
}

void MigrationSqlTest::canonicalModeCatalog()
{
    createDatabase(44);
    if ( QTest::currentTestFailed() )
        return;
    QSqlQuery query;
    QVERIFY(query.exec("UPDATE modes SET enabled=0,rprt='custom',dxcc='PHONE' WHERE name IN ('CW','PSK2')"));
    QVERIFY(query.exec("INSERT INTO contacts(id,callsign,mode,submode) VALUES(9701,'MODETEST','C4FM','legacy')"));
    DBSchemaMigration migration;
    QVERIFY2(MigrationSqlTest_FriendAccessor::migrate(migration, 45), qPrintable(migration.errorString()));
    QVERIFY(query.exec("SELECT mode,submode FROM contacts WHERE id=9701"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("C4FM"));
    QCOMPARE(query.value(1).toString(), QString("legacy"));
    QVERIFY(query.exec("SELECT name,enabled,rprt,dxcc FROM modes WHERE name IN ('CW','PSK2K') ORDER BY name"));
    for ( const QString &name : {QString("CW"), QString("PSK2K")} )
    {
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toString(), name);
        QCOMPARE(query.value(1).toInt(), 0);
        QCOMPARE(query.value(2).toString(), QString("custom"));
        QCOMPARE(query.value(3).toString(), QString("PHONE"));
    }
    QVERIFY(query.exec("SELECT COUNT(*) FROM modes WHERE name IN ('PSK2','C4FM','DSTAR','PSK31','FT4','PCW','ASCI')"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 0);
    const QMap<QString, QStringList> expected = {
        {"CW", {"PCW"}}, {"ISCAT", {"ISCAT-A", "ISCAT-B"}}, {"RTTY", {"ASCI"}},
        {"TOR", {"AMTORFEC", "GTOR", "NAVTEX", "SITORB"}},
        {"JT9", {"JT9-1", "JT9-2", "JT9-5", "JT9-10", "JT9-30", "JT9A", "JT9B", "JT9C", "JT9D", "JT9E", "JT9E FAST", "JT9F", "JT9F FAST", "JT9G", "JT9G FAST", "JT9H", "JT9H FAST"}}
    };
    QVERIFY(query.exec("SELECT name,submodes FROM modes WHERE name IN ('CW','ISCAT','RTTY','TOR','JT9')"));
    int checked = 0;
    while ( query.next() )
    {
        QCOMPARE(QJsonDocument::fromJson(query.value(1).toByteArray()).toVariant().toStringList(), expected.value(query.value(0).toString()));
        ++checked;
    }
    QCOMPARE(checked, expected.size());
    QFile aliasesFile(":/res/data/legacy_modes.json");
    QVERIFY(aliasesFile.open(QIODevice::ReadOnly));
    const QJsonObject aliases = QJsonDocument::fromJson(aliasesFile.readAll()).object();
    QVERIFY(!aliases.isEmpty());
    QHash<QString, QStringList> modes;
    QSet<QString> submodes;
    QVERIFY(query.exec("SELECT name,submodes FROM modes"));
    while ( query.next() )
    {
        const QStringList values = QJsonDocument::fromJson(query.value(1).toByteArray()).toVariant().toStringList();
        modes.insert(query.value(0).toString(), values);
        for ( const QString &value : values )
            submodes.insert(value);
    }
    for ( QJsonObject::const_iterator alias = aliases.constBegin(); alias != aliases.constEnd(); ++alias )
    {
        QVERIFY2(!modes.contains(alias.key()) && !submodes.contains(alias.key()), qPrintable(alias.key()));
        const QJsonObject pair = alias.value().toObject();
        const QString mode = pair.value("mode").toString();
        const QString submode = pair.value("submode").toString();
        QVERIFY2(modes.contains(mode), qPrintable(alias.key()));
        QVERIFY2(submode.isEmpty() || modes.value(mode).contains(submode), qPrintable(alias.key()));
    }
}

void MigrationSqlTest::clubLogStationChanges_data()
{
    QTest::addColumn<QString>("initialStatus");
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("expectedStatus");
    QTest::newRow("station-Y") << "Y" << "station_callsign" << "M";
    QTest::newRow("station-M") << "M" << "station_callsign" << "M";
    QTest::newRow("station-N") << "N" << "station_callsign" << "N";
    QTest::newRow("operator-Y") << "Y" << "operator" << "M";
    QTest::newRow("operator-N") << "N" << "operator" << "N";
}

void MigrationSqlTest::clubLogStationChanges()
{
    QFETCH(QString, initialStatus);
    QFETCH(QString, field);
    QFETCH(QString, expectedStatus);
    createDatabase(44);
    if ( QTest::currentTestFailed() )
        return;
    {
        // Represent a deployed version-44 trigger that does not track station_callsign.
        QSqlQuery query;
        QVERIFY(query.exec("DROP TRIGGER update_contacts_upload_status"));
        QVERIFY(query.exec("CREATE TRIGGER update_contacts_upload_status AFTER UPDATE OF callsign,operator ON contacts "
                           "WHEN OLD.clublog_qso_upload_status='Y' "
                           "AND (OLD.callsign IS NOT NEW.callsign OR OLD.operator IS NOT NEW.operator) "
                           "BEGIN UPDATE contacts SET clublog_qso_upload_status='M' WHERE id=NEW.id; END"));
        QVERIFY(query.prepare("INSERT INTO contacts(id,callsign,station_callsign,operator,clublog_qso_upload_status) "
                              "VALUES(1,'W1AW','OK1ABC','OK2ABC',?)"));
        query.addBindValue(initialStatus);
        QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
        QVERIFY(query.exec("PRAGMA foreign_keys=ON"));
    }
    DBSchemaMigration migration;
    QVERIFY(migration.run());
    QCOMPARE(currentVersion(), MigrationSqlTest_FriendAccessor::latestVersion());
    QSqlQuery query;
    QVERIFY(query.exec("SELECT clublog_qso_upload_status FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), initialStatus);
    query.finish();
    QVERIFY(query.exec(field == "station_callsign"
                       ? "UPDATE contacts SET station_callsign='OK3ABC' WHERE id=1"
                       : "UPDATE contacts SET operator='OK3ABC' WHERE id=1"));
    QVERIFY(query.exec("SELECT clublog_qso_upload_status FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), expectedStatus);
}

void MigrationSqlTest::eqslDownloadDatesPreserveOnlyCompatibleScopes()
{
    createDatabase(6);
    if ( QTest::currentTestFailed() )
        return;
    LogParam::clearCache();

    const QDate fullHistory(1900, 1, 1);
    const QDate legacyDate(2026, 6, 1);
    const QDate receivedSince(2026, 10, 1);
    const QDate nextReceivedSince(2026, 11, 1);
    const QDate qsoSince(2025, 1, 1);
    const QString account = QStringLiteral("OK1ABC");
    const QString profile = QStringLiteral("Home");

    LogParam::setDownloadQSLServiceLastDate("eqsl", legacyDate);
    LogParam::setDownloadQSLeQSLLastProfile(profile);
    LogParam::setDownloadQSLServiceLastQSOQSL("eqsl", true);
    QSqlQuery query;
    QVERIFY(query.exec("INSERT INTO log_param VALUES "
                       "('downloadqsl/eqsl/lastdate/qso/4f4b31414243/486f6d65', '2026-10-15'), "
                       "('downloadqsl/eqsl/lastdate/qsl/4f4b31414243/486f6d65', '2026-10-01')"));

    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, profile, false), fullHistory);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, profile, true), receivedSince);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate("OK2ABC", profile, true), fullHistory);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, "home", true), fullHistory);

    QVERIFY(query.exec("INSERT INTO log_param VALUES "
                       "('downloadqsl/eqsl/lastdate/legacyscope', 'downloadqsl/eqsl/lastdate/qsl/4f4b31414243/all'), "
                       "('downloadqsl/eqsl/lastdate/qsl/4f4b31414243/all', '2026-06-01')"));
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, QString(), true), fullHistory);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, QString(), false), fullHistory);

    LogParam::setDownloadQSLeQSLStartDate(account, profile, false, qsoSince);
    LogParam::setDownloadQSLeQSLStartDate(account, QString(), true, nextReceivedSince);
    LogParam::clearCache();
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, QString(), true), nextReceivedSince);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, profile, false), qsoSince);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, profile, true), receivedSince);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate(account, "home", false), fullHistory);
    QCOMPARE(LogParam::getDownloadQSLeQSLStartDate("OK2ABC", profile, false), fullHistory);
}

void MigrationSqlTest::lotwDownloadDatesAreScopedByAccount()
{
    createDatabase(6);
    if ( QTest::currentTestFailed() )
        return;
    LogParam::clearCache();

    const QDate fullHistory(1900, 1, 1);
    const QDate firstAccountDate(2026, 10, 1);
    const QDate secondAccountDate(2026, 10, 20);
    const QString call = QStringLiteral("OK1ABC/P");
    LogParam::setDownloadQSLServiceLastDate("lotw", QDate(2026, 6, 1));
    LogParam::setDownloadQSLServiceLastQSOQSL("lotw", true);
    LogParam::setDownloadQSLLoTWLastCall(call);
    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("account-a", call, true), fullHistory);

    QSqlQuery query;
    QVERIFY(query.exec("INSERT INTO log_param VALUES "
                       "('downloadqsl/lotw/lastdate/qsl/4f4b314142432f50', '2026-10-15')"));

    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("account-a", call, true), fullHistory);
    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("Account-A", call, true), fullHistory);
    LogParam::setDownloadQSLLoTWLastDate("account-a", call, true, firstAccountDate);
    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("Account-A", call, true), fullHistory);
    LogParam::setDownloadQSLLoTWLastDate("Account-A", call, true, secondAccountDate);
    LogParam::clearCache();
    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("account-a", "ok1abc/p", true), firstAccountDate);
    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("Account-A", call, true), secondAccountDate);
    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("account-a", call, false), fullHistory);
    QCOMPARE(LogParam::getDownloadQSLLoTWLastDate("account-a", "OK1ABC", true), fullHistory);
}

QTEST_MAIN(MigrationSqlTest)

#include "tst_migration.moc"

void MigrationSqlTest::cwTimingDefaults()
{
    createDatabase(44);
    if ( QTest::currentTestFailed() )
        return;
    QSqlQuery query;
    QVERIFY(query.exec("INSERT INTO rig_profiles (profile_name, model, assigned_cw_key, cwkey_output) VALUES ('CW rig', 1, 'Shared WinKey', 2)"));
    DBSchemaMigration migration;
    QVERIFY2(migration.run(), qPrintable(migration.errorString()));
    QCOMPARE(currentVersion(), 45);
    QVERIFY(query.exec("SELECT assigned_cw_key, cwkey_output, cw_ptt_timing_enabled, cw_ptt_lead_in_ms, cw_ptt_tail_ms FROM rig_profiles WHERE profile_name='CW rig'"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("Shared WinKey"));
    QCOMPARE(query.value(1).toInt(), 2);
    QCOMPARE(query.value(2).toInt(), 0);
    QVERIFY(query.value(3).isNull());
    QVERIFY(query.value(4).isNull());
    QVERIFY(query.exec("UPDATE rig_profiles SET cw_ptt_timing_enabled=1, cw_ptt_lead_in_ms=100, cw_ptt_tail_ms=50 WHERE profile_name='CW rig'"));
    QVERIFY(query.exec("UPDATE rig_profiles SET cw_ptt_timing_enabled=0, cw_ptt_lead_in_ms=NULL, cw_ptt_tail_ms=NULL WHERE profile_name='CW rig'"));
    QVERIFY(query.exec("SELECT cw_ptt_timing_enabled, cw_ptt_lead_in_ms, cw_ptt_tail_ms FROM rig_profiles WHERE profile_name='CW rig'"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 0);
    QVERIFY(query.value(1).isNull());
    QVERIFY(query.value(2).isNull());
}
