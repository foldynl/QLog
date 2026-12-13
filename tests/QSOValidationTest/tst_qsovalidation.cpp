#include <QtTest>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlField>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QTranslator>
#include "validationEngine/QSOValidationEngine.h"
#include "validationEngine/QSOValidationTask.h"
#include "validationEngine/rules/QSODuplicateRule.h"
#include "validationEngine/rules/QSOFrequencyRule.h"
#include "validationEngine/rules/QSOInvalidCharactersRule.h"
#include "core/LogParam.h"
#include "validationEngine/rules/QSOModeSubmodeRule.h"
#include "models/QSOValidationModel.h"
#include "models/QSOValidationChangesModel.h"
#include "data/Data.h"

static QHash<QString, QVariant> settings;

class RuleMetadataTranslator : public QTranslator
{
public:
    bool isEmpty() const override { return false; }
    QString translate(const char *context, const char *source, const char *, int) const override
    {
        return qstrcmp(context, "QSOTimeRule") == 0 && qstrcmp(source, "Time order") == 0
               ? QString("Translated time order") : QString();
    }
};
bool LogParam::qsoValidationRuleEnabled(const QString &id, bool fallback)
{
    return getParam(id, fallback).toBool();
}

bool LogParam::setQSOValidationRuleEnabled(const QString &id, bool enabled)
{
    return setParam(id, enabled);
}

QVariant LogParam::getParam(const QString &key, const QVariant &fallback)
{
    return settings.value(key, fallback);
}

bool LogParam::setParam(const QString &key, const QVariant &value)
{
    settings.insert(key, value);
    return true;
}

class QSOValidationTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void rulesAndPreferences();
    void ruleMetadataSchema();
    void ruleMetadataTranslations();
    void enumValues();
    void referenceValues();
    void secondarySubdivisions_data();
    void secondarySubdivisions();
    void sotaAltitudeRepair_data();
    void sotaAltitudeRepair();
    void sotaAltitudeLookupFailure();
    void enumRepair();
    void auxiliaryEnumRepair();
    void auxiliaryRepairPreservesDate();
    void enumRepairWithUploadTrigger();
    void satelliteData_data();
    void satelliteData();
    void satelliteRepair_data();
    void satelliteRepair();
    void satelliteManualRepair();
    void satelliteFieldNormalization_data();
    void satelliteFieldNormalization();
    void stationCallsign_data();
    void stationCallsign();
    void stationCallsignRepair_data();
    void stationCallsignRepair();
    void stationDataRepair();
    void stationIdentityData();
    void gridsquares_data();
    void gridsquares();
    void gridsquareRepair_data();
    void gridsquareRepair();
    void vuccGrids_data();
    void vuccGrids();
    void vuccRepair();
    void modeSubmode_data();
    void modeSubmode();
    void modeCatalogFailures();
    void modePairRepair();
    void invalidCharacters_data();
    void invalidCharacters();
    void invalidCharacterFieldsAreGrouped();
    void invalidCharacterPositionsAndSafeText();
    void invalidCharacterBoundaries();
    void invalidTextPresentation();
    void invalidCharacterScanAndProjection();
    void textRepairAndRecheck();
    void textRepairRejectsOtherChanges();
    void manualTextEdits_data();
    void manualTextEdits();
    void textRepairDetectsConflict();
    void compactFindingSnapshots();
    void duplicateSubmodes_data();
    void duplicateSubmodes();
    void duplicateKeyBoundaries();
    void frequencyOverlappingBands();
    void projectedRuleRecords();
    void validationModeDisplay();
    void previewNoOpFields();
    void changesPreviewModel();
    void previewLoadsRequiredCatalogs_data();
    void previewLoadsRequiredCatalogs();
    void previewKeeperTargets_data();
    void previewKeeperTargets();
    void expectedSnapshotShapes_data();
    void expectedSnapshotShapes();
    void recheckPreservesInputResults();
    void timeAndBand();
    void exactDuplicates();
    void explicitRepairs();
    void asynchronousScan();
    void batchConflictAndGuiWrites();
    void batchRollback();
    void cancellationBetweenBatches();
    void groupedDuplicates();
    void scanFailure();
    void utcDuringLocalDstGap();
    void standardEmptyValues();
    void scanCancellation();
    void dateTimeStorageDuplicate();
    void groupedIssueFields();
    void revertingInlineEditDiscardsDraft();
    void duplicateDeletionPreview();
    void duplicateDeletionConflict();
    void duplicateDeletionRollback();
    void duplicateQueueRecords();
    void duplicateDeletionKeepsOtherFindings();
    void duplicateDeletionRetargetsKeeper();
    void duplicateDeletionPartialBatch();
    void incrementalQueueUpdates();
    void recheckUpdatesContainChangedQSOs();
    void issueCountsFollowUpdates();
    void bulkQueueRemovals();
    void queueFilteringAndSorting();
    void queueSortingTies_data();
    void queueSortingTies();
    void queueRefreshDeduplicates();
    void fullRefreshPreservesDrafts();
    void guidedMultiFieldSave();
    void guidedExpectedValueConflict();
    void targetedDuplicateClosure();
    void guidedDuplicateDeletion();
    void asynchronousEditorChoices();
    void editorChoicesFailure_data();
    void editorChoicesFailure();
    void concurrentPeerMergeNotifications();
    void concurrentPeerMergeNotifications_data();
    void asynchronousFullRecords();
    void missingFullRecords();
    void cancelledFullRecords();
    void repeatedLogbookChanges();
    void duplicateDeletionRequiresComparison();
    void displayFormats();
    void severityPriority();
private:
    QTemporaryDir directory;
    QSqlDatabase db;
    QSqlRecord record(qint64 id = 1) const;
    QVector<QSOValidationChange> editRequests(const QList<qint64> &ids, const QString &field, const QVariant &value) const;
    QSOValidationChange deletionRequest(qint64 id, qint64 keeper) const;
};

void QSOValidationTest::initTestCase()
{
    QLoggingCategory::setFilterRules("*.debug=false");
    QCoreApplication::setOrganizationName("QLogTests");
    QCoreApplication::setApplicationName("QSOValidationTest");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(directory.filePath("log.sqlite"));
    QVERIFY(db.open());
    QSqlQuery query(db);
    QVERIFY(query.exec("PRAGMA journal_mode=WAL"));
    QStringList columns;
    for ( int column = 0; column < LogbookModel::COLUMN_LAST_ELEMENT; ++column )
        columns.append(QString("unused_%1 TEXT").arg(column));
    columns[LogbookModel::COLUMN_ID] = "id INTEGER PRIMARY KEY";
    columns[LogbookModel::COLUMN_TIME_ON] = "start_time TEXT";
    columns[LogbookModel::COLUMN_TIME_OFF] = "end_time TEXT";
    columns[LogbookModel::COLUMN_CALL] = "callsign TEXT";
    columns[LogbookModel::COLUMN_FREQUENCY] = "freq REAL";
    columns[LogbookModel::COLUMN_BAND] = "band TEXT";
    columns[LogbookModel::COLUMN_FREQ_RX] = "freq_rx REAL";
    columns[LogbookModel::COLUMN_BAND_RX] = "band_rx TEXT";
    columns[LogbookModel::COLUMN_MODE] = "mode TEXT";
    columns[LogbookModel::COLUMN_SUBMODE] = "submode TEXT";
    columns[LogbookModel::COLUMN_PROP_MODE] = "prop_mode TEXT";
    columns[LogbookModel::COLUMN_SAT_MODE] = "sat_mode TEXT";
    columns[LogbookModel::COLUMN_SAT_NAME] = "sat_name TEXT";
    columns[LogbookModel::COLUMN_STATION_CALLSIGN] = "station_callsign TEXT DEFAULT 'OK1XYZ'";
    columns[LogbookModel::COLUMN_OPERATOR] = "operator TEXT";
    columns[LogbookModel::COLUMN_MY_DXCC] = "my_dxcc INTEGER DEFAULT 503";
    columns[LogbookModel::COLUMN_MY_CQ_ZONE] = "my_cq_zone INTEGER DEFAULT 15";
    columns[LogbookModel::COLUMN_MY_ITU_ZONE] = "my_itu_zone INTEGER DEFAULT 28";
    columns[LogbookModel::COLUMN_MY_COUNTRY] = "my_country TEXT DEFAULT 'Czech Republic'";
    columns[LogbookModel::COLUMN_MY_COUNTRY_INTL] = "my_country_intl TEXT DEFAULT 'Czech Republic'";
    columns[LogbookModel::COLUMN_DXCC] = "dxcc INTEGER";
    columns[LogbookModel::COLUMN_COUNTRY] = "country TEXT";
    columns[LogbookModel::COLUMN_STATE] = "state TEXT";
    columns[LogbookModel::COLUMN_COUNTY] = "cnty TEXT";
    columns[LogbookModel::COLUMN_GRID] = "gridsquare TEXT";
    columns[LogbookModel::COLUMN_MY_GRIDSQUARE] = "my_gridsquare TEXT";
    columns[LogbookModel::COLUMN_VUCC_GRIDS] = "vucc_grids TEXT";
    columns[LogbookModel::COLUMN_MY_VUCC_GRIDS] = "my_vucc_grids TEXT";
    columns[LogbookModel::COLUMN_DISTANCE] = "distance REAL";
    columns[LogbookModel::COLUMN_QSL_RCVD] = "qsl_rcvd TEXT DEFAULT 'N' REFERENCES adif_enum_qsl_rcvd(value)";
    columns[LogbookModel::COLUMN_QSL_SENT] = "qsl_sent TEXT DEFAULT 'N' REFERENCES adif_enum_qsl_sent(value)";
    columns[LogbookModel::COLUMN_LOTW_RCVD] = "lotw_qsl_rcvd TEXT DEFAULT 'N'";
    columns[LogbookModel::COLUMN_LOTW_SENT] = "lotw_qsl_sent TEXT DEFAULT 'N'";
    columns[LogbookModel::COLUMN_EQSL_QSL_RCVD] = "eqsl_qsl_rcvd TEXT DEFAULT 'N'";
    columns[LogbookModel::COLUMN_EQSL_QSL_SENT] = "eqsl_qsl_sent TEXT DEFAULT 'N'";
    columns[LogbookModel::COLUMN_COMMENT] = "comment TEXT";
    columns[LogbookModel::COLUMN_NAME] = "name TEXT";
    columns[LogbookModel::COLUMN_NAME_INTL] = "name_intl TEXT";
    columns[LogbookModel::COLUMN_COMMENT_INTL] = "comment_intl TEXT";
    columns[LogbookModel::COLUMN_ADDRESS_INTL] = "address_intl TEXT";
    columns[LogbookModel::COLUMN_DCL_QSL_SENT] = "dcl_qsl_sent TEXT DEFAULT 'N'";
    columns[LogbookModel::COLUMN_DCL_QSL_RCVD] = "dcl_qsl_rcvd TEXT DEFAULT 'N'";
    columns[LogbookModel::COLUMN_QSL_SENT_VIA] = "qsl_sent_via TEXT";
    columns[LogbookModel::COLUMN_QSL_RCVD_VIA] = "qsl_rcvd_via TEXT";
    columns[LogbookModel::COLUMN_QSO_COMPLETE] = "qso_complete TEXT";
    columns[LogbookModel::COLUMN_ANT_PATH] = "ant_path TEXT";
    columns[LogbookModel::COLUMN_CONTINENT] = "cont TEXT";
    columns[LogbookModel::COLUMN_REGION] = "region TEXT";
    columns[LogbookModel::COLUMN_MORSE_KEY_TYPE] = "morse_key_type TEXT";
    columns[LogbookModel::COLUMN_MY_MORSE_KEY_TYPE] = "my_morse_key_type TEXT";
    columns[LogbookModel::COLUMN_EQSL_AG] = "eqsl_ag TEXT";
    columns[LogbookModel::COLUMN_CLUBLOG_QSO_UPLOAD_STATUS] = "clublog_qso_upload_status TEXT REFERENCES adif_enum_qso_upload_status(value)";
    columns[LogbookModel::COLUMN_HRDLOG_QSO_UPLOAD_STATUS] = "hrdlog_qso_upload_status TEXT REFERENCES adif_enum_qso_upload_status(value)";
    columns[LogbookModel::COLUMN_QRZCOM_QSO_UPLOAD_STATUS] = "qrzcom_qso_upload_status TEXT";
    columns[LogbookModel::COLUMN_HAMLOGEU_QSO_UPLOAD_STATUS] = "hamlogeu_qso_upload_status TEXT";
    columns[LogbookModel::COLUMN_HAMQTH_QSO_UPLOAD_STATUS] = "hamqth_qso_upload_status TEXT";
    columns[LogbookModel::COLUMN_QRZCOM_QSO_DOWNLOAD_STATUS] = "qrzcom_qso_download_status TEXT";
    columns[LogbookModel::COLUMN_FORCE_INIT] = "force_init TEXT";
    columns[LogbookModel::COLUMN_QSO_RANDOM] = "qso_random TEXT";
    columns[LogbookModel::COLUMN_SILENT_KEY] = "silent_key TEXT";
    columns[LogbookModel::COLUMN_SWL] = "swl TEXT";
    columns[LogbookModel::COLUMN_POTA_REF] = "pota_ref TEXT";
    columns[LogbookModel::COLUMN_MY_POTA_REF] = "my_pota_ref TEXT";
    columns[LogbookModel::COLUMN_SOTA_REF] = "sota_ref TEXT";
    columns[LogbookModel::COLUMN_MY_SOTA_REF] = "my_sota_ref TEXT";
    columns[LogbookModel::COLUMN_ALTITUDE] = "altitude REAL";
    columns[LogbookModel::COLUMN_MY_ALTITUDE] = "my_altitude REAL";
    columns[LogbookModel::COLUMN_WWFF_REF] = "wwff_ref TEXT";
    columns[LogbookModel::COLUMN_MY_WWFF_REF] = "my_wwff_ref TEXT";
    columns[LogbookModel::COLUMN_IOTA] = "iota TEXT";
    columns[LogbookModel::COLUMN_MY_IOTA] = "my_iota TEXT";
    columns[LogbookModel::COLUMN_QSL_SENT_DATE] = "qsl_sdate TEXT";
    columns[LogbookModel::COLUMN_QSL_RCVD_DATE] = "qsl_rdate TEXT";
    columns[LogbookModel::COLUMN_CLUBLOG_QSO_UPLOAD_DATE] = "clublog_qso_upload_date TEXT";
    columns[LogbookModel::COLUMN_HRDLOG_QSO_UPLOAD_DATE] = "hrdlog_qso_upload_date TEXT";
    columns[LogbookModel::COLUMN_FIELDS] = "fields TEXT";
    columns[LogbookModel::COLUMN_CHECK] = "\"check\" TEXT";
    QVERIFY(query.exec("CREATE TABLE contacts(" + columns.join(',') + ")"));
    QVERIFY(query.exec("CREATE TABLE contacts_autovalue(contactid INTEGER PRIMARY KEY, wavelog_qso_upload_status TEXT, wavelog_qso_upload_date TEXT)"));
    QVERIFY(query.exec("CREATE TABLE contacts_qsl_cards(contactid INTEGER REFERENCES contacts(id) ON DELETE CASCADE, "
                       "source TEXT, name TEXT, data TEXT)"));
    QVERIFY(query.exec("CREATE TABLE pota_directory(reference TEXT, active INTEGER)"));
    QVERIFY(query.exec("CREATE TABLE sota_summits(summit_code TEXT PRIMARY KEY,summit_name TEXT,altm INTEGER)"));
    QVERIFY(query.exec("CREATE TABLE wwff_directory(reference TEXT)"));
    QVERIFY(query.exec("CREATE TABLE iota(iotaid TEXT)"));
    QVERIFY(query.exec("CREATE TABLE adif_enum_secondary_subdivision(dxcc INTEGER NOT NULL, code TEXT NOT NULL, "
                       "subdivision_name TEXT NOT NULL, primary_code TEXT, aux TEXT, PRIMARY KEY (dxcc, code))"));
    QVERIFY(query.exec("INSERT INTO adif_enum_secondary_subdivision VALUES"
                       "(291,'NV,Clark','Clark','NV',''),(339,'01001','Sapporo','#01',''),(281,'31001','Abaurregaina',NULL,'')"));
    QFile enums(QFINDTESTDATA("../../res/sql/migration_016.sql"));
    QVERIFY(enums.open(QIODevice::ReadOnly));
    // Reuse the real small enum catalogs, stopping before the contacts migration.
    const QString migration = QString::fromUtf8(enums.readAll());
    const QString definitions = migration.mid(migration.indexOf("CREATE TABLE IF NOT EXISTS adif_enum_")).section("CREATE TABLE \"contacts\"", 0, 0);
    for ( const QString &statement : definitions.split(';') )
    {
        if ( statement.contains("contacts") )
            break;
        if ( !statement.trimmed().isEmpty() )
            QVERIFY2(query.exec(statement), qPrintable(query.lastError().text()));
    }
    QVERIFY(query.exec("CREATE TABLE modes(name TEXT PRIMARY KEY, submodes TEXT, enabled INTEGER)"));
    QVERIFY(query.exec("CREATE TABLE dxcc_entities_clublog(id INTEGER PRIMARY KEY,name TEXT)"));
    QVERIFY(query.exec("INSERT INTO dxcc_entities_clublog VALUES(0,'None'),(503,'Czech Republic'),(230,'Germany')"));
    QVERIFY(query.exec("INSERT INTO modes VALUES('SSB','[\"LSB\",\"USB\"]',1),('CW','[\"PCW\"]',1),('FT8',NULL,0),('MFSK','[\"FT4\"]',1),('JT65','[\"JT65A\"]',1),('DIGITALVOICE','[\"C4FM\",\"DSTAR\"]',1),('PSK','[\"PSK31\"]',1)"));
    QVERIFY(query.exec("CREATE INDEX time_idx ON contacts(start_time)"));
    QVERIFY(query.exec("CREATE TABLE bands(name TEXT, start_freq REAL, end_freq REAL, sat_designator TEXT)"));
    QVERIFY(query.exec("INSERT INTO bands VALUES('20m',14,14.35,''),('40m',7,7.2,'')"));
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name) VALUES(1,'2026-01-01 12:00:00','2026-01-01 12:01:00','OK1ABC/P',14.1,'20m',0,'','SSB','','')"));
}

void QSOValidationTest::cleanupTestCase()
{
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(QSqlDatabase::defaultConnection);
}

QSqlRecord QSOValidationTest::record(qint64 id) const
{
    QSqlQuery query(db);
    query.prepare("SELECT * FROM contacts WHERE id=?");
    query.addBindValue(id);
    query.exec();
    query.next();
    return query.record();
}

QVector<QSOValidationChange> QSOValidationTest::editRequests(const QList<qint64> &ids, const QString &field, const QVariant &value) const
{
    QVector<QSOValidationChange> requests;
    for ( qint64 id : ids )
    {
        QSOValidationChange change;
        change.before = change.after = record(id);
        change.fields << field;
        change.after.setValue(field, value);
        requests.append(change);
    }
    return requests;
}

QSOValidationChange QSOValidationTest::deletionRequest(qint64 id, qint64 keeper) const
{
    QSOValidationChange change;
    change.before = record(id);
    change.after = record(keeper);
    change.duplicateOf = keeper;
    return change;
}

void QSOValidationTest::rulesAndPreferences()
{
    QCOMPARE(QSOValidationEngine::rules().size(), 11);
    QVERIFY(QSOValidationEngine::enabledRules().contains("satellite_consistency"));
    QVERIFY(QSOValidationEngine::enabledRules().contains("invalid_gridsquare"));
    QVERIFY(QSOValidationEngine::enabledRules().contains("missing_station_callsign"));
    QVERIFY(QSOValidationEngine::enabledRules().contains("invalid_mode_submode"));
    for ( const QSOValidationRuleInfo &rule : QSOValidationEngine::rules() )
        QCOMPARE(rule.checkInDetail, rule.id != "xml_invalid_characters" && rule.id != "invalid_enum_values"
                                     && rule.id != "unknown_reference" && rule.id != "invalid_secondary_subdivision");
    QVERIFY(QSOValidationEngine::enabledRules().contains("possible_duplicate"));
    QVERIFY(QSOValidationEngine::setRuleEnabled("possible_duplicate", false));
    QVERIFY(!QSOValidationEngine::enabledRules().contains("possible_duplicate"));
    QVERIFY(QSOValidationEngine::setRuleEnabled("possible_duplicate", true));
}

