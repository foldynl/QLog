#include <QNetworkAccessManager>
#include <QUrl>
#include <QUrlQuery>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QHttpMultiPart>
#include <QSqlError>
#include <QSqlField>
#include <QTimeZone>
#include "ClubLog.h"
#include "core/debug.h"
#include "core/CredentialStore.h"
#include "core/LogParam.h"
#include "data/Data.h"

MODULE_IDENTIFICATION("qlog.service.clublog.clublog");

const QString ClubLogBase::SECURE_STORAGE_KEY = "Clublog";
const QString ClubLogBase::API_KEY = "7a45c2b20f932ca8908b975a60f0a78a7602f65a";

REGISTRATION_SECURE_SERVICE(ClubLogBase);

// https://clublog.org/support/knowledgebase/faqs/general-faqs/which-adif-fields-does-club-log-use/
QStringList ClubLogUploader::uploadedFields =
{
    "start_time",
    "qsl_rdate",
    "qsl_sdate",
    "callsign",
    "operator",
    "mode",
    "band",
    "band_rx",
    "freq",
    "qsl_rcvd",
    "lotw_qsl_rcvd",
    "qsl_sent",
    "dxcc",
    "prop_mode",
    "credit_granted",
    "rst_sent",
    "rst_rcvd",
    "notes",
    "gridsquare",
    "vucc_grids",
    "sat_name"
};

const QString ClubLogBase::getEmail()
{
    FCT_IDENTIFICATION;

    return LogParam::getClublogLogbookReqEmail();
}

bool ClubLogBase::isUploadImmediatelyEnabled()
{
    FCT_IDENTIFICATION;

    return LogParam::getClublogUploadImmediatelyEnabled();
}

const QString ClubLogBase::getPasswd()
{
    FCT_IDENTIFICATION;

    return getPassword(ClubLogBase::SECURE_STORAGE_KEY, getEmail());
}

void ClubLogBase::saveUsernamePassword(const QString &newEmail, const QString &newPassword)
{
    FCT_IDENTIFICATION;

    const QString &oldEmail = getEmail();
    if ( oldEmail != newEmail )
    {
        deletePassword(ClubLogBase::SECURE_STORAGE_KEY, oldEmail);
    }
    LogParam::setClublogLogbookReqEmail(newEmail);
    savePassword(ClubLogBase::SECURE_STORAGE_KEY,
                 newEmail, newPassword);
}

void ClubLogBase::saveUploadImmediatelyConfig(bool value)
{
    FCT_IDENTIFICATION;

    LogParam::setClublogUploadImmediatelyEnabled(value);
}

void ClubLogBase::registerCredentials()
{
    // both storage keys belong to the same logical service
    CredentialRegistry::instance().add(SECURE_STORAGE_KEY, []()
    {
        return QList<CredentialDescriptor>
        {
            { SECURE_STORAGE_KEY, [](){ return getEmail(); } }
        };
    });
}

ClubLogUploader::ClubLogUploader(QObject *parent) :
    ClubLogUploader(parent, nullptr)
{
    FCT_IDENTIFICATION;
}

ClubLogUploader::ClubLogUploader(QObject *parent, QNetworkAccessManager *network) :
    GenericQSOUploader(uploadedFields, parent, network),
    ClubLogBase(),
    rx("[a-zA-Z]")
{
    FCT_IDENTIFICATION;

    if ( !query_updateRT.prepare("UPDATE contacts "
                                 "SET clublog_qso_upload_status='Y', clublog_qso_upload_date = strftime('%Y-%m-%d',DATETIME('now', 'utc')) "
                                 "WHERE id = :id AND callsign = :callsign") )
        qCWarning(runtime) << "Update statement is not prepared";
}

ClubLogUploader::~ClubLogUploader()
{
    FCT_IDENTIFICATION;

    ClubLogUploader::abortRequest();
}

