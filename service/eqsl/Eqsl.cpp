#include <QUrlQuery>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QHttpMultiPart>
#include <QSqlRecord>
#include <QDir>
#include <QTemporaryDir>

#include "Eqsl.h"
#include "core/debug.h"
#include "core/CredentialStore.h"
#include "logformat/AdiFormat.h"
#include "core/LogParam.h"
#include "data/Data.h"
#include "service/NetworkReplyError.h"

MODULE_IDENTIFICATION("qlog.service.eqsl.eqsl");

extern QTemporaryDir tempDir;

/* http://www.eqsl.cc/qslcard/ADIFContentSpecs.cfm */
QStringList EQSLUploader::uploadedFields =
{
    "start_time",
    "callsign",
    "mode",
    "freq",
    "band",
    "prop_mode",
    "rst_sent",
    "submode",
    "sat_mode",
    "sat_name",
    "my_cnty",
    "my_gridsquare",
    "qslmsg",
    "comment"
};

const QString EQSLBase::SECURE_STORAGE_KEY = "eQSL";
REGISTRATION_SECURE_SERVICE(EQSLBase);

const QString EQSLBase::getUsername()
{
    FCT_IDENTIFICATION;

    return LogParam::getEQSLLogbookUsername();
}

const QString EQSLBase::getPasswd()
{
    FCT_IDENTIFICATION;

    return getPassword(EQSLBase::SECURE_STORAGE_KEY, getUsername());
}


void EQSLBase::saveUsernamePassword(const QString &newUsername, const QString &newPassword)
{
    FCT_IDENTIFICATION;

    const QString &oldUsername = getUsername();

    if ( oldUsername != newUsername )
    {
        deletePassword(EQSLBase::SECURE_STORAGE_KEY, oldUsername);
    }
    LogParam::setEQSLLogbookUsername(newUsername);

    savePassword(EQSLBase::SECURE_STORAGE_KEY,
                 newUsername, newPassword);
}

void EQSLBase::registerCredentials()
{
    // both storage keys belong to the same logical service
    CredentialRegistry::instance().add(SECURE_STORAGE_KEY, []()
    {
        return QList<CredentialDescriptor>
        {
            { SECURE_STORAGE_KEY, [](){ return getUsername(); } }
        };
    });
}

EQSLUploader::EQSLUploader(QObject *parent) :
    EQSLUploader(parent, nullptr)
{
    FCT_IDENTIFICATION;
}

EQSLUploader::EQSLUploader(QObject *parent, QNetworkAccessManager *network) :
    GenericQSOUploader(uploadedFields, parent, network),
    currentReply(nullptr),
    commentAsQSLMSG(false),
    disableqslmsg(true)
{
    FCT_IDENTIFICATION;
}

EQSLUploader::~EQSLUploader()
{
    FCT_IDENTIFICATION;

    EQSLUploader::abortRequest();
}

void EQSLUploader::uploadNextQSO()
{
    FCT_IDENTIFICATION;

    if ( currentContactIndex < 0 )
        return;

    if ( currentContactIndex == queuedContacts.size() )
    {
        finishUpload();
        return;
    }

    QMap<QString, QString> applTags;
    if ( !qthProfile.isEmpty() )
        applTags.insert("app_eqsl_qth_nickname", qthProfile);

    const QByteArray data = generateADIF({queuedContacts.at(currentContactIndex)}, &applTags);

    /* http://www.eqsl.cc/qslcard/ImportADIF.txt */
    QHttpMultiPart *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);

    /* UserName */
    QHttpPart userPart;
    userPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"eqsl_user\""));
    userPart.setBody(uploadUsername.toUtf8());

    /* Password */
    QHttpPart passPart;
    passPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"eqsl_pswd\""));
    passPart.setBody(uploadPassword.toUtf8());

    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant("application/octet-stream"));
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"Filename\"; filename=\"eqsl.adi\""));
    filePart.setBody(data);

    multiPart->append(userPart);
    multiPart->append(passPart);
    multiPart->append(filePart);

    QUrl url(UPLOAD_ADIF_PAGE);
    QNetworkRequest request(url);

    currentReply = getNetworkAccessManager()->post(request, multiPart);
    multiPart->setParent(currentReply);
}