void QSOValidationTest::ruleMetadataSchema()
{
    const QSqlRecord schema = db.record("contacts");
    const QList<QSOValidationField> original = QSOValidationEngine::editableFields("xml_invalid_characters", schema);
    QSqlRecord protectedSchema = schema;
    QSqlField comment = schema.field("comment");
    comment.setReadOnly(true);
    protectedSchema.replace(schema.indexOf("comment"), comment);
    const QList<QSOValidationField> protectedFields = QSOValidationEngine::editableFields("xml_invalid_characters", protectedSchema);
    QCOMPARE(protectedFields.size(), original.size() - 1);
    for ( const QSOValidationField &field : protectedFields )
        QVERIFY(field.column != LogbookModel::COLUMN_COMMENT);
    QCOMPARE(QSOValidationEngine::editableFields("xml_invalid_characters", schema).size(), original.size());
    QVERIFY(QSOValidationEngine::editableFields("not_a_rule", schema).isEmpty());
}

void QSOValidationTest::ruleMetadataTranslations()
{
    const QString original = QSOValidationEngine::rules().first().name;
    RuleMetadataTranslator translator;
    const bool installed = QCoreApplication::installTranslator(&translator);
    const QString translated = QSOValidationEngine::rules().first().name;
    QCoreApplication::removeTranslator(&translator);
    QVERIFY(installed);
    QCOMPARE(translated, QString("Translated time order"));
    QCOMPARE(QSOValidationEngine::rules().first().name, original);
}

void QSOValidationTest::enumValues()
{
    QVERIFY(!QSOFieldEnums::choices(QSOFieldEnums::QSL_SENT).value("Y").isEmpty());
    QVERIFY(QSOFieldEnums::choices(QSOFieldEnums::QSO_COMPLETE, true).contains("Nil"));
    QVERIFY(!QSOFieldEnums::choices(QSOFieldEnums::QSL_RCVD).contains("V"));
    QVERIFY(QSOFieldEnums::choices(QSOFieldEnums::QSL_RCVD, false, true).contains("V"));
    QCOMPARE(QSOFieldEnums::choices(QSOFieldEnums::PROP_MODE).value("SAT"), QCoreApplication::translate("Data", "Satellite"));
    QVERIFY(QSOValidationEngine::enabledRules().contains("invalid_enum_values"));
    QSqlRecord qso = record();
    qso.setValue("qsl_sent", "Y");
    qso.setValue("qsl_rcvd", "v");
    qso.setValue("qsl_sent_via", "M");
    qso.setValue("qso_complete", "Nil");
    qso.setValue("force_init", "n");
    qso.setValue("mode", "NOT_A_MODE"); // The existing mode rule owns this field.
    const QSOValidationResult valid = QSOValidationEngine::validateQSO(qso, db, {"invalid_enum_values"});
    QVERIFY2(valid.error.isEmpty(), qPrintable(valid.error));
    QVERIFY(valid.items.isEmpty());

    qso.setValue("qsl_sent", "YES");
    qso.setValue("qsl_rcvd", "WRONG");
    qso.setValue("force_init", "MAYBE");
    const QSOValidationResult invalid = QSOValidationEngine::validateQSO(qso, db, {"invalid_enum_values"});
    QVERIFY2(invalid.error.isEmpty(), qPrintable(invalid.error));
    QCOMPARE(invalid.items.size(), 1);
    QCOMPARE(invalid.items.first().findings.size(), 1);
    const QSOValidationFinding &finding = invalid.items.first().findings.first();
    QCOMPARE(finding.severity, QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
    QVERIFY(finding.fields.contains("qsl_sent"));
    QVERIFY(finding.fields.contains("qsl_rcvd"));
    QVERIFY(finding.fields.contains("force_init"));
    const QList<QSOValidationField> satelliteFields = QSOValidationEngine::editableFields("satellite_consistency", db.record("contacts"));
    QCOMPARE(satelliteFields.first().type, QSOValidationField::ENUM);
    QCOMPARE(satelliteFields.first().enumeration->domain, QSOFieldEnums::PROP_MODE);
    QCOMPARE(invalid.items.first().record.value("qsl_sent").toString(), QString("YES"));
}

void QSOValidationTest::referenceValues()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO pota_directory VALUES('US-1234',0),('CA-0001',1)"));
    QSqlRecord qso = record();
    qso.setValue("pota_ref", "us-1234@US-WY, CA-0001@CA-AB");
    const QSOValidationResult known = QSOValidationEngine::validateQSO(qso, db, {"unknown_reference"});
    QVERIFY2(known.error.isEmpty(), qPrintable(known.error));
    QVERIFY(known.items.isEmpty());
    QVERIFY(!known.notices.isEmpty()); // Other catalogs are empty; no per-QSO false positives.
    qso.setValue("my_pota_ref", "US-9999, CA-0001");
    QVERIFY(query.exec("INSERT INTO sota_summits(summit_code) VALUES('OK/ST-001')"));
    qso.setValue("sota_ref", "OK/ST-001@US-WY"); // Location qualifiers belong to POTA only.
    const QSOValidationResult unknown = QSOValidationEngine::validateQSO(qso, db, {"unknown_reference"});
    QCOMPARE(unknown.items.size(), 1);
    QCOMPARE(unknown.items.first().findings.first().severity, QSOValidationRuleInfo::QLOG_SEVERITY_WARNING);
    QCOMPARE(unknown.items.first().findings.first().fields, (QStringList{"my_pota_ref", "sota_ref"}));
    QVERIFY(unknown.items.first().findings.first().message.contains("US-9999"));
    QCOMPARE(qso.value("my_pota_ref").toString(), QString("US-9999, CA-0001"));
    QVERIFY(query.exec("DELETE FROM pota_directory"));
    QVERIFY(query.exec("DELETE FROM sota_summits"));
    QVERIFY(query.exec("ALTER TABLE pota_directory RENAME TO saved_pota"));
    QVERIFY(!QSOValidationEngine::validateQSO(qso, db, {"unknown_reference"}).error.isEmpty());
    QVERIFY(query.exec("ALTER TABLE saved_pota RENAME TO pota_directory"));
}

void QSOValidationTest::secondarySubdivisions_data()
{
    QTest::addColumn<int>("dxcc");
    QTest::addColumn<QString>("state");
    QTest::addColumn<QString>("county");
    QTest::addColumn<QStringList>("affectedFields");
    QTest::newRow("empty-county") << 291 << QString("NV") << QString(" ") << QStringList();
    QTest::newRow("known") << 291 << QString("NV") << QString("NV,Clark") << QStringList();
    QTest::newRow("case-whitespace") << 291 << QString(" nv ") << QString(" nv,clark ") << QStringList();
    QTest::newRow("empty-state") << 291 << QString() << QString("NV,Clark") << QStringList();
    QTest::newRow("unknown") << 291 << QString("NV") << QString("Clark") << QStringList{"cnty"};
    QTest::newRow("other-entity-code") << 291 << QString() << QString("01001") << QStringList{"cnty"};
    QTest::newRow("unlisted-entity") << 503 << QString() << QString("Praha") << QStringList();
    QTest::newRow("state-mismatch") << 291 << QString("CT") << QString("NV,Clark") << QStringList{"cnty", "state"};
    QTest::newRow("japan-prefix") << 339 << QString("01") << QString("01001") << QStringList();
    QTest::newRow("japan-mismatch") << 339 << QString("02") << QString("01001") << QStringList{"cnty", "state"};
    QTest::newRow("no-primary") << 281 << QString("NA") << QString("31001") << QStringList();
}

void QSOValidationTest::secondarySubdivisions()
{
    QFETCH(int, dxcc);
    QFETCH(QString, state);
    QFETCH(QString, county);
    QFETCH(QStringList, affectedFields);
    QSqlRecord qso = record();
    qso.setValue("dxcc", dxcc);
    qso.setValue("state", state);
    qso.setValue("cnty", county);
    const QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db, {"invalid_secondary_subdivision"});
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.items.size(), affectedFields.isEmpty() ? 0 : 1);
    if ( affectedFields.isEmpty() )
        return;
    const QSOValidationFinding &finding = result.items.first().findings.first();
    QCOMPARE(finding.severity, QSOValidationRuleInfo::QLOG_SEVERITY_WARNING);
    QCOMPARE(finding.fields, affectedFields);
    QCOMPARE(result.items.first().record.value("dxcc").toInt(), dxcc);
}

void QSOValidationTest::sotaAltitudeRepair_data()
{
    QTest::addColumn<QString>("referenceField");
    QTest::addColumn<QString>("replacement");
    QTest::addColumn<QVariant>("altitude");
    QTest::newRow("contact") << QString("sota_ref") << QString(" ok/st-001 ") << QVariant(1350);
    QTest::newRow("station") << QString("my_sota_ref") << QString("OK/ST-001") << QVariant(1350);
    QTest::newRow("clear-contact") << QString("sota_ref") << QString() << QVariant();
    QTest::newRow("clear-station") << QString("my_sota_ref") << QString() << QVariant();
    QTest::newRow("unknown") << QString("sota_ref") << QString("OK/XX-999") << QVariant();
    QTest::newRow("unnamed") << QString("sota_ref") << QString("OK/ST-002") << QVariant();
    QTest::newRow("unchanged") << QString("sota_ref") << QString("BAD") << QVariant(1234);
}

void QSOValidationTest::sotaAltitudeRepair()
{
    QFETCH(QString, referenceField);
    QFETCH(QString, replacement);
    QFETCH(QVariant, altitude);
    const QString altitudeField = referenceField == "sota_ref" ? "altitude" : "my_altitude";
    const QString otherAltitude = referenceField == "sota_ref" ? "my_altitude" : "altitude";
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO sota_summits VALUES('OK/ST-001','Known summit',1350),('OK/ST-002','',900)"));
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,mode,sota_ref,my_sota_ref,altitude,my_altitude) "
                       "SELECT 9920,start_time,end_time,'OK8SOTA',freq,band,mode,'BAD','BAD',1234,4567 FROM contacts WHERE id=1"));
    const QSqlRecord before = record(9920);
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges(editRequests({9920}, referenceField, replacement));
    QTRY_COMPARE(prepared.size(), 1);
    QCOMPARE(failed.size(), 0);
    if ( replacement == "BAD" )
        QVERIFY(engine.preview().changes.isEmpty());
    else
    {
        QCOMPARE(engine.preview().changes.size(), 1);
        QSOValidationChange change = engine.preview().changes.first();
        QCOMPARE(change.fields, (QStringList{referenceField, altitudeField}));
        QCOMPARE(change.after.value(altitudeField).isNull(), altitude.isNull());
        QCOMPARE(change.after.value(altitudeField).toDouble(), altitude.toDouble());
        QCOMPARE(record(9920).value(altitudeField), before.value(altitudeField));
        // Retried batch drafts contain derived fields; only the reference determines the altitude.
        change.after.setValue(altitudeField, -999);
        engine.discardPreview();
        prepared.clear();
        engine.prepareChanges({change});
        QTRY_COMPARE(prepared.size(), 1);
        QCOMPARE(failed.size(), 0);
        QCOMPARE(engine.preview().changes.first().after.value(altitudeField).isNull(), altitude.isNull());
        QCOMPARE(engine.preview().changes.first().after.value(altitudeField).toDouble(), altitude.toDouble());
        QSignalSpy saved(&engine, &QSOValidationEngine::applyFinished);
        engine.applyChanges();
        QTRY_COMPARE(saved.size(), 1);
        QCOMPARE(saved.first().first().toInt(), 1);
    }
    const QSqlRecord after = record(9920);
    QCOMPARE(after.value(referenceField).toString(), replacement.trimmed().toUpper());
    QCOMPARE(after.value(altitudeField).isNull(), altitude.isNull());
    QCOMPARE(after.value(altitudeField).toDouble(), altitude.toDouble());
    QCOMPARE(after.value(otherAltitude), before.value(otherAltitude));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9920"));
    QVERIFY(query.exec("DELETE FROM sota_summits"));
}

void QSOValidationTest::sotaAltitudeLookupFailure()
{
    QSOValidationTask task;
    task.path = db.databaseName();
    task.operation = QSOValidationTask::REQUEST_PREVIEW;
    task.requested = editRequests({1}, "sota_ref", "OK/ST-001");
    QSqlQuery query(db);
    QVERIFY(query.exec("ALTER TABLE sota_summits RENAME TO saved_sota"));
    task.run();
    QVERIFY(query.exec("ALTER TABLE saved_sota RENAME TO sota_summits"));
    QVERIFY(!task.result.error.isEmpty());
    QVERIFY(task.preview.changes.isEmpty());
    QVERIFY(record().value("sota_ref").isNull());
}

