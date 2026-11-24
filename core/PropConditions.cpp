#include <QNetworkAccessManager>
#include <QUrl>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QTimer>
#include <QStandardPaths>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDomDocument>
#include "PropConditions.h"
#include "debug.h"
#include "data/Data.h"

//#define FLUX_URL "https://services.swpc.noaa.gov/products/summary/10cm-flux.json"
#define K_INDEX_URL "https://www.hamqsl.com/solarxml.php"
#define SOLAR_SUMMARY_IMG "https://www.hamqsl.com/solar101vhf.php"
#define AURORA_MAP "https://services.swpc.noaa.gov/json/ovation_aurora_latest.json"
#define MUF_POINTS "https://prop.kc2g.com/api/stations.json?maxage=2700"
#define DXC_TRENDS "https://api.ure.es/v2/heatmap"
#define IBP_STATUS_URL "https://www.ncdxf.org/beacon/IBPStatus.csv"

// the resend mechanism was implemented only because of a issue with prop.kc2g.com
// This site has IPv4 and IPv6 DNS record, and if the notebook is IPv4 only, QT uses an IPv6
// address for the first attempt and an IPv4 address for the second attempt.
// This resulted in a long interval before information was obtained from this server.
// Resend mechanism accelerates all this.
#define RESEND_ATTEMPTS 3
//intervals are defined in seconds
#define RESEND_BASE_INTERVAL 5
#define BASE_UPDATE_INTERVAL (15 * 60)

// in seconds
#define DXTRENDS_UPDATE_INTERVAL (5 * 60)
// in seconds
#define DXTRENDS_TIMEOUT 60

// in seconds
#define IBP_STATUS_UPDATE_INTERVAL (60 * 60)
#define IBP_STATUS_TIMEOUT 60

static bool jsonToFiniteDouble(const QJsonValue &jsonValue, double &value)
{
    bool ok = jsonValue.isDouble();
    value = ok ? jsonValue.toDouble()
               : jsonValue.toString().toDouble(&ok);
    return ok && qIsFinite(value);
}

MODULE_IDENTIFICATION("qlog.core.conditions");

PropConditions::PropConditions(QObject *parent) : QObject(parent),
    agentString(QString("QLog/%1").arg(VERSION).toUtf8())
{
    FCT_IDENTIFICATION;

    nam = new QNetworkAccessManager(this);
    connect(nam, &QNetworkAccessManager::finished, this, &PropConditions::processReply);

    QTimer *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &PropConditions::update);
    update();
    timer->start(BASE_UPDATE_INTERVAL * 1000);

    QTimer *ibpTimer = new QTimer(this);
    const auto updateIbpStatus = [this]()
    {
        QNetworkReply *reply = nam->get(prepareRequest(QUrl(IBP_STATUS_URL)));
        QTimer::singleShot(IBP_STATUS_TIMEOUT * 1000, reply, &QNetworkReply::abort);
    };
    connect(ibpTimer, &QTimer::timeout, this, updateIbpStatus);
    updateIbpStatus();
    ibpTimer->start(IBP_STATUS_UPDATE_INTERVAL * 1000);

    QTimer *timerTrends = new QTimer(this);
    connect(timerTrends, &QTimer::timeout, this, &PropConditions::updateDxTrends);
    updateDxTrends();
    timerTrends->start(DXTRENDS_UPDATE_INTERVAL * 1000);

    connect(&dxTrendTimeoutTimer, &QTimer::timeout, this, &PropConditions::dxTrendTimeout);

}

void PropConditions::update()
{
    FCT_IDENTIFICATION;

    nam->get(prepareRequest(QUrl(SOLAR_SUMMARY_IMG)));
    nam->get(prepareRequest(QUrl(K_INDEX_URL)));
    nam->get(prepareRequest(QUrl(AURORA_MAP)));
    nam->get(prepareRequest(QUrl(MUF_POINTS)));
}