const QSqlRecord EQSLUploader::stripRecord(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    QSqlRecord newRecord(GenericQSOUploader::stripRecord(record));

    if ( disableqslmsg )
        newRecord.remove(newRecord.indexOf("qslmsg"));
    else if ( commentAsQSLMSG )
        newRecord.setValue("qslmsg", record.value("comment"));

    int commentIndex = newRecord.indexOf("comment");
    if (commentIndex != -1) newRecord.remove(commentIndex);

    return newRecord;
}

void EQSLUploader::uploadQSOList(const QList<QSqlRecord> &qsos, const QVariantMap &addlParams)
{
    FCT_IDENTIFICATION;

    if ( currentContactIndex >= 0 )
    {
        qCWarning(runtime) << "eQSL upload is already in progress";
        return;
    }

    queuedContacts = qsos;
    currentContactIndex = 0;
    uploadedCount = 0;
    duplicateCount = 0;
    rejectedCount = 0;
    uploadSummary.clear();
    uploadDetails.clear();
    qthProfile = addlParams["qthprofile"].toString();
    commentAsQSLMSG = addlParams["commentasqslmsg"].toBool();
    disableqslmsg = addlParams["disableqslmsg"].toBool();
    uploadUsername = getUsername();
    uploadPassword = getPasswd();

    if ( !qsos.isEmpty() && (uploadUsername.isEmpty() || uploadPassword.isEmpty()) )
    {
        finishUpload(tr("eQSL username or password is missing"));
        return;
    }

    uploadNextQSO();
}