void QSOValidationTest::enumRepair()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("UPDATE contacts SET qsl_sent='BAD', qsl_sdate='2026-01-01' WHERE id=1"));
    QSOValidationTask task;
    task.path = db.databaseName();
    task.operation = QSOValidationTask::REQUEST_PREVIEW;
    task.enabled = QStringList{"invalid_enum_values"};
    task.requested = editRequests({1}, "qsl_sent", "YES");
    task.run();
    QVERIFY(!task.result.error.isEmpty());
    task.result = QSOValidationResult();
    task.requested = editRequests({1}, "qsl_sent", "N");
    task.run();
    QVERIFY(!task.result.error.isEmpty()); // The existing date must be reviewed explicitly.
    task.result = QSOValidationResult();
    task.preview = QSOValidationPreview();
    task.requested[0].after.setNull("qsl_sdate");
    task.requested[0].fields.append("qsl_sdate");
    task.run();
    QVERIFY2(task.result.error.isEmpty(), qPrintable(task.result.error));
    QCOMPARE(task.preview.changes.size(), 1);
    QVERIFY(task.preview.changes.first().after.isNull("qsl_sdate"));
    QCOMPARE(task.preview.changes.first().after.value("qsl_sent").toString(), QString("N"));

    QVERIFY(query.exec("PRAGMA foreign_keys=ON"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(task.requested);
    QTRY_VERIFY(!prepared.isEmpty());
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_VERIFY(!applied.isEmpty());
    QCOMPARE(applied.first().first().toInt(), 1);
    QCOMPARE(record().value("qsl_sent").toString(), QString("N"));
    QVERIFY(record().isNull("qsl_sdate"));
    QVERIFY(query.exec("PRAGMA foreign_keys=OFF"));
}

void QSOValidationTest::auxiliaryEnumRepair()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts_autovalue VALUES(1,'BAD','2026-01-01')"));
    QSOValidationTask scan;
    scan.path = db.databaseName();
    scan.enabled = QStringList{"invalid_enum_values"};
    scan.run();
    QVERIFY2(scan.result.error.isEmpty(), qPrintable(scan.result.error));
    QCOMPARE(scan.result.items.size(), 1);
    QSOValidationChange request;
    request.before = request.after = scan.result.items.first().record;
    request.fields = QStringList{"wavelog_qso_upload_status"};
    request.after.setValue("wavelog_qso_upload_status", "M");
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({request});
    QTRY_VERIFY(!prepared.isEmpty());
    QCOMPARE(engine.preview().changes.size(), 1);
    // An auxiliary edit outside QLog between preview and apply must not be overwritten.
    QVERIFY(query.exec("UPDATE contacts_autovalue SET wavelog_qso_upload_date='2026-02-02' WHERE contactid=1"));
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_VERIFY(!applied.isEmpty());
    QCOMPARE(applied.first().first().toInt(), 0);
    engine.discardPreview();
    scan.run();
    request.before = scan.result.items.first().record;
    request.before.append(record().field(LogbookModel::COLUMN_QSL_SENT));
    request.after = request.before;
    request.after.setValue("wavelog_qso_upload_status", "M");
    request.after.setValue("qsl_sent", "Y");
    request.fields.append("qsl_sent");
    prepared.clear();
    engine.prepareChanges({request});
    QTRY_VERIFY(!prepared.isEmpty());
    QVERIFY(query.exec("CREATE TEMP TRIGGER fail_aux BEFORE UPDATE ON contacts_autovalue BEGIN SELECT RAISE(ABORT,'write failure'); END"));
    applied.clear();
    engine.applyChanges();
    QTRY_VERIFY(!applied.isEmpty());
    QCOMPARE(applied.first().first().toInt(), 0);
    QCOMPARE(record().value("qsl_sent").toString(), QString("N"));
    QVERIFY(query.exec("DROP TRIGGER fail_aux"));
    applied.clear();
    engine.applyChanges();
    QTRY_VERIFY(!applied.isEmpty());
    QCOMPARE(applied.first().first().toInt(), 1);
    QVERIFY(query.exec("SELECT wavelog_qso_upload_status,wavelog_qso_upload_date FROM contacts_autovalue WHERE contactid=1"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("M"));
    QCOMPARE(query.value(1).toString(), QString("2026-02-02"));
    QSOValidationTask recheck;
    recheck.path = db.databaseName();
    recheck.operation = QSOValidationTask::RECHECK;
    recheck.enabled = scan.enabled;
    recheck.previous = scan.result;
    recheck.ids = QList<qint64>{1};
    recheck.run();
    QVERIFY2(recheck.result.error.isEmpty(), qPrintable(recheck.result.error));
    QVERIFY(recheck.result.items.isEmpty());
    QVERIFY(query.exec("DELETE FROM contacts_autovalue WHERE contactid=1"));
    QVERIFY(query.exec("UPDATE contacts SET qsl_sent='N' WHERE id=1"));
}

void QSOValidationTest::enumRepairWithUploadTrigger()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("UPDATE contacts SET qsl_sent='BAD', hrdlog_qso_upload_status='BAD', "
                       "clublog_qso_upload_status='BAD', clublog_qso_upload_date='2026-01-01' WHERE id=1"));
    // Match the maintenance trigger: data edits retain OLD statuses or mark uploaded data modified.
    // Status-only updates do not fire it. A single mixed UPDATE loses the explicit corrections.
    QVERIFY(query.exec("CREATE TRIGGER maintain_upload_status AFTER UPDATE OF qsl_sent ON contacts "
                       "WHEN old.qsl_sent IS NOT new.qsl_sent BEGIN UPDATE contacts SET "
                       "hrdlog_qso_upload_status=CASE WHEN old.hrdlog_qso_upload_status='Y' THEN 'M' ELSE old.hrdlog_qso_upload_status END, "
                       "clublog_qso_upload_status=CASE WHEN old.clublog_qso_upload_status='Y' THEN 'M' ELSE old.clublog_qso_upload_status END "
                       "WHERE id=new.id; END"));
    QVERIFY(query.exec("PRAGMA foreign_keys=ON"));
    QSOValidationChange request;
    request.before = request.after = record();
    request.fields = QStringList{"qsl_sent", "hrdlog_qso_upload_status", "clublog_qso_upload_status"};
    request.after.setValue("qsl_sent", "N");
    request.after.setValue("hrdlog_qso_upload_status", "N");
    request.after.setValue("clublog_qso_upload_status", "Y");
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({request});
    QTRY_COMPARE(prepared.size(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QVERIFY(query.exec("CREATE TEMP TRIGGER fail_ordinary BEFORE UPDATE OF qsl_sent ON contacts "
                       "BEGIN SELECT RAISE(ABORT,'write failure'); END"));
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(applied.size(), 1);
    QCOMPARE(applied.first().first().toInt(), 0);
    QCOMPARE(record().value("hrdlog_qso_upload_status").toString(), QString("BAD"));
    QCOMPARE(record().value("clublog_qso_upload_status").toString(), QString("BAD"));
    QVERIFY(query.exec("DROP TRIGGER fail_ordinary"));
    applied.clear();
    engine.applyChanges();
    QTRY_COMPARE(applied.size(), 1);
    QCOMPARE(applied.first().first().toInt(), 1);
    QCOMPARE(record().value("qsl_sent").toString(), QString("N"));
    QCOMPARE(record().value("hrdlog_qso_upload_status").toString(), QString("N"));
    QCOMPARE(record().value("clublog_qso_upload_status").toString(), QString("Y"));
    QCOMPARE(record().value("clublog_qso_upload_date").toString(), QString("2026-01-01"));
    QVERIFY(query.exec("DROP TRIGGER maintain_upload_status"));
    QVERIFY(query.exec("PRAGMA foreign_keys=OFF"));
    QVERIFY(query.exec("UPDATE contacts SET hrdlog_qso_upload_status=NULL, clublog_qso_upload_status=NULL, "
                       "clublog_qso_upload_date=NULL WHERE id=1"));
}

void QSOValidationTest::auxiliaryRepairPreservesDate()
{
    const QString callsign = record().value("callsign").toString();
    QSqlQuery query(db);
    QVERIFY(query.prepare("UPDATE contacts SET callsign=? WHERE id=1"));
    query.addBindValue(callsign + QChar(0x1c));
    QVERIFY(query.exec());
    QVERIFY(query.exec("INSERT INTO contacts_autovalue VALUES(1,'BAD','2026-01-01')"));
    // The real callsign trigger replaces the auxiliary row, clearing its old status/date.
    QVERIFY(query.exec("CREATE TEMP TRIGGER reset_callsign_metadata AFTER UPDATE OF callsign ON contacts "
                       "WHEN old.callsign IS NOT new.callsign BEGIN "
                       "INSERT OR REPLACE INTO contacts_autovalue(contactid) VALUES(new.id); END"));
    QVERIFY(query.exec(QSOValidationTask::selectRecords(true) + " WHERE contacts.id=1"));
    QVERIFY(query.next());
    QSOValidationChange request;
    request.before = request.after = query.record();
    query.finish();
    request.fields = QStringList{"callsign", "wavelog_qso_upload_status"};
    request.after.setValue("callsign", callsign);
    request.after.setValue("wavelog_qso_upload_status", "N");
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({request});
    QTRY_COMPARE(prepared.size(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(applied.size(), 1);
    QCOMPARE(applied.first().first().toInt(), 1);
    QVERIFY(query.exec("SELECT wavelog_qso_upload_status,wavelog_qso_upload_date FROM contacts_autovalue WHERE contactid=1"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("N"));
    QCOMPARE(query.value(1).toString(), QString("2026-01-01"));
    QVERIFY(query.exec("DROP TRIGGER reset_callsign_metadata"));
    QVERIFY(query.exec("DELETE FROM contacts_autovalue WHERE contactid=1"));
}

void QSOValidationTest::satelliteData_data()
{
    QTest::addColumn<QString>("propagation");
    QTest::addColumn<QString>("satellite");
    QTest::addColumn<QString>("satMode");
    QTest::addColumn<QStringList>("affectedFields");
    QTest::newRow("null") << QString() << QString() << QString() << QStringList();
    QTest::newRow("empty") << QString("") << QString("") << QString("") << QStringList();
    QTest::newRow("unspecified-propagation") << QString() << QString("RS-44") << QString("UV") << QStringList{"prop_mode", "sat_name", "sat_mode"};
    QTest::newRow("blank-propagation") << QString(" \t") << QString("RS-44") << QString("UV") << QStringList{"prop_mode", "sat_name", "sat_mode"};
    QTest::newRow("missing-propagation-name-only") << QString("") << QString("RS-44") << QString() << QStringList{"prop_mode", "sat_name", "sat_mode"};
    QTest::newRow("missing-propagation-mode-only") << QString("") << QString() << QString("Legacy mode-X") << QStringList{"prop_mode", "sat_name", "sat_mode"};
    QTest::newRow("missing-propagation-blank-details") << QString() << QString(" ") << QString("\t") << QStringList();
    QTest::newRow("satellite-without-details") << QString("SAT") << QString() << QString() << QStringList();
    QTest::newRow("satellite-name-only") << QString("SAT") << QString("RS-44") << QString() << QStringList();
    QTest::newRow("satellite-mode-only") << QString("SAT") << QString() << QString("UV") << QStringList();
    QTest::newRow("satellite-both") << QString("SAT") << QString("RS-44") << QString("UV") << QStringList();
    QTest::newRow("unknown-satellite-name") << QString("SAT") << QString("UNLISTED") << QString() << QStringList();
    QTest::newRow("satellite-unlisted-mode") << QString("SAT") << QString("RS-44") << QString("legacy mode-X") << QStringList();
    QTest::newRow("satellite-case-whitespace") << QString(" sat ") << QString("RS-44") << QString("UV") << QStringList();
    QTest::newRow("terrestrial") << QString("RPT") << QString() << QString() << QStringList();
    QTest::newRow("blank-satellite-details") << QString("EME") << QString(" \t") << QString(" ") << QStringList();
    QTest::newRow("eme-name") << QString("EME") << QString("RS-44") << QString() << QStringList{"prop_mode", "sat_name", "sat_mode"};
    QTest::newRow("rpt-mode") << QString("RPT") << QString() << QString("UV") << QStringList{"prop_mode", "sat_name", "sat_mode"};
    QTest::newRow("both-conflict") << QString("TR") << QString("RS-44") << QString("UV") << QStringList{"prop_mode", "sat_name", "sat_mode"};
    QTest::newRow("conflict-case-whitespace") << QString(" eme ") << QString(" RS-44 ") << QString() << QStringList{"prop_mode", "sat_name", "sat_mode"};
}

void QSOValidationTest::satelliteData()
{
    QFETCH(QString, propagation);
    QFETCH(QString, satellite);
    QFETCH(QString, satMode);
    QFETCH(QStringList, affectedFields);
    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT sat_mode,id,prop_mode,sat_name FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSqlRecord qso = query.record();
    qso.setValue("prop_mode", propagation);
    qso.setValue("sat_name", satellite);
    qso.setValue("sat_mode", satMode);
    const QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db, {"satellite_consistency"});
    QVERIFY(result.error.isEmpty());
    QCOMPARE(result.items.size(), affectedFields.isEmpty() ? 0 : 1);
    QCOMPARE(qso.value("prop_mode").toString(), propagation);
    QCOMPARE(qso.value("sat_name").toString(), satellite);
    QCOMPARE(qso.value("sat_mode").toString(), satMode);
    if ( affectedFields.isEmpty() )
        return;
    const QSOValidationItem &item = result.items.first();
    QCOMPARE(item.findings.size(), 1);
    QCOMPARE(item.findings.first().severity, QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
    QCOMPARE(item.findings.first().fields, affectedFields);
    QVERIFY(!item.findings.first().message.isEmpty());
    for ( const QString &field : affectedFields )
        QCOMPARE(item.record.value(field), qso.value(field));
}

void QSOValidationTest::satelliteRepair_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("value");
    QTest::addColumn<QString>("originalPropagation");
    QTest::newRow("propagation") << QString("prop_mode") << QString("SAT") << QString("EME");
    QTest::newRow("clear-name") << QString("sat_name") << QString() << QString("EME");
    QTest::newRow("clear-mode") << QString("sat_mode") << QString() << QString("EME");
    QTest::newRow("missing-propagation") << QString("prop_mode") << QString("SAT") << QString();
}

void QSOValidationTest::satelliteRepair()
{
    QFETCH(QString, field);
    QFETCH(QString, value);
    QFETCH(QString, originalPropagation);
    QSqlQuery query(db);
    QVERIFY(query.prepare("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,mode,prop_mode,sat_name,sat_mode) "
                          "SELECT 9804,start_time,end_time,'SATTEST',freq,band,mode,?,?,? FROM contacts WHERE id=1"));
    query.addBindValue(originalPropagation);
    query.addBindValue(field == "sat_mode" ? QString() : QString("RS-44"));
    query.addBindValue(field == "sat_name" ? QString() : QString("  legacy mode-X  "));
    QVERIFY(query.exec());
    const QSqlRecord before = record(9804);
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QVERIFY2(engine.results().error.isEmpty(), qPrintable(engine.results().error));
    QCOMPARE(engine.results().items.size(), 1);
    QCOMPARE(engine.results().items.first().findings.size(), 1);
    QCOMPARE(engine.results().items.first().findings.first().ruleId, QString("satellite_consistency"));
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({9804}, field, value));
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QSignalSpy saved(&engine, &QSOValidationEngine::changesApplied);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(saved.count(), 1);
    QCOMPARE(record(9804).value(field).toString(), value);
    for ( const QString &name : {QString("prop_mode"), QString("sat_name"), QString("sat_mode")} )
        if ( name != field )
            QCOMPARE(record(9804).value(name), before.value(name));
    const QVector<QSOValidationChange> committed = qvariant_cast<QVector<QSOValidationChange>>(saved.first().first());
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(updated.count(), 1);
    QVERIFY(engine.results().items.isEmpty());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9804"));
}

void QSOValidationTest::satelliteManualRepair()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode,prop_mode,sat_name,sat_mode) "
                       "SELECT 9806,start_time,'SATTEST',freq,band,mode,'EME','RS-44','Legacy mode-X' FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QCOMPARE(engine.results().items.size(), 1);
    for ( const QString &field : {QString("sat_name"), QString("sat_mode")} )
    {
        QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
        engine.prepareChanges(editRequests({9806}, field, QString()));
        QTRY_COMPARE(prepared.count(), 1);
        QCOMPARE(engine.preview().changes.size(), 1);
        QCOMPARE(engine.preview().changes.first().fields, QStringList{field});
        QSignalSpy saved(&engine, &QSOValidationEngine::changesApplied);
        QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
        engine.applyChanges();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(saved.count(), 1);
        const QVector<QSOValidationChange> committed = qvariant_cast<QVector<QSOValidationChange>>(saved.first().first());
        QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
        engine.recheckQSOs(committed);
        QTRY_COMPARE(updated.count(), 1);
        QCOMPARE(record(9806).value("prop_mode").toString(), QString("EME"));
        QCOMPARE(engine.results().items.size(), field == "sat_name" ? 1 : 0);
        if ( field == "sat_name" )
            QCOMPARE(record(9806).value("sat_mode").toString(), QString("Legacy mode-X"));
    }
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9806"));
}

void QSOValidationTest::satelliteFieldNormalization_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("value");
    QTest::addColumn<QString>("expected");
    QTest::newRow("propagation") << QString("prop_mode") << QString(" sat ") << QString("SAT");
    QTest::newRow("satellite-mode-text") << QString("sat_mode") << QString(" uv ") << QString(" uv ");
    QTest::newRow("satellite-mode-unlisted") << QString("sat_mode") << QString("legacy mode-X ") << QString("legacy mode-X ");
}

void QSOValidationTest::satelliteFieldNormalization()
{
    QFETCH(QString, field);
    QFETCH(QString, value);
    QFETCH(QString, expected);
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode,prop_mode,sat_name) "
                       "SELECT 9805,start_time,'SATTEST',freq,band,mode,'EME','RS-44' FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({9805}, field, value));
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().after.value(field).toString(), expected);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(record(9805).value(field).toString(), expected);
    if ( field == "prop_mode" )
    {
        QVERIFY(query.exec("SELECT UPPER(prop_mode)='SAT' FROM contacts WHERE id=9805"));
        QVERIFY(query.next());
        QVERIFY(query.value(0).toBool());
    }
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9805"));
}

void QSOValidationTest::stationCallsign_data()
{
    QTest::addColumn<QString>("station");
    QTest::addColumn<QString>("operatorCall");
    QTest::addColumn<QStringList>("affectedFields");
    QTest::newRow("null") << QString() << QString() << QStringList{"station_callsign", "operator"};
    QTest::newRow("empty") << QString("") << QString("") << QStringList{"station_callsign", "operator"};
    QTest::newRow("whitespace") << QString(" \t") << QString("\r\n ") << QStringList{"station_callsign", "operator"};
    QTest::newRow("station-only") << QString("OK1ABC/P") << QString() << QStringList();
    QTest::newRow("operator-only") << QString() << QString("OK1ABC") << QStringList();
    QTest::newRow("both-same") << QString("OK1ABC") << QString("OK1ABC") << QStringList();
    QTest::newRow("guest-operator") << QString("OL1HQ") << QString("OK1ABC") << QStringList();
    QTest::newRow("blank-station") << QString(" \t") << QString("ok1abc") << QStringList();
    QTest::newRow("blank-operator") << QString("OK1ABC") << QString(" \t") << QStringList();
    QTest::newRow("portable-prefix") << QString("DL/OK1ABC/P") << QString("ok1xyz") << QStringList();
    QTest::newRow("invalid-station") << QString("UNKNOWN") << QString("OK1ABC") << QStringList{"station_callsign"};
    QTest::newRow("invalid-operator") << QString("OK1ABC") << QString("UNKNOWN") << QStringList{"operator"};
    QTest::newRow("invalid-fallback") << QString() << QString("UNKNOWN") << QStringList{"operator"};
    QTest::newRow("both-invalid") << QString("UNKNOWN") << QString("???") << QStringList{"station_callsign", "operator"};
    QTest::newRow("trailing-junk") << QString("OK1ABC!") << QString() << QStringList{"station_callsign"};
    QTest::newRow("trailing-newline") << QString() << QString("OK1ABC\n") << QStringList{"operator"};
    QTest::newRow("surrounding-spaces") << QString(" OK1ABC ") << QString() << QStringList{"station_callsign"};
}

void QSOValidationTest::stationCallsign()
{
    QFETCH(QString, station);
    QFETCH(QString, operatorCall);
    QFETCH(QStringList, affectedFields);
    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT operator,id,station_callsign FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSqlRecord qso = query.record();
    qso.setValue("station_callsign", station);
    qso.setValue("operator", operatorCall);
    const QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db, {"missing_station_callsign"});
    QVERIFY(result.error.isEmpty());
    QCOMPARE(result.items.size(), affectedFields.isEmpty() ? 0 : 1);
    QCOMPARE(qso.value("station_callsign").toString(), station);
    QCOMPARE(qso.value("operator").toString(), operatorCall);
    if ( !affectedFields.isEmpty() )
    {
        const QSOValidationItem &item = result.items.first();
        QCOMPARE(item.findings.size(), 1);
        QCOMPARE(item.findings.first().fields, affectedFields);
        QCOMPARE(item.findings.first().severity, QSOValidationRuleInfo::QLOG_SEVERITY_WARNING);
        QVERIFY(!item.findings.first().message.isEmpty());
    }
}

void QSOValidationTest::stationCallsignRepair_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("original");
    QTest::newRow("station-missing") << QString("station_callsign") << QString();
    QTest::newRow("operator-missing") << QString("operator") << QString();
    QTest::newRow("station-invalid") << QString("station_callsign") << QString("UNKNOWN");
    QTest::newRow("operator-invalid") << QString("operator") << QString("OK1ABC!");
}

void QSOValidationTest::stationCallsignRepair()
{
    QFETCH(QString, field);
    QFETCH(QString, original);
    QSqlQuery query(db);
    QVERIFY(query.prepare("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,mode,station_callsign,operator) "
                          "SELECT 9801,start_time,end_time,'STATIONTEST',freq,band,mode,?,? FROM contacts WHERE id=1"));
    query.addBindValue(field == "station_callsign" ? original : QString());
    query.addBindValue(field == "operator" ? original : QString());
    QVERIFY(query.exec());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QVERIFY2(engine.results().error.isEmpty(), qPrintable(engine.results().error));
    QCOMPARE(engine.results().items.size(), 1);
    QCOMPARE(engine.results().items.first().record.value("id").toInt(), 9801);
    QCOMPARE(engine.results().items.first().findings.first().ruleId, QString("missing_station_callsign"));
    QCOMPARE(engine.results().items.first().record.value("my_dxcc").toInt(), 503);
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({9801}, field, " ok1abc/p "));
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().after.value(field).toString(), QString("OK1ABC/P"));
    QCOMPARE(record(9801).value(field).toString(), original);
    QSignalSpy saved(&engine, &QSOValidationEngine::changesApplied);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(saved.count(), 1);
    QCOMPARE(record(9801).value(field).toString(), QString("OK1ABC/P"));
    const QVector<QSOValidationChange> committed = qvariant_cast<QVector<QSOValidationChange>>(saved.first().first());
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(updated.count(), 1);
    QVERIFY(engine.results().items.isEmpty());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9801"));
}

void QSOValidationTest::stationIdentityData()
{
    QCOMPARE(Data::stationCallsign(" ol1hq ", "OK1ABC"), QString("OL1HQ"));
    QCOMPARE(Data::stationCallsign(" \t", " ok1abc/p "), QString("OK1ABC/P"));
    QVERIFY(Data::stationCallsign(QString(), QString()).isEmpty());
    DxccEntity entity{};
    entity.dxcc = 230;
    entity.country = QString::fromUtf8("Německo");
    entity.cqz = 14;
    entity.ituz = 28;
    const QVariantMap fields = Data::stationFields(entity);
    QCOMPARE(fields.value("my_dxcc").toInt(), 230);
    QCOMPARE(fields.value("my_cq_zone").toInt(), 14);
    QCOMPARE(fields.value("my_itu_zone").toInt(), 28);
    QCOMPARE(fields.value("my_country").toString(), QString("Nemecko"));
    QCOMPARE(fields.value("my_country_intl").toString(), entity.country);
    for ( const QVariant &value : Data::stationFields(DxccEntity()) )
        QVERIFY(value.isNull());
}

void QSOValidationTest::stationDataRepair()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,mode) "
                       "SELECT 9803,start_time,end_time,'DATATEST',freq,band,mode FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSOValidationChange change = editRequests({9803}, "station_callsign", "DL/OK1ABC").first();
    change.fields << "my_dxcc" << "my_cq_zone" << "my_itu_zone";
    change.after.setValue("my_dxcc", 230);
    change.after.setValue("my_cq_zone", 16); // An explicit zone must survive saving.
    change.after.setValue("my_itu_zone", 29);
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({change});
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().after.value("my_country").toString(), QString("Germany"));
    QCOMPARE(engine.preview().changes.first().after.value("my_country_intl").toString(), QString("Germany"));
    QCOMPARE(record(9803).value("my_dxcc").toInt(), 503);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(record(9803).value("my_dxcc").toInt(), 230);
    QCOMPARE(record(9803).value("my_cq_zone").toInt(), 16);
    QCOMPARE(record(9803).value("my_itu_zone").toInt(), 29);
    QCOMPARE(record(9803).value("my_country").toString(), QString("Germany"));
    change = editRequests({9803}, "my_dxcc", 230).first();
    change.fields << "my_country" << "my_country_intl";
    change.after.setValue("my_country", "Wrong country");
    change.after.setValue("my_country_intl", "Wrong country");
    prepared.clear();
    engine.prepareChanges({change});
    QTRY_COMPARE(prepared.count(), 1);
    QVERIFY(engine.preview().changes.isEmpty());
    engine.discardPreview();
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges(editRequests({9803}, "my_cq_zone", 41));
    QTRY_COMPARE(failed.count(), 1);
    engine.prepareChanges(editRequests({9803}, "my_itu_zone", 91));
    QTRY_COMPARE(failed.count(), 2);
    engine.prepareChanges(editRequests({9803}, "my_dxcc", 999999));
    QTRY_COMPARE(failed.count(), 3);
    prepared.clear();
    engine.prepareChanges(editRequests({9803}, "my_dxcc", 0));
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().after.value("my_dxcc").toInt(), 0);
    QVERIFY(!engine.preview().changes.first().after.value("my_dxcc").isNull());
    QCOMPARE(engine.preview().changes.first().after.value("my_country").toString(), QString("None"));
    engine.discardPreview();
    prepared.clear();
    engine.prepareChanges(editRequests({9803}, "my_dxcc", QVariant()));
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QVERIFY(engine.preview().changes.first().after.value("my_country").isNull());
    QVERIFY(engine.preview().changes.first().after.value("my_country_intl").isNull());
    engine.discardPreview();
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9803"));
}

void QSOValidationTest::gridsquares_data()
{
    QTest::addColumn<QString>("grid");
    QTest::addColumn<QString>("myGrid");
    QTest::addColumn<QStringList>("affectedFields");
    QTest::newRow("null") << QString() << QString() << QStringList();
    QTest::newRow("empty") << QString("") << QString("") << QStringList();
    QTest::newRow("two-four") << QString("AA") << QString("RR99") << QStringList();
    QTest::newRow("six-eight") << QString("JN99AA") << QString("jo70xx99") << QStringList();
    QTest::newRow("dx-only") << QString("JN99AA00") << QString() << QStringList();
    QTest::newRow("own-only") << QString() << QString("JO70") << QStringList();
    QTest::newRow("bad-field") << QString("SS00AA") << QString("JO70AA") << QStringList{"gridsquare"};
    QTest::newRow("bad-subsquare") << QString("JN99AA") << QString("JN99YY") << QStringList{"my_gridsquare"};
    QTest::newRow("both-invalid") << QString("UNKNOWN") << QString("INVALID") << QStringList{"gridsquare", "my_gridsquare"};
    QTest::newRow("odd-length") << QString("JN9") << QString("JN99A") << QStringList{"gridsquare", "my_gridsquare"};
    QTest::newRow("ten-twelve") << QString("JN99AA00AA") << QString("JO70AA00AA00") << QStringList{"gridsquare", "my_gridsquare"};
    QTest::newRow("whitespace") << QString(" ") << QString("\t") << QStringList{"gridsquare", "my_gridsquare"};
    QTest::newRow("trailing-junk") << QString("JN99AA!") << QString("JO70AA\n") << QStringList{"gridsquare", "my_gridsquare"};
    QTest::newRow("surrounding-spaces") << QString(" JN99AA") << QString("JO70AA ") << QStringList{"gridsquare", "my_gridsquare"};
}