bool ClubLogUploader::sendRealtimeRequest(const OnlineUploadCommand command,
                                         const QSqlRecord &record,
                                         const QString &uploadCallsign,
                                         const QSqlRecord &updatedRecord)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << command << uploadCallsign;

    if ( !isUploadImmediatelyEnabled() )
    {
        qCDebug(runtime) << "Instant Upload is disabled, no action";
        return false;
    }

    const QString &email = getEmail();
    const QString &password = getPasswd();

    if ( email.isEmpty() || uploadCallsign.isEmpty() || password.isEmpty() )
        return false;

    QUrl url;
    QUrlQuery query;

    query.addQueryItem("email", email.toUtf8().toPercentEncoding());
    query.addQueryItem("callsign", uploadCallsign.toUtf8().toPercentEncoding());
    query.addQueryItem("password", password.toUtf8().toPercentEncoding());
    query.addQueryItem("api", API_KEY);

    switch (command)
    {
    case ClubLogUploader::INSERT_QSO:
    {
        url.setUrl(API_LIVE_UPLOAD_URL);
        QByteArray data = generateADIF({record});
        data.replace("\n", " ");
        query.addQueryItem("adif", data.trimmed().toPercentEncoding());
    }
        break;
    case ClubLogUploader::UPDATE_QSO:
    case ClubLogUploader::DELETE_QSO:
        url.setUrl(API_LIVE_DELETE_URL);
        query.addQueryItem("dxcall", record.value("callsign").toByteArray());
        query.addQueryItem("datetime", record.value("start_time").toDateTime().toTimeZone(QTimeZone::utc()).toString("yyyy-MM-dd hh:mm:ss").toUtf8());
        query.addQueryItem("bandid", record.value("band").toString().replace(rx, "").toUtf8()); //clublog support non-ADIF bands enumaration, need remove m, cm, mm string
        break;
    default:
        qCWarning(runtime) << "Unsupported RT Command" << command;
        return false;
    }

    qCDebug(runtime) << Data::safeQueryString(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    QNetworkReply *currentReply = getNetworkAccessManager()->post(request, query.query(QUrl::FullyEncoded).toUtf8());

    QVariant messageType;
    switch ( command )
    {
    case ClubLogUploader::INSERT_QSO:
    {
        messageType = "realtimeInsert";
        QVariantMap uploadedValues;
        for ( const QString &field : uploadedFields + QStringList{"station_callsign"} )
            uploadedValues.insert(field, record.value(field));
        currentReply->setProperty("uploadedValues", uploadedValues);
        currentReply->setProperty("replacement", RTupdatesInProgress.contains(record.value("id").toULongLong()));
        break;
    }
    case ClubLogUploader::UPDATE_QSO:
        messageType = "realtimeUpdate";
        break;
    case ClubLogUploader::DELETE_QSO:
        messageType = "realtimeDelete";
        break;
    }

    // Validator duplicate removal can replace a deleted local ID with the retained QSO.
    currentReply->setProperty("contactID", updatedRecord.isEmpty() ? record.value("id") : updatedRecord.value("id"));
    currentReply->setProperty("messageType", messageType);
    currentReply->setProperty("uploadCallsign", uploadCallsign);
    activeReplies << currentReply;
    return true;
}

void ClubLogUploader::uploadQSOList(const QList<QSqlRecord> &qsos, const QVariantMap &addlParams)
{
    FCT_IDENTIFICATION;

    uploadAdif(generateADIF(qsos),
               addlParams["uploadCallsign"].toString(),
               addlParams["clearFlag"].toBool());
}