EQSLUploader::UploadResult EQSLUploader::parseUploadResponse(QString response, QStringList &messages)
{
    FCT_IDENTIFICATION;

    static const QRegularExpression breaks("<br\\s*/?>", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tags("<[^>]*>");
    static const QRegularExpression messagePattern("\\b(Error|Warning|Caution):[^\\r\\n]*");
    static const QRegularExpression resultPattern("\\bResult:\\s*(\\d+) out of (\\d+) records added\\b");
    static const QRegularExpression duplicatePattern("\\bBad record:\\s*Duplicate\\s*$");
    static const QRegularExpression rejectionPattern("\\b(?:Bad (?:QSO Date|QSO Time|Callsign|Mode|Band/Freq|Sat_Mode):|QSO Date/Time in Future:)");
    response.replace(breaks, "\n");
    response.remove(tags);

    bool fatal = false;
    bool rejected = false;
    bool duplicate = false;
    auto messageMatches = messagePattern.globalMatch(response);
    while ( messageMatches.hasNext() )
    {
        const auto match = messageMatches.next();
        const QString message = match.captured().trimmed();
        messages.append(message);
        if ( match.captured(1) == "Error" )
        {
            // Account date mismatches affect this QSO; authentication failures affect the whole run.
            if ( message.startsWith("Error: No match on eQSL_User/eQSL_Pswd for date ")
                 || message.startsWith("Error: Multiple accounts match eQSL_User/eQSL_Pswd for date ") )
                rejected = true;
            else
                fatal = true;
        }
        else if ( match.captured(1) == "Warning" )
        {
            duplicate = duplicate || duplicatePattern.match(message).hasMatch();
            rejected = rejected || rejectionPattern.match(message).hasMatch();
        }
    }

    if ( fatal || (duplicate && rejected) )
        return FAILED;

    auto results = resultPattern.globalMatch(response);
    if ( !results.hasNext() )
    {
        if ( duplicate )
            return DUPLICATE;
        return rejected ? REJECTED : FAILED;
    }

    const auto result = results.next();
    if ( results.hasNext() || result.captured(2) != "1" )
        return FAILED;

    if ( result.captured(1) == "1" )
        return (duplicate || rejected) ? FAILED : ACCEPTED;

    if ( result.captured(1) == "0" )
        return duplicate ? DUPLICATE : REJECTED;

    return FAILED;
}

void EQSLUploader::processReply(QNetworkReply* reply)
{
    FCT_IDENTIFICATION;

    if ( reply != currentReply || currentContactIndex < 0 )
    {
        reply->deleteLater();
        return;
    }

    currentReply = nullptr;
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if ( reply->error() != QNetworkReply::NoError || status != 200 )
    {
        finishUpload(tr("eQSL request failed (HTTP %1): %2").arg(status).arg(reply->errorString()));
        return;
    }

    QStringList messages;
    const UploadResult result = parseUploadResponse(QString::fromUtf8(reply->readAll()), messages);
    const QSqlRecord qso = queuedContacts.at(currentContactIndex);
    const QString description = tr("%1 (%2 UTC)").arg(qso.value("callsign").toString(),
                                                    qso.value("start_time").toDateTime().toUTC().toString("yyyy-MM-dd HH:mm:ss"));

    if ( result == FAILED )
    {
        const QString reason = messages.isEmpty() ? tr("Unknown reply from eQSL") : messages.join("\n");
        finishUpload(tr("%1: %2").arg(description, reason));
        return;
    }

    if ( result == REJECTED && messages.isEmpty() )
        messages.append(tr("eQSL did not accept the QSO"));
    if ( result != DUPLICATE && !messages.isEmpty() )
        uploadDetails.append(tr("%1: %2").arg(description, messages.join("\n")));

    if ( result == REJECTED )
        ++rejectedCount;
    else
    {
        if ( result == DUPLICATE )
            ++duplicateCount;
        else
            ++uploadedCount;
        emit uploadedQSO(qso.value("id").toULongLong(), result == ACCEPTED);
    }

    // A status-write failure or user cancellation may abort from a signal handler.
    if ( currentContactIndex < 0 )
        return;

    ++currentContactIndex;
    emit uploadProgress(currentContactIndex);
    if ( currentContactIndex >= 0 )
        uploadNextQSO();
}

void EQSLUploader::finishUpload(const QString &error)
{
    FCT_IDENTIFICATION;

    if ( currentContactIndex < 0 )
        return;

    abortRequest();
    if ( !error.isEmpty() || rejectedCount > 0 )
        emit uploadError(error.isEmpty() ? tr("Some QSOs were rejected by eQSL") : error);
    else
        emit uploadFinished();
}

void EQSLUploader::abortRequest()
{
    FCT_IDENTIFICATION;

    if ( currentContactIndex >= 0 )
    {
        uploadSummary = tr("eQSL: %1 added, %2 already present, %3 rejected, %4 not processed.")
                            .arg(uploadedCount).arg(duplicateCount).arg(rejectedCount)
                            .arg(queuedContacts.size() - uploadedCount - duplicateCount - rejectedCount);
    }
    currentContactIndex = -1;
    queuedContacts.clear();
    uploadUsername.clear();
    uploadPassword.clear();

    QNetworkReply *reply = currentReply;
    currentReply = nullptr;
    if ( reply )
        reply->abort();
}

EQSLQSLDownloader::EQSLQSLDownloader(QObject *parent) :
    GenericQSLDownloader(parent),
    EQSLBase(),
    currentReply(nullptr),
    qslStorage(new QSLStorage(this))
{
    FCT_IDENTIFICATION;
}

EQSLQSLDownloader::~EQSLQSLDownloader()
{
    FCT_IDENTIFICATION;

    disconnect(getNetworkAccessManager(), nullptr, this, nullptr);
    if ( currentReply )
    {
        currentReply->abort();
        currentReply->deleteLater();
    }
    qslStorage->deleteLater();
}

void EQSLQSLDownloader::receiveQSL(const QDate &start_date, bool qso_since, const QString &qthNick)
{
    FCT_IDENTIFICATION;

    receiveQSL(start_date, qso_since ? QDate::currentDate().addDays(1) : QDate(), qthNick);
}

void EQSLQSLDownloader::receiveQSL(const QDate &startDate, const QDate &endDate, const QString &qthNick)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << startDate << endDate << qthNick;

    aborted = false;
    QList<QPair<QString, QString>> params;

    if ( !qthNick.isEmpty() )
        params.append(qMakePair(QString("QTHNickname"), qthNick));

    if ( startDate.isValid() )
    {
        if ( endDate.isValid() )
        {
            params.append(qMakePair(QString("LimitDateLo"), startDate.toString("MM/dd/yyyy")));
            params.append(qMakePair(QString("LimitDateHi"), endDate.toString("MM/dd/yyyy")));
        }
        else
            params.append(qMakePair(QString("RcvdSince"), startDate.toString("yyyyMMdd")));
    }

    get(params);
}

