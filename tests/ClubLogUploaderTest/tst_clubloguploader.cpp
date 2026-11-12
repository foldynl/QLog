#include <QtTest>
#include <QNetworkReply>
#include <QPointer>
#include <QSqlError>
#include <QSqlField>
#include <QUrlQuery>

// Replace transport only; run the production uploader, ADIF export and SQL writes.
#define private public
#include "service/GenericQSOUploader.h"
#undef private
#include "service/clublog/ClubLog.h"

extern bool instantUploadEnabled;

class ScriptedReply : public QNetworkReply
{
public:
    ScriptedReply(const QNetworkRequest &request, QObject *parent) : QNetworkReply(parent)
    {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly);
    }

    void complete(int status = 200, const QByteArray &response = QByteArray())
    {
        body = response;
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        if ( status >= 400 )
            setError(QNetworkReply::ContentAccessDenied, QStringLiteral("Scripted rejection"));
        setFinished(true);
        emit finished();
    }

    void abort() override
    {
        aborted = true;
        setError(QNetworkReply::OperationCanceledError, QStringLiteral("Scripted cancellation"));
        setFinished(true);
        emit finished();
    }

    bool aborted = false;

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        const qint64 size = qMin(maxSize, qint64(body.size()) - offset);
        if ( size <= 0 )
            return -1;
        memcpy(data, body.constData() + offset, size);
        offset += size;
        return size;
    }

private:
    QByteArray body;
    qint64 offset = 0;
};

class ScriptedNetwork : public QNetworkAccessManager
{
public:
    explicit ScriptedNetwork(QObject *parent) : QNetworkAccessManager(parent) {}
    QList<QUrl> urls;
    QList<QUrlQuery> bodies;
    QList<QPointer<ScriptedReply>> replies;

protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *data) override
    {
        urls.append(request.url());
        bodies.append(QUrlQuery(QString::fromUtf8(data->readAll())));
        ScriptedReply *reply = new ScriptedReply(request, this);
        replies.append(reply);
        return reply;
    }
};

class ClubLogUploaderTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanupTestCase();
    void ordinaryChangesRemainModified();
    void replacesOriginalIdentity_data();
    void replacesOriginalIdentity();
    void disabledAndNoStatusDoNotUpload();
    void deleteFailureDoesNotInsert();
    void insertFailureStopsQueuedChanges();
    void typedDateTimeIsMarkedUploaded();
    void newQSOIsMarkedUploaded();
    void batchUploadLeavesStatusToCaller();
    void statusWriteFailureIsReported();
    void cancellationStopsQueuedChanges();
    void serializesRepeatedIdentityChanges();
    void serializesRepeatedLogChanges();
    void laterOrdinaryEditRemainsModified();
    void operatorFallback_data();
    void operatorFallback();
    void newQSOUsesOperatorFallback();
    void deletionUsesOperatorFallback();
    void forbiddenDisablesRealtime_data();
    void forbiddenDisablesRealtime();
    void serverFailureKeepsRealtimeEnabled();
    void forbiddenBatchKeepsRealtimeEnabled();
    void replacesCommittedValidationChange_data();
    void replacesCommittedValidationChange();

private:
    QSqlRecord original;
    void save(const QSqlRecord &record);
    QString status() const;
};

class UploadFixture
{
public:
    UploadFixture() : network(new ScriptedNetwork(&uploader))
    {
        uploader.nam = network;
        QObject::connect(network, &QNetworkAccessManager::finished,
                         &uploader, &GenericQSOUploader::onNetworkReply);
    }
    ~UploadFixture()
    {
        QObject::disconnect(network, nullptr, &uploader, nullptr);
        uploader.abortRequest();
    }
    ClubLogUploader uploader;
    ScriptedNetwork *network;
};

void ClubLogUploaderTest::initTestCase()
{
    QLoggingCategory::setFilterRules(QStringLiteral("*.debug=false"));
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(":memory:");
    QVERIFY(db.open());
    QStringList fields = ClubLogUploader::uploadedFields;
    fields << "station_callsign" << "clublog_qso_upload_status" << "clublog_qso_upload_date";
    QStringList columns = {"id INTEGER PRIMARY KEY"};
    for ( const QString &field : fields )
        columns << field + " TEXT";
    QSqlQuery query;
    QVERIFY2(query.exec("CREATE TABLE contacts(" + columns.join(',') + ")"), qPrintable(query.lastError().text()));
}