void QSOValidationTest::gridsquares()
{
    QFETCH(QString, grid);
    QFETCH(QString, myGrid);
    QFETCH(QStringList, affectedFields);
    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT my_gridsquare,id,gridsquare FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSqlRecord qso = query.record();
    qso.setValue("gridsquare", grid);
    qso.setValue("my_gridsquare", myGrid);
    const QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db, {"invalid_gridsquare"});
    QVERIFY(result.error.isEmpty());
    QCOMPARE(result.items.size(), affectedFields.isEmpty() ? 0 : 1);
    QCOMPARE(qso.value("gridsquare").toString(), grid);
    QCOMPARE(qso.value("my_gridsquare").toString(), myGrid);
    if ( !affectedFields.isEmpty() )
    {
        const QSOValidationItem &item = result.items.first();
        QCOMPARE(item.findings.size(), 1);
        QCOMPARE(item.findings.first().fields, affectedFields);
        QCOMPARE(item.findings.first().severity, QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
        QVERIFY(!item.findings.first().message.isEmpty());
    }
}

void QSOValidationTest::gridsquareRepair_data()
{
    QTest::addColumn<QStringList>("fields");
    QTest::addColumn<QString>("replacement");
    QTest::addColumn<int>("distance");
    QTest::newRow("dx") << QStringList{"gridsquare"} << QString(" cd01aa ") << 18189;
    QTest::newRow("own") << QStringList{"my_gridsquare"} << QString(" cd01aa ") << 18189;
    QTest::newRow("both") << QStringList{"gridsquare", "my_gridsquare"} << QString(" cd01aa ") << 0;
    QTest::newRow("clear-dx") << QStringList{"gridsquare"} << QString() << -1;
    QTest::newRow("clear-own") << QStringList{"my_gridsquare"} << QString() << -1;
}

void QSOValidationTest::gridsquareRepair()
{
    QFETCH(QStringList, fields);
    QFETCH(QString, replacement);
    QFETCH(int, distance);
    QSqlQuery query(db);
    QVERIFY(query.prepare("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,mode,gridsquare,my_gridsquare,distance) "
                          "SELECT 9802,start_time,end_time,'GRIDTEST',freq,band,mode,?,?,1234 FROM contacts WHERE id=1"));
    query.addBindValue(fields.contains("gridsquare") ? "JN99AA00AA" : "JO80AA");
    query.addBindValue(fields.contains("my_gridsquare") ? "JN99AA00AA" : "JO80AA");
    QVERIFY(query.exec());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QVERIFY2(engine.results().error.isEmpty(), qPrintable(engine.results().error));
    QCOMPARE(engine.results().items.size(), 1);
    QCOMPARE(engine.results().items.first().findings.first().fields, fields);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges(editRequests({9802}, fields.first(), "JN99AA00AA00"));
    QTRY_COMPARE(failed.count(), 1);
    QVERIFY(engine.preview().changes.isEmpty());
    QSOValidationChange change;
    change.before = change.after = record(9802);
    change.fields = fields;
    for ( const QString &field : fields )
        change.after.setValue(field, replacement);
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({change});
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(record(9802).value("distance").toDouble(), 1234.0);
    QSignalSpy saved(&engine, &QSOValidationEngine::changesApplied);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(saved.count(), 1);
    const QSqlRecord updated = record(9802);
    for ( const QString &field : fields )
        QCOMPARE(updated.value(field).toString(), replacement.trimmed().toUpper());
    if ( distance < 0 )
        QVERIFY(updated.value("distance").isNull());
    else
    {
        QVERIFY(!updated.value("distance").isNull());
        QCOMPARE(qRound(updated.value("distance").toDouble()), distance);
    }
    const QVector<QSOValidationChange> committed = qvariant_cast<QVector<QSOValidationChange>>(saved.first().first());
    QSignalSpy rechecked(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(rechecked.count(), 1);
    QVERIFY(engine.results().items.isEmpty());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9802"));
}

void QSOValidationTest::vuccGrids_data()
{
    QTest::addColumn<QString>("grids");
    QTest::addColumn<QString>("myGrids");
    QTest::addColumn<QStringList>("affectedFields");
    QTest::newRow("empty") << QString() << QString("") << QStringList();
    QTest::newRow("pairs") << QString("JO70,JN89") << QString("io83ug, io83uf") << QStringList();
    QTest::newRow("four") << QString("EM98,FM08,EM97,FM07") << QString() << QStringList();
    QTest::newRow("wrong-count") << QString("JO70") << QString("JO70,JO71,JO72") << QStringList{"vucc_grids", "my_vucc_grids"};
    QTest::newRow("invalid-locators") << QString("ZZ99,JO70") << QString("JO70AA00,JO70BB") << QStringList{"vucc_grids", "my_vucc_grids"};
    QTest::newRow("separators") << QString("JO70;JN89") << QString("JO70,JN89,") << QStringList{"vucc_grids", "my_vucc_grids"};
    QTest::newRow("trailing-newline") << QString("JO70,JN89\n") << QString(" ") << QStringList{"vucc_grids", "my_vucc_grids"};
}

void QSOValidationTest::vuccGrids()
{
    QFETCH(QString, grids);
    QFETCH(QString, myGrids);
    QFETCH(QStringList, affectedFields);
    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT my_vucc_grids,id,vucc_grids FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSqlRecord qso = query.record();
    qso.setValue("vucc_grids", grids);
    qso.setValue("my_vucc_grids", myGrids);
    const QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db, {"invalid_gridsquare"});
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.items.size(), affectedFields.isEmpty() ? 0 : 1);
    QCOMPARE(qso.value("vucc_grids").toString(), grids);
    QCOMPARE(qso.value("my_vucc_grids").toString(), myGrids);
    if ( affectedFields.isEmpty() )
        return;
    QCOMPARE(result.items.first().findings.size(), 1);
    QCOMPARE(result.items.first().findings.first().fields, affectedFields);
    QCOMPARE(result.items.first().findings.first().severity, QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
}

void QSOValidationTest::vuccRepair()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,mode,gridsquare,my_gridsquare,vucc_grids,my_vucc_grids,distance) "
                       "SELECT 9811,start_time,end_time,'OK8VUCC',freq,band,mode,'JO80AA','JO81AA','BAD','JO70,JO71,JO72',1234 FROM contacts WHERE id=1"));
    QSOValidationTask scan;
    scan.path = db.databaseName();
    scan.enabled = QStringList{"invalid_gridsquare"};
    scan.run();
    QVERIFY2(scan.result.error.isEmpty(), qPrintable(scan.result.error));
    QCOMPARE(scan.result.items.size(), 1);
    QSOValidationChange request;
    request.before = request.after = record(9811);
    request.fields = QStringList{"vucc_grids", "my_vucc_grids"};
    request.after.setValue("vucc_grids", "JO70,JO71,JO72");
    request.after.setValue("my_vucc_grids", QString());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges({request});
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(failed.first().first().toString().contains("VUCC"));
    QVERIFY(engine.preview().changes.isEmpty());
    request.after.setValue("vucc_grids", " jo70, jn89 ");
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({request});
    QTRY_COMPARE(prepared.size(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QSignalSpy saved(&engine, &QSOValidationEngine::changesApplied);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.first().first().toInt(), 1);
    const QSqlRecord updated = record(9811);
    QCOMPARE(updated.value("vucc_grids").toString(), QString("JO70, JN89"));
    QVERIFY(updated.isNull("my_vucc_grids"));
    QCOMPARE(updated.value("gridsquare").toString(), QString("JO80AA"));
    QCOMPARE(updated.value("my_gridsquare").toString(), QString("JO81AA"));
    QCOMPARE(updated.value("distance").toDouble(), 1234.0);
    QCOMPARE(saved.size(), 1);
    QSignalSpy rechecked(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(qvariant_cast<QVector<QSOValidationChange>>(saved.first().first()));
    QTRY_COMPARE(rechecked.size(), 1);
    QVERIFY(engine.results().items.isEmpty());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9811"));
}

void QSOValidationTest::invalidCharacters_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("invalid");
    QTest::newRow("empty") << QString() << false;
    QTest::newRow("literal-punctuation") << QString("A & B < C > D \"quoted\"") << false;
    QTest::newRow("whitespace") << QString(" \t\r\n ") << false;
    QTest::newRow("international") << QString::fromUtf8("Žluťoučký 東京") << false;
    QTest::newRow("nul") << QString("a") + QChar(0) + "b" << true;
    QTest::newRow("control") << QString("a") + QChar(0x1c) + "b" << true;
    QTest::newRow("vertical-tab") << QString(QChar(0x0b)) << true;
    QTest::newRow("form-feed") << QString(QChar(0x0c)) << true;
    QTest::newRow("c1-controls-are-legal") << QString(QChar(0x85)) << false;
    QTest::newRow("fffd") << QString(QChar(0xfffd)) << false;
    QTest::newRow("fffe") << QString(QChar(0xfffe)) << true;
    QTest::newRow("ffff") << QString(QChar(0xffff)) << true;
    QTest::newRow("valid-surrogates") << QString(QChar(0xd83d)) + QChar(0xde00) << false;
    QTest::newRow("isolated-high") << QString(QChar(0xd83d)) << true;
    QTest::newRow("isolated-low") << QString(QChar(0xde00)) << true;
    QTest::newRow("separated-surrogates") << QString(QChar(0xd83d)) + QChar(0x1c) + QChar(0xde00) << true;
}

void QSOValidationTest::invalidCharacters()
{
    QFETCH(QString, text);
    QFETCH(bool, invalid);
    QCOMPARE(XmlText::hasInvalidCharacters(text), invalid);
    QSqlRecord qso = record();
    qso.setValue("comment", text);
    const QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db, {"xml_invalid_characters"});
    QCOMPARE(result.items.size(), invalid ? 1 : 0);
    if ( invalid )
    {
        QCOMPARE(result.items.first().findings.size(), 1);
        QCOMPARE(result.items.first().findings.first().fields, QStringList{"comment"});
        QCOMPARE(result.items.first().findings.first().severity, QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
    }
    QCOMPARE(qso.value("comment").toString(), text);
}

void QSOValidationTest::invalidCharacterFieldsAreGrouped()
{
    QSqlRecord qso = record();
    qso.setValue("name_intl", QString::fromUtf8("Žan") + QChar(0x1c));
    qso.setValue("comment", QString("x") + QString(8, QChar(1)) + "y");
    qso.setValue("address_intl", QString("street") + QChar(0x1d));
    const QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db, {"xml_invalid_characters"});
    QCOMPARE(result.items.size(), 1);
    QCOMPARE(result.items.first().findings.size(), 1);
    const QStringList fields = result.items.first().findings.first().fields;
    QCOMPARE(fields.size(), 3);
    QVERIFY(fields.contains("name_intl"));
    QVERIFY(fields.contains("comment"));
    QVERIFY(fields.contains("address_intl"));
    QSOValidationModel model;
    model.setResults(result);
    QCOMPARE(model.rowCount(), 1);
    const QList<QSOValidationIssue> issues = model.issues(1);
    QCOMPARE(issues.size(), 1);
    QCOMPARE(issues.first().textProblems.size(), 3);
    int count = 0;
    for ( const QSOValidationTextProblem &problem : issues.first().textProblems )
        count += problem.characters.size();
    QCOMPARE(count, 10);
}

void QSOValidationTest::invalidCharacterPositionsAndSafeText()
{
    const QString original = QString(" ") + QChar(0xd83d) + QChar(0xde00) + "A" + QChar(0x1c)
        + "\r\n& <text> " + QChar(0xd800) + QChar(1) + QChar(0xdc00);
    const QVector<XmlText::InvalidCharacter> invalid = XmlText::invalidCharacters(original);
    QCOMPARE(invalid.size(), 4);
    QCOMPARE(invalid.first().code, ushort(0x1c));
    QCOMPARE(invalid.first().offset, QString::size_type(4));
    QCOMPARE(invalid.first().position, QString::size_type(4));
    const QString clean = XmlText::safeText(original);
    QCOMPARE(clean, QString(" ") + QChar(0xd83d) + QChar(0xde00) + "A\r\n& <text> ");
    QCOMPARE(XmlText::safeText(original, QChar(' ')), QString(" ") + QChar(0xd83d) + QChar(0xde00) + "A \r\n& <text>    ");
    QCOMPARE(XmlText::safeText(QString("First") + QChar(0x1c) + "Second", QChar(' ')), QString("First Second"));
    QVERIFY(XmlText::hasInvalidCharacters(original));
    QVERIFY(!XmlText::hasInvalidCharacters(clean));
    QVERIFY(!XmlText::hasInvalidCharacters(QString()));
    QVERIFY(XmlText::invalidCharacters(clean).isEmpty());
    QCOMPARE(XmlText::safeText(clean).constData(), clean.constData());
    const QString many(4096, QChar(0));
    QCOMPARE(XmlText::invalidCharacters(many).size(), 4096);
    QCOMPARE(XmlText::invalidCharacters(many).last().position, QString::size_type(4096));
    QCOMPARE(XmlText::safeText(many), QString(""));
    QCOMPARE(XmlText::safeText(many, QChar(' ')), QString(4096, QChar(' ')));
    const QString legal = QString(QChar(0xfdd0)) + QChar(0xdbff) + QChar(0xdfff);
    QVERIFY(XmlText::invalidCharacters(legal).isEmpty());
    QCOMPARE(XmlText::safeText(legal), legal);
}

void QSOValidationTest::invalidTextPresentation()
{
    const QString large = QString("a") + QChar(1);
    const QString original = large.repeated(20000);
    const QString preview = QSOValidationModel::displayInvalidText(original);
    QVERIFY(preview.size() <= 168);
    QVERIFY(preview.contains(QString::fromUtf8("⟦U+0001⟧")));
    QVERIFY(preview.endsWith(QChar(0x2026)));
    const QString emoji = (QString(QChar(0xd83d)) + QChar(0xde00)).repeated(1000);
    QVERIFY(XmlText::invalidCharacters(QSOValidationModel::displayInvalidText(emoji, 1001)).isEmpty());
    QCOMPARE(QSOValidationModel::displayInvalidText(QString("& <literal>")), QString("& <literal>"));
    QCOMPARE(QSOValidationModel::displayInvalidText(QString()), QString());
}

void QSOValidationTest::invalidCharacterBoundaries()
{
    for ( uint code = 0; code <= 0xffff; ++code )
    {
        const bool legal = code == 9 || code == 10 || code == 13
            || (code >= 0x20 && code <= 0xd7ff) || (code >= 0xe000 && code <= 0xfffd);
        const QString text{QChar(static_cast<ushort>(code))};
        QCOMPARE(XmlText::hasInvalidCharacters(text), !legal);
        QCOMPARE(XmlText::invalidCharacters(text).isEmpty(), legal);
        QCOMPARE(XmlText::safeText(text), legal ? text : QString(""));
        QCOMPARE(XmlText::safeText(text, QChar(' ')), legal ? text : QString(" "));
    }
}

void QSOValidationTest::invalidCharacterScanAndProjection()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,mode,band) VALUES(9401,'2026-03-03 12:00:00','OK4ABC','SSB','20m')"));
    const QString bad = QString("Name") + QChar(0) + "Tail" + QChar(0x1c);
    QVERIFY(query.prepare("UPDATE contacts SET name_intl=? WHERE id=9401"));
    query.addBindValue(bad);
    QVERIFY(query.exec());
    QSOValidationTask task;
    task.path = db.databaseName();
    task.enabled = QStringList{"xml_invalid_characters"};
    task.start();
    QVERIFY(task.wait(5000));
    QVERIFY2(task.result.error.isEmpty(), qPrintable(task.result.error));
    QCOMPARE(task.result.items.size(), 1);
    QCOMPARE(task.result.items.first().record.value("id").toLongLong(), qint64(9401));
    QCOMPARE(task.result.items.first().findings.first().fields, QStringList{"name_intl"});
    QVERIFY(query.exec("SELECT name_intl,id,comment FROM contacts WHERE id=9401"));
    QVERIFY(query.next());
    QSOValidationContext context;
    QSOInvalidCharactersRule rule(QSOInvalidCharactersRule::metadata(db.record("contacts")));
    rule.check(query.record(), context);
    QCOMPARE(context.result.items.size(), 1);
    QCOMPARE(context.result.items.first().findings.first().textProblems.first().characters.first().offset, QString::size_type(4));
    QCOMPARE(query.value("name_intl").toString(), bad);
    query.finish();
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9401"));
}

void QSOValidationTest::textRepairAndRecheck()
{
    QSqlQuery query(db);
    const QString original = QString(" \tName ") + QChar(0x1c) + "\r\n& <text>  ";
    const QString originalStart = QString("2026-03-03") + QChar(0x1c) + "12:00:00";
    QVERIFY(query.prepare("INSERT INTO contacts(id,start_time,callsign,band,mode,name_intl,comment,\"check\",qsl_sent) "
                          "VALUES(9402,?,'OK5ABC',?,'SSB',?,?,?,?)"));
    const QString originalBand = QString(" 20m") + QChar(0x1c) + " ";
    const QString originalStatus = QString("N") + QChar(0x1c);
    query.addBindValue(originalStart);
    query.addBindValue(originalBand);
    query.addBindValue(original);
    query.addBindValue(QString(QChar(1)));
    query.addBindValue(original);
    query.addBindValue(originalStatus);
    QVERIFY(query.exec());
    QVERIFY(query.exec("PRAGMA foreign_keys=ON"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QVERIFY2(engine.results().error.isEmpty(), qPrintable(engine.results().error));
    QSOValidationChange change;
    change.before = change.after = record(9402);
    change.after.setValue("start_time", XmlText::safeText(originalStart, QChar(' ')));
    change.after.setValue("name_intl", XmlText::safeText(original, QChar(' ')));
    change.after.setValue("comment", QString(" "));
    change.after.setValue("band", XmlText::safeText(originalBand, QChar(' ')));
    change.after.setValue("check", XmlText::safeText(original, QChar(' ')));
    change.after.setValue("qsl_sent", XmlText::safeText(originalStatus, QChar(' ')));
    change.fields = QStringList{"start_time", "name_intl", "comment", "band", "name_intl", "check", "qsl_sent"};
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({change});
    QTRY_COMPARE(preview.count(), 1);
    QCOMPARE(record(9402).value("name_intl").toString(), original);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().fields.count("name_intl"), 1);
    QCOMPARE(engine.preview().changes.first().after.value("name_intl").toString(), XmlText::safeText(original, QChar(' ')));
    QCOMPARE(engine.preview().changes.first().after.value("qsl_sent").toString(), QString("N"));
    QVERIFY(!engine.preview().changes.first().after.value("comment").isNull());
    QSignalSpy saved(&engine, &QSOValidationEngine::changesApplied);
    engine.applyChanges();
    QTRY_COMPARE(saved.count(), 1);
    const QDateTime storedStart = record(9402).value("start_time").toDateTime();
    QVERIFY(storedStart.timeSpec() != Qt::LocalTime);
    QCOMPARE(storedStart.toUTC(), QDateTime(QDate(2026, 3, 3), QTime(12, 0), QTimeZone::utc()));
    QCOMPARE(record(9402).value("name_intl").toString(), XmlText::safeText(original, QChar(' ')));
    QCOMPARE(record(9402).value("comment").toString(), QString(" "));
    QCOMPARE(record(9402).value("band").toString(), XmlText::safeText(originalBand, QChar(' ')));
    QCOMPARE(record(9402).value("check").toString(), XmlText::safeText(original, QChar(' ')));
    const QVector<QSOValidationChange> committed = qvariant_cast<QVector<QSOValidationChange>>(saved.first().first());
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(updated.count(), 1);
    QSOValidationModel model;
    model.setResults(engine.results());
    QVERIFY(!model.indexForId(9402).isValid());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9402"));
    QVERIFY(query.exec("PRAGMA foreign_keys=OFF"));
}

void QSOValidationTest::textRepairRejectsOtherChanges()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges(editRequests({1}, "name_intl", "An unrelated replacement"));
    QTRY_COMPARE(failed.count(), 1);
    QVERIFY(engine.preview().changes.isEmpty());
    engine.prepareChanges(editRequests({1}, "fields", ""));
    QTRY_COMPARE(failed.count(), 2);
    QVERIFY(engine.preview().changes.isEmpty());
}