void EQSLQSLDownloader::getQSLImage(const QSqlRecord &qso)
{
    FCT_IDENTIFICATION;

    QString inCacheFilename;

    if ( isQSLImageInCache(qso, inCacheFilename) )
    {
        emit QSLImageFound(inCacheFilename);
        return;
    }

    /* QSL image is not in Cache */
    qCDebug(runtime) << "QSL is not in Cache";

    const QString &username = getUsername();
    const QString &password = getPasswd();
    const QDateTime &time_start = qso.value("start_time").toDateTime().toTimeZone(QTimeZone::utc());

    QUrlQuery query;

    query.addQueryItem("UserName", username.toUtf8().toPercentEncoding());
    query.addQueryItem("Password", password.toUtf8().toPercentEncoding());
    query.addQueryItem("CallsignFrom", qso.value("callsign").toString());
    query.addQueryItem("QSOYear", time_start.toString("yyyy"));
    query.addQueryItem("QSOMonth", time_start.toString("MM"));
    query.addQueryItem("QSODay", time_start.toString("dd"));
    query.addQueryItem("QSOHour", time_start.toString("hh"));
    query.addQueryItem("QSOMinute", time_start.toString("mm"));
    query.addQueryItem("QSOBand", qso.value("band").toString());
    query.addQueryItem("QSOMode", qso.value("mode").toString());

    QUrl url(QSL_IMAGE_FILENAME_PAGE);
    url.setQuery(query);

    qCDebug(runtime) << Data::safeQueryString(query);

    if ( currentReply )
    {
        qCWarning(runtime) << "processing a new request but the previous one hasn't been completed yet !!!";
    }

    currentReply = getNetworkAccessManager()->get(QNetworkRequest(url));
    currentReply->setProperty("messageType", QVariant("getQSLImageFileName"));
    currentReply->setProperty("onDiskFilename", QVariant(inCacheFilename));
    currentReply->setProperty("QSORecordID", QVariant(qso.value("id")));
}

void EQSLQSLDownloader::abortDownload()
{
    FCT_IDENTIFICATION;

    aborted = true;
    if ( currentReply )
    {
        currentReply->abort();
        currentReply = nullptr;
    }
}