void ClubLogUploaderTest::init()
{
    instantUploadEnabled = true;
    QSqlQuery query;
    QVERIFY(query.exec("DROP TRIGGER IF EXISTS reject_upload_status"));
    QVERIFY(query.exec("DELETE FROM contacts"));
    QVERIFY(query.exec("INSERT INTO contacts(id,callsign,start_time,band,mode,station_callsign,notes,clublog_qso_upload_status) "
                       "VALUES(1,'W1AW','2026-10-21T12:00:00Z','20m','CW','OK1ABC','original','Y')"));
    QVERIFY(query.exec("SELECT * FROM contacts WHERE id=1"));
    QVERIFY(query.next());
    original = query.record();
}

void ClubLogUploaderTest::cleanupTestCase()
{
    original.clear();
    QSqlDatabase::database().close();
    QSqlDatabase::removeDatabase(QSqlDatabase::defaultConnection);
}

void ClubLogUploaderTest::save(const QSqlRecord &record)
{
    QStringList assignments;
    for ( int i = 0; i < record.count(); ++i )
        if ( record.fieldName(i) != "id" && record.fieldName(i) != "clublog_qso_upload_status" )
            assignments << record.fieldName(i) + "=?";
    QSqlQuery query;
    QVERIFY(query.prepare("UPDATE contacts SET " + assignments.join(',') + ",clublog_qso_upload_status='M' WHERE id=1"));
    int binding = 0;
    for ( int i = 0; i < record.count(); ++i )
        if ( record.fieldName(i) != "id" && record.fieldName(i) != "clublog_qso_upload_status" )
            query.bindValue(binding++, record.value(i));
    QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
}

QString ClubLogUploaderTest::status() const
{
    QSqlQuery query("SELECT clublog_qso_upload_status FROM contacts WHERE id=1");
    return query.next() ? query.value(0).toString() : QString();
}

void ClubLogUploaderTest::ordinaryChangesRemainModified()
{
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue("notes", "edited");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    QCOMPARE(fixture.network->urls.size(), 0);
    QCOMPARE(status(), QString("M"));
}

void ClubLogUploaderTest::replacesOriginalIdentity_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("value");
    QTest::newRow("callsign") << "callsign" << "W2AW";
    QTest::newRow("time") << "start_time" << "2026-10-21T13:00:00Z";
    QTest::newRow("band") << "band" << "40m";
    QTest::newRow("mode") << "mode" << "SSB";
    QTest::newRow("own-log") << "station_callsign" << "OK2ABC";
}

void ClubLogUploaderTest::replacesOriginalIdentity()
{
    QFETCH(QString, field);
    QFETCH(QString, value);
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue(field, value);
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(fixture.network->urls.at(0).path(), QString("/delete.php"));
    const QUrlQuery deletion = fixture.network->bodies.at(0);
    QCOMPARE(deletion.queryItemValue("dxcall"), QString("W1AW"));
    QCOMPARE(deletion.queryItemValue("datetime"), QString("2026-10-21 12:00:00"));
    QCOMPARE(deletion.queryItemValue("bandid"), QString("20"));
    QCOMPARE(deletion.queryItemValue("callsign"), QString("OK1ABC"));
    fixture.network->replies.at(0)->complete();
    QCOMPARE(fixture.network->urls.size(), 2);
    QCOMPARE(fixture.network->urls.at(1).path(), QString("/realtime.php"));
    const QUrlQuery insertion = fixture.network->bodies.at(1);
    QCOMPARE(insertion.queryItemValue("callsign"), field == "station_callsign" ? value : QString("OK1ABC"));
    const QString adif = insertion.queryItemValue("adif", QUrl::FullyDecoded);
    QVERIFY(adif.contains(field == "callsign" ? "W2AW" : "W1AW"));
    if ( field == "start_time" ) QVERIFY(adif.contains("130000"));
    if ( field == "mode" || field == "band" ) QVERIFY(adif.contains(value));
    QCOMPARE(status(), QString("M"));
    fixture.network->replies.at(1)->complete();
    QCOMPARE(status(), QString("Y"));
}

