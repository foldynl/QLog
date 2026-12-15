#include <QSqlQuery>
#include <QCache>
#include <QBuffer>
#include <QColor>
#include <QImage>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPageSize>
#include <QSqlError>

#include "LogParam.h"
#include "AdifRecovery.h"
#include "DatabaseBackup.h"
#include "debug.h"
#include "data/Data.h"
#include "models/LogbookModel.h"
#include "data/BandPlan.h"
#include "data/DxSpot.h"

MODULE_IDENTIFICATION("qlog.core.logparam");

#define PARAMMUTEXLOCKER     qCDebug(runtime) << "Waiting for mutex"; \
                             QMutexLocker locker(&cacheMutex); \
                             qCDebug(runtime) << "Using logparam"

LogParam::LogParam(QObject *parent) :
    QObject(parent)
{
    FCT_IDENTIFICATION;
}

bool LogParam::setLOVParam(const QString &LOVName, const QVariant &value)
{
    return setParam(LOVName, value);
}

QDate LogParam::getLOVaParam(const QString &LOVName)
{
    return getParam(LOVName).toDate();
}

bool LogParam::setLastBackupDate(const QDate date)
{
    return setParam("last_backup", date);
}

QDate LogParam::getLastBackupDate()
{
    return getParam("last_backup").toDate();
}

BackupConfig LogParam::getBackupConfig()
{
    FCT_IDENTIFICATION;

    const QJsonObject values = QJsonDocument::fromJson(getParam("backup/config").toByteArray()).object();
    BackupConfig config;
    config.enabled = values.value("enabled").toBool();
    config.directory = values.value("directory").toString(QDir::home().filePath("QLog/Backups"));
    config.copies = qBound(1, values.value("copies").toInt(10), 1000);
    return config;
}

bool LogParam::setBackupConfig(const BackupConfig &config)
{
    FCT_IDENTIFICATION;

    if ( config.copies < 1 || config.copies > 1000 || (config.enabled && config.directory.isEmpty()) )
        return false;
    QJsonObject values;
    values.insert("enabled", config.enabled);
    values.insert("directory", config.directory);
    values.insert("copies", config.copies);
    return setParam("backup/config", QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact)));
}

QString LogParam::getBackupError()
{
    FCT_IDENTIFICATION;
    return getParam("backup/error").toString();
}

bool LogParam::setBackupError(const QString &error)
{
    FCT_IDENTIFICATION;
    return setParam("backup/error", error);
}

bool LogParam::setLogID(const QString &id)
{
    return setParam("logid", id);
}

QString LogParam::getLogID()
{
    return getParam("logid").toString();
}

bool LogParam::setContestSeqnoType(const QVariant &data)
{
    return setParam("contest/seqnotype", data);
}

int LogParam::getContestSeqnoType()
{
    return getParam("contest/seqnotype", Data::SeqType::SINGLE).toInt();
}

bool LogParam::setContestManuDupeType(const QVariant &data)
{
    return setParam("contest/dupetype", data);
}

int LogParam::getContestDupeType()
{
    return getParam("contest/dupetype", Data::DupeType::ALL_BANDS).toInt();
}

bool LogParam::setContestLinkExchange(const QVariant &data)
{
    return setParam("contest/linkexchangetype", data);
}

int LogParam::getContestLinkExchange()
{
    return getParam("contest/linkexchangetype", LogbookModel::COLUMN_INVALID).toInt();
}

bool LogParam::setContestLinkExchangeFlexibleType(int columnID)
{
    return setParam("contest/linkexchangeflexibletype", columnID);
}

int LogParam::getContestLinkExchangeFlexibleType()
{
    return getParam("contest/linkexchangeflexibletype", LogbookModel::COLUMN_INVALID).toInt();
}

bool LogParam::setContestFilter(const QString &filterName)
{
    return setParam("contest/filter", filterName);
}

QString LogParam::getContestFilter()
{
    return getParam("contest/filter").toString();
}

bool LogParam::setContestID(const QString &contestID)
{
    return setParam("contest/contestid", contestID);
}

QString LogParam::getContestID()
{
    return getParam("contest/contestid", QString()).toString();
}

bool LogParam::setContestDupeDate(const QDateTime date)
{
    return setParam("contest/dupeDate", date);
}

QDateTime LogParam::getContestDupeDate()
{
    return getParam("contest/dupeDate").toDateTime();
}

void LogParam::removeConetstDupeDate()
{
    removeParamGroup("contest/dupeDate");
}

bool LogParam::getDxccConfirmedByLotwState()
{
    return getParam("others/dxccconfirmedbylotw", true).toBool();
}

bool LogParam::setDxccConfirmedByLotwState(bool state)
{
    return setParam("others/dxccconfirmedbylotw", state);
}

bool LogParam::setDxccConfirmedByPaperState(bool state)
{
    return setParam("others/dxccconfirmedbypaper", state);
}

bool LogParam::getDxccConfirmedByPaperState()
{
    return getParam("others/dxccconfirmedbypaper", true).toBool();
}

bool LogParam::setDxccConfirmedByEqslState(bool state)
{
    return setParam("others/dxccconfirmedbyeqsl", state);
}

bool LogParam::getDxccConfirmedByEqslState()
{
    return getParam("others/dxccconfirmedbyeqsl", false).toBool();
}

int LogParam::getContestSeqno(const QString &band)
{
    return getParam(( band.isEmpty() ) ? "contest/seqnos/single"
                                       : QString("contest/seqnos/%1").arg(band), 1).toInt();
}

bool LogParam::setContestSeqno(int value, const QString &band)
{
    return setParam(( band.isEmpty() ) ? "contest/seqnos/single"
                                       : QString("contest/seqnos/%1").arg(band), value);
}

void LogParam::removeContestSeqno()
{
    removeParamGroup("contest/seqnos/");
}

bool LogParam::setDXCTrendContinent(const QString &cont)
{
    return setParam("dxc/trendContinent", cont);
}

QString LogParam::getDXCTrendContinent(const QString &def)
{
    return getParam("dxc/trendContinent", def).toString();
}

void LogParam::removeDXCTrendContinent()
{
    removeParamGroup("dxc/trendContinent");
}

SpotNoteTarget LogParam::getBandmapNoteTarget()
{
    FCT_IDENTIFICATION;

    const int target = getParam(QStringLiteral("bandmap/notetarget"), static_cast<int>(SpotNoteTarget::LOCAL_ONLY)).toInt();
    return target >= static_cast<int>(SpotNoteTarget::LOCAL_ONLY) && target <= static_cast<int>(SpotNoteTarget::COMMENT)
           ? static_cast<SpotNoteTarget>(target) : SpotNoteTarget::LOCAL_ONLY;
}

bool LogParam::setBandmapNoteTarget(SpotNoteTarget target)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << static_cast<int>(target);

    return setParam(QStringLiteral("bandmap/notetarget"), static_cast<int>(target));
}

QStringList LogParam::bandmapsWidgets()
{
    QStringList keys = getKeys("bandmap/");
    keys.removeAll("guide");
    keys.removeAll("notetarget");
    return keys;
}

void LogParam::removeBandmapWidgetGroup(const QString &group)
{
    removeParamGroup("bandmap/" + group);
}

double LogParam::getBandmapScrollFreq(const QString &widgetID, const QString &bandName)
{
    return getParam("bandmap/" + widgetID + "/" + bandName + "/scrollfreq" , 0.0).toDouble();
}

bool LogParam::setBandmapScrollFreq(const QString &widgetID, const QString &bandName, double scroll)
{
    return setParam("bandmap/" + widgetID + "/" + bandName + "/scrollfreq", scroll);
}

QVariant LogParam::getBandmapZoom(const QString &widgetID, const QString &bandName, const QVariant &defaultValue)
{
    return getParam("bandmap/" + widgetID + "/" + bandName + "/zoom", defaultValue);
}

bool LogParam::setBandmapZoom(const QString &widgetID, const QString &bandName, const QVariant &zoom)
{
    return setParam("bandmap/" + widgetID + "/" + bandName + "/zoom", zoom);
}

bool LogParam::setBandmapAging(const QString &widgetID, int aging)
{
    return setParam("bandmap/" + widgetID + "/spotaging", aging);
}

int LogParam::getBandmapAging(const QString &widgetID)
{
    return getParam("bandmap/" + widgetID + "/spotaging", 0).toInt();
}

bool LogParam::setBandmapCenterRX(const QString &widgetID, bool centerRX)
{
    return setParam("bandmap/" + widgetID + "/centerrx", centerRX);
}

bool LogParam::getBandmapCenterRX(const QString &widgetID)
{
    return getParam("bandmap/" + widgetID + "/centerrx", true).toBool();
}

bool LogParam::setBandmapFocusNotes(const QString &widgetID, bool enabled)
{
    FCT_IDENTIFICATION;

    return setParam("bandmap/" + widgetID + "/focusnotes", enabled);
}

bool LogParam::getBandmapFocusNotes(const QString &widgetID)
{
    FCT_IDENTIFICATION;

    return getParam("bandmap/" + widgetID + "/focusnotes", false).toBool();
}

bool LogParam::setBandmapShowEmergency(const QString &widgetID, bool show)
{
    return setParam("bandmap/" + widgetID + "/showemergency", show);
}