void EQSLQSLDownloader::processReply(QNetworkReply *reply)
{
    FCT_IDENTIFICATION;

    /* always process one requests per class */
    currentReply = nullptr;

    const int replyStatusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString messageType = reply->property("messageType").toString();

    if ( reply->error() != QNetworkReply::NoError
         || replyStatusCode < 200
         || replyStatusCode >= 300)
    {
        qCDebug(runtime) << "eQSL error URL " << reply->request().url().adjusted(QUrl::RemoveQuery | QUrl::RemoveUserInfo);
        qCDebug(runtime) << "eQSL error" << reply->error();
        qCDebug(runtime) << "HTTP Status Code" << replyStatusCode;

        if ( reply->error() != QNetworkReply::OperationCanceledError )
        {
            const QString error = formatNetworkReplyError(reply, replyStatusCode);
            if ( replyStatusCode == 503 && (messageType == "getADIFFileName" || messageType == "getADIF") )
                emit receiveQSLFailed(tr("eQSL is temporarily unavailable. Please try again later.\n\n"
                                         "If a large download keeps failing, try a shorter QSO Date Range."));
            else
                emit receiveQSLFailed(error);
            emit QSLImageError(error);
        }
        else
            emit receiveQSLFailed(tr("QSL download canceled"));
        reply->deleteLater();
        return;
    }

    qCDebug(runtime) << "Received Message Type: " << messageType;

    /*******************/
    /* getADIFFileName */
    /*******************/
    if ( messageType == "getADIFFileName" )
    {
        //getting the first page where a ADIF filename is present
        QString replyString(reply->readAll());

        qCDebug(runtime) << replyString;

        if ( replyString.contains("No such Username/Password found")
             || replyString.contains("No such Callsign found") )
        {
            qCDebug(runtime) << "Incorrect Password or QTHProfile Id";
            emit receiveQSLFailed(tr("Incorrect Password or QTHProfile Id"));
        }
        else
        {
            static QRegularExpression re("/downloadedfiles/(.*.adi)\">.ADI file");
            QRegularExpressionMatch match = re.match(replyString);

            if ( match.hasMatch() )
            {
                const QString &filename = match.captured(1);
                downloadADIF(filename);
            }
            else if ( replyString.contains("You have no log entries"))
            {
                emit receiveQSLComplete(QSLMergeStat());
            }
            else
            {
                qCInfo(runtime) << "File not found in HTTP reply ";
                emit receiveQSLFailed(tr("ADIF file not found in eQSL response"));
            }
        }
    }
    /***********************/
    /* getQSLImageFileName */
    /***********************/
    else if ( messageType == "getQSLImageFileName" )
    {
        //getting the first page where an Image filename is present

        QString replyString(reply->readAll());

        qCDebug(runtime) << replyString;

        if ( replyString.contains("No such Username/Password found") )
            emit QSLImageError(tr("Incorrect Username or password"));
        else
        {
            static QRegularExpression re("<img src=\"(.*)\" alt");
            QRegularExpressionMatch match = re.match(replyString);

            if ( match.hasMatch() )
            {
                QString filename = match.captured(1);
                QString onDiskFilename = reply->property("onDiskFilename").toString();
                qulonglong qsoid = reply->property("QSORecordID").toULongLong();
                downloadImage(filename, onDiskFilename, qsoid);
            }
            else
            {
                static QRegularExpression rError("Error: (.*)");
                QRegularExpressionMatch matchError = rError.match(replyString);

                if (matchError.hasMatch() )
                {
                    QString msg = matchError.captured(1);
                    emit QSLImageError(msg);
                }
                else
                {
                    static QRegularExpression rWarning("Warning: (.*) --");
                    QRegularExpressionMatch matchWarning = rWarning.match(replyString);

                    if ( matchWarning.hasMatch() )
                    {
                        QString msg = matchWarning.captured(1);
                        emit QSLImageError(msg);
                    }
                    else
                    {
                        qCInfo(runtime) << replyString;
                        emit QSLImageError(tr("Unknown Error"));
                    }

                }
            }
        }
    }
    /***********/
    /* getADIF */
    /***********/
    else if ( messageType == "getADIF")
    {
        qint64 size = reply->size();
        qCDebug(runtime) << "Reply size: " << size;

        const QByteArray data = reply->readAll();
        const QByteArray adif = data.trimmed().toUpper();
        if ( !adif.contains("<EOH>")
             || (!adif.endsWith("<EOH>") && !adif.endsWith("<EOR>")) )
        {
            emit receiveQSLFailed(tr("eQSL returned an invalid or incomplete ADIF response"));
            reply->deleteLater();
            return;
        }

        /* Currently, QT returns an incorrect stream position value in Network stream
         * when the stream is used in QTextStream. Therefore
         * QLog downloads a response, saves it to a temp file and opens
         * the file as a stream */
        QTemporaryFile tempFile;

        if ( ! tempFile.open() )
        {
            qCDebug(runtime) << "Cannot open temp file";
            emit receiveQSLFailed(tr("Cannot open temporary file: %1").arg(tempFile.errorString()));
            reply->deleteLater();
            return;
        }

        if ( tempFile.write(data) != data.size()
             || !tempFile.flush()
             || !tempFile.seek(0) )
        {
            emit receiveQSLFailed(tr("Cannot save eQSL response to temporary file: %1")
                                 .arg(tempFile.errorString()));
            reply->deleteLater();
            return;
        }

        emit receiveQSLStarted();

        /* see above why QLog uses a temp file */
        QTextStream stream(&tempFile);
        AdiFormat adi(stream);
        adi.setFilterMyCallsign(downloadCallsign);

        connect(&adi, &AdiFormat::importPosition, this, [this, size](qint64 position)
        {
            if ( size > 0 )
            {
                double progress = position * 100.0 / size;
                emit receiveQSLProgress(static_cast<qulonglong>(progress));
            }
        });

        connect(&adi, &AdiFormat::QSLMergeFinished, this, [this](QSLMergeStat stats)
        {
            emit receiveQSLComplete(stats);
        });

        connect(&adi, &AdiFormat::QSLMergeFailed, this, [this](const QString &error)
        {
            emit receiveQSLFailed(error);
        });

        adi.runQSLImport(adi.EQSL, &aborted);

        tempFile.close();
    }
    /********************/
    /* downloadQSLImage */
    /********************/
    else if ( messageType == "downloadQSLImage")
    {
        qint64 size = reply->size();
        qCDebug(runtime) << "Reply size: " << size;

        const QByteArray &data = reply->readAll();

        const QString &onDiskFilename = reply->property("onDiskFilename").toString();
        qulonglong qsoID = reply->property("QSORecordID").toULongLong();

        QFile file(onDiskFilename);
        if ( !file.open(QIODevice::WriteOnly))
        {
            emit QSLImageError(tr("Cannot save the image to file") + " " + onDiskFilename);

            return;
        }
        file.write(data);
        file.flush();
        file.close();
        if ( !qslStorage->add(QSLObject(qsoID, QSLObject::EQSL,
                                        QFileInfo(onDiskFilename).fileName(), data,
                                        QSLObject::RAWBYTES)) )
        {
            qWarning() << "Cannot save the eQSL image to database cache";
            // ??? database is only a cache for images. not needed to inform operator about this ????
        }
        emit QSLImageFound(onDiskFilename);
    }

    reply->deleteLater();
}