void ClubLogUploader::uploadAdif(const QByteArray& data,
                         const QString &uploadCallsign,
                         bool clearFlag)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << data;

    const QString &email = getEmail();
    const QString &password = getPasswd();

    if ( email.isEmpty() || uploadCallsign.isEmpty() || password.isEmpty() )
        return;

    QUrl url(API_LOG_UPLOAD_URL);

    QHttpMultiPart* multipart = new QHttpMultiPart(QHttpMultiPart::FormDataType);

    QHttpPart emailPart;
    emailPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"email\""));
    emailPart.setBody(email.toUtf8());

    QHttpPart callsignPart;
    callsignPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"callsign\""));
    callsignPart.setBody(uploadCallsign.toUtf8());

    QHttpPart passwordPart;
    passwordPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"password\""));
    passwordPart.setBody(password.toUtf8());

    QHttpPart clearPart;
    clearPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"clear\""));
    clearPart.setBody( (clearFlag) ? "1" : "0");

    QHttpPart apiPart;
    apiPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"api\""));
    apiPart.setBody(API_KEY.toUtf8());

    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant("application/octet-stream"));
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"file\"; filename=\"clublog.adi\""));
    filePart.setBody(data);

    multipart->append(emailPart);
    multipart->append(passwordPart);
    multipart->append(callsignPart);
    multipart->append(clearPart);
    multipart->append(apiPart);
    multipart->append(filePart);

    QNetworkRequest request(url);

    if ( activeReplies.count() > 0 )
        qCWarning(runtime) << "processing a new request but the previous one hasn't been completed yet !!!";

    QNetworkReply * currentReply = getNetworkAccessManager()->post(request, multipart);
    currentReply->setProperty("messageType", QVariant("uploadADIFFile"));
    currentReply->setProperty("uploadCallsign", uploadCallsign);
    multipart->setParent(currentReply);
    activeReplies << currentReply;
}

void ClubLogUploader::processReply(QNetworkReply* reply)
{
    FCT_IDENTIFICATION;

    // abortRequest() removes replies before aborting them; ignore late completions too.
    if ( !activeReplies.removeOne(reply) )
    {
        reply->deleteLater();
        return;
    }

    int replyStatusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString messageType = reply->property("messageType").toString();
    const qulonglong contactID = reply->property("contactID").toULongLong();

    if ( reply->error() != QNetworkReply::NoError
         || replyStatusCode < 200
         || replyStatusCode >= 300)
    {
        if ( messageType == "realtimeUpdate" || reply->property("replacement").toBool() )
            RTupdatesInProgress.remove(contactID);
        qCDebug(runtime) << "Clublog error URL " << reply->request().url().toString();
        qCDebug(runtime) << "Clublog error" << reply->errorString();
        qCDebug(runtime) << "HTTP Status Code" << replyStatusCode;

        if ( replyStatusCode == 403 && messageType != "uploadADIFFile"
             && reply->error() != QNetworkReply::OperationCanceledError )
        {
            // Disable durably before abort() can synchronously re-enter this slot.
            saveUploadImmediatelyConfig(false);
            abortRequest();
            const QString reason = QString::fromUtf8(reply->readAll()).trimmed().left(1024);
            emit uploadError(tr("Club Log denied access for callsign %1. Automatic QSO uploads have been turned off."
                                "<br><br>Open Settings and check your Club Log email, password and callsign. "
                                "Use an application password generated on the Club Log website. "
                                "After correcting the settings, turn on Immediately Upload again."
                                "<br><br>Club Log response: %2")
                             .arg(reply->property("uploadCallsign").toString().toHtmlEscaped(),
                                  (reason.isEmpty() ? reply->errorString() : reason).toHtmlEscaped()));
            reply->deleteLater();
            return;
        }

        if ( reply->error() != QNetworkReply::OperationCanceledError )
            emit uploadError(tr("Clublog Operation for Callsign %1 failed.<br>%2").arg(reply->property("uploadCallsign").toString(),
                                                                                    reply->errorString()));
        reply->deleteLater();
        return;
    }

    qCDebug(runtime) << "Received Message Type: " << messageType;

    /******************/
    /* uploadADIFFile */
    /******************/
    if ( messageType == "uploadADIFFile" )
    {
        emit uploadFinished();
    }
    /******************/
    /* realtimeInsert */
    /******************/
    else if ( messageType == "realtimeInsert" )
    {
        if ( !updateRealtimeUploadStatus(contactID, reply->property("uploadedValues").toMap()) )
            RTupdatesInProgress.remove(contactID);
        else if ( reply->property("replacement").toBool() )
        {
            auto pending = RTupdatesInProgress.find(contactID);
            if ( pending != RTupdatesInProgress.end() )
            {
                const QSqlRecord uploaded = pending.value().takeFirst();
                if ( pending.value().isEmpty() )
                    RTupdatesInProgress.erase(pending);
                // The next replacement deletes the version just inserted remotely.
                else if ( !sendRealtimeRequest(UPDATE_QSO, uploaded, generateUploadCallsign(uploaded)) )
                    RTupdatesInProgress.remove(contactID);
            }
        }
    }
    /******************/
    /* realtimeUpdate */
    /******************/
    else if ( messageType == "realtimeUpdate")
    {
        const auto pending = RTupdatesInProgress.constFind(contactID);
        if ( pending != RTupdatesInProgress.constEnd() && !pending.value().isEmpty() )
        {
            const QSqlRecord insertRecord = pending.value().first();
            if ( !sendRealtimeRequest(INSERT_QSO, insertRecord, generateUploadCallsign(insertRecord)) )
                RTupdatesInProgress.remove(contactID);
        }
        else
            qCWarning(runtime) << "Cannot find record for realtime update" << contactID;
    }
    /******************/
    /* realtimeDelete */
    /******************/
    else if ( messageType == "realtimeDelete")
    {
        //delete response - no action
    }
    /*************/
    /* Otherwise */
    /*************/
    else
        qWarning() << "Unrecognized Clublog response" << reply->property("messageType").toString();

    reply->deleteLater(); 
}