void QSOValidationTest::manualTextEdits_data()
{
    QTest::addColumn<QString>("original");
    QTest::addColumn<QString>("proposed");
    QTest::addColumn<bool>("allowed");
    const QString bad = QString("Name") + QChar(0x1c);
    QTest::newRow("edited-after-cleanup") << bad << QString("  New Name & <text>  ") << true;
    QTest::newRow("empty-text") << bad << QString("") << true;
    QTest::newRow("line-breaks") << bad << QString("First\r\nSecond\t") << true;
    QTest::newRow("invalid-text") << bad << (QString("Other") + QChar(1)) << false;
    QTest::newRow("unaffected-field") << QString("Name") << QString("Other") << false;
}

void QSOValidationTest::manualTextEdits()
{
    QFETCH(QString, original);
    QFETCH(QString, proposed);
    QFETCH(bool, allowed);
    QSqlQuery query(db);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9404"));
    QVERIFY(query.prepare("INSERT INTO contacts(id,name_intl) VALUES(9404,?)"));
    query.addBindValue(original);
    QVERIFY(query.exec());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges(editRequests({9404}, "name_intl", proposed));
    QTRY_VERIFY(preview.count() + failed.count() == 1);
    QCOMPARE(failed.isEmpty(), allowed);
    QCOMPARE(record(9404).value("name_intl").toString(), original);
    if ( allowed )
    {
        QCOMPARE(engine.preview().changes.size(), 1);
        const QVariant value = engine.preview().changes.first().after.value("name_intl");
        QCOMPARE(value.toString(), proposed);
        QVERIFY(!value.isNull());
    }
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9404"));
}

void QSOValidationTest::textRepairDetectsConflict()
{
    QSqlQuery query(db);
    QVERIFY(query.prepare("INSERT INTO contacts(id,name_intl) VALUES(9403,?)"));
    query.addBindValue(QString("Text") + QChar(1));
    QVERIFY(query.exec());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({9403}, "name_intl", "Text"));
    QTRY_COMPARE(preview.count(), 1);
    QVERIFY(query.exec("UPDATE contacts SET name_intl='Changed elsewhere' WHERE id=9403"));
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(applied.count(), 1);
    QCOMPARE(applied.first().first().toInt(), 0);
    QCOMPARE(record(9403).value("name_intl").toString(), QString("Changed elsewhere"));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9403"));
}

void QSOValidationTest::compactFindingSnapshots()
{
    QSqlRecord original = record();
    original.setValue("name_intl", QString("Name") + QChar(1));
    QSOValidationContext context;
    QSOValidationFinding time;
    time.fields = QStringList{"end_time"};
    context.add(original, time);
    QVERIFY(context.result.items.first().record.count() < original.count());
    QSOValidationFinding text;
    text.fields = QStringList{"name_intl"};
    context.add(original, text);
    const QSqlRecord snapshot = context.result.items.first().record;
    QCOMPARE(snapshot.value("name_intl"), original.value("name_intl"));
    QCOMPARE(snapshot.value("end_time"), original.value("end_time"));
    QCOMPARE(snapshot.value("mode"), original.value("mode"));
    QVERIFY(!snapshot.contains("comment"));
    QCOMPARE(context.result.items.first().findings.size(), 2);
}

void QSOValidationTest::timeAndBand()
{
    QSqlRecord qso = record();
    auto result = QSOValidationEngine::validateQSO(qso, db);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(result.items.isEmpty());
    qso.setValue("end_time", "2026-01-01 11:59:59");
    qso.setValue("band", "40m");
    result = QSOValidationEngine::validateQSO(qso, db);
    QCOMPARE(result.items.size(), 1);
    QCOMPARE(result.items.first().findings.size(), 2);
    QVERIFY(QSOValidationEngine::validateQSO(qso, db, QStringList()).items.isEmpty());
    qso.setValue("end_time", QVariant());
    qso.setValue("band", "20m");
    qso.setValue("freq", 14.3500001);
    QVERIFY(QSOValidationEngine::validateQSO(qso, db).items.isEmpty());
    qso.setValue("freq", 14.350001);
    QVERIFY(!QSOValidationEngine::validateQSO(qso, db).items.isEmpty());
}

void QSOValidationTest::exactDuplicates()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name) SELECT 2,start_time,end_time,lower(callsign),freq,lower(band),freq_rx,band_rx,lower(mode),submode,NULL FROM contacts WHERE id=1"));
    auto result = QSOValidationEngine::validateQSO(record(), db);
    QCOMPARE(result.items.size(), 1);
    QCOMPARE(result.groups.size(), 1);
    QVERIFY(result.groups.first().contains(2));
    QSqlRecord qso = record();
    qso.setValue("start_time", "2026-01-01 12:00:01");
    QVERIFY(QSOValidationEngine::validateQSO(qso, db).items.isEmpty());
    qso = record();
    qso.setValue("sat_name", "QO-100");
    qso.setValue("prop_mode", "SAT");
    QVERIFY(QSOValidationEngine::validateQSO(qso, db).items.isEmpty());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=2"));
}

void QSOValidationTest::explicitRepairs()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({1}, "freq", 7.1));
    QTRY_COMPARE(preview.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().after.value("band").toString(), QString("20m"));
    QSignalSpy applied(&engine, &QSOValidationEngine::changesApplied);
    engine.applyChanges();
    QTRY_COMPARE(applied.count(), 1);
    QCOMPARE(record().value("freq").toDouble(), 7.1);
    QCOMPARE(record().value("band").toString(), QString("20m"));
    QSqlQuery query(db);
    QVERIFY(query.exec("UPDATE contacts SET freq=14.1 WHERE id=1"));
    engine.prepareChanges(editRequests({1}, "band", "40m"));
    QTRY_COMPARE(preview.count(), 3);
    QVERIFY(query.exec("UPDATE contacts SET end_time='2026-01-01 12:02:00' WHERE id=1"));
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.applyChanges();
    QTRY_VERIFY(!failed.isEmpty());
    QCOMPARE(record().value("band").toString(), QString("20m"));
}

void QSOValidationTest::asynchronousScan()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy finished(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(finished.count(), 1);
    QVERIFY(engine.results().error.isEmpty());
    QCOMPARE(engine.results().checked, qint64(1));
    QSqlQuery query(db);
    QVERIFY(query.exec("UPDATE contacts SET end_time='2026-01-01 12:03:00'"));
    QTRY_VERIFY(engine.isStale());
}

void QSOValidationTest::batchConflictAndGuiWrites()
{
    QSqlQuery query(db);
    QVERIFY(db.transaction());
    for ( int id = 1000; id < 1205; ++id )
        QVERIFY(query.exec(QString("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name) SELECT %1,start_time,end_time,callsign,freq,'40m',freq_rx,band_rx,mode,submode,sat_name FROM contacts WHERE id=1").arg(id)));
    QVERIFY(db.commit());
    QSOValidationEngine engine(db.databaseName());
    QList<qint64> ids;
    for ( int id = 1000; id < 1205; ++id )
        ids << id;
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests(ids, "band", "20m"));
    QTRY_COMPARE(preview.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 205);
    int batches = 0;
    connect(&engine, &QSOValidationEngine::changesApplied, this, [&](const QVector<QSOValidationChange> &changes)
    {
        QCOMPARE(QThread::currentThread(), thread());
        QCOMPARE(changes.size(), 100);
        ++batches;
        // Simulate a network insert after the commit, then a conflicting edit in
        // the next batch. This transaction must not be nested in the repair.
        QVERIFY(db.transaction());
        QSqlQuery incoming(db);
        QVERIFY(incoming.exec("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name) SELECT 1500,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name FROM contacts WHERE id=1"));
        QVERIFY(incoming.exec("UPDATE contacts SET end_time='2026-01-01 12:09:00' WHERE id=1150"));
        QVERIFY(db.commit());
    });
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(finished.first().at(0).toInt(), 100);
    QCOMPARE(batches, 1);
    QCOMPARE(engine.preview().changes.size(), 105);
    QVERIFY(query.exec("SELECT COUNT(*) FROM contacts WHERE id BETWEEN 1000 AND 1204 AND band='20m'"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 100);
    query.finish();
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 1000 AND 1500"));
}

void QSOValidationTest::batchRollback()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("CREATE TRIGGER fail_repair BEFORE UPDATE OF band ON contacts BEGIN SELECT RAISE(ABORT,'test failure'); END"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({1}, "band", "40m"));
    QTRY_COMPARE(preview.count(), 1);
    QSignalSpy saved(&engine, &QSOValidationEngine::changesApplied);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(saved.count(), 0);
    QCOMPARE(finished.first().at(0).toInt(), 0);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(record().value("band").toString(), QString("20m"));
    QVERIFY(query.exec("DROP TRIGGER fail_repair"));
}

void QSOValidationTest::cancellationBetweenBatches()
{
    QSqlQuery query(db);
    QVERIFY(db.transaction());
    for ( int id = 2000; id < 2105; ++id )
        QVERIFY(query.exec(QString("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name) SELECT %1,start_time,end_time,callsign,freq,'40m',freq_rx,band_rx,mode,submode,sat_name FROM contacts WHERE id=1").arg(id)));
    QVERIFY(db.commit());
    QSOValidationEngine engine(db.databaseName());
    QList<qint64> ids;
    for ( int id = 2000; id < 2105; ++id )
        ids << id;
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests(ids, "band", "20m"));
    QTRY_COMPARE(preview.count(), 1);
    connect(&engine, &QSOValidationEngine::changesApplied, &engine, &QSOValidationEngine::stopCheck);
    QSignalSpy finished(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(finished.first().at(0).toInt(), 100);
    QCOMPARE(engine.preview().changes.size(), 5);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 2000 AND 2104"));
}

void QSOValidationTest::groupedDuplicates()
{
    QSqlQuery query(db);
    QVERIFY(db.transaction());
    for ( int id = 3000; id < 3300; ++id )
        QVERIFY(query.exec(QString("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name) SELECT %1,start_time,end_time,callsign,freq,band,freq_rx,band_rx,mode,submode,sat_name FROM contacts WHERE id=1").arg(id)));
    QVERIFY(db.commit());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(done.count(), 1);
    QCOMPARE(engine.results().items.size(), 301);
    QCOMPARE(engine.results().groups.size(), 1);
    QCOMPARE(engine.results().groups.first().size(), 301);
    for ( const auto &item : engine.results().items )
    {
        QCOMPARE(item.findings.size(), 1);
        QCOMPARE(item.findings.first().group, 0);
    }
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 3000 AND 3299"));
}

void QSOValidationTest::scanFailure()
{
    QSOValidationEngine engine(directory.filePath("missing.sqlite"));
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(done.count(), 1);
    QVERIFY(!engine.results().error.isEmpty());
    QCOMPARE(engine.results().checked, qint64(0));
}

void QSOValidationTest::utcDuringLocalDstGap()
{
    QSqlRecord qso = record();
    qso.setValue("start_time", "2026-03-29 02:30:00");
    qso.setValue("end_time", "2026-03-29 02:31:00");
    const auto result = QSOValidationEngine::validateQSO(qso, db);
    QVERIFY2(result.items.isEmpty(), "UTC timestamps must remain valid during a local DST gap");
}

void QSOValidationTest::standardEmptyValues()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({1}, "freq", 0.0));
    QTRY_COMPARE(preview.count(), 1);
    QVERIFY(engine.preview().changes.first().after.value("freq").isNull());
    engine.prepareChanges(editRequests({1}, "sat_name", QString()));
    QTRY_COMPARE(preview.count(), 2);
    QVERIFY(engine.preview().changes.first().after.value("sat_name").isNull());
}

void QSOValidationTest::scanCancellation()
{
    QSOValidationEngine engine(db.databaseName());
    connect(&engine, &QSOValidationEngine::stateChanged, &engine, [&engine]()
    {
        if ( engine.isChecking() )
            engine.stopCheck();
    });
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(done.count(), 1);
    QVERIFY(engine.results().cancelled);
    QCOMPARE(engine.results().checked, qint64(0));
    QVERIFY(!engine.isBusy());
}

void QSOValidationTest::dateTimeStorageDuplicate()
{
    QSqlQuery query(db);
    QVERIFY(query.prepare("INSERT INTO contacts(id,start_time,callsign,band,mode) VALUES(2,?,'OK1ABC/P','20m','SSB')"));
    query.addBindValue(QDateTime(QDate(2026,1,1), QTime(12,0), QTimeZone("UTC")));
    QVERIFY(query.exec());
    QVERIFY(query.exec("SELECT start_time FROM contacts WHERE id=2"));
    QVERIFY(query.next());
    const QString stored = query.value(0).toString();
    query.finish();
    const auto result = QSOValidationEngine::validateQSO(record(), db);
    QVERIFY2(result.items.size() == 1, qPrintable(stored));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=2"));
}


void QSOValidationTest::groupedIssueFields()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT band,freq,id,start_time,callsign,mode FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSOValidationItem item;
    item.record = query.record();
    QSOValidationFinding finding;
    finding.ruleId = "invalid_characters";
    finding.message = "Invalid character in name";
    finding.fields << "name_intl";
    item.findings << finding;
    finding.message = "Invalid character in comment and address";
    finding.fields = QStringList({"comment", "address_intl", "name_intl"});
    item.findings << finding;
    finding.ruleId = "other_rule";
    finding.message = "Another issue";
    finding.severity = QSOValidationRuleInfo::QLOG_SEVERITY_ERROR;
    item.findings << finding;
    QSOValidationResult result;
    result.items << item;
    QSOValidationModel model;
    model.setResults(result);
    QCOMPARE(model.rowCount(), 1);
    const QModelIndex index = model.indexForId(1);
    QVERIFY(!model.flags(index).testFlag(Qt::ItemIsEditable));
    QCOMPARE(model.rowCount(index), 0);
    QCOMPARE(index.data(QSOValidationModel::ISSUE_COUNT_ROLE).toInt(), 2);
    const auto issues = model.issues(1);
    QCOMPARE(issues.size(), 2);
    QCOMPARE(issues.first().fields, QStringList({"name_intl", "comment", "address_intl"}));
    QCOMPARE(issues.first().messages.size(), 2);
    QCOMPARE(model.item(1)->findings.size(), 3);
    QVERIFY(!model.item(999));
}

void QSOValidationTest::incrementalQueueUpdates()
{
    QSqlRecord qso = record();
    qso.setValue("band", "40m");
    QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db);
    QVERIFY(!result.items.isEmpty());
    QSOValidationItem second = result.items.first();
    second.record.setValue("id", 2);
    second.record.setValue("callsign", "SECOND");
    result.items.prepend(second);
    QSOValidationModel model;
    model.setResults(result);
    const QPersistentModelIndex kept = model.indexForId(1);
    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    model.setDraft(1, true);
    result.items.removeFirst();
    result.items.first().record.setValue("callsign", "UPDATED");
    model.updateResults(result, {1, 2});
    QVERIFY(kept.isValid());
    QCOMPARE(kept.row(), 0);
    QCOMPARE(kept.data().toString(), QString("UPDATED"));
    QCOMPARE(resets.size(), 0);
    QCOMPARE(model.rowCount(), 1);
    result.items.clear();
    model.updateResults(result, {1});
    QVERIFY(kept.isValid());
    QVERIFY(kept.data(QSOValidationModel::DRAFT_ROLE).toBool());
    QVERIFY(model.issues(1).isEmpty());
    QCOMPARE(model.item(1)->record.value("callsign").toString(), QString("UPDATED"));
    model.setDraft(1, false);
    QVERIFY(!kept.isValid());
    QCOMPARE(model.rowCount(), 0);
    model.updateResults(QSOValidationEngine::validateQSO(qso, db), {1});
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(resets.size(), 0);
}

void QSOValidationTest::recheckUpdatesContainChangedQSOs()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) VALUES"
                       "(9901,'2026-11-11 10:01:00','OK8AAA',14.1,'40m','SSB'),"
                       "(9902,'2026-11-11 10:02:00','OK8BBB',14.1,'40m','SSB'),"
                       "(9903,'2026-11-11 10:03:00','OK8CCC',14.1,'40m','SSB')"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.size(), 1);
    QVERIFY2(engine.results().error.isEmpty(), qPrintable(engine.results().error));
    QSOValidationModel model;
    model.setResults(engine.results());
    const QPersistentModelIndex unaffected = model.indexForId(9903);
    QVERIFY(unaffected.isValid());
    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    QSOValidationChange resolved;
    resolved.before = record(9901);
    QVERIFY(query.exec("UPDATE contacts SET band='20m' WHERE id=9901"));
    resolved.after = record(9901);
    QSOValidationChange remaining;
    remaining.before = record(9902);
    QVERIFY(query.exec("UPDATE contacts SET freq=14.2 WHERE id=9902"));
    remaining.after = record(9902);
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs({resolved, remaining});
    QTRY_COMPARE(updated.size(), 1);
    QCOMPARE(updated.first().size(), 2);
    const QList<qint64> ids = updated.first().first().value<QList<qint64>>();
    QCOMPARE(QSet<qint64>(ids.begin(), ids.end()), (QSet<qint64>{9901, 9902}));
    const QSOValidationResult changes = updated.first().at(1).value<QSOValidationResult>();
    QCOMPARE(changes.items.size(), 1);
    QCOMPARE(changes.items.first().record.value("id").toLongLong(), qint64(9902));
    model.updateResults(changes, ids);
    QVERIFY(!model.indexForId(9901).isValid());
    QVERIFY(model.indexForId(9902).isValid());
    QVERIFY(unaffected.isValid());
    QCOMPARE(unaffected.data().toString(), QString("OK8CCC"));
    QCOMPARE(resets.size(), 0);
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(engine.results().items.size(), 2);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 9901 AND 9903"));
}

void QSOValidationTest::issueCountsFollowUpdates()
{
    QSOValidationFinding firstFinding;
    firstFinding.ruleId = "first";
    QSOValidationFinding secondFinding;
    secondFinding.ruleId = "second";
    QSOValidationItem first;
    first.record = record();
    first.record.setValue("id", 1);
    first.findings = {firstFinding, firstFinding, secondFinding};
    QSOValidationItem second = first;
    second.record.setValue("id", 2);
    second.findings = {firstFinding};
    QSOValidationResult initial;
    initial.items = {first, first, second};
    QSOValidationModel model;
    model.setResults(initial);
    QCOMPARE(model.issueCount(), 3);
    model.setDraft(1, true);
    QSOValidationResult changes;
    second.findings.append(secondFinding);
    changes.items = {second};
    model.updateResults(changes, {1, 2, 2});
    QCOMPARE(model.issueCount(), 2);
    QVERIFY(model.indexForId(1).isValid());
    first.findings = {firstFinding};
    changes.items = {first};
    model.updateResults(changes, {1});
    QCOMPARE(model.issueCount(), 3);
    model.updateResults(QSOValidationResult(), {2});
    QCOMPARE(model.issueCount(), 1);
    model.setResults(QSOValidationResult());
    QCOMPARE(model.issueCount(), 0);
    QCOMPARE(model.rowCount(), 1);
    model.setDraft(1, false);
    QCOMPARE(model.issueCount(), 0);
    QCOMPARE(model.rowCount(), 0);
    model.updateResults(initial, {1, 2});
    QCOMPARE(model.issueCount(), 3);
}