void ClubLogUploaderTest::disabledAndNoStatusDoNotUpload()
{
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue("callsign", "W2AW");
    instantUploadEnabled = false;
    fixture.uploader.updateQSOImmediately(changed);
    instantUploadEnabled = true;
    changed.setValue("clublog_qso_upload_status", "N");
    fixture.uploader.updateQSOImmediately(changed);
    QCOMPARE(fixture.network->urls.size(), 0);
}

void ClubLogUploaderTest::deleteFailureDoesNotInsert()
{
    UploadFixture fixture;
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    QSqlRecord changed = original;
    changed.setValue("start_time", "2026-10-21T13:00:00Z");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    fixture.network->replies.at(0)->complete(403);
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(errors.size(), 1);
    QCOMPARE(status(), QString("M"));
}

void ClubLogUploaderTest::serializesRepeatedIdentityChanges()
{
    UploadFixture fixture;
    QSqlRecord first = original;
    first.setValue("start_time", "2026-10-21T13:00:00Z");
    fixture.uploader.updateQSOImmediately(first);
    save(first);
    QSqlRecord second = first;
    second.setValue("start_time", "2026-10-21T14:00:00Z");
    fixture.uploader.updateQSOImmediately(second);
    save(second);
    QCOMPARE(fixture.network->urls.size(), 1);
    fixture.network->replies.at(0)->complete();
    fixture.network->replies.at(1)->complete();
    QCOMPARE(status(), QString("M"));
    QCOMPARE(fixture.network->urls.size(), 3);
    QCOMPARE(fixture.network->bodies.at(2).queryItemValue("datetime"), QString("2026-10-21 13:00:00"));
    fixture.network->replies.at(2)->complete();
    QVERIFY(fixture.network->bodies.at(3).queryItemValue("adif", QUrl::FullyDecoded).contains("140000"));
    fixture.network->replies.at(3)->complete();
    QCOMPARE(status(), QString("Y"));
}

void ClubLogUploaderTest::insertFailureStopsQueuedChanges()
{
    UploadFixture fixture;
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    QSqlRecord changed = original;
    changed.setValue("start_time", "2026-10-21T13:00:00Z");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    changed.setValue("start_time", "2026-10-21T14:00:00Z");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    fixture.network->replies.at(0)->complete();
    fixture.network->replies.at(1)->complete(403);
    QCOMPARE(fixture.network->urls.size(), 2);
    QCOMPARE(errors.size(), 1);
    QCOMPARE(status(), QString("M"));
}

void ClubLogUploaderTest::typedDateTimeIsMarkedUploaded()
{
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue("start_time", QDateTime::fromString("2026-10-21T13:00:00Z", Qt::ISODate));
    changed.setValue("qsl_rdate", QDate(2026, 10, 20));
    changed.setValue("qsl_sdate", QDate(2026, 10, 21));
    changed.setValue("freq", 14.025);
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    fixture.network->replies.at(0)->complete();
    fixture.network->replies.at(1)->complete();
    QCOMPARE(status(), QString("Y"));
}

void ClubLogUploaderTest::newQSOIsMarkedUploaded()
{
    UploadFixture fixture;
    QSqlQuery query;
    QVERIFY(query.exec("UPDATE contacts SET clublog_qso_upload_status='N' WHERE id=1"));
    original.setValue("clublog_qso_upload_status", "N");
    fixture.uploader.insertQSOImmediately(original);
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(fixture.network->urls.first().path(), QString("/realtime.php"));
    fixture.network->replies.first()->complete();
    QCOMPARE(status(), QString("Y"));
}

void ClubLogUploaderTest::batchUploadLeavesStatusToCaller()
{
    UploadFixture fixture;
    QSignalSpy finished(&fixture.uploader, &GenericQSOUploader::uploadFinished);
    save(original);
    fixture.uploader.uploadQSOList({original}, ClubLogUploader::generateUploadConfigMap("OK1ABC", false));
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(fixture.network->urls.first().path(), QString("/putlogs.php"));
    fixture.network->replies.first()->complete();
    QCOMPARE(finished.size(), 1);
    QCOMPARE(status(), QString("M"));
}