bool ClubLogUploader::updateRealtimeUploadStatus(qulonglong contactID, const QVariantMap &uploadedValues)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << contactID;

    QSqlQuery current;
    if ( !current.prepare("SELECT * FROM contacts WHERE id = :id") )
    {
        qCWarning(runtime) << "Cannot prepare realtime QSO check" << current.lastError();
        emit uploadError(tr("Cannot update Club Log upload status for QSO %1").arg(contactID));
        return false;
    }
    current.bindValue(":id", contactID);
    if ( !current.exec() )
    {
        qCWarning(runtime) << "Cannot check realtime QSO" << current.lastError();
        emit uploadError(tr("Cannot update Club Log upload status for QSO %1").arg(contactID));
        return false;
    }
    if ( !current.next() )
        return true;

    const QSqlRecord stored = current.record();
    // A later edit must remain M even if an earlier request has just succeeded.
    for ( auto field = uploadedValues.constBegin(); field != uploadedValues.constEnd(); ++field )
    {
        const QVariant actual = stored.value(field.key());
        const QVariant expected = field.value();
        if ( field.key() == "start_time" )
        {
            if ( actual.toDateTime() != expected.toDateTime() )
                return true;
        }
        else if ( field.key() == "qsl_rdate" || field.key() == "qsl_sdate" )
        {
            if ( actual.toDate() != expected.toDate() )
                return true;
        }
        else if ( actual.toString() != expected.toString() )
            return true;
    }
    current.finish();

    query_updateRT.bindValue(":id", contactID);
    query_updateRT.bindValue(":callsign", stored.value("callsign"));
    if ( !query_updateRT.exec() || query_updateRT.numRowsAffected() != 1 )
    {
        qCWarning(runtime) << "RT Response: SQL Error" << query_updateRT.lastError();
        emit uploadError(tr("Cannot update Club Log upload status for QSO %1").arg(contactID));
        return false;
    }
    emit uploadedQSO(contactID);
    return true;
}