bool LogParam::getBandmapShowEmergency(const QString &widgetID)
{
    return getParam("bandmap/" + widgetID + "/showemergency", true).toBool();
}

bool LogParam::setBandmapShowIBP(const QString &widgetID, bool show)
{
    return setParam("bandmap/" + widgetID + "/showibp", show);
}

bool LogParam::getBandmapShowIBP(const QString &widgetID)
{
    return getParam("bandmap/" + widgetID + "/showibp", true).toBool();
}

bool LogParam::setBandmapGuideProfiles(const QString &json)
{
    return setParam("bandmap/guide/profiles", json);
}

QString LogParam::getBandmapGuideProfiles()
{
    return getParam("bandmap/guide/profiles", QString()).toString();
}

bool LogParam::setBandmapGuideCurrentProfile(const QString &id)
{
    return setParam("bandmap/guide/currentprofile", id);
}

QString LogParam::getBandmapGuideCurrentProfile()
{
    return getParam("bandmap/guide/currentprofile", QString()).toString();
}

bool LogParam::setBandmapGuideEnabled(bool state)
{
    return setParam("bandmap/guide/enabled", state);
}

bool LogParam::getBandmapGuideEnabled()
{
    return getParam("bandmap/guide/enabled", false).toBool();
}

QString LogParam::getAwardsLastAward()
{
    FCT_IDENTIFICATION;

    return getParam("awards/lastaward").toString();
}

void LogParam::setAwardsLastAward(const QString &award)
{
    FCT_IDENTIFICATION;

    setParam("awards/lastaward", award);
}

QString LogParam::getAwardsLastMyEntity()
{
    FCT_IDENTIFICATION;

    return getParam("awards/lastmyentity").toString();
}

void LogParam::setAwardsLastMyEntity(const QString &entity)
{
    FCT_IDENTIFICATION;

    setParam("awards/lastmyentity", entity);
}

QString LogParam::getAwardsLastUserFilter()
{
    FCT_IDENTIFICATION;

    return getParam("awards/lastuserfilter").toString();
}

void LogParam::setAwardsLastUserFilter(const QString &filter)
{
    FCT_IDENTIFICATION;

    setParam("awards/lastuserfilter", filter);
}

bool LogParam::getAwardsConfirmedByState(const QString &name)
{
    FCT_IDENTIFICATION;

    bool defaultState = false;
    if ( name == "lotw" )
        defaultState = getDxccConfirmedByLotwState();
    else if ( name == "paper" )
        defaultState = getDxccConfirmedByPaperState();
    else if ( name == "eqsl" )
        defaultState = getDxccConfirmedByEqslState();

    return getParam("awards/confirmedby/" + name, defaultState).toBool();
}

void LogParam::setAwardsConfirmedByState(const QString &name, bool state)
{
    FCT_IDENTIFICATION;

    setParam("awards/confirmedby/" + name, state);
}

bool LogParam::getAwardsModeState(const QString &name)
{
    FCT_IDENTIFICATION;

    return getParam("awards/mode/" + name, true).toBool();
}

void LogParam::setAwardsModeState(const QString &name, bool state)
{
    FCT_IDENTIFICATION;

    setParam("awards/mode/" + name, state);
}

bool LogParam::getAwardsShowState(const QString &name)
{
    FCT_IDENTIFICATION;

    return getParam("awards/show/" + name, false).toBool();
}

void LogParam::setAwardsShowState(const QString &name, bool state)
{
    FCT_IDENTIFICATION;

    setParam("awards/show/" + name, state);
}

QString LogParam::getUploadQSOLastCall()
{
    return getParam("uploadqso/lastcall").toString();
}

void LogParam::setUploadQSOLastCall(const QString &call)
{
    setParam("uploadqso/lastcall", call);
}

bool LogParam::getUploadeqslQSLComment()
{
    return getParam("uploadqso/eqsl/last_checkcomment", false).toBool();
}

void LogParam::setUploadeqslQSLComment(const bool state)
{
    setParam("uploadqso/eqsl/last_checkcomment", state);
}

bool LogParam::getUploadeqslQSLMessage()
{
    return getParam("uploadqso/eqsl/last_checkqslsmsg", false).toBool();
}

QString LogParam::getUploadeqslQTHProfile()
{
    return getParam("uploadqso/eqsl/last_QTHProfile").toString();
}

void LogParam::setUploadeqslQTHProfile(const QString &qthProfile)
{
    setParam("uploadqso/eqsl/last_QTHProfile", qthProfile);
}

void LogParam::setUploadeqslQSLMessage(const bool state)
{
    setParam("uploadqso/eqsl/last_checkqslsmsg", state);
}

bool LogParam::getUploadServiceState(const QString &name)
{
    return getParam("uploadqso/" + name + "/enabled", false).toBool();
}

void LogParam::setUploadServiceState(const QString &name, bool state)
{
    setParam("uploadqso/" + name + "/enabled", state);
}

int LogParam::getUploadQSOFilterType()
{
    return getParam("uploadqso/filtertype").toInt();
}

void LogParam::setUploadQSOFilterType(int filterID)
{
    setParam("uploadqso/filtertype", filterID);
}

QString LogParam::getUploadLoTWLocation()
{
    return getParam("uploadqso/lotw/last_location").toString();
}

void LogParam::setUploadLoTWLocation(const QString &location)
{
    setParam("uploadqso/lotw/last_location", location);
}

QString LogParam::getImportQslSentStatusPaper()
{
    return getParam("import/qsl_sent_status/paper", "Q").toString();
}

void LogParam::setImportQslSentStatusPaper(const QString &status)
{
    setParam("import/qsl_sent_status/paper", status);
}

QString LogParam::getImportQslSentStatusLoTW()
{
    return getParam("import/qsl_sent_status/lotw", "Q").toString();
}

void LogParam::setImportQslSentStatusLoTW(const QString &status)
{
    setParam("import/qsl_sent_status/lotw", status);
}

QString LogParam::getImportQslSentStatusEQSL()
{
    return getParam("import/qsl_sent_status/eqsl", "Q").toString();
}

void LogParam::setImportQslSentStatusEQSL(const QString &status)
{
    setParam("import/qsl_sent_status/eqsl", status);
}

QString LogParam::getImportQslSentStatusDCL()
{
    return getParam("import/qsl_sent_status/dcl", "Q").toString();
}

void LogParam::setImportQslSentStatusDCL(const QString &status)
{
    setParam("import/qsl_sent_status/dcl", status);
}

QList<AdifRecoveryConfig> LogParam::getAdifRecoveryFiles()
{
    return AdifRecovery::deserializeConfigList(getParam("adifrecovery/files").toString());
}

void LogParam::setAdifRecoveryFiles(const QList<AdifRecoveryConfig> &files)
{
    setParam("adifrecovery/files", AdifRecovery::serializeConfigList(files));
}

AdifRecoveryState LogParam::getAdifRecoveryState(const QString &fileKey)
{
    return AdifRecovery::deserializeState(getParam("adifrecovery/state/" + fileKey).toString());
}

void LogParam::setAdifRecoveryState(const QString &fileKey, const AdifRecoveryState &state)
{
    setParam("adifrecovery/state/" + fileKey, AdifRecovery::serializeState(state));
}

void LogParam::removeAdifRecoveryState(const QString &fileKey)
{
    removeParamGroup("adifrecovery/state/" + fileKey);
}

QString LogParam::getAdifRecoveryQslSentStatusPaper()
{
    return getParam("adifrecovery/qsl_sent_status/paper", "Q").toString();
}

void LogParam::setAdifRecoveryQslSentStatusPaper(const QString &status)
{
    setParam("adifrecovery/qsl_sent_status/paper", status);
}

QString LogParam::getAdifRecoveryQslSentStatusLoTW()
{
    return getParam("adifrecovery/qsl_sent_status/lotw", "Q").toString();
}

void LogParam::setAdifRecoveryQslSentStatusLoTW(const QString &status)
{
    setParam("adifrecovery/qsl_sent_status/lotw", status);
}

QString LogParam::getAdifRecoveryQslSentStatusEQSL()
{
    return getParam("adifrecovery/qsl_sent_status/eqsl", "Q").toString();
}

void LogParam::setAdifRecoveryQslSentStatusEQSL(const QString &status)
{
    setParam("adifrecovery/qsl_sent_status/eqsl", status);
}

QString LogParam::getAdifRecoveryQslSentStatusDCL()
{
    return getParam("adifrecovery/qsl_sent_status/dcl", "Q").toString();
}

void LogParam::setAdifRecoveryQslSentStatusDCL(const QString &status)
{
    setParam("adifrecovery/qsl_sent_status/dcl", status);
}

bool LogParam::getDownloadQSLServiceState(const QString &name)
{
    return getParam("downloadqsl/" + name + "/enabled", false).toBool();
}

void LogParam::setDownloadQSLServiceState(const QString &name, bool state)
{
    setParam("downloadqsl/" + name + "/enabled", state);
}

void LogParam::setDownloadQSLServiceLastDate(const QString &name, const QDate &date)
{
    setParam("downloadqsl/" + name + "/lastdate", date);
}

bool LogParam::getDownloadQSLServiceLastQSOQSL(const QString &name)
{
    return getParam("downloadqsl/" + name + "/qsoqsl", true).toBool();
}