void ClubLogUploaderTest::statusWriteFailureIsReported()
{
    UploadFixture fixture;
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    QSignalSpy uploaded(&fixture.uploader, &GenericQSOUploader::uploadedQSO);
    QSqlRecord changed = original;
    changed.setValue("callsign", "W2AW");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    QSqlQuery query;
    QVERIFY(query.exec("CREATE TRIGGER reject_upload_status BEFORE UPDATE OF clublog_qso_upload_status ON contacts "
                       "WHEN NEW.clublog_qso_upload_status='Y' BEGIN SELECT RAISE(ABORT,'Scripted write failure'); END"));
    fixture.network->replies.at(0)->complete();
    fixture.network->replies.at(1)->complete();
    QCOMPARE(errors.size(), 1);
    QCOMPARE(uploaded.size(), 0);
    QCOMPARE(status(), QString("M"));
}

void ClubLogUploaderTest::serializesRepeatedLogChanges()
{
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue("station_callsign", "OK2ABC");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    changed.setValue("notes", "edited between log changes");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    changed.setValue("station_callsign", "OK3ABC");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(fixture.network->bodies.at(0).queryItemValue("callsign"), QString("OK1ABC"));
    fixture.network->replies.at(0)->complete();
    QCOMPARE(fixture.network->bodies.at(1).queryItemValue("callsign"), QString("OK2ABC"));
    fixture.network->replies.at(1)->complete();
    QCOMPARE(status(), QString("M"));
    QCOMPARE(fixture.network->bodies.at(2).queryItemValue("callsign"), QString("OK2ABC"));
    fixture.network->replies.at(2)->complete();
    QCOMPARE(fixture.network->bodies.at(3).queryItemValue("callsign"), QString("OK3ABC"));
    QVERIFY(fixture.network->bodies.at(3).queryItemValue("adif", QUrl::FullyDecoded).contains("edited between log changes"));
    fixture.network->replies.at(3)->complete();
    QCOMPARE(status(), QString("Y"));
}

void ClubLogUploaderTest::cancellationStopsQueuedChanges()
{
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue("start_time", "2026-10-21T13:00:00Z");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    changed.setValue("start_time", "2026-10-21T14:00:00Z");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    fixture.uploader.abortRequest();
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(status(), QString("M"));
}

void ClubLogUploaderTest::laterOrdinaryEditRemainsModified()
{
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue("start_time", "2026-10-21T13:00:00Z");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    changed.setValue("notes", "edited after request");
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    fixture.network->replies.at(0)->complete();
    fixture.network->replies.at(1)->complete();
    QCOMPARE(fixture.network->urls.size(), 2);
    QCOMPARE(status(), QString("M"));
}

void ClubLogUploaderTest::operatorFallback_data()
{
    QTest::addColumn<QString>("oldStation");
    QTest::addColumn<QString>("oldOperator");
    QTest::addColumn<QString>("newStation");
    QTest::addColumn<QString>("newOperator");
    QTest::addColumn<QString>("oldTarget");
    QTest::addColumn<QString>("newTarget");
    QTest::newRow("operator-with-station") << "OK1ABC" << "OK2ABC" << "OK1ABC" << "OK3ABC" << "OK1ABC" << "OK1ABC";
    QTest::newRow("null-station") << QString() << "OK1ABC" << QString() << "OK2ABC" << "OK1ABC" << "OK2ABC";
    QTest::newRow("empty-station") << "" << "OK1ABC" << "" << "OK2ABC" << "OK1ABC" << "OK2ABC";
    QTest::newRow("blank-station") << "  " << " ok1abc " << " " << " ok2abc " << "OK1ABC" << "OK2ABC";
    QTest::newRow("station-added") << "" << "OK1ABC" << "OK2ABC" << "OK1ABC" << "OK1ABC" << "OK2ABC";
    QTest::newRow("station-removed") << "OK1ABC" << "OK2ABC" << "" << "OK2ABC" << "OK1ABC" << "OK2ABC";
    QTest::newRow("same-target") << "OK1ABC" << "OK1ABC" << "" << "OK1ABC" << "OK1ABC" << "OK1ABC";
    QTest::newRow("same-target-format") << " ok1abc " << "OK2ABC" << "OK1ABC" << "OK2ABC" << "OK1ABC" << "OK1ABC";
}