void QSOValidationTest::bulkQueueRemovals()
{
    QSOValidationResult result;
    QSqlRecord qso = record();
    QSOValidationFinding finding;
    finding.ruleId = "test";
    for ( int id = 1; id <= 100; ++id )
    {
        QSOValidationItem item;
        item.record = qso;
        item.record.setValue("id", id);
        item.findings.append(finding);
        result.items.append(item);
    }
    QSOValidationModel model;
    model.setResults(result);
    model.setDraft(1, true);
    const QPersistentModelIndex retained = model.indexForId(100);
    const QPersistentModelIndex removed = model.indexForId(3);
    QPersistentModelIndex createdOnLayout;
    connect(&model, &QAbstractItemModel::layoutAboutToBeChanged, this, [&]()
    {
        const QModelIndex index = model.indexForId(98);
        createdOnLayout = index.sibling(index.row(), QSOValidationModel::TIME);
    });
    QSOValidationFilter filter;
    filter.setSourceModel(&model);
    QItemSelectionModel selection(&filter);
    selection.select(filter.mapFromSource(model.indexForId(1)), QItemSelectionModel::Select);
    selection.select(filter.mapFromSource(model.indexForId(2)), QItemSelectionModel::Select);
    selection.select(filter.mapFromSource(model.indexForId(100)), QItemSelectionModel::Select);
    const auto verifyRows = [&]()
    {
        for ( int row = 0; row < model.rowCount(); ++row )
        {
            const QModelIndex index = model.index(row, 0);
            const qint64 id = index.data(QSOValidationModel::QSO_ID_ROLE).toLongLong();
            QCOMPARE(model.indexForId(id), index);
            QVERIFY(model.item(id));
            QCOMPARE(model.item(id)->record.value("id").toLongLong(), id);
        }
    };
    connect(&model, &QAbstractItemModel::layoutAboutToBeChanged, this, verifyRows);
    connect(&model, &QAbstractItemModel::layoutChanged, this, verifyRows);
    connect(&model, &QAbstractItemModel::rowsAboutToBeRemoved, this, verifyRows);
    connect(&model, &QAbstractItemModel::rowsRemoved, this, verifyRows);
    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    QSignalSpy removals(&model, &QAbstractItemModel::rowsRemoved);
    QSOValidationResult remaining;
    QList<qint64> ids;
    for ( const auto &item : result.items )
    {
        const qint64 id = item.record.value("id").toLongLong();
        if ( id % 2 )
            ids.append(id);
        else
            remaining.items.append(item);
    }
    model.updateResults(remaining, ids);
    QCOMPARE(removals.count(), 1);
    QCOMPARE(resets.count(), 0);
    QCOMPARE(model.rowCount(), 51);
    QCOMPARE(model.issueCount(), 50);
    QVERIFY(retained.isValid());
    QCOMPARE(retained.row(), 50);
    QCOMPARE(retained.data(QSOValidationModel::QSO_ID_ROLE).toLongLong(), qint64(100));
    QVERIFY(!removed.isValid());
    QVERIFY(createdOnLayout.isValid());
    QCOMPARE(createdOnLayout.column(), int(QSOValidationModel::TIME));
    QCOMPARE(createdOnLayout.data(QSOValidationModel::QSO_ID_ROLE).toLongLong(), qint64(98));
    QSet<qint64> selected;
    for ( const auto &index : selection.selectedIndexes() )
        selected.insert(index.data(QSOValidationModel::QSO_ID_ROLE).toLongLong());
    QCOMPARE(selected, (QSet<qint64>{1, 2, 100}));
    QVERIFY(model.indexForId(1).data(QSOValidationModel::DRAFT_ROLE).toBool());
    QVERIFY(model.issues(1).isEmpty());
    QVERIFY(!model.indexForId(3).isValid());
    QVERIFY(!model.item(3));
}

void QSOValidationTest::queueFilteringAndSorting()
{
    QSqlRecord qso = record();
    qso.setValue("band", "40m");
    qso.setValue("end_time", "2026-01-01 11:00:00");
    QSOValidationResult result = QSOValidationEngine::validateQSO(qso, db);
    QSOValidationItem warning = result.items.first();
    warning.record.setValue("id", 2);
    warning.record.setValue("callsign", "DL2ABC");
    warning.record.setValue("start_time", "2026-01-02 12:00:00");
    for ( int index = warning.findings.size() - 1; index >= 0; --index )
        if ( warning.findings.at(index).severity != QSOValidationRuleInfo::QLOG_SEVERITY_WARNING )
            warning.findings.removeAt(index);
    result.items.prepend(warning);
    QSOValidationModel model;
    model.setResults(result);
    QSOValidationFilter filter;
    filter.setSourceModel(&model);
    QCOMPARE(filter.rowCount(), 2);
    QCOMPARE(filter.index(0, 0).data(QSOValidationModel::QSO_ID_ROLE).toLongLong(), qint64(1));
    filter.setSeverity(QSOValidationRuleInfo::QLOG_SEVERITY_WARNING);
    QCOMPARE(filter.rowCount(), 2);
    filter.setSeverity(QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
    QCOMPARE(filter.rowCount(), 1);
    filter.setSeverity(QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION);
    QCOMPARE(filter.rowCount(), 0);
    model.setDraft(2, true);
    QCOMPARE(filter.rowCount(), 1);
    filter.setSearch("  dl2abc  ");
    QCOMPARE(filter.rowCount(), 1);
    filter.setSearch("missing");
    QCOMPARE(filter.rowCount(), 0);
    filter.setSearch(QString());
    filter.setSeverity(-1);
    filter.sort(QSOValidationModel::TIME, Qt::DescendingOrder);
    QCOMPARE(filter.index(0, 0).data(QSOValidationModel::QSO_ID_ROLE).toLongLong(), qint64(2));
}

void QSOValidationTest::queueSortingTies_data()
{
    QTest::addColumn<int>("column");
    QTest::addColumn<QList<qint64>>("expected");
    QTest::newRow("severity") << int(QSOValidationModel::QLOG_SEVERITY) << (QList<qint64>{5, 4, 1, 3, 6, 2});
    QTest::newRow("time") << int(QSOValidationModel::TIME) << (QList<qint64>{1, 3, 4, 2, 5, 6});
    QTest::newRow("callsign") << int(QSOValidationModel::CALL) << (QList<qint64>{6, 4, 1, 3, 2, 5});
    QTest::newRow("band-mode") << int(QSOValidationModel::BAND_MODE) << (QList<qint64>{6, 4, 1, 3, 2, 5});
    QTest::newRow("issues") << int(QSOValidationModel::ISSUES) << (QList<qint64>{4, 1, 3, 6, 2, 5});
}

void QSOValidationTest::queueSortingTies()
{
    QFETCH(int, column);
    QFETCH(QList<qint64>, expected);

    QSOValidationResult result;
    for ( int id = 1; id <= 6; ++id )
    {
        QSOValidationItem item;
        item.record = record();
        item.record.setValue("id", id);
        item.record.setValue("callsign", id == 5 ? "ZULU" : id == 6 ? "ALFA" : "SAME");
        item.record.setValue("band", id == 5 ? "40m" : id == 6 ? "10m" : "20m");
        const int day = id == 1 || id == 3 ? 1 : id == 5 ? 3 : id == 6 ? 4 : 2;
        item.record.setValue("start_time", QString("2026-01-%1 12:00:00").arg(day, 2, 10, QLatin1Char('0')));
        QSOValidationFinding finding;
        finding.ruleId = "test";
        finding.severity = id == 2 || id == 6 ? QSOValidationRuleInfo::QLOG_SEVERITY_WARNING : QSOValidationRuleInfo::QLOG_SEVERITY_ERROR;
        item.findings.append(finding);
        if ( id == 5 )
        {
            finding.ruleId = "second";
            item.findings.append(finding);
        }
        result.items.append(item);
    }
    QSOValidationModel model;
    model.setResults(result);
    QSOValidationFilter filter;
    filter.setSourceModel(&model);
    for ( Qt::SortOrder order : {Qt::AscendingOrder, Qt::DescendingOrder} )
    {
        filter.sort(column, order);
        for ( int row = 0; row < expected.size(); ++row )
            QCOMPARE(filter.index(row, 0).data(QSOValidationModel::QSO_ID_ROLE).toLongLong(),
                     expected.at(order == Qt::AscendingOrder ? row : expected.size() - row - 1));
    }
}

void QSOValidationTest::queueRefreshDeduplicates()
{
    QSqlRecord qso = record();
    qso.setValue("band", "40m");
    QSOValidationResult initial = QSOValidationEngine::validateQSO(qso, db);
    QSOValidationItem second = initial.items.first();
    second.record.setValue("id", 2);
    initial.items.append(second);
    initial.items.append(initial.items.first());
    QSOValidationModel model;
    model.setResults(initial);
    QCOMPARE(model.rowCount(), 2);
    model.setDraft(1, true);
    model.setDraft(2, true);

    QSOValidationResult refreshed;
    refreshed.items.append(initial.items.first());
    refreshed.items.first().record.setValue("callsign", "REFRESHED");
    QSOValidationItem added = second;
    added.record.setValue("id", 4);
    refreshed.items.append(added);
    refreshed.items.append(added);
    model.setResults(refreshed);
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.indexForId(1).data().toString(), QString("REFRESHED"));
    QVERIFY(model.indexForId(1).data(QSOValidationModel::DRAFT_ROLE).toBool());
    QVERIFY(model.indexForId(2).data(QSOValidationModel::DRAFT_ROLE).toBool());
    QVERIFY(model.issues(2).isEmpty());
    QCOMPARE(model.indexForId(4).row(), 1);

    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    added.record.setValue("id", 5);
    refreshed.items.append(added);
    model.updateResults(refreshed, {4, 4, 5, 5, 99});
    QCOMPARE(model.rowCount(), 4);
    QCOMPARE(model.indexForId(5).row(), 3);
    QVERIFY(!model.issues(4).isEmpty());
    QCOMPARE(resets.count(), 0);
    model.setDraft(2, false);
    QCOMPARE(model.rowCount(), 3);
    QVERIFY(!model.item(2));
    QVERIFY(model.item(5));
}

void QSOValidationTest::revertingInlineEditDiscardsDraft()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({1}, "band", "40m"));
    QTRY_COMPARE(preview.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    engine.prepareChanges(editRequests({1}, "band", "20m"));
    QTRY_COMPARE(preview.count(), 2);
    QVERIFY(engine.preview().changes.isEmpty());
}

void QSOValidationTest::duplicateDeletionPreview()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT 2,start_time,callsign,band,mode FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.startCheck();
    QTRY_COMPARE(done.size(), 1);
    engine.prepareChanges({deletionRequest(2, 1)});
    QTRY_COMPARE(preview.size(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().duplicateOf, qint64(1));
    engine.discardPreview();
    QVERIFY(engine.preview().changes.isEmpty());
    engine.prepareChanges({deletionRequest(2, 1), deletionRequest(1, 2)});
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(engine.preview().changes.isEmpty());
    engine.prepareChanges({deletionRequest(2, 1)});
    QTRY_COMPARE(preview.size(), 3);
    QVector<QSOValidationChange> saved;
    connect(&engine, &QSOValidationEngine::changesApplied, &engine, [&](const QVector<QSOValidationChange> &changes)
    {
        QCOMPARE(QThread::currentThread(), QCoreApplication::instance()->thread());
        saved += changes;
    });
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(applied.size(), 1);
    QCOMPARE(saved.size(), 1);
    QCOMPARE(saved.first().before.value("id").toLongLong(), qint64(2));
    QCOMPARE(saved.first().after.value("id").toLongLong(), qint64(1));
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(saved);
    QTRY_COMPARE(updated.size(), 1);
    QVERIFY(engine.results().items.isEmpty());
    QVERIFY(engine.results().groups.isEmpty());
    QVERIFY(query.exec("SELECT COUNT(*) FROM contacts WHERE id IN(1,2)"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
    QVERIFY(engine.preview().changes.isEmpty());
}

void QSOValidationTest::duplicateDeletionConflict()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT 2,start_time,callsign,band,mode FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    QSignalSpy applied(&engine, &QSOValidationEngine::changesApplied);
    engine.startCheck();
    QTRY_COMPARE(done.size(), 1);
    engine.prepareChanges({deletionRequest(2, 1)});
    QTRY_COMPARE(preview.size(), 1);
    QVERIFY(query.exec("UPDATE contacts SET callsign='OTHER' WHERE id=1"));
    engine.applyChanges();
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(applied.size(), 0);
    QVERIFY(query.exec("SELECT COUNT(*) FROM contacts WHERE id=2"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
    QVERIFY(query.exec("UPDATE contacts SET callsign='OK1ABC/P' WHERE id=1"));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=2"));
}

void QSOValidationTest::duplicateDeletionRollback()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT 2,start_time,callsign,band,mode FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    QSignalSpy applied(&engine, &QSOValidationEngine::changesApplied);
    engine.startCheck();
    QTRY_COMPARE(done.size(), 1);
    engine.prepareChanges({deletionRequest(2, 1)});
    QTRY_COMPARE(preview.size(), 1);
    QVERIFY(query.exec("CREATE TRIGGER refuse_delete BEFORE DELETE ON contacts WHEN OLD.id=2 BEGIN SELECT RAISE(ABORT,'test'); END"));
    engine.applyChanges();
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(applied.size(), 0);
    QVERIFY(query.exec("SELECT COUNT(*) FROM contacts WHERE id IN(1,2)"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 2);
    QVERIFY(query.exec("DROP TRIGGER refuse_delete"));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=2"));
}

void QSOValidationTest::duplicateQueueRecords()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode,qsl_rcvd,station_callsign) SELECT 2,start_time,callsign,band,mode,'Y','OK2XYZ' FROM contacts WHERE id=1"));
    QVERIFY(query.exec("INSERT INTO contacts_qsl_cards VALUES(1,'0','card','test image')"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(done.size(), 1);
    QSOValidationModel model;
    model.setResults(engine.results());
    QCOMPARE(model.rowCount(), 2);
    QVERIFY(model.indexForId(1).isValid());
    QVERIFY(model.indexForId(2).isValid());
    QVERIFY(model.indexForId(1) != model.indexForId(2));
    for ( qint64 id : {qint64(1), qint64(2)} )
    {
        const QList<QSOValidationIssue> issues = model.issues(id);
        QCOMPARE(issues.size(), 1);
        QCOMPARE(issues.first().ruleId, QString("possible_duplicate"));
        QCOMPARE(QSet<qint64>(issues.first().relatedIds.begin(), issues.first().relatedIds.end()), QSet<qint64>({1, 2}));
    }
    QSignalSpy loaded(&engine, &QSOValidationEngine::recordsReady);
    engine.loadQSORecords({1, 2});
    QTRY_COMPARE(loaded.count(), 1);
    const QSOValidationRecords comparison = loaded.first().first().value<QSOValidationRecords>();
    QCOMPARE(comparison.value(2).value("station_callsign").toString(), QString("OK2XYZ"));
    QCOMPARE(comparison.value(2).value("qsl_rcvd").toString(), QString("Y"));
    QVERIFY(comparison.value(1).value("has_qsl_cards").toBool());
    QVERIFY(comparison.value(2).contains("has_qsl_cards"));
    QVERIFY(!comparison.value(2).value("has_qsl_cards").toBool());
    QVERIFY(query.exec("DELETE FROM contacts_qsl_cards WHERE contactid=1"));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=2"));
}

void QSOValidationTest::duplicateDeletionKeepsOtherFindings()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("UPDATE contacts SET freq=7.1 WHERE id=1"));
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT 2,start_time,callsign,band,mode FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy saved(&engine, &QSOValidationEngine::applyFinished);
    engine.startCheck();
    QTRY_COMPARE(done.size(), 1);
    engine.prepareChanges({deletionRequest(2, 1)});
    QTRY_COMPARE(preview.size(), 1);
    QVector<QSOValidationChange> committed;
    connect(&engine, &QSOValidationEngine::changesApplied, this, [&](const QVector<QSOValidationChange> &changes) { committed += changes; });
    engine.applyChanges();
    QTRY_COMPARE(saved.size(), 1);
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(updated.size(), 1);
    QCOMPARE(engine.results().items.size(), 1);
    QCOMPARE(engine.results().items.first().record.value("id").toLongLong(), qint64(1));
    QCOMPARE(engine.results().items.first().findings.size(), 1);
    QCOMPARE(engine.results().items.first().findings.first().ruleId, QString("frequency_band_consistency"));
    QVERIFY(query.exec("UPDATE contacts SET freq=14.1 WHERE id=1"));
}

void QSOValidationTest::duplicateDeletionRetargetsKeeper()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT 2,start_time,callsign,band,mode FROM contacts WHERE id=1"));
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT 3,start_time,callsign,band,mode FROM contacts WHERE id=1"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    QSignalSpy saved(&engine, &QSOValidationEngine::applyFinished);
    engine.prepareChanges({deletionRequest(2, 1)});
    QTRY_COMPARE(preview.size(), 1);
    QCOMPARE(engine.preview().changes.first().duplicateOf, qint64(1));
    engine.prepareChanges({deletionRequest(2, 3), deletionRequest(1, 3)});
    QTRY_COMPARE(preview.size(), 2);
    QCOMPARE(engine.preview().changes.size(), 2);
    for ( const auto &change : engine.preview().changes )
        QCOMPARE(change.duplicateOf, qint64(3));
    engine.prepareChanges({deletionRequest(2, 3), deletionRequest(1, 3), deletionRequest(3, 1)});
    QTRY_COMPARE(failed.size(), 1);
    engine.applyChanges();
    QTRY_COMPARE(saved.size(), 1);
    QCOMPARE(saved.first().first().toInt(), 2);
    QVERIFY(query.exec("SELECT id FROM contacts"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toLongLong(), qint64(3));
    QVERIFY(!query.next());
    QVERIFY(query.exec("UPDATE contacts SET id=1,freq=14.1 WHERE id=3"));
}

void QSOValidationTest::duplicateDeletionPartialBatch()
{
    QSqlQuery query(db);
    QVERIFY(db.transaction());
    for ( int id = 2; id <= 103; ++id )
        QVERIFY(query.exec(QString("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT %1,start_time,callsign,band,mode FROM contacts WHERE id=1").arg(id)));
    QVERIFY(db.commit());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy done(&engine, &QSOValidationEngine::resultsChanged);
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy saved(&engine, &QSOValidationEngine::applyFinished);
    engine.startCheck();
    QTRY_COMPARE(done.size(), 1);
    QVector<QSOValidationChange> requests;
    for ( int id = 2; id <= 103; ++id )
        requests.append(deletionRequest(id, 1));
    engine.prepareChanges(requests);
    QTRY_COMPARE(preview.size(), 1);
    QVector<QSOValidationChange> committed;
    connect(&engine, &QSOValidationEngine::changesApplied, this, [&](const QVector<QSOValidationChange> &changes) { committed += changes; });
    QVERIFY(query.exec("CREATE TRIGGER refuse_batch BEFORE DELETE ON contacts WHEN OLD.id=102 BEGIN SELECT RAISE(ABORT,'test'); END"));
    engine.applyChanges();
    QTRY_COMPARE(saved.size(), 1);
    QCOMPARE(saved.first().at(0).toInt(), 100);
    QCOMPARE(engine.preview().changes.size(), 2);
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(updated.size(), 1);
    QCOMPARE(engine.results().items.size(), 3);
    const auto group = engine.results().groups.first();
    QCOMPARE(QSet<qint64>(group.begin(), group.end()), QSet<qint64>({1, 102, 103}));
    for ( const auto &item : engine.results().items )
        QVERIFY(item.record.value("id").toLongLong() == 1 || item.record.value("id").toLongLong() >= 102);
    QVERIFY(query.exec("SELECT COUNT(*) FROM contacts"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 3);
    QVERIFY(query.exec("DROP TRIGGER refuse_batch"));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id>=2"));
}

void QSOValidationTest::fullRefreshPreservesDrafts()
{
    QSqlRecord qso = record();
    qso.setValue("band", "40m");
    QSOValidationModel model;
    model.setResults(QSOValidationEngine::validateQSO(qso, db));
    model.setDraft(1, true);
    model.setResults(QSOValidationResult());
    QCOMPARE(model.rowCount(), 1);
    QVERIFY(model.indexForId(1).data(QSOValidationModel::DRAFT_ROLE).toBool());
    QCOMPARE(model.item(1)->record.value("band").toString(), QString("40m"));
    QVERIFY(model.issues(1).isEmpty());
    model.setDraft(1, false);
    QCOMPARE(model.rowCount(), 0);
}

void QSOValidationTest::guidedMultiFieldSave()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,end_time,callsign,freq,band,mode) "
                       "VALUES(7001,'2026-01-01T20:00:00.000+00:00','2026-01-01T19:00:00.000+00:00','OK7TEST',7.1,'20m','SSB')"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QVERIFY(query.exec("SELECT id,start_time,end_time,callsign,freq,band,mode FROM contacts WHERE id=7001"));
    QVERIFY(query.next());
    QSOValidationChange request;
    request.before = request.after = query.record();
    request.fields = QStringList{"end_time", "freq"};
    const QDateTime expectedEnd(QDate(2026, 1, 1), QTime(20, 1), QTimeZone::utc());
    request.after.setValue("end_time", expectedEnd);
    request.after.setValue("freq", 14.1);
    QVector<QSOValidationChange> committed;
    bool guiWrite = false;
    connect(&engine, &QSOValidationEngine::changesApplied, this, [&](const QVector<QSOValidationChange> &changes)
    {
        guiWrite = QThread::currentThread() == thread();
        committed += changes;
    });
    connect(&engine, &QSOValidationEngine::previewReady, &engine, &QSOValidationEngine::applyChanges);
    connect(&engine, &QSOValidationEngine::applyFinished, this, [&](int, const QString &)
    {
        engine.recheckQSOs(committed);
    });
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.prepareChanges(QVector<QSOValidationChange>{request});
    QTRY_COMPARE(updated.count(), 1);
    QVERIFY(guiWrite);
    QCOMPARE(committed.size(), 1);
    QCOMPARE(scanned.count(), 1);
    for ( const auto &item : engine.results().items )
        QVERIFY(item.record.value("id").toLongLong() != 7001);
    QVERIFY(query.exec("SELECT freq,end_time FROM contacts WHERE id=7001"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toDouble(), 14.1);
    const QDateTime storedEnd = query.value(1).toDateTime();
    QVERIFY(storedEnd.timeSpec() != Qt::LocalTime);
    QCOMPARE(storedEnd.toUTC(), expectedEnd);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=7001"));
}

void QSOValidationTest::guidedExpectedValueConflict()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) VALUES(7001,'2026-01-01 20:00:00','OK7TEST',7.1,'20m','SSB')"));
    QVERIFY(query.exec("SELECT id,freq FROM contacts WHERE id=7001"));
    QVERIFY(query.next());
    QSOValidationChange request;
    request.before = request.after = query.record();
    request.after.setValue("freq", 14.1);
    request.fields = QStringList{"freq"};
    QVERIFY(query.exec("UPDATE contacts SET freq=7.2 WHERE id=7001"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy failure(&engine, &QSOValidationEngine::operationFailed);
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(QVector<QSOValidationChange>{request});
    QTRY_COMPARE(failure.count(), 1);
    QCOMPARE(prepared.count(), 0);
    QVERIFY(engine.preview().changes.isEmpty());
    QVERIFY(query.exec("SELECT freq FROM contacts WHERE id=7001"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toDouble(), 7.2);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=7001"));
}

void QSOValidationTest::targetedDuplicateClosure()
{
    QSqlQuery query(db);
    for ( int id = 7001; id <= 7005; ++id )
    {
        QVERIFY(query.prepare("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) VALUES(?,?,'OK7TEST',14.1,'20m','SSB')"));
        query.addBindValue(id);
        query.addBindValue(id <= 7002 ? "2026-01-01 20:00:00" : id == 7003 ? "2026-01-01 21:00:00" : "2026-01-01 22:00:00");
        QVERIFY(query.exec());
    }
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QVERIFY(query.exec("SELECT * FROM contacts WHERE id=7001"));
    QVERIFY(query.next());
    QSOValidationChange request;
    request.before = request.after = query.record();
    request.fields = QStringList{"start_time"};
    request.after.setValue("start_time", "2026-01-01 21:00:00");
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(QVector<QSOValidationChange>{request});
    QTRY_COMPARE(prepared.count(), 1);
    QVector<QSOValidationChange> committed;
    connect(&engine, &QSOValidationEngine::changesApplied, this, [&](const QVector<QSOValidationChange> &changes) { committed += changes; });
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(applied.count(), 1);
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(updated.count(), 1);
    const QList<qint64> affected = updated.first().first().value<QList<qint64>>();
    QVERIFY(affected.contains(7001));
    QVERIFY(affected.contains(7002));
    QVERIFY(affected.contains(7003));
    QVERIFY(!affected.contains(7004));
    QSet<qint64> queued;
    for ( const auto &item : engine.results().items )
    {
        queued.insert(item.record.value("id").toLongLong());
        for ( const auto &finding : item.findings )
            if ( finding.group >= 0 )
                QVERIFY(engine.results().groups.value(finding.group).contains(item.record.value("id").toLongLong()));
    }
    QVERIFY(queued.contains(7001));
    QVERIFY(!queued.contains(7002));
    QVERIFY(queued.contains(7003));
    QVERIFY(queued.contains(7004));
    QVERIFY(queued.contains(7005));
    QCOMPARE(scanned.count(), 1);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 7001 AND 7005"));
}

void QSOValidationTest::guidedDuplicateDeletion()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) VALUES(7001,'2026-01-01 20:00:00','OK7TEST',14.1,'20m','SSB'),(7002,'2026-01-01 20:00:00','OK7TEST',14.1,'20m','SSB')"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QVERIFY(query.exec("SELECT * FROM contacts WHERE id=7001"));
    QVERIFY(query.next());
    QSOValidationChange request;
    request.before = query.record();
    request.duplicateOf = 7002;
    QVERIFY(query.exec("SELECT * FROM contacts WHERE id=7002"));
    QVERIFY(query.next());
    request.after = query.record();
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(QVector<QSOValidationChange>{request});
    QTRY_COMPARE(prepared.count(), 1);
    QVERIFY(query.exec("UPDATE contacts SET comment='New comparison value' WHERE id=7002"));
    QSignalSpy applied(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(applied.count(), 1);
    QCOMPARE(applied.first().first().toInt(), 0);
    QVERIFY(query.exec("SELECT COUNT(*) FROM contacts WHERE id BETWEEN 7001 AND 7002"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 2);
    engine.discardPreview();
    QVERIFY(query.exec("SELECT * FROM contacts WHERE id=7002"));
    QVERIFY(query.next());
    request.after = query.record();
    prepared.clear();
    engine.prepareChanges(QVector<QSOValidationChange>{request});
    QTRY_COMPARE(prepared.count(), 1);
    QVector<QSOValidationChange> committed;
    connect(&engine, &QSOValidationEngine::changesApplied, this, [&](const QVector<QSOValidationChange> &changes) { committed += changes; });
    connect(&engine, &QSOValidationEngine::applyFinished, this, [&](int, const QString &) { engine.recheckQSOs(committed); });
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.applyChanges();
    QTRY_COMPARE(applied.count(), 2);
    QTRY_COMPARE(updated.count(), 1);
    QCOMPARE(applied.last().first().toInt(), 1);
    QCOMPARE(updated.count(), 1);
    const QList<qint64> affected = updated.first().first().value<QList<qint64>>();
    QVERIFY(affected.contains(7001));
    QVERIFY(affected.contains(7002));
    for ( const auto &item : engine.results().items )
        QVERIFY(item.record.value("id").toLongLong() < 7001 || item.record.value("id").toLongLong() > 7002);
    QCOMPARE(scanned.count(), 1);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=7002"));
}

void QSOValidationTest::asynchronousEditorChoices()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy choices(&engine, &QSOValidationEngine::editorChoicesReady);
    engine.loadEditorChoices();
    QTRY_COMPARE(choices.count(), 1);
    QCOMPARE(choices.first().at(0).toStringList(), (QStringList{"40m", "20m"}));
    QCOMPARE(choices.first().at(1).toStringList(), (QStringList{"CW", "DIGITALVOICE", "FT8", "JT65", "MFSK", "PSK", "SSB"}));
}

void QSOValidationTest::editorChoicesFailure_data()
{
    QTest::addColumn<QString>("missingTable");
    QTest::newRow("missing-bands") << QString("bands");
    QTest::newRow("missing-modes") << QString("modes");
}

void QSOValidationTest::editorChoicesFailure()
{
    QFETCH(QString, missingTable);

    const QString path = directory.filePath("missing-" + missingTable + ".sqlite");
    const QString connection = "EditorChoicesFailure";
    {
        QSqlDatabase fixture = QSqlDatabase::addDatabase("QSQLITE", connection);
        fixture.setDatabaseName(path);
        QVERIFY(fixture.open());
        QSqlQuery query(fixture);
        QVERIFY(query.exec(missingTable == "bands" ? "CREATE TABLE modes(name TEXT)"
                                                   : "CREATE TABLE bands(name TEXT,start_freq REAL,end_freq REAL,sat_designator TEXT)"));
        fixture.close();
    }
    QSqlDatabase::removeDatabase(connection);

    QSOValidationEngine engine(path);
    QSignalSpy choices(&engine, &QSOValidationEngine::editorChoicesReady);
    QSignalSpy failure(&engine, &QSOValidationEngine::operationFailed);
    engine.loadEditorChoices();
    QTRY_COMPARE(failure.count(), 1);
    QVERIFY(!failure.first().first().toString().isEmpty());
    QCOMPARE(choices.count(), 0);
    QVERIFY(!engine.isBusy());
}

void QSOValidationTest::concurrentPeerMergeNotifications_data()
{
    QTest::addColumn<int>("remainingPeers");
    QTest::newRow("remove-singleton") << 1;
    QTest::newRow("refresh-retained-group") << 2;
}

void QSOValidationTest::concurrentPeerMergeNotifications()
{
    QFETCH(int, remainingPeers);
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) VALUES(7001,'2026-01-01 20:00:00','OK7TEST',14.1,'20m','SSB'),(7002,'2026-01-01 20:00:00','OK7TEST',14.1,'20m','SSB'),(7003,'2026-01-01 21:00:00','OK7TEST',14.1,'20m','SSB'),(7004,'2026-01-01 21:00:00','OK7TEST',14.1,'20m','SSB')"));
    if ( remainingPeers == 2 )
        QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) VALUES(7005,'2026-01-01 21:00:00','OK7TEST',14.1,'20m','SSB')"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    QSOValidationModel model;
    model.setResults(engine.results());
    connect(&engine, &QSOValidationEngine::resultsUpdated, this, [&](const QList<qint64> &ids, const QSOValidationResult &changes)
    {
        model.updateResults(changes, ids);
    });
    QVERIFY(query.exec("SELECT * FROM contacts WHERE id=7001"));
    QVERIFY(query.next());
    QSOValidationChange snapshot;
    snapshot.before = snapshot.after = query.record();
    QVERIFY(query.exec("UPDATE contacts SET start_time='2026-01-01 20:00:00' WHERE id=7003"));
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(QVector<QSOValidationChange>{snapshot});
    QTRY_COMPARE(updated.count(), 1);
    const QList<qint64> affected = updated.first().first().value<QList<qint64>>();
    QVERIFY(affected.contains(7004));
    if ( remainingPeers == 2 )
    {
        QVERIFY(affected.contains(7005));
        const QList<qint64> related = model.issues(7004).first().relatedIds;
        QCOMPARE(QSet<qint64>(related.begin(), related.end()), (QSet<qint64>{7004, 7005}));
    }
    else
        QVERIFY(!model.indexForId(7004).isValid());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 7001 AND 7005"));
}