void EQSLQSLDownloader::get(const QList<QPair<QString, QString>> &params)
{
    FCT_IDENTIFICATION;

    const QString &username = getUsername();
    const QString &password = getPasswd();

    // Keep the request's station identity through the ADIF download.
    downloadCallsign = username.trimmed().toUpper();

    QUrlQuery query;
    query.setQueryItems(params);
    query.addQueryItem("UserName", username.toUtf8().toPercentEncoding());
    query.addQueryItem("Password", password.toUtf8().toPercentEncoding());

    QUrl url(DOWNLOAD_1ST_PAGE);
    url.setQuery(query);

    qCDebug(runtime) << Data::safeQueryString(query);

    if ( currentReply )
        qCWarning(runtime) << "processing a new request but the previous one hasn't been completed yet !!!";

    currentReply = getNetworkAccessManager()->get(QNetworkRequest(url));
    currentReply->setProperty("messageType", QVariant("getADIFFileName"));
}

void EQSLQSLDownloader::downloadADIF(const QString &filename)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << filename;

    QUrlQuery query;
    QUrl url(DOWNLOAD_2ND_PAGE + filename);
    url.setQuery(query);

    qCDebug(runtime) << url.toString();

    if ( currentReply )
    {
        qCWarning(runtime) << "processing a new request but the previous one hasn't been completed yet !!!";
    }

    currentReply = getNetworkAccessManager()->get(QNetworkRequest(url));
    currentReply->setProperty("messageType", QVariant("getADIF"));
}

void EQSLQSLDownloader::downloadImage(const QString &URLFilename,
                         const QString &onDiskFilename,
                         const qulonglong qsoid)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << URLFilename << onDiskFilename << qsoid;

    QUrlQuery query;
    QUrl url(QSL_IMAGE_DOWNLOAD_PAGE + URLFilename);
    url.setQuery(query);

    qCDebug(runtime) << url.toString();

    currentReply = getNetworkAccessManager()->get(QNetworkRequest(url));
    currentReply->setProperty("messageType", QVariant("downloadQSLImage"));
    currentReply->setProperty("onDiskFilename", QVariant(onDiskFilename));
    currentReply->setProperty("QSORecordID", qsoid);
}

QString EQSLQSLDownloader::QSLImageFilename(const QSqlRecord &qso)
{
    FCT_IDENTIFICATION;

    /* QSL Fileformat YYYYMMDD_ID_Call_eqsl.jpg */

    const QDateTime &time_start = qso.value("start_time").toDateTime().toTimeZone(QTimeZone::utc());

    const QString &ret = QString("%1_%2_%3_eqsl.jpg").arg(time_start.toString("yyyyMMdd"),
                                                   qso.value("id").toString(),
                                                   qso.value("callsign").toString().replace(QRegularExpression(QString::fromUtf8("[-`~!@#$%^&*()_—+=|:;<>«»,.?/{}\'\"]")),"_"));
    qCDebug(runtime) << "EQSL Image Filename: " << ret;
    return ret;
}

bool EQSLQSLDownloader::isQSLImageInCache(const QSqlRecord &qso, QString &fullPath)
{
    FCT_IDENTIFICATION;

    bool isFileExists = false;

    const QString &expectingFilename = QSLImageFilename(qso);
    const QSLObject &eqsl = qslStorage->getQSL(qso, QSLObject::EQSL, expectingFilename);
    QFile f(tempDir.path() + QDir::separator() + eqsl.getQSLName());
    qCDebug(runtime) << "Using temp file" << f.fileName();
    fullPath = f.fileName();

    if ( eqsl.getBLOB() != QByteArray()
         && f.open(QFile::WriteOnly) )
    {
        f.write(eqsl.getBLOB());
        f.flush();
        f.close();
        isFileExists = true;
    }

    qCDebug(runtime) << isFileExists << " " << fullPath;

    return isFileExists;
}