void LogParam::setDownloadQSLServiceLastQSOQSL(const QString &name, bool state)
{
    setParam("downloadqsl/" + name + "/qsoqsl", state);
}

static QString downloadQSLLoTWLastDateKey(const QString &username, const QString &call, bool qslSince)
{
    FCT_IDENTIFICATION;

    const QByteArray normalizedCall = call.trimmed().toUpper().toUtf8();

    return QStringLiteral("downloadqsl/lotw/lastdate/%1/%2/%3")
            .arg(qslSince ? QStringLiteral("qsl") : QStringLiteral("qso"),
                 QString::fromLatin1(username.toUtf8().toHex()),
                 QString::fromLatin1(normalizedCall.toHex()));
}

QDate LogParam::getDownloadQSLLoTWLastDate(const QString &username, const QString &call, bool qslSince)
{
    FCT_IDENTIFICATION;

    if ( username.isEmpty() || call.trimmed().isEmpty() )
        return QDate(1900, 1, 1);

    // Earlier dates have no account identity and could skip records for this account.
    const QDate date = getParam(downloadQSLLoTWLastDateKey(username, call, qslSince)).toDate();
    return date.isValid() ? date : QDate(1900, 1, 1);
}

void LogParam::setDownloadQSLLoTWLastDate(const QString &username, const QString &call,
                                         bool qslSince, const QDate &date)
{
    FCT_IDENTIFICATION;

    if ( username.isEmpty() || call.trimmed().isEmpty() || !date.isValid() )
        return;

    setParam(downloadQSLLoTWLastDateKey(username, call, qslSince), date);
}

bool LogParam::hasDownloadQSLLoTWLastCall()
{
    return getParam("downloadqsl/lotw/lastmycallsign").isValid();
}

QString LogParam::getDownloadQSLLoTWLastCall()
{
    return getParam("downloadqsl/lotw/lastmycallsign").toString();
}

void LogParam::setDownloadQSLLoTWLastCall(const QString &call)
{
    // an empty callsign means All Log Callsigns; a null QString would be stored as NULL,
    // which getParam() reads as a missing value
    setParam("downloadqsl/lotw/lastmycallsign", call.isNull() ? QString("") : call);
}

static QString downloadQSLeQSLStartDateKey(const QString &username, const QString &profile, const QString &dateType)
{
    FCT_IDENTIFICATION;

    const QByteArray normalizedUsername = username.trimmed().toUpper().toUtf8();
    const QByteArray normalizedProfile = profile.trimmed().toUtf8();
    const QString profileScope = normalizedProfile.isEmpty()
            ? QStringLiteral("all")
            : QString::fromLatin1(normalizedProfile.toHex());

    return QStringLiteral("downloadqsl/eqsl/%1/%2/%3")
            .arg(dateType, QString::fromLatin1(normalizedUsername.toHex()), profileScope);
}

QDate LogParam::getDownloadQSLeQSLStartDate(const QString &username, const QString &profile, bool qslSince)
{
    FCT_IDENTIFICATION;

    if ( username.trimmed().isEmpty() )
        return QDate(1900, 1, 1);

    const QString dateType = qslSince ? QStringLiteral("receivedsince") : QStringLiteral("qsosince");
    const QDate date = getParam(downloadQSLeQSLStartDateKey(username, profile, dateType)).toDate();
    if ( date.isValid() )
        return date;

    if ( qslSince )
    {
        const QString oldKey = downloadQSLeQSLStartDateKey(username, profile, QStringLiteral("lastdate/qsl"));
        const QDate oldDate = getParam(oldKey).toDate();
        // The scope marker identifies a date that may have been copied without knowing its original account.
        if ( oldDate.isValid() && getParam("downloadqsl/eqsl/lastdate/legacyscope").toString() != oldKey )
            return oldDate;
    }

    return QDate(1900, 1, 1);
}

void LogParam::setDownloadQSLeQSLStartDate(const QString &username, const QString &profile,
                                          bool qslSince, const QDate &date)
{
    FCT_IDENTIFICATION;

    if ( username.trimmed().isEmpty() || !date.isValid() )
        return;

    const QString dateType = qslSince ? QStringLiteral("receivedsince") : QStringLiteral("qsosince");
    setParam(downloadQSLeQSLStartDateKey(username, profile, dateType), date);
}

QString LogParam::getDownloadQSLeQSLLastProfile()
{
    return getParam("downloadqsl/eqsl/lastqthprofile").toString();
}

void LogParam::setDownloadQSLeQSLLastProfile(const QString &profile)
{
    setParam("downloadqsl/eqsl/lastqthprofile", profile);
}

QString LogParam::getQRZCOMCallbookUsername()
{
    return getParam("services/qrzcom/callbook/username").toString().trimmed();
}

void LogParam::setQRZCOMCallbookUsername(const QString &username)
{
    setParam("services/qrzcom/callbook/username", username);
}

QStringList LogParam::getQRZCOMAPICallsignsList()
{
    return getParamStringList("services/qrzcom/logbook/apicallsigns");
}

void LogParam::setQRZCOMAPICallsignsList(const QStringList &list)
{
    setParam("services/qrzcom/logbook/apicallsigns", list);
}

QString LogParam::getCloudlogAPIEndpoint()
{
    return getParam(CLOUDLOG_API_ENDPOINT_KEY, "http://localhost").toString();
}

void LogParam::setCloudlogAPIEndpoint(const QString &endpoint)
{
    setParam(CLOUDLOG_API_ENDPOINT_KEY, endpoint);
}

uint LogParam::getCloudlogStationID()
{
    return getParam("services/cloudlog/logbook/stationid").toUInt();
}

void LogParam::setCloudlogStationID(uint stationID)
{
    setParam("services/cloudlog/logbook/stationid", stationID);
}

QString LogParam::getClublogLogbookReqEmail()
{
    return getParam("services/clublog/logbook/regemail").toString().trimmed();
}

void LogParam::setClublogLogbookReqEmail(const QString &email)
{
    setParam("services/clublog/logbook/regemail", email);
}

bool LogParam::getClublogUploadImmediatelyEnabled()
{
    return getParam("services/clublog/logbook/uploadimmediately", false).toBool();
}

void LogParam::setClublogUploadImmediatelyEnabled(bool state)
{
    setParam("services/clublog/logbook/uploadimmediately", state);
}

QString LogParam::getEQSLLogbookUsername()
{
    return getParam("services/eqsl/logbook/username").toString().trimmed();
}

void LogParam::setEQSLLogbookUsername(const QString &username)
{
    setParam("services/eqsl/logbook/username", username);
}

QString LogParam::getHamQTHCallbookUsername()
{
    return getParam("services/hamqth/callbook/username").toString().trimmed();
}

void LogParam::setHamQTHCallbookUsername(const QString &username)
{
    setParam("services/hamqth/callbook/username", username);
}

QString LogParam::getHRDLogLogbookReqCallsign()
{
    return getParam("services/hrdlog/logbook/regcallsign").toString().trimmed();
}

void LogParam::setHRDLogLogbookReqCallsign(const QString &callsign)
{
    setParam("services/hrdlog/logbook/regcallsign", callsign);
}

bool LogParam::getHRDLogOnAir()
{
    return getParam("services/hrdlog/logbook/onair", false).toBool();
}

void LogParam::setHRDLogOnAir(bool state)
{
    setParam("services/hrdlog/logbook/onair", state);
}

QString LogParam::getKSTChatUsername()
{
    return getParam("services/kst/chat/username").toString().trimmed();
}

void LogParam::setKSTChatUsername(const QString &username)
{
    setParam("services/kst/chat/username", username);
}

QString LogParam::getLoTWCallbookUsername()
{
    return getParam("services/lotw/callbook/username").toString().trimmed();
}

void LogParam::setLoTWCallbookUsername(const QString &username)
{
    setParam("services/lotw/callbook/username", username);
}

QString LogParam::getLoTWTQSLPath(const QString &defaultPath)
{
    return getParam("services/lotw/callbook/tqsl", defaultPath).toString().trimmed();
}

bool LogParam::setLoTWTQSLPath(const QString &path)
{
    FCT_IDENTIFICATION;
    return setParam("services/lotw/callbook/tqsl", path);
}

bool LogParam::isLoTWTQSLPathKey(const QString &key)
{
    return key.compare("services/lotw/callbook/tqsl", Qt::CaseInsensitive) == 0;
}

QString LogParam::getPrimaryCallbook(const QString &defaultValue)
{
    return getParam("callbook/primary", defaultValue).toString();
}

void LogParam::setPrimaryCallbook(const QString &callbookName)
{
    setParam("callbook/primary", callbookName);
}

QString LogParam::getSecondaryCallbook(const QString &defaultValue)
{
    return getParam("callbook/secondary", defaultValue).toString();
}

void LogParam::setSecondaryCallbook(const QString &callbookName)
{
    setParam("callbook/secondary", callbookName);
}

QString LogParam::getQSLManagerSource(const QString &defaultValue)
{
    return getParam("qslmanager/source", defaultValue).toString();
}

void LogParam::setQSLManagerSource(const QString &sourceId)
{
    setParam("qslmanager/source", sourceId);
}

QString LogParam::getCallbookWebLookupURL(const QString &defaultURL)
{
    return getParam("callbook/weblookupurl", defaultURL).toString();
}

void LogParam::setCallbookWebLookupURL(const QString &url)
{
    setParam("callbook/weblookupurl", url);
}

