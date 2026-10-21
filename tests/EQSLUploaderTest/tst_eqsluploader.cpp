#include <QtTest>
#include <QHttpMultiPart>
#include <QNetworkReply>
#include <QPointer>
#include <QSqlField>
#include <QSqlRecord>

// Replace only the transport; the production uploader and ADIF generator run unchanged.
#define private public
#include "service/GenericQSOUploader.h"
#undef private
#include "service/eqsl/Eqsl.h"

class ScriptedReply : public QNetworkReply
{
public:
    explicit ScriptedReply(const QNetworkRequest &request, QObject *parent) : QNetworkReply(parent)
    {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly);
    }

    void complete(const QByteArray &response, int status = 200,
                  QNetworkReply::NetworkError error = QNetworkReply::NoError)
    {
        body = response;
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        if ( error != QNetworkReply::NoError )
            setError(error, QStringLiteral("Scripted network error"));
        setFinished(true);
        if ( !body.isEmpty() )
            emit readyRead();
        emit finished();
    }

    void abort() override
    {
        aborted = true;
        if ( !isFinished() )
            complete(QByteArray(), 0, QNetworkReply::OperationCanceledError);
    }

    qint64 bytesAvailable() const override
    {
        return body.size() - offset + QNetworkReply::bytesAvailable();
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
    explicit ScriptedNetwork(QObject *parent) : QNetworkAccessManager(parent)
    {
    }

    QList<QByteArray> requests;
    QList<QPointer<ScriptedReply>> replies;

protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *data) override
    {
        requests.append(data ? data->readAll() : QByteArray());
        ScriptedReply *reply = new ScriptedReply(request, this);
        replies.append(reply);
        return reply;
    }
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
        uploader.abortRequest();
    }

    EQSLUploader uploader;
    ScriptedNetwork *network;
};

class EQSLUploaderTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void sendsOneQsoPerRequest();
    void recordRejectionDoesNotDiscardOtherSuccesses();
    void classifiesReplies_data();
    void classifiesReplies();
    void preservesUploadSettings_data();
    void preservesUploadSettings();
    void cancelFromNotification_data();
    void cancelFromNotification();
    void abortIgnoresLateReplyAndAllowsRestart();
    void emptyListCompletesWithoutRequest();
    void networkFailurePreservesPreviousSuccess();
    void concurrentStartDoesNotReplaceActiveUpload();
    void releasesMultipartWithReply();

private:
    static QSqlRecord contact(qulonglong id, const QString &callsign);
};

void EQSLUploaderTest::initTestCase()
{
    QLoggingCategory::setFilterRules(QStringLiteral("*.debug=false\n*.info=false"));
}

QSqlRecord EQSLUploaderTest::contact(qulonglong id, const QString &callsign)
{
    QSqlRecord record;
    const QList<QPair<QString, QVariant>> values = {
        {"id", QVariant::fromValue(id)}, {"callsign", callsign},
        {"mode", "FT8"}, {"band", "20m"},
        {"start_time", QDateTime::fromString("2026-10-21T12:00:00Z", Qt::ISODate)},
        {"qslmsg", "Original message"}, {"comment", "Operator comment"}
    };
    for ( const auto &value : values )
    {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        QSqlField field(value.first, value.second.type());
#else
        QSqlField field(value.first, value.second.metaType());
#endif
        field.setValue(value.second);
        record.append(field);
    }
    return record;
}

void EQSLUploaderTest::sendsOneQsoPerRequest()
{
    UploadFixture fixture;
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA"), contact(12, "OK1BBB")}, {});
    QCOMPARE(fixture.network->requests.size(), 1);
    QVERIFY(fixture.network->requests.first().contains("OK1AAA"));
    QVERIFY(!fixture.network->requests.first().contains("OK1BBB"));
    fixture.network->replies.first()->complete("Result: 1 out of 1 records added<BR>");
    QTRY_COMPARE(fixture.network->requests.size(), 2);
    QVERIFY(fixture.network->requests.last().contains("OK1BBB"));
}