void ClubLogUploaderTest::operatorFallback()
{
    QFETCH(QString, oldStation);
    QFETCH(QString, oldOperator);
    QFETCH(QString, newStation);
    QFETCH(QString, newOperator);
    QFETCH(QString, oldTarget);
    QFETCH(QString, newTarget);
    original.setValue("station_callsign", oldStation);
    original.setValue("operator", oldOperator);
    save(original);
    UploadFixture fixture;
    QSqlRecord changed = original;
    changed.setValue("station_callsign", newStation);
    changed.setValue("operator", newOperator);
    fixture.uploader.updateQSOImmediately(changed);
    save(changed);
    if ( oldTarget == newTarget )
    {
        QCOMPARE(fixture.network->urls.size(), 0);
        QCOMPARE(status(), QString("M"));
        return;
    }
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(fixture.network->urls.first().path(), QString("/delete.php"));
    QCOMPARE(fixture.network->bodies.first().queryItemValue("callsign"), oldTarget);
    fixture.network->replies.first()->complete();
    QCOMPARE(fixture.network->urls.size(), 2);
    QCOMPARE(fixture.network->bodies.at(1).queryItemValue("callsign"), newTarget);
    fixture.network->replies.at(1)->complete();
    QCOMPARE(status(), QString("Y"));
}

void ClubLogUploaderTest::newQSOUsesOperatorFallback()
{
    original.setValue("station_callsign", QString());
    original.setValue("operator", " ok1abc ");
    save(original);
    UploadFixture fixture;
    fixture.uploader.insertQSOImmediately(original);
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(fixture.network->bodies.first().queryItemValue("callsign"), QString("OK1ABC"));
    fixture.network->replies.first()->complete();
    QCOMPARE(status(), QString("Y"));
}

void ClubLogUploaderTest::deletionUsesOperatorFallback()
{
    original.setValue("station_callsign", QString());
    original.setValue("operator", "OK1ABC");
    UploadFixture fixture;
    fixture.uploader.deleteQSOImmediately(original);
    QCOMPARE(fixture.network->urls.size(), 1);
    QCOMPARE(fixture.network->urls.first().path(), QString("/delete.php"));
    QCOMPARE(fixture.network->bodies.first().queryItemValue("callsign"), QString("OK1ABC"));
}

void ClubLogUploaderTest::forbiddenDisablesRealtime_data()
{
    QTest::addColumn<int>("command");
    QTest::newRow("insert") << int(ClubLogUploader::INSERT_QSO);
    QTest::newRow("update") << int(ClubLogUploader::UPDATE_QSO);
    QTest::newRow("delete") << int(ClubLogUploader::DELETE_QSO);
}