void PropConditions::updateDxTrends()
{
    FCT_IDENTIFICATION;

    dxTrendResult.clear();
    dxTrendTimeoutTimer.stop();
    dxTrendPendingConnections.clear(); // pending connections will be ignored.

    for ( const QString& continent : Data::getContinentList() )
        dxTrendPendingConnections << nam->get(prepareRequest(QUrl(DXC_TRENDS + QString("/%0/15").arg(continent))));

    dxTrendTimeoutTimer.start(DXTRENDS_TIMEOUT * 1000);
}

void PropConditions::processReply(QNetworkReply* reply)
{
    FCT_IDENTIFICATION;

    const int replyStatusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if ( reply->request().url() == QUrl(IBP_STATUS_URL) )
    {
        const QList<IBPBeacon::Station> beacons =
            reply->error() == QNetworkReply::NoError && replyStatusCode >= 200 && replyStatusCode < 300
            ? IBPBeacon::beaconsWithStatus(reply->readAll())
            : IBPBeacon::beacons();
        reply->deleteLater();
        emit ibpBeaconsUpdated(beacons);
        return;
    }

    QByteArray data = reply->readAll();

    qCDebug(runtime) << data;

    qCDebug(runtime) << reply->error()
                     << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                     << reply->url();

    if ( reply->error() == QNetworkReply::NoError
         && replyStatusCode >= 200 && replyStatusCode < 300 )
    {
        failedRequests[reply->url()] = 0;

        const QUrl &replyURL = reply->url();
        if (replyURL == QUrl(SOLAR_SUMMARY_IMG))
        {
            QFile file(solarSummaryFile());

            if ( file.open(QIODevice::WriteOnly))
            {
                file.write(data);
                file.flush();
                file.close();
            }
        }
        else if (replyURL == QUrl(K_INDEX_URL))
        {
            QDomDocument doc;

            if ( !doc.setContent(data) )
            {
                qWarning() << "Cannot parse response from " << K_INDEX_URL;
                return;
            }

            QDomNodeList solarData = doc.elementsByTagName("solardata");
            QDomNode n = solarData.item(0);

            if ( n.isNull() )
            {
                qWarning() << "Cannot find solardata in " << K_INDEX_URL;
                return;
            }

            QDomElement aindex = n.firstChildElement("aindex");
            QDomElement kindex = n.firstChildElement("kindex");
            QDomElement solarflux = n.firstChildElement("solarflux");

            bool ok = false;

            if ( !aindex.isNull() )
            {
                const int value = aindex.text().toInt(&ok);
                if ( ok )
                {
                    a_index = value;
                    qCDebug(runtime) << "A-Index: " << a_index;
                    a_index_last_update = QDateTime::currentDateTime();
                    emit AIndexUpdated();
                }
            }

            if ( !kindex.isNull() )
            {
                const double value = kindex.text().toDouble(&ok);
                if ( ok && qIsFinite(value) )
                {
                    k_index = value;
                    qCDebug(runtime) << "K-Index: " << k_index;
                    k_index_last_update = QDateTime::currentDateTime();
                    emit KIndexUpdated();
                }
            }

            if ( !solarflux.isNull() )
            {
                const int value = solarflux.text().toInt(&ok);
                if ( ok )
                {
                    flux = value;
                    qCDebug(runtime) << "Flux: " << flux;
                    flux_last_update = QDateTime::currentDateTime();
                    emit fluxUpdated();
                }
            }
        }
        else if (replyURL == QUrl(AURORA_MAP))
        {
            auroraMap.clear();

            QJsonDocument doc = QJsonDocument::fromJson(data);
            if ( ! doc.isNull() )
            {
                const double skipElement = 0.0;

                qCDebug(runtime) << "Aurora forecast Time:" << doc["Forecast Time"].toString();
                const QJsonArray &jsonArray = doc["coordinates"].toArray();
                for ( const QJsonValue &value : jsonArray )
                {
                    const QJsonArray obj = value.toArray();
                    double longitude;
                    double latitude;
                    double probability;

                    if ( obj.size() != 3
                         || !jsonToFiniteDouble(obj[0], longitude)
                         || !jsonToFiniteDouble(obj[1], latitude)
                         || !jsonToFiniteDouble(obj[2], probability) )
                        continue;

                    if ( longitude > 180.0 )
                        longitude -= 360.0;

                    auroraMap.addPoint(longitude, latitude, probability, &skipElement);
                }
                auroraMap_last_update = QDateTime::currentDateTime();
                emit auroraMapUpdated();
            }
        }
        else if (replyURL == QUrl(MUF_POINTS))
        {
            mufMap.clear();

            QJsonDocument doc = QJsonDocument::fromJson(data);

            if ( ! doc.isNull() )
            {
                const double skipElement = 0.0;

                const QJsonArray &jsonArray = doc.array();
                for ( const QJsonValue &value : jsonArray )
                {
                    const QJsonObject obj = value.toObject();
                    const QJsonObject station = obj["station"].toObject();
                    double longitude;
                    double latitude;
                    double muf;

                    if ( !jsonToFiniteDouble(station["longitude"], longitude)
                         || !jsonToFiniteDouble(station["latitude"], latitude)
                         || !jsonToFiniteDouble(obj["mufd"], muf) )
                        continue;

                    if ( longitude > 180.0 )
                        longitude -= 360.0;

                    mufMap.addPoint(longitude, latitude, muf, &skipElement);
                }
                mufMap_last_update = QDateTime::currentDateTime();
                emit mufMapUpdated();
            }
        }
        else if ( dxTrendPendingConnections.contains(reply) )
        {
            dxTrendPendingConnections.remove(reply);

            QJsonDocument doc = QJsonDocument::fromJson(data);
            const QString &requestContinent = replyURL.path().section('/', -2, -2);

            if ( ! doc.isNull() )
            {
                QJsonObject jsonObject = doc.object();
                for ( auto continentIt = jsonObject.begin(); continentIt != jsonObject.end(); ++continentIt )
                {
                    const QString &toContinent = continentIt.key();  // "AF", "AS", "EU"....
                    const QJsonObject &values = continentIt->toObject();

                    for ( auto valueIt = values.begin(); valueIt != values.end(); ++valueIt )
                    {
                        const QString &band = valueIt.key() + "m";  // "10", "12", "15" ...
                        int spotCount = valueIt->toString().toInt();  // Number of Spots
                        dxTrendResult[requestContinent][toContinent][band] = spotCount;
                    }
                }
            }

            if ( dxTrendPendingConnections.isEmpty() )
            {
                dxTrendTimeoutTimer.stop();
                qCDebug(runtime) << "DXTrend finalized";
                emit dxTrendFinalized(dxTrendResult);
            }
        }

        reply->deleteLater();
        emit conditionsUpdated();
    }
    else
    {
        qCDebug(runtime) << "HTTP Status Code" << replyStatusCode;
        dxTrendPendingConnections.remove(reply);
        repeateRequest(reply->url());
        reply->deleteLater();
    }
}