void EQSLUploaderTest::recordRejectionDoesNotDiscardOtherSuccesses()
{
    UploadFixture fixture;
    QSignalSpy uploaded(&fixture.uploader, &GenericQSOUploader::uploadedQSO);
    QSignalSpy finished(&fixture.uploader, &GenericQSOUploader::uploadFinished);
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA"), contact(12, "OK1BBB"), contact(13, "OK1CCC")}, {});
    fixture.network->replies.at(0)->complete("Result: 1 out of 1 records added<BR>");
    QTRY_COMPARE(uploaded.size(), 1);
    QTRY_COMPARE(fixture.network->requests.size(), 2);
    fixture.network->replies.at(1)->complete("Warning: Y=2026 M=10 D=21 Bad Mode: BAD<BR>Result: 0 out of 1 records added<BR>");
    QTRY_COMPARE(fixture.network->requests.size(), 3);
    fixture.network->replies.at(2)->complete("Result: 1 out of 1 records added<BR>");
    QTRY_COMPARE(uploaded.size(), 2);
    QTRY_COMPARE(errors.size(), 1);
    QCOMPARE(finished.size(), 0);
    QCOMPARE(uploaded.at(0).at(0).toULongLong(), qulonglong(11));
    QCOMPARE(uploaded.at(1).at(0).toULongLong(), qulonglong(13));
    QCOMPARE(fixture.uploader.getUploadSummary(), QString("eQSL: 2 added, 0 already present, 1 rejected, 0 not processed."));
    QVERIFY(fixture.uploader.getUploadDetails().join("\n").contains("OK1BBB"));
    QVERIFY(fixture.uploader.getUploadDetails().join("\n").contains("Bad Mode"));
}

void EQSLUploaderTest::classifiesReplies_data()
{
    QTest::addColumn<QByteArray>("body");
    QTest::addColumn<bool>("accepted");
    QTest::addColumn<bool>("duplicate");
    QTest::addColumn<bool>("fatal");
    QTest::newRow("accepted") << QByteArray("Result: 1 out of 1 records added<BR>") << true << false << false;
    QTest::newRow("accepted-caution") << QByteArray("Caution: ProgramID or Logger not found<br/>Result: 1 out of 1 records added") << true << false << false;
    QTest::newRow("accepted-satellite-warning") << QByteArray("Warning: Sat_Name not found: TEST<br>Result: 1 out of 1 records added") << true << false << false;
    QTest::newRow("duplicate") << QByteArray("Warning: Y=2026 M=10 D=21 Bad record: Duplicate<BR>Result: 0 out of 1 records added") << false << true << false;
    QTest::newRow("duplicate-without-result") << QByteArray("Warning: Y=2026 M=10 D=21 Bad record: Duplicate<BR>") << false << true << false;
    QTest::newRow("rejected") << QByteArray("Warning: Y=2026 M=10 D=21 Bad Band/Freq: 99m<BR>Result: 0 out of 1 records added") << false << false << false;
    QTest::newRow("rejected-without-result") << QByteArray("Warning: Bad QSO Date: 20261321<BR>") << false << false << false;
    QTest::newRow("account-date") << QByteArray("Error: No match on eQSL_User/eQSL_Pswd for date 20261021 1200<BR>") << false << false << false;
    QTest::newRow("ambiguous-account-date") << QByteArray("Error: Multiple accounts match eQSL_User/eQSL_Pswd for date 20261021 1200<BR>") << false << false << false;
    QTest::newRow("zero-accepted") << QByteArray("Result: 0 out of 1 records added") << false << false << false;
    QTest::newRow("authentication") << QByteArray("Error: No match on eQSL_User/eQSL_Pswd<BR>") << false << false << true;
    QTest::newRow("maintenance") << QByteArray("Error: The system is down until tomorrow<BR>") << false << false << true;
    QTest::newRow("error-overrides-result") << QByteArray("Result: 1 out of 1 records added<br>Error: File not saved") << false << false << true;
    QTest::newRow("duplicate-conflicts-with-success") << QByteArray("Warning: Y=2026 M=10 D=21 Bad record: Duplicate<BR>Result: 1 out of 1 records added") << false << false << true;
    QTest::newRow("rejection-conflicts-with-success") << QByteArray("Warning: Y=2026 M=10 D=21 Bad Mode: BAD<BR>Result: 1 out of 1 records added") << false << false << true;
    QTest::newRow("mode-named-duplicate") << QByteArray("Warning: Y=2026 M=10 D=21 Bad Mode: Duplicate<BR>Result: 0 out of 1 records added") << false << false << false;
    QTest::newRow("partial-batch-response") << QByteArray("Result: 1 out of 2 records added") << false << false << true;
    QTest::newRow("multiple-results") << QByteArray("Result: 1 out of 1 records added<br>Result: 0 out of 1 records added") << false << false << true;
    QTest::newRow("invalid-count") << QByteArray("Result: 99999999999999999999 out of 1 records added") << false << false << true;
    QTest::newRow("unrecognized-warning") << QByteArray("Warning: Unexpected service condition<BR>") << false << false << true;
    QTest::newRow("caution-alone") << QByteArray("Caution: ProgramID or Logger not found") << false << false << true;
    QTest::newRow("html-error-page") << QByteArray("<html><body>Temporarily unavailable</body></html>") << false << false << true;
}