void ClubLogUploaderTest::forbiddenDisablesRealtime()
{
    QFETCH(int, command);
    UploadFixture fixture;
    save(original);
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    QSignalSpy uploaded(&fixture.uploader, &GenericQSOUploader::uploadedQSO);
    QSqlRecord changed = original;
    changed.setValue("callsign", "W2AW");
    if ( command == ClubLogUploader::UPDATE_QSO )
        fixture.uploader.updateQSOImmediately(changed);
    else
        QVERIFY(fixture.uploader.sendRealtimeRequest(static_cast<ClubLogUploader::OnlineUploadCommand>(command), original, "OK1ABC"));
    fixture.uploader.insertQSOImmediately(original);
    QCOMPARE(fixture.network->urls.size(), 2);
    fixture.network->replies.first()->complete(403, "Access denied: <account>");
    QVERIFY(!instantUploadEnabled);
    QVERIFY(fixture.network->replies.at(1)->aborted);
    QCOMPARE(errors.size(), 1);
    const QString error = errors.first().first().toString();
    QVERIFY(error.contains("OK1ABC"));
    QVERIFY(error.contains("&lt;account&gt;"));
    // A reply may have finished before cancellation and deliver its notification later.
    fixture.network->replies.at(1)->complete(403);
    fixture.uploader.onNetworkReply(fixture.network->replies.at(1));
    QCOMPARE(errors.size(), 1);
    QCOMPARE(uploaded.size(), 0);
    QCOMPARE(status(), QString("M"));
    fixture.uploader.insertQSOImmediately(original);
    fixture.uploader.updateQSOImmediately(changed);
    fixture.uploader.deleteQSOImmediately(original);
    QCOMPARE(fixture.network->urls.size(), 2);
    {
        UploadFixture restarted;
        restarted.uploader.insertQSOImmediately(original);
        QVERIFY(restarted.network->urls.isEmpty());
    }
    // Manual batches remain available while realtime uploads are disabled.
    fixture.uploader.uploadQSOList({original}, ClubLogUploader::generateUploadConfigMap("OK1ABC", false));
    QCOMPARE(fixture.network->urls.size(), 3);
    fixture.network->replies.last()->complete();
    instantUploadEnabled = true;
    fixture.uploader.insertQSOImmediately(original);
    QCOMPARE(fixture.network->urls.size(), 4);
    fixture.network->replies.last()->complete();
}

void ClubLogUploaderTest::serverFailureKeepsRealtimeEnabled()
{
    UploadFixture fixture;
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    fixture.uploader.insertQSOImmediately(original);
    fixture.network->replies.first()->complete(500);
    QVERIFY(instantUploadEnabled);
    QCOMPARE(errors.size(), 1);
    fixture.uploader.insertQSOImmediately(original);
    QCOMPARE(fixture.network->urls.size(), 2);
    fixture.network->replies.last()->complete();
}

void ClubLogUploaderTest::forbiddenBatchKeepsRealtimeEnabled()
{
    UploadFixture fixture;
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    fixture.uploader.uploadQSOList({original}, ClubLogUploader::generateUploadConfigMap("OK1ABC", false));
    fixture.network->replies.first()->complete(403);
    QVERIFY(instantUploadEnabled);
    QCOMPARE(errors.size(), 1);
}

void ClubLogUploaderTest::replacesCommittedValidationChange_data()
{
    QTest::addColumn<int>("retainedID");
    QTest::newRow("same-qso") << 1;
    QTest::newRow("removed-duplicate") << 2;
}

void ClubLogUploaderTest::replacesCommittedValidationChange()
{
    QFETCH(int, retainedID);
    UploadFixture fixture;
    QSqlRecord first = original;
    first.setValue("id", retainedID);
    first.setValue("notes", "validated");
    QSqlQuery query;
    QVERIFY(query.prepare("UPDATE contacts SET id=?,notes='validated',clublog_qso_upload_status='M' WHERE id=1"));
    query.addBindValue(retainedID);
    QVERIFY(query.exec());
    // Validation supplies both snapshots after its database transaction commits.
    fixture.uploader.replaceQSOImmediately(original, first);
    QSqlRecord second = first;
    second.setValue("notes", "validated again");
    QVERIFY(query.exec("UPDATE contacts SET notes='validated again'"));
    fixture.uploader.replaceQSOImmediately(first, second);
    QCOMPARE(fixture.network->urls.size(), 1);
    fixture.network->replies.at(0)->complete();
    QCOMPARE(fixture.network->urls.size(), 2);
    fixture.network->replies.at(1)->complete();
    QCOMPARE(fixture.network->urls.size(), 3);
    fixture.network->replies.at(2)->complete();
    QCOMPARE(fixture.network->urls.size(), 4);
    QVERIFY(fixture.network->bodies.at(3).queryItemValue("adif", QUrl::FullyDecoded).contains("validated again"));
    fixture.network->replies.at(3)->complete();
    QVERIFY(query.exec("SELECT clublog_qso_upload_status FROM contacts"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("Y"));
}

QTEST_GUILESS_MAIN(ClubLogUploaderTest)
#include "tst_clubloguploader.moc"