QString LogParam::getNetworkNotifLogQSOAddrs()
{
    return getParam("network/notif/log/qso/addrs").toString();
}

void LogParam::setNetworkNotifLogQSOAddrs(const QString &addrs)
{
    setParam("network/notif/log/qso/addrs", addrs);
}

QString LogParam::getNetworkNotifDXCSpotAddrs()
{
    return getParam("network/notif/dxc/spot/addrs").toString();
}

void LogParam::setNetworkNotifDXCSpotAddrs(const QString &addrs)
{
    setParam("network/notif/dxc/spot/addrs", addrs);
}

QString LogParam::getNetworkNotifWSJTXCQSpotAddrs()
{
    return getParam("network/notif/wsjtx/cqspot/addrs").toString();
}

void LogParam::setNetworkNotifWSJTXCQSpotAddrs(const QString &addrs)
{
    setParam("network/notif/wsjtx/cqspot/addrs", addrs);
}

QString LogParam::getNetworkNotifAlertsSpotAddrs()
{
    return getParam("network/notif/alerts/spot/addrs").toString();
}

void LogParam::setNetworkNotifAlertsSpotAddrs(const QString &addrs)
{
    setParam("network/notif/alerts/spot/addrs", addrs);
}

QString LogParam::getNetworkNotifRigStateAddrs()
{
    return getParam("network/notif/rig/state/addrs").toString();
}

void LogParam::setNetworkNotifRigStateAddrs(const QString &addrs)
{
    setParam("network/notif/rig/state/addrs", addrs);
}

int LogParam::getNetworkFldigiUDPListenerPort(int defaultPort)
{
    return getParam("network/listener/fldigi/udp/port", defaultPort).toInt();
}

void LogParam::setNetworkFldigiUDPListenerPort(int port)
{
    setParam("network/listener/fldigi/udp/port", port);
}

int LogParam::getNetworkWsjtxListenerPort(int defaultPort)
{
    return getParam("network/listener/wsjtx/port", defaultPort).toInt();
}

void LogParam::setNetworkNotifRigStateAddrs(int port)
{
    setParam("network/listener/wsjtx/port", port);
}

QString LogParam::getNetworkWsjtxForwardAddrs()
{
    return getParam("network/forwarder/wsjtx/addrs").toString();
}

void LogParam::setNetworkWsjtxForwardAddrs(const QString &addrs)
{
    setParam("network/forwarder/wsjtx/addrs", addrs);
}

bool LogParam::getNetworkWsjtxListenerJoinMulticast()
{
    return getParam("network/listener/wsjtx/multicast/join", false).toBool();
}

void LogParam::setNetworkWsjtxListenerJoinMulticast(bool state)
{
    setParam("network/listener/wsjtx/multicast/join", state);
}

QString LogParam::getNetworkWsjtxListenerMulticastAddr()
{
    return getParam("network/listener/wsjtx/multicast/addr").toString();
}

void LogParam::setNetworkWsjtxListenerMulticastAddr(const QString &addr)
{
    setParam("network/listener/wsjtx/multicast/addr", addr);
}

int LogParam::getNetworkWsjtxListenerMulticastTTL()
{
    return getParam("network/listener/wsjtx/multicast/ttl").toInt();
}

void LogParam::setNetworkWsjtxListenerMulticastTTL(int ttl)
{
    setParam("network/listener/wsjtx/multicast/ttl", ttl);
}

QStringList LogParam::getEnabledMemberlists()
{
    return getParamStringList("memberlist/enabledlists");
}

void LogParam::setEnabledMemberlists(const QStringList &list)
{
    setParam("memberlist/enabledlists", list);
}

int LogParam::getAlertAging()
{
    return getParam("alert/aging").toInt();
}

void LogParam::setAlertAging(int aging)
{
    setParam("alert/aging", aging);
}

QByteArray LogParam::getAlertWidgetState()
{
    return QByteArray::fromBase64(getParam("alert/widgetstate").toByteArray());
}

void LogParam::setAlertWidgetState(const QByteArray &state)
{
    setParam("alert/widgetstate", state.toBase64());
}

bool LogParam::getCWConsoleSendWord()
{
    return getParam("cwconsole/sendword", false).toBool();
}

void LogParam::setCWConsoleSendWord(bool state)
{
    setParam("cwconsole/sendword", state);
}

bool LogParam::getChatSelectedRoom()
{
    return getParam("chat/selectedroom", 0).toInt();
}

void LogParam::setChatSelectedRoom(int room)
{
    setParam("chat/selectedroom", room);
}

double LogParam::getNewContactFreq()
{
    return getParam("newcontact/freq", 3.5).toDouble();
}

void LogParam::setNewContactFreq(double freq)
{
    setParam("newcontact/freq", freq);
}

QString LogParam::getNewContactBand()
{
    return getParam("newcontact/band").toString();
}

void LogParam::setNewContactBand(const QString &band)
{
    setParam("newcontact/band", band);
}

QString LogParam::getNewContactMode()
{
    return getParam("newcontact/mode", "CW").toString();
}

void LogParam::setNewContactMode(const QString &mode)
{
    setParam("newcontact/mode", mode);
}

QString LogParam::getNewContactSubMode()
{
    return getParam("newcontact/submode").toString();
}

void LogParam::setNewContactSubMode(const QString &submode)
{
    setParam("newcontact/submode", submode);
}

double LogParam::getNewContactPower()
{
    return getParam("newcontact/power", 100).toDouble();
}

void LogParam::setNewContactPower(double power)
{
    setParam("newcontact/power", power);
}

int LogParam::getNewContactTabIndex()
{
    return getParam("newcontact/tabindex", 0).toInt();
}

void LogParam::setNewContactTabIndex(int index)
{
    setParam("newcontact/tabindex", index);
}

QString LogParam::getNewContactQSLSent()
{
    return getParam("newcontact/sqlsent", "Q").toString();
}

void LogParam::setNewContactQSLSent(const QString &qslsent)
{
    setParam("newcontact/sqlsent", qslsent);
}

QString LogParam::getNewContactLoTWQSLSent()
{
    return getParam("newcontact/lotwsqlsent", "Q").toString();
}

void LogParam::setNewContactLoTWQSLSent(const QString &qslsent)
{
    setParam("newcontact/lotwsqlsent", qslsent);
}

QString LogParam::getNewContactEQSLWQSLSent()
{
    return getParam("newcontact/eqslsqlsent", "Q").toString();
}

void LogParam::setNewContactEQSLQSLSent(const QString &qslsent)
{
    setParam("newcontact/eqslsqlsent", qslsent);
}

QString LogParam::getNewContactQSLVia()
{
    return getParam("newcontact/qslvia").toString();
}

void LogParam::setNewContactQSLVia(const QString &qslvia)
{
    setParam("newcontact/qslvia", qslvia);
}

QString LogParam::getNewContactPropMode()
{
    return getParam("newcontact/propmode").toString();
}

void LogParam::setNewContactPropMode(const QString &propmode)
{
    setParam("newcontact/propmode", propmode);
}

bool LogParam::getNewContactTabsExpanded()
{
    return getParam("newcontact/tabsexpand", true).toBool();
}

void LogParam::setNewContactTabsExpanded(bool state)
{
    setParam("newcontact/tabsexpand", state);
}

QString LogParam::getNewContactSatName()
{
    return getParam("newcontact/satname").toString();
}

void LogParam::setNewContactSatName(const QString &name)
{
    setParam("newcontact/satname", name);
}

QStringList LogParam::getMapLayerStates(const QString &widgetID)
{
    return getKeys(widgetID + "/layerstate/");
}

bool LogParam::getMapLayerState(const QString &widgetID, const QString &layerName)
{
    return getParam(widgetID + "/layerstate/" + layerName).toBool();
}

void LogParam::setMapLayerState(const QString &widgetID, const QString &layerName, bool state)
{
    setParam(widgetID + "/layerstate/" + layerName, state);
}

double LogParam::getOfflineMapZoom()
{
    return getParam("offlinemap/mapzoom", 1.0).toDouble();
}

void LogParam::setOfflineMapZoom(double zoom)
{
    setParam("offlinemap/mapzoom", zoom);
}

QPointF LogParam::getOfflineMapCenter()
{
    return QPointF(getParam("offlinemap/mapcenterx", qQNaN()).toDouble(),
                   getParam("offlinemap/mapcentery", qQNaN()).toDouble());
}

void LogParam::setOfflineMapCenter(const QPointF &center)
{
    setParam("offlinemap/mapcenterx", center.x());
    setParam("offlinemap/mapcentery", center.y());
}

double LogParam::getRotatorMapZoom()
{
    return getParam("rotator/mapzoom", 1.0).toDouble();
}

void LogParam::setRotatorMapZoom(double zoom)
{
    setParam("rotator/mapzoom", zoom);
}

QPointF LogParam::getRotatorMapCenter()
{
    return QPointF(getParam("rotator/mapcenterx", 0.0).toDouble(),
                   getParam("rotator/mapcentery", 0.0).toDouble());
}

void LogParam::setRotatorMapCenter(const QPointF &center)
{
    setParam("rotator/mapcenterx", center.x());
    setParam("rotator/mapcentery", center.y());
}