void PropConditions::repeateRequest(const QUrl &url)
{
    FCT_IDENTIFICATION;

    failedRequests[url]++;

    if ( failedRequests[url] <= RESEND_ATTEMPTS )
    {
        int resendInterval = RESEND_BASE_INTERVAL * failedRequests[url];
        qCDebug(runtime) << "Scheduled URL request resend" << resendInterval << "; URL:" << url.toString();

        QTimer::singleShot(1000 * RESEND_BASE_INTERVAL * failedRequests[url], this, [this, url]()
        {
            qCDebug(runtime) << "Resending request" << url.toString();
            QNetworkReply *req = nam->get(prepareRequest(url));
            if ( url.toString().contains(DXC_TRENDS))
                dxTrendPendingConnections << req;

        });
    }
    else
    {
        qCDebug(runtime) << "Propagation - detected consecutive errors from" << url.toString();
    }
}

QNetworkRequest PropConditions::prepareRequest(const QUrl &url)
{
    FCT_IDENTIFICATION;

    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", agentString);
    return req;
}

void PropConditions::dxTrendTimeout()
{
    FCT_IDENTIFICATION;

    dxTrendTimeoutTimer.stop();

    for ( auto it = dxTrendPendingConnections.begin(); it != dxTrendPendingConnections.end(); )
    {
        QNetworkReply* reply = *it;
        it = dxTrendPendingConnections.erase(it);
        if ( reply )
        {
            reply->abort();
            reply->deleteLater();
        }
    }

    dxTrendPendingConnections.clear();
    dxTrendResult.clear();
    emit dxTrendFinalized(dxTrendResult); // emit empty result
}