void ClubLogUploader::abortRequest()
{
    FCT_IDENTIFICATION;

    RTupdatesInProgress.clear();
    // abort() can synchronously finish the reply and re-enter processReply().
    while ( !activeReplies.isEmpty() )
    {
        QNetworkReply *reply = activeReplies.takeFirst();
        reply->abort();
        reply->deleteLater();
    }
}

void ClubLogUploader::insertQSOImmediately(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    sendRealtimeRequest(ClubLogUploader::INSERT_QSO,
                        record,
                        generateUploadCallsign(record));
}

void ClubLogUploader::updateQSOImmediately(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    if ( !isUploadImmediatelyEnabled() )
        return;

    const QString &uploadStatus = record.value("clublog_qso_upload_status").toString();

    if ( uploadStatus.isEmpty() || uploadStatus == "N" )
    {
        qCDebug(runtime) << "QSO would not be uploaded to Clublog - nothing to do";
        return;
    }
    // This notification is emitted from beforeUpdate: the DB still holds the old identity.
    QSqlQuery previous;
    if ( !previous.prepare("SELECT id, callsign, start_time, band, mode, station_callsign, operator, clublog_qso_upload_status FROM contacts WHERE id = :id") )
    {
        qCWarning(runtime) << "Cannot prepare original Club Log QSO query" << previous.lastError();
        emit uploadError(tr("Cannot read the original QSO for Club Log update"));
        return;
    }
    const qulonglong contactID = record.value("id").toULongLong();
    previous.bindValue(":id", contactID);
    if ( !previous.exec() || !previous.next() )
    {
        qCWarning(runtime) << "Cannot read original Club Log QSO" << contactID << previous.lastError();
        emit uploadError(tr("Cannot read the original QSO for Club Log update"));
        return;
    }
    const QSqlRecord oldRecord = previous.record();
    const bool identityChanged = oldRecord.value("callsign") != record.value("callsign")
                                 || oldRecord.value("start_time").toDateTime() != record.value("start_time").toDateTime()
                                 || oldRecord.value("band") != record.value("band")
                                 || oldRecord.value("mode") != record.value("mode")
                                 || generateUploadCallsign(oldRecord) != generateUploadCallsign(record);
    if ( !identityChanged )
        return; // Ordinary edits remain M for a subsequent batch merge.

    replaceQSOImmediately(oldRecord, record);
}

void ClubLogUploader::replaceQSOImmediately(const QSqlRecord &before, const QSqlRecord &after)
{
    FCT_IDENTIFICATION;

    if ( !isUploadImmediatelyEnabled() )
        return;

    const QString uploadStatus = before.value("clublog_qso_upload_status").toString();
    if ( uploadStatus.isEmpty() || uploadStatus == "N" )
        return;

    // Keep replacements ordered, including validator changes applied after commit.
    const qulonglong contactID = after.value("id").toULongLong();
    auto &pending = RTupdatesInProgress[contactID];
    pending.append(after);
    if ( pending.size() == 1
         && !sendRealtimeRequest(UPDATE_QSO, before, generateUploadCallsign(before), after) )
        RTupdatesInProgress.remove(contactID);
}

void ClubLogUploader::deleteQSOImmediately(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    const QString &uploadStatus = record.value("clublog_qso_upload_status").toString();

    if ( uploadStatus.isEmpty() || uploadStatus == "N" )
    {
        qCDebug(runtime) << "QSO would not be uploaded to Clublog - nothing to do";
        return;
    }

    sendRealtimeRequest(ClubLogUploader::DELETE_QSO,
                        record,
                        generateUploadCallsign(record));
}

const QString ClubLogUploader::generateUploadCallsign(const QSqlRecord &record) const
{
    FCT_IDENTIFICATION;

    // ADIF uses OPERATOR as the station callsign when STATION_CALLSIGN is absent.
    const QString callsign = record.value("station_callsign").toString().trimmed();
    return (callsign.isEmpty() ? record.value("operator").toString().trimmed() : callsign).toUpper();
}