uint LogParam::getWsjtxFilterDxccStatus()
{
    return getParam("wsjtx/filter/dxccstatus", (DxccStatus::NewEntity | DxccStatus::NewBand |
                                                DxccStatus::NewMode   | DxccStatus::NewSlot |
                                                DxccStatus::Worked    | DxccStatus::Confirmed)).toUInt();
}

void LogParam::setWsjtxFilterDxccStatus(uint mask)
{
    setParam("wsjtx/filter/dxccstatus", mask);
}

DxccLogStatusCondition LogParam::getWsjtxFilterLogStatus()
{
    FCT_IDENTIFICATION;

    const QVariant value = getParam("wsjtx/filter/logstatus");
    return value.isValid() ? DxccLogStatusCondition::fromJson(value.toString())
                           : DxccLogStatusCondition(getWsjtxFilterDxccStatus());
}

bool LogParam::setWsjtxFilterLogStatus(const DxccLogStatusCondition &condition)
{
    FCT_IDENTIFICATION;

    return setParam("wsjtx/filter/logstatus", condition.toJson());
}

QString LogParam::getWsjtxFilterContRE()
{
    return getParam("wsjtx/filter/contregexp", "NOTHING|AF|AN|AS|EU|NA|OC|SA").toString();
}

void LogParam::setWsjtxFilterContRE(const QString &re)
{
    setParam("wsjtx/filter/contregexp", re);
}

int LogParam::getWsjtxFilterDistance()
{
    return getParam("wsjtx/filter/distance", 0).toInt();
}

void LogParam::setWsjtxFilterDistance(int dist)
{
    setParam("wsjtx/filter/distance", dist);
}

int LogParam::getWsjtxFilterSNR()
{
    return getParam("wsjtx/filter/snr", -41).toInt();
}

void LogParam::setWsjtxFilterSNR(int snr)
{
    setParam("wsjtx/filter/snr", snr);
}

QStringList LogParam::getWsjtxMemberlists()
{
    return getParamStringList("wsjtx/filter/memberlists");
}

void LogParam::setWsjtxMemberlists(const QStringList &list)
{
    setParam("wsjtx/filter/memberlists", list);
}

QByteArray LogParam::getWsjtxWidgetState()
{
    return QByteArray::fromBase64(getParam("wsjtx/widgetstate").toByteArray());
}

void LogParam::setWsjtxWidgetState(const QByteArray &state)
{
    setParam("wsjtx/widgetstate", state.toBase64());
}

bool LogParam::getWsjtxOutputColorCQSpot()
{
    return getParam("wsjtx/output/colorcqspot", false).toBool();
}

void LogParam::setWsjtxOutputColorCQSpot(bool state)
{
    setParam("wsjtx/output/colorcqspot", state);
}

uint LogParam::getDXCFilterDxccStatus()
{
    return getParam("dxc/filter/dx/dxccstatus", (DxccStatus::NewEntity | DxccStatus::NewBand |
                                                 DxccStatus::NewMode   | DxccStatus::NewSlot |
                                                 DxccStatus::Worked    | DxccStatus::Confirmed)).toUInt();
}

void LogParam::setDXCFilterDxccStatus(uint mask)
{
    setParam("dxc/filter/dx/dxccstatus", mask);
}

DxccLogStatusCondition LogParam::getDXCFilterLogStatus()
{
    FCT_IDENTIFICATION;

    const QVariant value = getParam("dxc/filter/dx/logstatus");
    return value.isValid() ? DxccLogStatusCondition::fromJson(value.toString())
                           : DxccLogStatusCondition(getDXCFilterDxccStatus());
}

bool LogParam::setDXCFilterLogStatus(const DxccLogStatusCondition &condition)
{
    FCT_IDENTIFICATION;

    return setParam("dxc/filter/dx/logstatus", condition.toJson());
}

QString LogParam::getDXCFilterContRE()
{
    return getParam("dxc/filter/dx/contregexp", "NOTHING|AF|AN|AS|EU|NA|OC|SA").toString();
}

void LogParam::setDXCFilterContRE(const QString &re)
{
    setParam("dxc/filter/dx/contregexp", re);
}

QString LogParam::getDXCFilterSpotterContRE()
{
    return getParam("dxc/filter/spotter/contregexp", "NOTHING|AF|AN|AS|EU|NA|OC|SA").toString();
}

void LogParam::setDXCFilterSpotterContRE(const QString &re)
{
    setParam("dxc/filter/spotter/contregexp", re);
}

bool LogParam::getDXCFilterDedup()
{
    return getParam("dxc/filter/dedup", false).toBool();
}

void LogParam::setDXCFilterDedup(bool state)
{
    setParam("dxc/filter/dedup", state);
}

int LogParam::getDXCFilterDedupTime(int defaultValue)
{
    return getParam("dxc/filter/deduptime", defaultValue).toInt();
}

void LogParam::setDXCFilterDedupTime(int value)
{
    setParam("dxc/filter/deduptime", value);
}

int LogParam::getDXCFilterDedupFreq(int defaultValue)
{
    return getParam("dxc/filter/dedupfreq", defaultValue).toInt();
}

void LogParam::setDXCFilterDedupFreq(int value)
{
    setParam("dxc/filter/dedupfreq", value);
}

QStringList LogParam::getDXCFilterMemberlists()
{
    return getParamStringList("dxc/filter/dx/memberlists");
}

void LogParam::setDXCFilterMemberlists(const QStringList &list)
{
    setParam("dxc/filter/dx/memberlists", list);
}

bool LogParam::getDXCAutoconnectServer()
{
    return getParam("dxc/autoconnect", false).toBool();
}

void LogParam::setDXCAutoconnectServer(bool state)
{
    setParam("dxc/autoconnect", state);
}

bool LogParam::getDXCKeepQSOs()
{
    return getParam("dxc/keepqsos", false).toBool();
}

void LogParam::setDXCKeepQSOs(bool state)
{
    setParam("dxc/keepqsos", state);
}

QByteArray LogParam::getDXCDXTableState()
{
    return QByteArray::fromBase64(getParam("dxc/dxtablestate").toByteArray());
}

void LogParam::setDXCDXTableState(const QByteArray &state)
{
    setParam("dxc/dxtablestate", state.toBase64());
}

QByteArray LogParam::getDXCWCYTableState()
{
    return QByteArray::fromBase64(getParam("dxc/wcytablestate").toByteArray());
}

void LogParam::setDXCWCYTableState(const QByteArray &state)
{
    setParam("dxc/wcytablestate", state.toBase64());
}

QByteArray LogParam::getDXCWWVTableState()
{
    return QByteArray::fromBase64(getParam("dxc/wwvtablestate").toByteArray());
}

void LogParam::setDXCWWVTableState(const QByteArray &state)
{
    setParam("dxc/wwvtablestate", state.toBase64());
}

QByteArray LogParam::getDXCTOALLTableState()
{
    return QByteArray::fromBase64(getParam("dxc/toalltablestate").toByteArray());
}

void LogParam::setDXCTOALLTableState(const QByteArray &state)
{
    setParam("dxc/toalltablestate", state.toBase64());
}

int LogParam::getDXCConsoleFontSize()
{
    return getParam("dxc/console/fontsize", -1).toInt();
}

void LogParam::setDXCConsoleFontSize(int value)
{
    setParam("dxc/console/fontsize", value);
}

QStringList LogParam::getDXCServerlist()
{
    return getParamStringList("dxc/serverlist", {"hamqth.com:7300"});
}

void LogParam::setDXCServerlist(const QStringList &list)
{
    setParam("dxc/serverlist", list);
}

QString LogParam::getDXCLastServer()
{
    return getParam("dxc/lastserver").toString();
}

void LogParam::setDXCLastServer(const QString &server)
{
    setParam("dxc/lastserver", server);
}

QByteArray LogParam::getDXCCommandHistory(const QString &server)
{
    FCT_IDENTIFICATION;

    return getParam(QStringLiteral("dxc/commandhistory/%1").arg(server)).toByteArray();
}

bool LogParam::setDXCCommandHistory(const QString &server, const QByteArray &history)
{
    FCT_IDENTIFICATION;

    return setParam(QStringLiteral("dxc/commandhistory/%1").arg(server), history);
}

QString LogParam::getDXCSpotCommentTemplate()
{
    FCT_IDENTIFICATION;

    return getParam(QStringLiteral("dxc/spotcommenttemplate")).toString();
}

QStringList LogParam::getDXCSpotCommentTemplateHistory()
{
    FCT_IDENTIFICATION;

    return getParamStringList(QStringLiteral("dxc/spotcommenttemplatehistory"), {getDXCSpotCommentTemplate()});
}

bool LogParam::setDXCSpotCommentTemplateHistory(const QStringList &history)
{
    FCT_IDENTIFICATION;

    return setParam(QStringLiteral("dxc/spotcommenttemplatehistory"), history);
}

bool LogParam::setDXCSpotCommentTemplate(const QString &text)
{
    FCT_IDENTIFICATION;

    return setParam(QStringLiteral("dxc/spotcommenttemplate"), text);
}

bool LogParam::getDXCCopyCommentToQSO()
{
    FCT_IDENTIFICATION;

    return getParam(QStringLiteral("dxc/copycommenttoqso"), false).toBool();
}

bool LogParam::setDXCCopyCommentToQSO(bool enabled)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << enabled;

    return setParam(QStringLiteral("dxc/copycommenttoqso"), enabled);
}