PropConditions::~PropConditions()
{
    dxTrendTimeout();
    nam->deleteLater();
}

bool PropConditions::isFluxValid()
{
    FCT_IDENTIFICATION;
    bool ret = false;

    qCDebug(runtime)<<"Date valid: " << flux_last_update.isValid() << " last_update: " << flux_last_update;

    ret = (flux_last_update.isValid()
           && flux_last_update.secsTo(QDateTime::currentDateTime()) < 20 * 60);

    qCDebug(runtime)<< "Result: " << ret;
    return ret;
}

bool PropConditions::isKIndexValid()
{
    FCT_IDENTIFICATION;
    bool ret = false;

    qCDebug(runtime)<<"Date valid: " << k_index_last_update.isValid() << " last_update: " << k_index_last_update;

    ret = (k_index_last_update.isValid()
           && k_index_last_update.secsTo(QDateTime::currentDateTime()) < 20 * 60);

    qCDebug(runtime)<< "Result: " << ret;

    return ret;
}

bool PropConditions::isAIndexValid()
{
    FCT_IDENTIFICATION;
    bool ret = false;

    qCDebug(runtime)<<"Date valid: " << a_index_last_update.isValid() << " last_update: " << a_index_last_update;

    ret = (a_index_last_update.isValid()
           && a_index_last_update.secsTo(QDateTime::currentDateTime()) < 20 * 60);

    qCDebug(runtime)<< "Result: " << ret;

    return ret;
}

bool PropConditions::isAuroraMapValid()
{
    FCT_IDENTIFICATION;

    qCDebug(runtime)<<"Date valid: " << auroraMap_last_update.isValid()
                    << " last_update: " << auroraMap_last_update
                    << " aurora count: " << auroraMap.count();

    bool ret = (auroraMap_last_update.isValid()
           && auroraMap_last_update.secsTo(QDateTime::currentDateTime()) < 20 * 60
           && auroraMap.count() > 0);

    qCDebug(runtime)<< "Result: " << ret;

    return ret;
}

bool PropConditions::isMufMapValid()
{
    FCT_IDENTIFICATION;

    qCDebug(runtime)<<"Date valid: " << mufMap_last_update.isValid()
                    << " last_update: " << mufMap_last_update
                    << " aurora count: " << mufMap.count();

    bool ret = (mufMap_last_update.isValid()
           && mufMap_last_update.secsTo(QDateTime::currentDateTime()) < 20 * 60
           && mufMap.count() > 0);

    qCDebug(runtime)<< "Result: " << ret;

    return ret;
}

int PropConditions::getFlux()
{
    FCT_IDENTIFICATION;
    qCDebug(runtime)<<"Current Flux: " << flux << " last_update: " << flux_last_update;
    return flux;

}

int PropConditions::getAIndex()
{
    FCT_IDENTIFICATION;
    qCDebug(runtime)<<"Current A-Index: " << a_index << " last_update: " << a_index_last_update;
    return a_index;
}

double PropConditions::getKIndex()
{
    FCT_IDENTIFICATION;
    qCDebug(runtime)<<"Current K-Index: " << k_index << " last_update: " << k_index_last_update;
    return k_index;
}

QList<GenericValueMap<double>::MapPoint> PropConditions::getAuroraPoints() const
{
    FCT_IDENTIFICATION;

    return auroraMap.getMap();
}

QList<GenericValueMap<double>::MapPoint> PropConditions::getMUFPoints() const
{
    return mufMap.getMap();
}

QString PropConditions::solarSummaryFile()
{
    FCT_IDENTIFICATION;

    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    return dir.filePath("solar101vhf.gif");
}