void QSOValidationTest::asynchronousFullRecords()
{
    QSqlQuery query(db);
    QVERIFY(db.transaction());
    const QString field = db.record("contacts").fieldName(LogbookModel::COLUMN_NAME);
    QVERIFY(query.prepare("INSERT INTO contacts(id," + field + ") VALUES(?,?)"));
    QList<qint64> ids;
    for ( qint64 id = 8001; id <= 8405; ++id )
    {
        query.bindValue(0, id);
        query.bindValue(1, QString("Full record %1").arg(id));
        QVERIFY(query.exec());
        ids.append(id);
    }
    QVERIFY(db.commit());
    ids.append(8001);
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges(editRequests({1}, "end_time", "2026-01-01 12:02:00"));
    QTRY_COMPARE(preview.count(), 1);
    QSignalSpy ready(&engine, &QSOValidationEngine::recordsReady);
    QSignalSpy results(&engine, &QSOValidationEngine::resultsChanged);
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    QVERIFY(query.exec("PRAGMA data_version"));
    QVERIFY(query.next());
    const qint64 version = query.value(0).toLongLong();
    engine.loadQSORecords(ids);
    QTRY_COMPARE(ready.count(), 1);
    const QSOValidationRecords records = ready.first().first().value<QSOValidationRecords>();
    QCOMPARE(records.size(), 405);
    const int columns = db.record("contacts").count();
    for ( qint64 id = 8001; id <= 8405; ++id )
    {
        QCOMPARE(records.value(id).count(), columns + 1); // Includes the QSL-card flag.
        QCOMPARE(records.value(id).value(field).toString(), QString("Full record %1").arg(id));
    }
    QVERIFY(query.exec("PRAGMA data_version"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toLongLong(), version);
    QCOMPARE(preview.count(), 1);
    QCOMPARE(results.count(), 0);
    QCOMPARE(updated.count(), 0);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().after.value("end_time").toDateTime(),
             QDateTime(QDate(2026, 1, 1), QTime(12, 2), QTimeZone::utc()));
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 8001 AND 8405"));
}

void QSOValidationTest::missingFullRecords()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy ready(&engine, &QSOValidationEngine::recordsReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.loadQSORecords({1, 999999999});
    QTRY_COMPARE(failed.count(), 1);
    QVERIFY(!failed.first().first().toString().isEmpty());
    QCOMPARE(ready.count(), 0);
    QCOMPARE(preview.count(), 0);
}

void QSOValidationTest::cancelledFullRecords()
{
    QSOValidationTask task;
    task.operation = QSOValidationTask::READ_RECORDS;
    task.path = db.databaseName();
    task.ids = {1};
    task.cancelled.storeRelaxed(1);
    task.start();
    QVERIFY(task.wait(5000));
    QVERIFY(task.result.error.contains("cancelled"));
    QVERIFY(task.records.isEmpty());
}

void QSOValidationTest::duplicateDeletionRequiresComparison()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,band,mode) SELECT 2,start_time,callsign,band,mode FROM contacts WHERE id=1"));
    QSOValidationChange request;
    request.before = record(2);
    request.duplicateOf = 1;
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    QSignalSpy preview(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({request});
    QTRY_VERIFY(!engine.isBusy());
    QCOMPARE(failed.size(), 1);
    QCOMPARE(preview.size(), 0);
    QVERIFY(engine.preview().changes.isEmpty());

    request.after = record(1);
    request.after.remove(request.after.indexOf("comment"));
    engine.prepareChanges({request});
    QTRY_VERIFY(!engine.isBusy());
    QCOMPARE(failed.size(), 2);
    QCOMPARE(preview.size(), 0);
    QVERIFY(engine.preview().changes.isEmpty());

    request.after = record(1);
    QVERIFY(query.exec("UPDATE contacts SET comment='Changed outside the comparison' WHERE id=1"));
    engine.prepareChanges({request});
    QTRY_VERIFY(!engine.isBusy());
    QCOMPARE(failed.size(), 3);
    QCOMPARE(preview.size(), 0);
    QVERIFY(engine.preview().changes.isEmpty());
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=2"));
}

void QSOValidationTest::repeatedLogbookChanges()
{
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy changed(&engine, &QSOValidationEngine::logbookChanged);
    QVERIFY(changed.isValid());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.size(), 1);
    QSqlQuery query(db);
    QVERIFY(query.exec("UPDATE contacts SET comment='First external change' WHERE id=1"));
    QTRY_COMPARE(changed.size(), 1);
    QVERIFY(engine.isStale());
    QVERIFY(query.exec("UPDATE contacts SET comment='Second external change' WHERE id=1"));
    QTRY_COMPARE(changed.size(), 2);
}

void QSOValidationTest::displayFormats()
{
    const QLocale previousLocale;
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QSettings preferences;
    preferences.setValue("usesystemdateformat", false);
    preferences.setValue("customdateformatstring", "dd.MM.yyyy");
    preferences.setValue("use24hformat", true);

    QSOValidationItem item;
    item.record = record();
    item.record.setValue("start_time", "2026-02-03 13:04:05");
    QSOValidationFinding finding;
    finding.ruleId = "test";
    item.findings.append(finding);
    QSOValidationResult result;
    result.items.append(item);
    QSOValidationModel model;
    model.setResults(result);
    const QModelIndex index = model.index(0, QSOValidationModel::TIME);
    const QString time24 = index.data().toString().simplified();
    const LogLocale locale;
    const QString date = QSOValidationModel::displayValue(QDate(2026, 2, 3), QSOValidationField::TEXT, locale);
    const QString frequency = QSOValidationModel::displayValue(14.074123, QSOValidationField::FREQUENCY, locale);
    const QString invalid = QSOValidationModel::displayValue("invalid time", QSOValidationField::DATE_TIME, locale);

    preferences.setValue("use24hformat", false);
    const QString time12 = index.data().toString().simplified();
    preferences.setValue("usesystemdateformat", true);
    const QString systemDate = index.data().toString().simplified();

    preferences.remove("use24hformat");
    preferences.remove("usesystemdateformat");
    preferences.remove("customdateformatstring");
    QLocale::setDefault(previousLocale);
    QCOMPARE(time24, QString("03.02.2026 13:04:05"));
    QCOMPARE(time12, QString("03.02.2026 1:04:05 PM"));
    QCOMPARE(systemDate, QString("2/3/2026 1:04:05 PM"));
    QCOMPARE(date, QString("03.02.2026"));
    QCOMPARE(frequency, QString("14.07412 MHz"));
    QCOMPARE(invalid, QString("invalid time"));
    QCOMPARE(QSOValidationModel::displayValue("invalid date", QSOValidationField::DATE, locale), QString("invalid date"));
}

void QSOValidationTest::severityPriority()
{
    QSOValidationResult result;
    const auto append = [&](qint64 id, const QList<QSOValidationRuleInfo::Severity> &severities)
    {
        QSOValidationItem item;
        item.record = record();
        item.record.setValue("id", id);
        for ( auto severity : severities )
        {
            QSOValidationFinding finding;
            finding.ruleId = QString::number(severity);
            finding.severity = severity;
            item.findings.append(finding);
        }
        result.items.append(item);
    };
    append(1, {QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION});
    append(2, {QSOValidationRuleInfo::QLOG_SEVERITY_WARNING, QSOValidationRuleInfo::QLOG_SEVERITY_ERROR, QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION});
    append(3, {QSOValidationRuleInfo::QLOG_SEVERITY_ERROR});
    append(4, {QSOValidationRuleInfo::QLOG_SEVERITY_WARNING});
    QSOValidationModel model;
    model.setResults(result);
    QCOMPARE(model.indexForId(1).data(QSOValidationModel::QLOG_SEVERITY_PRIORITY_ROLE).toInt(), int(QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION));
    QCOMPARE(model.indexForId(2).data(QSOValidationModel::QLOG_SEVERITY_PRIORITY_ROLE).toInt(), int(QSOValidationRuleInfo::QLOG_SEVERITY_ERROR));
    QCOMPARE(model.indexForId(4).data(QSOValidationModel::QLOG_SEVERITY_PRIORITY_ROLE).toInt(), int(QSOValidationRuleInfo::QLOG_SEVERITY_WARNING));

    model.setDraft(3, true);
    result.items.removeAt(2);
    model.updateResults(result, {3});
    QVERIFY(model.indexForId(3).data(QSOValidationModel::QLOG_SEVERITY_PRIORITY_ROLE).toInt() > QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION);
    QSOValidationFilter filter;
    filter.setSourceModel(&model);
    const QList<qint64> ordered = {2, 4, 1, 3};
    for ( int row = 0; row < ordered.size(); ++row )
        QCOMPARE(filter.index(row, 0).data(QSOValidationModel::QSO_ID_ROLE).toLongLong(), ordered.at(row));
    filter.setSeverity(QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
    QCOMPARE(filter.rowCount(), 2);
    filter.setSeverity(QSOValidationRuleInfo::QLOG_SEVERITY_WARNING);
    QCOMPARE(filter.rowCount(), 3);
    filter.setSeverity(QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION);
    QCOMPARE(filter.rowCount(), 3);
}

void QSOValidationTest::previewNoOpFields()
{
    QSOValidationChange request;
    request.before = request.after = record();
    request.fields = QStringList{"band", "freq", "freq", "end_time", "freq_rx", "callsign"};
    request.after.setValue("band", " 20M ");
    request.after.setValue("freq", "14.1000");
    request.after.setValue("end_time", "2026-01-01T12:01:00Z");
    request.after.setValue("freq_rx", 0.0);
    request.after.setValue("callsign", " ok1abc/p ");
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy ready(&engine, &QSOValidationEngine::previewReady);
    engine.prepareChanges({request});
    QTRY_COMPARE(ready.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    const auto change = engine.preview().changes.first();
    QCOMPARE(change.fields, QStringList{"freq_rx"});
    QVERIFY(!change.before.isNull("freq_rx"));
    QVERIFY(change.after.isNull("freq_rx"));
}

void QSOValidationTest::changesPreviewModel()
{
    QSOValidationChange first;
    first.before = first.after = record();
    first.before.setValue("name_intl", "Original");
    first.after.setValue("name_intl", "Corrected");
    first.after.setValue("freq", 14.2);
    first.fields = QStringList{"freq", "name_intl"};
    QSOValidationChange second = first;
    second.before.setValue("id", 2);
    second.before.setValue("callsign", "OK8XYZ");
    second.before.setNull("comment");
    second.after.setValue("comment", "Reviewed");
    second.fields = QStringList{"comment"};
    QSOValidationPreview preview;
    preview.changes = {QSOValidationChange(), first, second};
    QSOValidationChangesModel model(preview, {{"freq", "Frequency"}, {"name_intl", "Name"}});
    preview.changes.clear();
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.columnCount(), 4);
    QCOMPARE(model.rowCount(model.index(0, 0)), 0);
    QCOMPARE(model.columnCount(model.index(0, 0)), 0);
    QCOMPARE(model.headerData(QSOValidationChangesModel::CURRENT_VALUE, Qt::Horizontal).toString(), QString("Current value"));
    QCOMPARE(model.headerData(QSOValidationChangesModel::NEW_VALUE, Qt::Horizontal).toString(), QString("New value"));
    QCOMPARE(model.index(0, QSOValidationChangesModel::FIELD).data().toString(), QString("Frequency"));
    QCOMPARE(model.index(0, QSOValidationChangesModel::CURRENT_VALUE).data().toString(), QString("14.10000 MHz"));
    QCOMPARE(model.index(0, QSOValidationChangesModel::NEW_VALUE).data().toString(), QString("14.20000 MHz"));
    QCOMPARE(model.index(1, QSOValidationChangesModel::FIELD).data().toString(), QString("Name"));
    QCOMPARE(model.index(1, QSOValidationChangesModel::CURRENT_VALUE).data().toString(), QString("Original"));
    QCOMPARE(model.index(1, QSOValidationChangesModel::NEW_VALUE).data().toString(), QString("Corrected"));
    QVERIFY(model.index(0, QSOValidationChangesModel::QSO).data().toString().contains("OK1ABC/P"));
    QVERIFY(model.index(2, QSOValidationChangesModel::QSO).data().toString().contains("OK8XYZ"));
    QCOMPARE(model.index(2, QSOValidationChangesModel::FIELD).data().toString(), QString("COMMENT"));
    QCOMPARE(model.index(2, QSOValidationChangesModel::CURRENT_VALUE).data().toString(), QString("Empty"));
    QCOMPARE(model.index(2, QSOValidationChangesModel::NEW_VALUE).data().toString(), QString("Reviewed"));
    QVERIFY(!model.flags(model.index(0, 0)).testFlag(Qt::ItemIsEditable));
    QVERIFY(!model.data(QModelIndex()).isValid());
    QVERIFY(!model.index(3, 0).isValid());
    QSOValidationChangesModel empty(QSOValidationPreview(), {});
    QCOMPARE(empty.rowCount(), 0);
    QCOMPARE(empty.columnCount(), 4);
}

void QSOValidationTest::previewLoadsRequiredCatalogs_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("value");
    QTest::addColumn<bool>("accepted");
    QTest::newRow("unrelated-catalog") << QString("band") << QString("40m") << true;
    QTest::newRow("required-catalog") << QString("mode") << QString("MFSK") << false;
}