QString LogParam::getDXCFilterModeRE()
{
    QString defaultValue = "NOTHING|"
            + BandPlan::MODE_GROUP_STRING_PHONE + "|"
            + BandPlan::MODE_GROUP_STRING_CW + "|"
            + BandPlan::MODE_GROUP_STRING_FTx + "|"
            + BandPlan::MODE_GROUP_STRING_DIGITAL;
    return getParam("dxc/filter/dx/moderegexp", defaultValue).toString();
}

void LogParam::setDXCFilterModeRE(const QString &re)
{
    setParam("dxc/filter/dx/moderegexp", re);
}

QStringList LogParam::getDXCExcludedBands()
{
    return getParamStringList("dxc/filter/excludedbands");
}

void LogParam::setDXCExcludedBands(const QStringList &excluded)
{
    setParam("dxc/filter/excludedbands", excluded);
}

QSet<int> LogParam::getExportColumnSet(const QString &paramName, const QSet<int> &defaultValue)
{
    QSet<int> set;
    QStringList defaultValueList;

    for (int val : defaultValue)
        defaultValueList << QString::number(val);

    const QStringList sourceList = getParamStringList("exportadi/" + paramName, defaultValueList);

    for (const QString &s : sourceList)
        set.insert(s.toInt());

    return set;
}

void LogParam::setExportColumnSet(const QString &paramName, const QSet<int> &set)
{
    QStringList valueList;

    for (int val : set)
        valueList << QString::number(val);

    setParam("exportadi/" + paramName, valueList);
}

QByteArray LogParam::getLogbookState()
{
    return QByteArray::fromBase64(getParam("logbook/maintablestate").toByteArray());
}

void LogParam::setLogbookState(const QByteArray &state)
{
    setParam("logbook/maintablestate", state.toBase64());
}

int LogParam::getLogbookFilterSearchType(int defaultValue)
{
    return getParam("logbook/filter/searchtype", defaultValue).toInt();
}

void LogParam::setLogbookFilterSearchType(int type)
{
    setParam("logbook/filter/searchtype", type);
}

QString LogParam::getLogbookFilterBand()
{
    return getParam("logbook/filter/band").toString();
}

void LogParam::setLogbookFilterBand(const QString &name)
{
    setParam("logbook/filter/band", name);
}

QString LogParam::getLogbookFilterMode()
{
    return getParam("logbook/filter/mode").toString();
}

void LogParam::setLogbookFilterMode(const QString &name)
{
    setParam("logbook/filter/mode", name);
}

QString LogParam::getLogbookFilterCountry()
{
    return getParam("logbook/filter/country").toString();
}

void LogParam::setLogbookFilterCountry(const QString &name)
{
    setParam("logbook/filter/country", name);
}

QString LogParam::getLogbookFilterUserFilter()
{
    return getParam("logbook/filter/userfilter").toString();
}

void LogParam::setLogbookFilterUserFilter(const QString &name)
{
    setParam("logbook/filter/userfilter", name);
}

QString LogParam::getLogbookFilterClub()
{
    return getParam("logbook/filter/club").toString();
}

void LogParam::setLogbookFilterClub(const QString &name)
{
    setParam("logbook/filter/club", name);
}

QByteArray LogParam::getEncryptedPasswords()
{
    return QByteArray::fromBase64(getParam("security/encryptedpasswords").toByteArray());
}

bool LogParam::setEncryptedPasswords(const QByteArray &data)
{
    FCT_IDENTIFICATION;

    return setParam("security/encryptedpasswords", data.toBase64());
}

bool LogParam::removeEncryptedPasswords()
{
    FCT_IDENTIFICATION;
    return removeParamGroup("security/encryptedpasswords");
}

QString LogParam::getSourcePlatform()
{
    return getParam("sourceplatform").toString();
}

bool LogParam::setSourcePlatform(const QString &platform)
{
    FCT_IDENTIFICATION;

    return setParam("sourceplatform", platform);
}

bool LogParam::removeSourcePlatform()
{
    FCT_IDENTIFICATION;
    return removeParamGroup("sourceplatform");
}

bool LogParam::getAlertNotificationEnabled()
{
    FCT_IDENTIFICATION;

    return getParam("alert/notification/enabled", true).toBool();
}

void LogParam::setAlertNotificationEnabled(bool enabled)
{
    FCT_IDENTIFICATION;

    setParam("alert/notification/enabled", enabled);
}

int LogParam::getMainWindowDarkMode()
{
    return getParam("mainwindow/darkmode", 0).toInt();
}

void LogParam::setMainWindowDarkMode(int state)
{
    setParam("mainwindow/darkmode", state);
}

bool LogParam::getShowDxccFlags()
{
    return getParam("gui/show_dxcc_flags", true).toBool();
}

void LogParam::setShowDxccFlags(bool state)
{
    setParam("gui/show_dxcc_flags", state);
}

QVariantMap LogParam::getQsoStatusColors()
{
    const QByteArray json = getParam("gui/qso_status_colors", QByteArray()).toByteArray();
    const QJsonDocument doc = QJsonDocument::fromJson(json);

    return doc.isObject() ? doc.object().toVariantMap() : QVariantMap();
}