void EQSLUploaderTest::classifiesReplies()
{
    QFETCH(QByteArray, body);
    QFETCH(bool, accepted);
    QFETCH(bool, duplicate);
    QFETCH(bool, fatal);
    UploadFixture fixture;
    QSignalSpy uploaded(&fixture.uploader, &GenericQSOUploader::uploadedQSO);
    QSignalSpy finished(&fixture.uploader, &GenericQSOUploader::uploadFinished);
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    QSignalSpy progress(&fixture.uploader, &EQSLUploader::uploadProgress);
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA"), contact(12, "OK1BBB")}, {});
    fixture.network->replies.at(0)->complete(body);
    QTRY_COMPARE(fixture.network->requests.size(), fatal ? 1 : 2);
    QCOMPARE(uploaded.size(), (accepted || duplicate) ? 1 : 0);
    if ( !uploaded.isEmpty() )
    {
        QCOMPARE(uploaded.first().at(0).toULongLong(), qulonglong(11));
        QCOMPARE(uploaded.first().at(1).toBool(), !duplicate);
    }
    if ( fatal )
    {
        QTRY_COMPARE(errors.size(), 1);
        QCOMPARE(finished.size(), 0);
        QCOMPARE(progress.size(), 0);
        QCOMPARE(fixture.uploader.getUploadSummary(), QString("eQSL: 0 added, 0 already present, 0 rejected, 2 not processed."));
    }
    else
    {
        QCOMPARE(progress.size(), 1);
        QCOMPARE(progress.first().at(0).toInt(), 1);
        fixture.network->replies.at(1)->complete("Result: 1 out of 1 records added<BR>");
        const bool rejected = !accepted && !duplicate;
        QTRY_COMPARE(errors.size() + finished.size(), 1);
        QCOMPARE(errors.size(), rejected ? 1 : 0);
        QCOMPARE(finished.size(), rejected ? 0 : 1);
        QCOMPARE(uploaded.size(), rejected ? 1 : 2);
        QCOMPARE(progress.last().at(0).toInt(), 2);
    }
}

void EQSLUploaderTest::preservesUploadSettings_data()
{
    QTest::addColumn<bool>("disabled");
    QTest::addColumn<bool>("comment");
    QTest::addColumn<QByteArray>("message");
    QTest::newRow("none") << true << false << QByteArray();
    QTest::newRow("qsl-message") << false << false << QByteArray("Original message");
    QTest::newRow("comment") << false << true << QByteArray("Operator comment");
}

void EQSLUploaderTest::preservesUploadSettings()
{
    QFETCH(bool, disabled);
    QFETCH(bool, comment);
    QFETCH(QByteArray, message);
    UploadFixture fixture;
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA"), contact(12, "OK1BBB")},
                                   EQSLUploader::generateUploadConfigMap("Portable", disabled, comment));
    fixture.network->replies.first()->complete("Result: 1 out of 1 records added<BR>");
    QTRY_COMPARE(fixture.network->requests.size(), 2);
    for ( const QByteArray &request : fixture.network->requests )
    {
        QVERIFY(request.contains("Portable"));
        QCOMPARE(request.count("<eor>"), 1);
        QCOMPARE(request.contains("<qslmsg:"), !disabled);
        if ( !disabled )
            QVERIFY(request.contains(message));
        QVERIFY(!request.contains("<comment:"));
    }
}

void EQSLUploaderTest::cancelFromNotification_data()
{
    QTest::addColumn<int>("count");
    QTest::addColumn<bool>("fromProgress");
    QTest::newRow("status-with-remaining-qso") << 2 << false;
    QTest::newRow("status-on-last-qso") << 1 << false;
    QTest::newRow("progress-with-remaining-qso") << 2 << true;
    QTest::newRow("progress-on-last-qso") << 1 << true;
}