void QSOValidationTest::previewLoadsRequiredCatalogs()
{
    QFETCH(QString, field);
    QFETCH(QString, value);
    QFETCH(bool, accepted);
    QSOValidationTask task;
    task.path = db.databaseName();
    task.operation = QSOValidationTask::REQUEST_PREVIEW;
    task.enabled = QSOValidationEngine::enabledRules();
    task.requested = editRequests({1}, field, value);
    QSqlQuery query(db);
    QVERIFY(query.exec("ALTER TABLE modes RENAME TO saved_modes"));
    task.run();
    QVERIFY(query.exec("ALTER TABLE saved_modes RENAME TO modes"));
    QCOMPARE(task.result.error.isEmpty(), accepted);
    if ( accepted )
    {
        QCOMPARE(task.preview.changes.size(), 1);
        QCOMPARE(task.preview.changes.first().after.value(field).toString(), value);
    }
}

void QSOValidationTest::previewKeeperTargets_data()
{
    QTest::addColumn<int>("action");
    QTest::addColumn<bool>("reverse");
    QTest::newRow("unchanged-keeper-first") << 0 << false;
    QTest::newRow("unchanged-keeper-last") << 0 << true;
    QTest::newRow("edited-keeper-first") << 1 << false;
    QTest::newRow("edited-keeper-last") << 1 << true;
    QTest::newRow("deleted-keeper-first") << 2 << false;
    QTest::newRow("deleted-keeper-last") << 2 << true;
}

void QSOValidationTest::previewKeeperTargets()
{
    QFETCH(int, action);
    QFETCH(bool, reverse);

    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) SELECT 9001,start_time,callsign,freq,band,mode FROM contacts WHERE id=1"));
    QSOValidationChange keeper;
    keeper.before = keeper.after = record();
    if ( action == 1 )
    {
        keeper.fields << "freq";
        keeper.after.setValue("freq", 14.2);
    }
    else if ( action == 2 )
        keeper = deletionRequest(1, 9001);
    const auto deletion = deletionRequest(9001, 1);
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy ready(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failure(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges(reverse ? QVector<QSOValidationChange>{deletion, keeper}
                                   : QVector<QSOValidationChange>{keeper, deletion});
    if ( action == 0 )
    {
        QTRY_COMPARE(ready.count(), 1);
        QCOMPARE(engine.preview().changes.size(), 1);
        QCOMPARE(engine.preview().changes.first().duplicateOf, qint64(1));
    }
    else
    {
        QTRY_COMPARE(failure.count(), 1);
        QVERIFY(engine.preview().changes.isEmpty());
    }
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9001"));
}

void QSOValidationTest::expectedSnapshotShapes_data()
{
    QTest::addColumn<QString>("projection");
    QTest::addColumn<bool>("stale");
    QTest::newRow("full-current") << QString("*") << false;
    QTest::newRow("full-stale") << QString("*") << true;
    QTest::newRow("partial-current") << QString("id,freq") << false;
    QTest::newRow("partial-stale") << QString("id,freq") << true;
    QTest::newRow("reordered-current") << QString("freq,id") << false;
    QTest::newRow("reordered-stale") << QString("freq,id") << true;
    QTest::newRow("mixed-current") << QString("callsign,freq,id") << false;
    QTest::newRow("mixed-stale") << QString("callsign,freq,id") << true;
}

void QSOValidationTest::expectedSnapshotShapes()
{
    QFETCH(QString, projection);
    QFETCH(bool, stale);

    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT " + projection + " FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSOValidationChange request;
    request.before = request.after = query.record();
    request.fields << "freq";
    request.after.setValue("freq", 14.2);
    if ( stale )
        request.before.setValue("freq", 14.0);
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy ready(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges({request});
    if ( stale )
    {
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(engine.preview().changes.isEmpty());
        QCOMPARE(ready.count(), 0);
    }
    else
    {
        QTRY_COMPARE(ready.count(), 1);
        QCOMPARE(engine.preview().changes.size(), 1);
        QCOMPARE(engine.preview().changes.first().after.value("freq").toDouble(), 14.2);
        QCOMPARE(failed.count(), 0);
    }
}

void QSOValidationTest::recheckPreservesInputResults()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode) VALUES"
                       "(9101,'2026-01-05 12:00:00','OK1AAA',14.1,'20m','SSB'),"
                       "(9102,'2026-01-05 12:00:00','OK1AAA',14.1,'20m','SSB'),"
                       "(9103,'2026-01-05 12:01:00','OK1BBB',14.1,'20m','SSB'),"
                       "(9104,'2026-01-05 12:01:00','OK1BBB',14.1,'20m','SSB')"));
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    const QSOValidationResult before = engine.results();
    QCOMPARE(before.groups.size(), 2);

    QSOValidationTask task;
    task.path = db.databaseName();
    task.enabled = QSOValidationEngine::enabledRules();
    task.operation = QSOValidationTask::RECHECK;
    task.previous = before;
    task.requested = {deletionRequest(9102, 9101)};
    task.ids = {9101, 9102};
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9102"));
    task.start();
    QVERIFY(task.wait(5000));
    QVERIFY2(task.result.error.isEmpty(), qPrintable(task.result.error));
    QCOMPARE(task.result.groups.size(), 1);
    QCOMPARE(task.result.items.size(), 2);
    for ( const QSOValidationItem &item : task.result.items )
    {
        QVERIFY(item.record.value("id").toLongLong() >= 9103);
        QCOMPARE(item.findings.first().group, 0);
    }
    QCOMPARE(task.previous.groups, before.groups);
    QCOMPARE(task.previous.items.size(), before.items.size());
    for ( int index = 0; index < before.items.size(); ++index )
    {
        const QSOValidationItem &original = before.items.at(index);
        const QSOValidationItem &retained = task.previous.items.at(index);
        QVERIFY(QSOValidationTask::sameRecord(retained.record, original.record));
        QCOMPARE(retained.findings.size(), original.findings.size());
        for ( int finding = 0; finding < original.findings.size(); ++finding )
            QCOMPARE(retained.findings.at(finding).group, original.findings.at(finding).group);
    }
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 9101 AND 9104"));
}

void QSOValidationTest::duplicateSubmodes_data()
{
    QTest::addColumn<QString>("first");
    QTest::addColumn<QString>("second");
    QTest::addColumn<bool>("duplicate");
    QTest::newRow("same") << QString("FT8") << QString("ft8") << true;
    QTest::newRow("different") << QString("FT8") << QString("FT4") << false;
    QTest::newRow("missing") << QString() << QString("FT8") << false;
    QTest::newRow("both-empty") << QString("") << QString("") << true;
    QTest::newRow("null-and-empty") << QString() << QString("") << true;
}

void QSOValidationTest::duplicateSubmodes()
{
    QFETCH(QString, first);
    QFETCH(QString, second);
    QFETCH(bool, duplicate);

    QSqlQuery query(db);
    QVERIFY(query.prepare("INSERT INTO contacts(id,start_time,callsign,freq,band,mode,submode) "
                          "VALUES(?,'2026-02-01 12:00:00','OK2ABC',14.1,'20m','MFSK',?)"));
    for ( int id = 9201; id <= 9202; ++id )
    {
        query.bindValue(0, id);
        query.bindValue(1, id == 9201 ? first : second);
        QVERIFY(query.exec());
    }
    const QSOValidationResult synchronous = QSOValidationEngine::validateQSO(record(9201), db, {"possible_duplicate"});
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy scanned(&engine, &QSOValidationEngine::resultsChanged);
    engine.startCheck();
    QTRY_COMPARE(scanned.count(), 1);
    const int groups = engine.results().groups.size();
    QVERIFY(query.exec("DELETE FROM contacts WHERE id BETWEEN 9201 AND 9202"));
    QVERIFY(synchronous.error.isEmpty());
    QCOMPARE(synchronous.groups.size(), duplicate ? 1 : 0);
    QCOMPARE(groups, duplicate ? 1 : 0);
}

void QSOValidationTest::duplicateKeyBoundaries()
{
    QSqlRecord first = record();
    first.setValue("submode", "FT8|AO");
    first.setValue("sat_name", "91");
    QSqlRecord second = first;
    second.setValue("submode", "FT8");
    second.setValue("sat_name", "AO|91");
    QVERIFY(QSODuplicateRule::duplicateKey(first) != QSODuplicateRule::duplicateKey(second));
    for ( const QString &field : {QString("callsign"), QString("band"), QString("mode")} )
    {
        QSqlRecord incomplete = first;
        incomplete.setValue(field, QVariant());
        QVERIFY(QSODuplicateRule::duplicateKey(incomplete).isEmpty());
    }
}

void QSOValidationTest::frequencyOverlappingBands()
{
    Band first;
    first.name = "20m";
    first.start = 14.0;
    first.end = 14.35;
    Band second = first;
    second.name = "Custom";
    QSOValidationContext context;
    context.bands = {first, second};
    QSqlRecord qso = record();
    qso.setValue("band", "custom");
    QSOFrequencyRule rule;
    rule.check(qso, context);
    QVERIFY(context.result.items.isEmpty());
}

void QSOValidationTest::projectedRuleRecords()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT mode,id,freq_rx,callsign,start_time,freq,submode,band,end_time,band_rx,sat_name,operator,station_callsign FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSqlRecord projected = query.record();
    QSqlRecord full = record();
    for ( QSqlRecord *qso : {&projected, &full} )
    {
        qso->setValue("freq", 7.1);
        qso->setValue("end_time", "2026-01-01 11:00:00");
    }
    const QSOValidationResult expected = QSOValidationEngine::validateQSO(full, db);
    const QSOValidationResult actual = QSOValidationEngine::validateQSO(projected, db);
    QCOMPARE(actual.items.size(), expected.items.size());
    QCOMPARE(actual.items.first().findings.size(), expected.items.first().findings.size());
    for ( int index = 0; index < expected.items.first().findings.size(); ++index )
    {
        const QSOValidationFinding &finding = actual.items.first().findings.at(index);
        const QSOValidationFinding &reference = expected.items.first().findings.at(index);
        QCOMPARE(finding.ruleId, reference.ruleId);
        QCOMPARE(finding.fields, reference.fields);
        QCOMPARE(finding.message, reference.message);
    }
    QCOMPARE(QSODuplicateRule::duplicateKey(projected), QSODuplicateRule::duplicateKey(full));
}

void QSOValidationTest::validationModeDisplay()
{
    QSqlRecord qso = record();
    QCOMPARE(QSOValidationModel::displayMode(qso), QString("SSB"));
    qso.setValue("mode", "MFSK");
    qso.setValue("submode", "FT8");
    qso.setValue("band", "40m");
    QSOValidationModel model;
    model.setResults(QSOValidationEngine::validateQSO(qso, db));
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.index(0, QSOValidationModel::BAND_MODE).data().toString(), QString("40m · FT8"));

    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,start_time,callsign,freq,band,mode,submode) "
                       "VALUES(9301,'2026-02-02 12:00:00','OK3ABC',14.1,'40m','MFSK','FT8')"));
    QSOValidationTask task;
    task.path = db.databaseName();
    task.enabled = QStringList{"frequency_band_consistency"};
    task.start();
    QVERIFY(task.wait(5000));
    QVERIFY2(task.result.error.isEmpty(), qPrintable(task.result.error));
    model.setResults(task.result);
    const QModelIndex index = model.indexForId(9301);
    const QString summary = index.sibling(index.row(), QSOValidationModel::BAND_MODE).data().toString();
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9301"));
    QVERIFY(index.isValid());
    QCOMPARE(summary, QString("40m · FT8"));
}

void QSOValidationTest::modeSubmode_data()
{
    QTest::addColumn<QString>("mode");
    QTest::addColumn<QString>("submode");
    QTest::addColumn<int>("causes");
    QTest::newRow("ft8-disabled") << QString("FT8") << QString() << 0;
    QTest::newRow("ft4-pair") << QString("MFSK") << QString("FT4") << 0;
    QTest::newRow("jt65-pair") << QString("JT65") << QString("JT65A") << 0;
    QTest::newRow("case-insensitive") << QString("mfsk") << QString("ft4") << 0;
    QTest::newRow("mismatch") << QString("SSB") << QString("FT4") << 1;
    QTest::newRow("unknown-mode") << QString("XYZ123") << QString() << 1;
    QTest::newRow("submode-as-mode") << QString("FT4") << QString() << 1;
    QTest::newRow("import-c4fm") << QString("C4FM") << QString() << 1;
    QTest::newRow("import-psk31") << QString("PSK31") << QString() << 1;
    QTest::newRow("empty-mode") << QString() << QString() << 1;
    QTest::newRow("unknown-submode") << QString("FT8") << QString("XYZ") << 1;
    QTest::newRow("two-unknown") << QString("XYZ") << QString("ABC") << 2;
    QTest::newRow("space-mode") << QString(" FT8") << QString() << 1;
    QTest::newRow("space-submode") << QString("MFSK") << QString("FT4 ") << 1;
}

void QSOValidationTest::modeSubmode()
{
    QFETCH(QString, mode);
    QFETCH(QString, submode);
    QFETCH(int, causes);
    QSOValidationContext context;
    context.database = db;
    QVERIFY(context.loadModes());
    // The rule only needs the loaded reference data, even when its connection is absent.
    context.database = QSqlDatabase();
    QSqlQuery query(db);
    QVERIFY(query.exec("SELECT submode,id,mode FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    QSqlRecord qso = query.record();
    qso.setValue("mode", mode);
    qso.setValue("submode", submode);
    QSOModeSubmodeRule rule;
    rule.check(qso, context);
    QCOMPARE(qso.value("mode").toString(), mode);
    QCOMPARE(qso.value("submode").toString(), submode);
    QCOMPARE(context.result.items.size(), causes ? 1 : 0);
    if ( !causes )
        return;
    const QSOValidationItem &item = context.result.items.first();
    QCOMPARE(item.findings.size(), 1);
    const QSOValidationFinding &finding = item.findings.first();
    QCOMPARE(finding.severity, QSOValidationRuleInfo::QLOG_SEVERITY_ERROR);
    QCOMPARE(finding.fields, (QStringList{"mode", "submode"}));
    QCOMPARE(finding.message.split('\n').size(), causes);
}

void QSOValidationTest::modeCatalogFailures()
{
    const QString connection = "BrokenModeCatalog";
    {
        QSqlDatabase fixture = QSqlDatabase::addDatabase("QSQLITE", connection);
        fixture.setDatabaseName(":memory:");
        QVERIFY(fixture.open());
        QSOValidationContext context;
        context.database = fixture;
        QVERIFY(!context.loadModes());
        QSqlQuery query(fixture);
        QVERIFY(query.exec("CREATE TABLE modes(name TEXT,submodes TEXT)"));
        QVERIFY(!context.loadModes());
        QVERIFY(query.exec("INSERT INTO modes VALUES('SSB','broken')"));
        QVERIFY(!context.loadModes());
        QVERIFY(query.exec("UPDATE modes SET submodes='[1]'"));
        QVERIFY(!context.loadModes());
        QVERIFY(query.exec("UPDATE modes SET submodes='[\"USB\"]'"));
        QVERIFY(query.exec("INSERT INTO modes VALUES('FM','[\"USB\"]')"));
        QVERIFY(!context.loadModes());
        QVERIFY(context.result.items.isEmpty());
        QVERIFY(!context.result.error.isEmpty());
    }
    QSqlDatabase::removeDatabase(connection);
}

void QSOValidationTest::modePairRepair()
{
    QSqlQuery query(db);
    QVERIFY(query.exec("INSERT INTO contacts(id,callsign,mode,submode,start_time,end_time,freq,band) SELECT 9701,'MODETEST','SSB','FT4',start_time,end_time,freq,band FROM contacts WHERE id=1"));
    QSOValidationTask scan;
    scan.path = db.databaseName();
    scan.enabled = QStringList{"invalid_mode_submode"};
    scan.run();
    QVERIFY(scan.result.error.isEmpty());
    QCOMPARE(scan.result.items.size(), 1);
    QSOValidationTask disabled;
    disabled.path = db.databaseName();
    disabled.operation = QSOValidationTask::REQUEST_PREVIEW;
    disabled.requested = editRequests({9701}, "mode", "FT8");
    disabled.run();
    QVERIFY(!disabled.result.error.isEmpty());
    QSOValidationEngine engine(db.databaseName());
    QSignalSpy prepared(&engine, &QSOValidationEngine::previewReady);
    QSignalSpy failed(&engine, &QSOValidationEngine::operationFailed);
    engine.prepareChanges(editRequests({9701}, "mode", "FT8"));
    QTRY_COMPARE(failed.count(), 1);
    QVERIFY(engine.preview().changes.isEmpty());
    QSOValidationChange change = editRequests({9701}, "mode", "mfsk").first();
    change.fields << "submode";
    change.after.setValue("submode", "ft4");
    engine.prepareChanges({change});
    QTRY_COMPARE(prepared.count(), 1);
    QCOMPARE(engine.preview().changes.size(), 1);
    QCOMPARE(engine.preview().changes.first().after.value("mode").toString(), QString("MFSK"));
    QCOMPARE(engine.preview().changes.first().after.value("submode").toString(), QString("FT4"));
    QVector<QSOValidationChange> committed;
    connect(&engine, &QSOValidationEngine::changesApplied, this,
            [&committed](const QVector<QSOValidationChange> &changes) { committed += changes; });
    QSignalSpy saved(&engine, &QSOValidationEngine::applyFinished);
    engine.applyChanges();
    QTRY_COMPARE(saved.count(), 1);
    QCOMPARE(record(9701).value("mode").toString(), QString("MFSK"));
    QCOMPARE(record(9701).value("submode").toString(), QString("FT4"));
    QSignalSpy updated(&engine, &QSOValidationEngine::resultsUpdated);
    engine.recheckQSOs(committed);
    QTRY_COMPARE(updated.count(), 1);
    for ( const QSOValidationItem &item : engine.results().items )
        QVERIFY(item.record.value("id").toInt() != 9701);
    QVERIFY(query.exec("DELETE FROM contacts WHERE id=9701"));
}

QTEST_GUILESS_MAIN(QSOValidationTest)
#include "tst_qsovalidation.moc"