void LogParam::setQsoStatusColors(const QVariantMap &colors)
{
    QJsonObject object;
    for ( auto i = colors.constBegin(); i != colors.constEnd(); ++i )
        object.insert(i.key(), i.value().toString());

    setParam("gui/qso_status_colors", QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QByteArray LogParam::getMainWindowGeometry()
{
    return QByteArray::fromBase64(getParam("mainwindow/geometry").toByteArray());
}

void LogParam::setMainWindowGeometry(const QByteArray &state)
{
    setParam("mainwindow/geometry", state.toBase64());
}

QByteArray LogParam::getMainWindowState()
{
    return QByteArray::fromBase64(getParam("mainwindow/state").toByteArray());
}

void LogParam::setMainWindowState(const QByteArray &state)
{
    setParam("mainwindow/state", state.toBase64());
}

QString LogParam::getMainWindowBandmapWidgets()
{
    return getParam("mainwindow/bandmapwidgets").toString();
}

void LogParam::setMainWindowBandmapWidgets(const QString &value)
{
    setParam("mainwindow/bandmapwidgets", value);
}

void LogParam::removeMainWindowBandmapWidgets()
{
    removeParamGroup("mainwindow/bandmapwidgets");
}

int LogParam::getQslLabelTemplate()
{
    return getParam("qsllabel/template", 0).toInt();
}

void LogParam::setQslLabelTemplate(int index)
{
    setParam("qsllabel/template", index);
}

QString LogParam::getQslLabelFooterLeft()
{
    return getParam("qsllabel/footerleft", "").toString();
}

void LogParam::setQslLabelFooterLeft(const QString &text)
{
    setParam("qsllabel/footerleft", text);
}

QString LogParam::getQslLabelFooterRight()
{
    return getParam("qsllabel/footerright", "TNX & 73").toString();
}

void LogParam::setQslLabelFooterRight(const QString &text)
{
    setParam("qsllabel/footerright", text);
}

int LogParam::getQslLabelSkip()
{
    return getParam("qsllabel/skip", 0).toInt();
}

void LogParam::setQslLabelSkip(int count)
{
    setParam("qsllabel/skip", count);
}

int LogParam::getQslLabelZoom()
{
    return getParam("qsllabel/zoom", 100).toInt();
}

void LogParam::setQslLabelZoom(int zoom)
{
    setParam("qsllabel/zoom", zoom);
}

int LogParam::getQslLabelPrintMode()
{
    return getParam("qsllabel/print_mode", 0).toInt();
}

void LogParam::setQslLabelPrintMode(int mode)
{
    setParam("qsllabel/print_mode", mode);
}

int LogParam::getQslLabelPageSize()
{
    return getParam("qsllabel/page_size", static_cast<int>(QPageSize::A4)).toInt();
}

void LogParam::setQslLabelPageSize(int pageSize)
{
    setParam("qsllabel/page_size", pageSize);
}

double LogParam::getQslLabelCustomPageWidth()
{
    const double defaultWidth = QPageSize(QPageSize::A4).size(QPageSize::Millimeter).width();
    return getParam("qsllabel/custom_page_width_mm", defaultWidth).toDouble();
}

void LogParam::setQslLabelCustomPageWidth(double width)
{
    setParam("qsllabel/custom_page_width_mm", width);
}

double LogParam::getQslLabelCustomPageHeight()
{
    const double defaultHeight = QPageSize(QPageSize::A4).size(QPageSize::Millimeter).height();
    return getParam("qsllabel/custom_page_height_mm", defaultHeight).toDouble();
}

void LogParam::setQslLabelCustomPageHeight(double height)
{
    setParam("qsllabel/custom_page_height_mm", height);
}

QString LogParam::getQslLabelImageExportPath(const QString &defaultPath)
{
    const QString path = getParam("qsllabel/image_export_path", defaultPath).toString();
    return path.isEmpty() ? defaultPath : path;
}

void LogParam::setQslLabelImageExportPath(const QString &path)
{
    setParam("qsllabel/image_export_path", path);
}

int LogParam::getQslLabelCustomCols()
{
    return getParam("qsllabel/custom_cols", 3).toInt();
}

void LogParam::setQslLabelCustomCols(int cols)
{
    setParam("qsllabel/custom_cols", cols);
}

int LogParam::getQslLabelCustomRows()
{
    return getParam("qsllabel/custom_rows", 8).toInt();
}

void LogParam::setQslLabelCustomRows(int rows)
{
    setParam("qsllabel/custom_rows", rows);
}

double LogParam::getQslLabelCustomLabelWidth()
{
    return getParam("qsllabel/custom_labelwidth", 70.0).toDouble();
}

void LogParam::setQslLabelCustomLabelWidth(double width)
{
    setParam("qsllabel/custom_labelwidth", width);
}

double LogParam::getQslLabelCustomLabelHeight()
{
    return getParam("qsllabel/custom_labelheight", 35.0).toDouble();
}

void LogParam::setQslLabelCustomLabelHeight(double height)
{
    setParam("qsllabel/custom_labelheight", height);
}

double LogParam::getQslLabelCustomLeftMargin()
{
    return getParam("qsllabel/custom_leftmargin", 0.0).toDouble();
}

void LogParam::setQslLabelCustomLeftMargin(double margin)
{
    setParam("qsllabel/custom_leftmargin", margin);
}

double LogParam::getQslLabelCustomTopMargin()
{
    return getParam("qsllabel/custom_topmargin", 0.0).toDouble();
}

void LogParam::setQslLabelCustomTopMargin(double margin)
{
    setParam("qsllabel/custom_topmargin", margin);
}

double LogParam::getQslLabelCustomHSpacing()
{
    return getParam("qsllabel/custom_hspacing", 0.0).toDouble();
}

void LogParam::setQslLabelCustomHSpacing(double spacing)
{
    setParam("qsllabel/custom_hspacing", spacing);
}

double LogParam::getQslLabelCustomVSpacing()
{
    return getParam("qsllabel/custom_vspacing", 0.0).toDouble();
}

void LogParam::setQslLabelCustomVSpacing(double spacing)
{
    setParam("qsllabel/custom_vspacing", spacing);
}

double LogParam::getQslLabelCardWidth()
{
    return getParam("qsllabel/card_width", 140.0).toDouble();
}

void LogParam::setQslLabelCardWidth(double width)
{
    setParam("qsllabel/card_width", width);
}

double LogParam::getQslLabelCardHeight()
{
    return getParam("qsllabel/card_height", 90.0).toDouble();
}

void LogParam::setQslLabelCardHeight(double height)
{
    setParam("qsllabel/card_height", height);
}

double LogParam::getQslLabelCardGap()
{
    return getParam("qsllabel/card_gap", 2.0).toDouble();
}

void LogParam::setQslLabelCardGap(double gap)
{
    setParam("qsllabel/card_gap", gap);
}

double LogParam::getQslLabelCardLabelWidth()
{
    return getParam("qsllabel/card_label_width", 70.0).toDouble();
}

void LogParam::setQslLabelCardLabelWidth(double width)
{
    setParam("qsllabel/card_label_width", width);
}

double LogParam::getQslLabelCardLabelHeight()
{
    return getParam("qsllabel/card_label_height", 35.0).toDouble();
}

void LogParam::setQslLabelCardLabelHeight(double height)
{
    setParam("qsllabel/card_label_height", height);
}

double LogParam::getQslLabelCardLabelOffsetX()
{
    return getParam("qsllabel/card_label_offset_x", 5.0).toDouble();
}

void LogParam::setQslLabelCardLabelOffsetX(double offset)
{
    setParam("qsllabel/card_label_offset_x", offset);
}

double LogParam::getQslLabelCardLabelOffsetY()
{
    return getParam("qsllabel/card_label_offset_y", 5.0).toDouble();
}

void LogParam::setQslLabelCardLabelOffsetY(double offset)
{
    setParam("qsllabel/card_label_offset_y", offset);
}

bool LogParam::getQslLabelCardLabelOpaqueBackground()
{
    return getParam("qsllabel/card_label_opaque_background", true).toBool();
}

void LogParam::setQslLabelCardLabelOpaqueBackground(bool enabled)
{
    setParam("qsllabel/card_label_opaque_background", enabled);
}

QColor LogParam::getQslLabelCardLabelBackgroundColor()
{
    QColor color(getParam("qsllabel/card_label_background_color", QStringLiteral("#ffffffff")).toString());

    return color.isValid() ? color : QColor(Qt::white);
}

void LogParam::setQslLabelCardLabelBackgroundColor(const QColor &color)
{
    setParam("qsllabel/card_label_background_color",
             color.isValid() ? color.name(QColor::HexArgb) : QColor(Qt::white).name(QColor::HexArgb));
}

QImage LogParam::getQslLabelCardBackgroundImage()
{
    QImage image;
    const QString base64 = getParam("qsllabel/card_background_image", QString()).toString();

    if ( !base64.isEmpty() )
        image.loadFromData(QByteArray::fromBase64(base64.toLatin1()));

    return image;
}

void LogParam::setQslLabelCardBackgroundImage(const QImage &image)
{
    if ( image.isNull() )
    {
        setParam("qsllabel/card_background_image", QString());
        return;
    }

    QByteArray imageData;
    QBuffer buffer(&imageData);

    if ( !buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG") )
        return;

    setParam("qsllabel/card_background_image", QString::fromLatin1(imageData.toBase64()));
}

bool LogParam::getQslLabelPrintBorders()
{
    return getParam("qsllabel/print_borders", false).toBool();
}

void LogParam::setQslLabelPrintBorders(bool enabled)
{
    setParam("qsllabel/print_borders", enabled);
}

int LogParam::getQslLabelOrder()
{
    return getParam("qsllabel/order", 0).toInt();
}

void LogParam::setQslLabelOrder(int order)
{
    setParam("qsllabel/order", order);
}

bool LogParam::getQslLabelPrintQslManager()
{
    return getParam("qsllabel/qsl_manager", false).toBool();
}

void LogParam::setQslLabelPrintQslManager(bool enabled)
{
    setParam("qsllabel/qsl_manager", enabled);
}

bool LogParam::getQslLabelPrintRoutePrefix()
{
    return getParam("qsllabel/route_prefix", false).toBool();
}

void LogParam::setQslLabelPrintRoutePrefix(bool enabled)
{
    setParam("qsllabel/route_prefix", enabled);
}

QString LogParam::getQslLabelDateFormat()
{
    return getParam("qsllabel/date_format", "yyyy-MM-dd").toString();
}

void LogParam::setQslLabelDateFormat(const QString &format)
{
    setParam("qsllabel/date_format", format);
}

QString LogParam::getQslLabelSansFont()
{
    return getParam("qsllabel/sans_font", QString()).toString();
}

void LogParam::setQslLabelSansFont(const QString &family)
{
    setParam("qsllabel/sans_font", family);
}

QString LogParam::getQslLabelMonoFont()
{
    return getParam("qsllabel/mono_font", QString()).toString();
}

void LogParam::setQslLabelMonoFont(const QString &family)
{
    setParam("qsllabel/mono_font", family);
}

QColor LogParam::getQslLabelTextColor()
{
    QColor color(getParam("qsllabel/text_color", QStringLiteral("#ff000000")).toString());

    return color.isValid() ? color : QColor(Qt::black);
}

void LogParam::setQslLabelTextColor(const QColor &color)
{
    setParam("qsllabel/text_color",
             color.isValid() ? color.name(QColor::HexArgb) : QColor(Qt::black).name(QColor::HexArgb));
}

QString LogParam::getQslLabelExtraColumn()
{
    return getParam("qsllabel/extra_column", QString()).toString();
}

void LogParam::setQslLabelExtraColumn(const QString &column)
{
    setParam("qsllabel/extra_column", column);
}

QString LogParam::getQslLabelExtraColumnHeader()
{
    return getParam("qsllabel/extra_column_header", QString()).toString();
}

void LogParam::setQslLabelExtraColumnHeader(const QString &header)
{
    setParam("qsllabel/extra_column_header", header);
}

QString LogParam::getQslLabelToRadioText()
{
    return getParam("qsllabel/to_radio_text", QString()).toString();
}

void LogParam::setQslLabelToRadioText(const QString &text)
{
    setParam("qsllabel/to_radio_text", text);
}

QString LogParam::getQslLabelHdrDate()
{
    return getParam("qsllabel/hdr_date", QString()).toString();
}

void LogParam::setQslLabelHdrDate(const QString &text)
{
    setParam("qsllabel/hdr_date", text);
}

QString LogParam::getQslLabelHdrTime()
{
    return getParam("qsllabel/hdr_time", QString()).toString();
}

void LogParam::setQslLabelHdrTime(const QString &text)
{
    setParam("qsllabel/hdr_time", text);
}

QString LogParam::getQslLabelHdrBand()
{
    return getParam("qsllabel/hdr_band", QString()).toString();
}

void LogParam::setQslLabelHdrBand(const QString &text)
{
    setParam("qsllabel/hdr_band", text);
}

QString LogParam::getQslLabelHdrMode()
{
    return getParam("qsllabel/hdr_mode", QString()).toString();
}

void LogParam::setQslLabelHdrMode(const QString &text)
{
    setParam("qsllabel/hdr_mode", text);
}

QString LogParam::getQslLabelHdrQsl()
{
    return getParam("qsllabel/hdr_qsl", QString()).toString();
}

void LogParam::setQslLabelHdrQsl(const QString &text)
{
    setParam("qsllabel/hdr_qsl", text);
}

int LogParam::getQslLabelMaxRows()
{
    return getParam("qsllabel/max_rows", 4).toInt();
}

void LogParam::setQslLabelMaxRows(int rows)
{
    setParam("qsllabel/max_rows", rows);
}

double LogParam::getQslLabelFontSizeToRadio()
{
    return getParam("qsllabel/font_size_to_radio", 7.5).toDouble();
}

void LogParam::setQslLabelFontSizeToRadio(double size)
{
    setParam("qsllabel/font_size_to_radio", size);
}

double LogParam::getQslLabelFontSizeCallsign()
{
    return getParam("qsllabel/font_size_callsign", 14.0).toDouble();
}

void LogParam::setQslLabelFontSizeCallsign(double size)
{
    setParam("qsllabel/font_size_callsign", size);
}

double LogParam::getQslLabelFontSizeHeader()
{
    return getParam("qsllabel/font_size_header", 7.0).toDouble();
}

void LogParam::setQslLabelFontSizeHeader(double size)
{
    setParam("qsllabel/font_size_header", size);
}

double LogParam::getQslLabelFontSizeData()
{
    return getParam("qsllabel/font_size_data", 8.0).toDouble();
}

void LogParam::setQslLabelFontSizeData(double size)
{
    setParam("qsllabel/font_size_data", size);
}

bool LogParam::qsoValidationRuleEnabled(const QString &id, bool defaultValue)
{
    return getParam("qsovalidation/rules/rule" + id, defaultValue).toBool();
}

bool LogParam::setQSOValidationRuleEnabled(const QString &id, bool enabled)
{
    return setParam("qsovalidation/rules/rule" + id, enabled);
}

bool LogParam::setParam(const QString &name, const QVariant &value)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << name << paramValueForLog(name, value);

    QSqlQuery query;

    if ( ! query.prepare("INSERT OR REPLACE INTO log_param (name, value) "
                         "VALUES (:nam, :val)") )
    {
        qWarning()<< "Cannot prepare insert parameter statement for parameter" << name;
        return false;
    }

    query.bindValue(":nam", name);
    query.bindValue(":val", value);

    PARAMMUTEXLOCKER;

    if ( !query.exec() )
    {
        qWarning() << "SET - Cannot exec an insert parameter statement for" << name;
        return false;
    }

    localCache.remove(name);

    qCDebug(runtime) << "SET:" << name << "value" << paramValueForLog(name, value);
    return true;
}

bool LogParam::getUploadMonitorConfig(QVariantMap &config)
{
    FCT_IDENTIFICATION;
    const QByteArray value = getParam("uploadqso/monitoring/config").toByteArray();
    if ( value.isEmpty() )
    {
        config.clear();
        return true;
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(value, &error);
    if ( error.error != QJsonParseError::NoError || !document.isObject() || document.object().isEmpty() )
    {
        qCWarning(runtime) << "Invalid upload monitoring configuration" << error.errorString();
        return false;
    }
    config = document.object().toVariantMap();
    return true;
}

bool LogParam::setUploadMonitorConfig(const QVariantMap &config)
{
    FCT_IDENTIFICATION;
    return setParam("uploadqso/monitoring/config",
                    QJsonDocument::fromVariant(config).toJson(QJsonDocument::Compact));
}

QVariant LogParam::getParam(const QString &name, const QVariant &defaultValue)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << name;

    PARAMMUTEXLOCKER;

    const QVariant *valueCached = localCache.object(name);

    if ( valueCached )
    {
        qCDebug(runtime) << "GET:" << name << "Cached value: " << paramValueForLog(name, *valueCached);
        return *valueCached;
    }

    QSqlQuery query;

    if ( ! query.prepare("SELECT value FROM log_param WHERE name = :nam") )
    {
        qWarning()<< "GET - Cannot prepare select parameter statement for" << name;
        return defaultValue;
    }

    query.bindValue(":nam", name);

    if ( ! query.exec() )
    {
        qWarning() << "GET - Cannot execute GetParam Select for" << name << "using default"
                   << paramValueForLog(name, defaultValue);
        return defaultValue;
    }

    if ( query.first() )
    {
        if ( !query.isNull(0) )
        {
            QVariant dbValue = query.value(0);
            localCache.insert(name, new QVariant(dbValue));
            qCDebug(runtime) << "GET:" << name << "DB value: " << paramValueForLog(name, dbValue);
            return dbValue;
        }
        qCDebug(runtime) << "GET:" << name << "NULL value in DB - using default "
                         << paramValueForLog(name, defaultValue);
    }
    else
        qCDebug(runtime) << "GET:" << name << "Key not found in DB - using default "
                         << paramValueForLog(name, defaultValue);

    //localCache.insert(name, new QVariant(defaultValue)); // Do not insert default value here because
                                                           // in some use cases — for example, DXC and station_profile
                                                           // the profile is not yet accessible during the first call,
                                                           // and an empty value is incorrectly inserted into the cache.

    return defaultValue;
}

bool LogParam::setParam(const QString &name, const QStringList &value)
{
    FCT_IDENTIFICATION;

    return setParam(name, serializeStringList(value));
}

QStringList LogParam::getParamStringList(const QString &name, const QStringList &defaultValue)
{
    FCT_IDENTIFICATION;

    return deserializeStringList(getParam(name, serializeStringList(defaultValue)).toString());
}

void LogParam::clearCache()
{
    FCT_IDENTIFICATION;
    QMutexLocker locker(&cacheMutex);
    localCache.clear();
}

bool LogParam::removeParamGroup(const QString &paramGroup)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << paramGroup;

    PARAMMUTEXLOCKER;

    const QStringList &keys = localCache.keys();

    for ( const QString& key : keys )
        if (key.startsWith(paramGroup)) localCache.remove(key);

    QSqlQuery query;

    if ( ! query.prepare("DELETE FROM log_param WHERE name LIKE :group ") )
    {
        qCWarning(runtime) << "Cannot prepare delete parameter statement:" << paramGroup << query.lastError();
        return false;
    }

    query.bindValue(":group", paramGroup + "%");

    if ( ! query.exec() )
    {
        qCWarning(runtime) << "Cannot remove parameter group:" << paramGroup << query.lastError();
        return false;
    }
    return true;
}

QStringList LogParam::getKeys(const QString &group)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << group;

    PARAMMUTEXLOCKER;

    QSet<QString> keys; // unique values;
    QSqlQuery query;

    if ( ! query.prepare("SELECT name FROM log_param WHERE name LIKE :group ") )
    {
        qWarning()<< "Cannot prepare select parameter statement for" << group << query.lastError().text();
        return QStringList();
    }

    query.bindValue(":group", group + "%");

    if ( ! query.exec() )
    {
        qWarning() << "Cannot execute removeParamGroup statement for" << group;
        return QStringList();
    }

    while ( query.next() )
    {
        const QString &param = query.value(0).toString();
        const QString &subKey = param.mid(group.length()).section("/", 0, 0);
        if ( !subKey.isEmpty() ) keys.insert(subKey);
    }
#if (QT_VERSION >= QT_VERSION_CHECK(5, 14, 0))
    return QStringList(keys.begin(), keys.end());
#else
    return keys.toList();
#endif
}