void EQSLUploaderTest::cancelFromNotification()
{
    QFETCH(int, count);
    QFETCH(bool, fromProgress);
    UploadFixture fixture;
    QSignalSpy finished(&fixture.uploader, &GenericQSOUploader::uploadFinished);
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    if ( fromProgress )
        connect(&fixture.uploader, &EQSLUploader::uploadProgress, &fixture.uploader, &EQSLUploader::abortRequest);
    else
        connect(&fixture.uploader, &GenericQSOUploader::uploadedQSO, &fixture.uploader, &EQSLUploader::abortRequest);
    QList<QSqlRecord> contacts = {contact(11, "OK1AAA")};
    if ( count > 1 )
        contacts.append(contact(12, "OK1BBB"));
    fixture.uploader.uploadQSOList(contacts, {});
    fixture.network->replies.first()->complete("Result: 1 out of 1 records added<BR>");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(fixture.network->requests.size(), 1);
    QCOMPARE(finished.size(), 0);
    QCOMPARE(errors.size(), 0);
}

void EQSLUploaderTest::abortIgnoresLateReplyAndAllowsRestart()
{
    UploadFixture fixture;
    QSignalSpy uploaded(&fixture.uploader, &GenericQSOUploader::uploadedQSO);
    QSignalSpy finished(&fixture.uploader, &GenericQSOUploader::uploadFinished);
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA"), contact(12, "OK1BBB")}, {});
    ScriptedReply *oldReply = fixture.network->replies.first();
    fixture.uploader.abortRequest();
    QVERIFY(oldReply->aborted);
    fixture.uploader.uploadQSOList({contact(13, "OK1CCC")}, {});
    fixture.uploader.onNetworkReply(oldReply);
    fixture.network->replies.last()->complete("Result: 1 out of 1 records added<BR>");
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(uploaded.size(), 1);
    QCOMPARE(uploaded.first().at(0).toULongLong(), qulonglong(13));
    QCOMPARE(errors.size(), 0);
    QCOMPARE(fixture.network->requests.size(), 2);
}

void EQSLUploaderTest::emptyListCompletesWithoutRequest()
{
    UploadFixture fixture;
    QSignalSpy finished(&fixture.uploader, &GenericQSOUploader::uploadFinished);
    fixture.uploader.uploadQSOList({}, {});
    QCOMPARE(finished.size(), 1);
    QCOMPARE(fixture.network->requests.size(), 0);
    QCOMPARE(fixture.uploader.getUploadSummary(), QString("eQSL: 0 added, 0 already present, 0 rejected, 0 not processed."));
}

void EQSLUploaderTest::networkFailurePreservesPreviousSuccess()
{
    UploadFixture fixture;
    QSignalSpy uploaded(&fixture.uploader, &GenericQSOUploader::uploadedQSO);
    QSignalSpy errors(&fixture.uploader, &GenericQSOUploader::uploadError);
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA"), contact(12, "OK1BBB"), contact(13, "OK1CCC")}, {});
    fixture.network->replies.at(0)->complete("Result: 1 out of 1 records added<BR>");
    QTRY_COMPARE(fixture.network->requests.size(), 2);
    fixture.network->replies.at(1)->complete({}, 0, QNetworkReply::RemoteHostClosedError);
    QTRY_COMPARE(errors.size(), 1);
    QCOMPARE(uploaded.size(), 1);
    QCOMPARE(fixture.network->requests.size(), 2);
    QCOMPARE(fixture.uploader.getUploadSummary(), QString("eQSL: 1 added, 0 already present, 0 rejected, 2 not processed."));
}

void EQSLUploaderTest::concurrentStartDoesNotReplaceActiveUpload()
{
    UploadFixture fixture;
    QSignalSpy uploaded(&fixture.uploader, &GenericQSOUploader::uploadedQSO);
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA"), contact(12, "OK1BBB")}, {});
    fixture.uploader.uploadQSOList({contact(13, "OK1CCC")}, {});
    QCOMPARE(fixture.network->requests.size(), 1);
    fixture.network->replies.first()->complete("Result: 1 out of 1 records added<BR>");
    QTRY_COMPARE(fixture.network->requests.size(), 2);
    QVERIFY(fixture.network->requests.last().contains("OK1BBB"));
    QCOMPARE(uploaded.first().at(0).toULongLong(), qulonglong(11));
}

void EQSLUploaderTest::releasesMultipartWithReply()
{
    UploadFixture fixture;
    fixture.uploader.uploadQSOList({contact(11, "OK1AAA")}, {});
    QPointer<QHttpMultiPart> multipart = fixture.network->replies.first()->findChild<QHttpMultiPart *>();
    QVERIFY(!multipart.isNull());
    fixture.network->replies.first()->complete("Result: 1 out of 1 records added<BR>");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(multipart.isNull());
}

QTEST_GUILESS_MAIN(EQSLUploaderTest)
#include "tst_eqsluploader.moc"