QString LogParam::escapeString(const QString &input, QChar escapeChar, QChar delimiter)
{
    QString result;
    for (QChar ch : input)
    {
        if (ch == escapeChar || ch == delimiter) result += escapeChar;
        result += ch;
    }
    return result;
}

QString LogParam::unescapeString(const QString &input, QChar escapeChar)
{
    QString result;
    bool escaping = false;
    for ( QChar ch : input )
    {
        if ( escaping )
        {
            result += ch;
            escaping = false;
        }
        else if ( ch == escapeChar )
            escaping = true;
        else
            result += ch;
    }
    return result;
}

QString LogParam::serializeStringList(const QStringList &list, QChar delimiter, QChar escapeChar)
{
    QStringList escapedList;
    for ( const QString &item : list )
        escapedList << escapeString(item, escapeChar, delimiter);
    return escapedList.join(delimiter);
}

QStringList LogParam::deserializeStringList(const QString &input, QChar delimiter, QChar escapeChar)
{
    QStringList result;

    if ( !input.isEmpty() )
    {
        QString current;
        bool escaping = false;

        for ( QChar ch : input )
        {
            if ( escaping )
            {
                current += ch;
                escaping = false;
            }
            else if ( ch == escapeChar )
                escaping = true;
            else if ( ch == delimiter )
            {
                result << current;
                current.clear();
            }
            else
                current += ch;
        }
        result << current;
    }
    return result;
}

QCache<QString, QVariant> LogParam::localCache(300);

QMutex LogParam::cacheMutex;

const QString LogParam::CLOUDLOG_API_ENDPOINT_KEY = QStringLiteral("services/cloudlog/logbook/endpoint");

const QVariant &LogParam::paramValueForLog(const QString &name, const QVariant &value)
{
    static const QStringList maskerParamKeys
    {
        CLOUDLOG_API_ENDPOINT_KEY
    };

    static const QVariant maskedValue(LOG_CREDENTIAL_MASK);
    return maskerParamKeys.contains(name) ? maskedValue : value;
}

#undef PARAMMUTEXLOCKER
