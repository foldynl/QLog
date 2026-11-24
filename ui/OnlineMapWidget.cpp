#include <QGraphicsTextItem>
#include <QTime>
#include <QTimer>
#include <QDebug>
#include <QPainter>
#include <QVector3D>
#include <QtMath>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <QUuid>
#include <QVector>
#include <algorithm>
#include "OnlineMapWidget.h"
#include "HeardMeRuntimeProvider.h"
#include "core/debug.h"
#include "data/Gridsquare.h"
#include "data/GridStatus.h"
#include "data/StationProfile.h"
#include "data/AntProfile.h"
#include "core/debug.h"
#include "core/PropConditions.h"
#include "data/Band.h"
#include "data/Data.h"
#include "rotator/Rotator.h"
#include "rig/Rig.h"
#include "data/BandPlan.h"
#include "rig/macros.h"
#include "core/LogParam.h"

MODULE_IDENTIFICATION("qlog.ui.onlinemapwidget");

class OnlineMapWidget::GridStatusTask final : public QThread
{
public:
    GridStatusTask(QObject *parent, const QString &path, const QString &band,
                   bool satellite, int myDxcc, DxccConfirmationSources sources)
        : QThread(parent), path(path), band(band), satellite(satellite), myDxcc(myDxcc), sources(sources)
    {
        FCT_IDENTIFICATION;
    }

    GridStatus grids;

protected:
    void run() override
    {
        FCT_IDENTIFICATION;

        if ( isInterruptionRequested() )
            return;

        const QString connection = QStringLiteral("GridStatus-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        {
            QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            database.setDatabaseName(path);
            database.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=100"));
            if ( database.open() )
                readGrids(database);
            else
                qCWarning(runtime) << "Cannot open the logbook for grid status:" << database.lastError();
        }
        QSqlDatabase::removeDatabase(connection);
    }

private:
    void readGrids(const QSqlDatabase &database)
    {
        FCT_IDENTIFICATION;

        const QString sql = QStringLiteral(
            "SELECT gridsquare, MAX(CASE WHEN (%1) THEN 1 ELSE 0 END), vucc_grids "
            "FROM contacts WHERE my_dxcc = :myDxcc AND %2 "
            "AND COALESCE(swl, 'N') <> 'Y' "
            "AND (length(gridsquare) >= 4 OR COALESCE(vucc_grids, '') <> '') "
            "GROUP BY gridsquare, vucc_grids")
            .arg(DxccConfirmation::confirmationCondition(sources),
                 satellite ? QStringLiteral("UPPER(prop_mode) = 'SAT'")
                           : QStringLiteral("band = :band AND UPPER(COALESCE(prop_mode, '')) <> 'SAT'"));

        QSqlQuery query(database);
        query.setForwardOnly(true);
        if ( !query.prepare(sql) )
        {
            qCWarning(runtime) << "Cannot prepare grid status query:" << query.lastError();
            return;
        }

        if ( !satellite )
            query.bindValue(QStringLiteral(":band"), band);
        query.bindValue(QStringLiteral(":myDxcc"), myDxcc);
        if ( !query.exec() )
        {
            qCWarning(runtime) << "Cannot execute grid status query:" << query.lastError();
            return;
        }

        if ( !grids.read(query, this) && !isInterruptionRequested() )
            qCWarning(runtime) << "Cannot read grid status:" << query.lastError();
    }

    const QString path;
    const QString band;
    const bool satellite;
    const int myDxcc;
    const DxccConfirmationSources sources;
};

OnlineMapWidget::OnlineMapWidget(QWidget *parent):
  QWebEngineView(parent),
  mapController(new MapPageController(QStringLiteral("onlinemap"), this)),
  prop_cond(nullptr),
  lastSeenAzimuth(0.0),
  lastSeenElevation(0.0),
  isRotConnected(false)
{
    FCT_IDENTIFICATION;

    heardMeClock.start();
    heardMeTimer.setSingleShot(true);
    connect(&heardMeTimer, &QTimer::timeout, this, &OnlineMapWidget::refreshHeardMeMap);
    heardMeProvider = createHeardMeRuntimeProvider(this);

    mapController->attach(this,
                          MapLayer::Grid
                          | MapLayer::GridStatus
                          | MapLayer::Grayline
                          | MapLayer::Aurora
                          | MapLayer::Muf
                          | MapLayer::Ibp
                          | MapLayer::Beam
                          | MapLayer::Chat
                          | MapLayer::Wsjtx
                          | MapLayer::HeardMe);
    connect(mapController.data(), &MapPageController::loaded,
            this, &OnlineMapWidget::finishLoading);
    setFocusPolicy(Qt::ClickFocus);
    setContextMenuPolicy(Qt::NoContextMenu);

    double freq = LogParam::getNewContactFreq();
    freq += RigProfilesManager::instance()->getCurProfile1().ritOffset;

    setIBPBand(VFO1, 0.0, freq, 0.0);

    connect(mapController.data(), &MapPageController::chatCallsignPressed, this, &OnlineMapWidget::chatCallsignTrigger);
    connect(mapController.data(), &MapPageController::wsjtxCallsignPressed, this, &OnlineMapWidget::wsjtxCallsignTrigger);
    connect(mapController.data(), &MapPageController::IBPPressed, this, &OnlineMapWidget::IBPCallsignTrigger);
    connect(mapController.data(), &MapPageController::antennaAzimuthRequested, this, &OnlineMapWidget::antennaAzimuthRequested);
    connect(mapController.data(), &MapPageController::layerVisibilityChanged,
            this, [this](const QString &key, bool visible)
    {
        if ( key == QLatin1String("heardMeLayer") )
            emit heardMeLayerVisibilityChanged(visible);
        else if ( key == QLatin1String("gridStatusLayer") )
        {
            gridStatusVisible = visible;
            if ( visible )
                refreshGridStatus();
            else if ( gridStatusTask )
                gridStatusTask->requestInterruption();
        }
    });
}

bool OnlineMapWidget::isHeardMeLayerVisible() const
{
    FCT_IDENTIFICATION;

    const QString key = QStringLiteral("heardMeLayer");
    const QStringList states = LogParam::getMapLayerStates(QStringLiteral("onlinemap"));
    return states.contains(key)
           && LogParam::getMapLayerState(QStringLiteral("onlinemap"), key);
}

void OnlineMapWidget::setTarget(double lat, double lon)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << lat << " " << lon;

    if ( ! qIsNaN(lat) && ! qIsNaN(lon) )
    {
        /* Draw a new path */
        const Gridsquare myGrid = Gridsquare::mapDisplayGrid(StationProfilesManager::instance()->getCurProfile1().locator);

        if ( myGrid.isValid() )
        {
            mapController->drawPath(QList<MapCoordinate>()
                                    << MapCoordinate(myGrid.getLatitude(), myGrid.getLongitude())
                                    << MapCoordinate(lat, lon));
        }
        else
        {
            mapController->clearPath();
        }
    }
    else
    {
        mapController->clearPath();
    }
}

void OnlineMapWidget::setAntennaTarget(double azimuth)
{
    FCT_IDENTIFICATION;

    mapController->setAntennaTarget(azimuth);
}

void OnlineMapWidget::changeTheme(int theme, bool isDark)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << theme << isDark;

    //theme == 1 dart
    mapController->setDarkTheme(isDark);
}

void OnlineMapWidget::auroraDataUpdate()
{
    FCT_IDENTIFICATION;

    QList<MapHeatPoint> mapPoints;

    if ( !prop_cond ) return;

    if ( prop_cond->isAuroraMapValid() )
    {
        const QList<GenericValueMap<double>::MapPoint> &points = prop_cond->getAuroraPoints();

        for ( const GenericValueMap<double>::MapPoint &point : points )
        {
            if ( point.value > 10 )
            {
                const double wrappedLongitude = point.longitude < 0.0
                                                ? point.longitude + 360.0
                                                : point.longitude - 360.0;
                mapPoints << MapHeatPoint(point.latitude, point.longitude, point.value)
                          << MapHeatPoint(point.latitude, wrappedLongitude, point.value);
            }
        }
    }

    mapController->setAuroraData(mapPoints);
}

void OnlineMapWidget::mufDataUpdate()
{
    FCT_IDENTIFICATION;

    QList<MapPoint> mapPoints;

    if ( !prop_cond ) return;

    if ( prop_cond->isMufMapValid() )
    {
        const QList<GenericValueMap<double>::MapPoint> &points = prop_cond->getMUFPoints();

        for ( const GenericValueMap<double>::MapPoint &point : points )
        {
            const QString label = QString::number(point.value, 'f', 0);
            const double wrappedLongitude = point.longitude < 0.0
                                            ? point.longitude + 360.0
                                            : point.longitude - 360.0;
            mapPoints << MapPoint(label, point.latitude, point.longitude)
                      << MapPoint(label, point.latitude, wrappedLongitude);
        }
    }

    mapController->drawMuf(mapPoints);
}

void OnlineMapWidget::setIBPBand(VFOID vfoid, double, double ritFreq, double)
{
    FCT_IDENTIFICATION;

    // IBP tracks the rig's RX frequency. Grid status follows the New Contact band.
    if ( vfoid == VFO2 )
        return;

    setMapBand(BandPlan::freq2Band(ritFreq).name);
}

void OnlineMapWidget::setCurrentBand(const QString &band)
{
    FCT_IDENTIFICATION;

    setMapBand(band);

    if ( gridStatusBand == band )
        return;

    gridStatusBand = band;
    if ( !gridStatusVisible || gridStatusSatellite )
        return;

    mapController->clearGridLayers();
    refreshGridStatus();
}

void OnlineMapWidget::setMapBand(const QString &band)
{
    FCT_IDENTIFICATION;

    mapController->setCurrentBand(band);
    if ( heardMeBand != band )
    {
        heardMeBand = band;
        if ( !heardMeReports.isEmpty() )
        {
            heardMeDirty = true;
            scheduleHeardMeRefresh(0);
        }
    }
}

void OnlineMapWidget::refreshGridStatus()
{
    FCT_IDENTIFICATION;

    if ( !gridStatusVisible )
        return;

    const int dxcc = StationProfilesManager::instance()->getCurProfile1().dxcc;
    Data *data = Data::instance();
    const DxccConfirmationSources sources = data->dxccConfirmationSources();
    const bool satellite = data->isSatelliteDxccContext();
    if ( gridStatusDxcc != dxcc || gridStatusSources != sources || gridStatusSatellite != satellite )
    {
        gridStatusDxcc = dxcc;
        gridStatusSources = sources;
        gridStatusSatellite = satellite;
        mapController->clearGridLayers();
    }

    if ( gridStatusRefreshPending )
        return;

    // A pending refresh supersedes any result from the current query.
    gridStatusRefreshPending = true;
    if ( gridStatusTask )
        gridStatusTask->requestInterruption();
    else
        QTimer::singleShot(0, this, &OnlineMapWidget::startGridStatusRefresh);
}

void OnlineMapWidget::startGridStatusRefresh()
{
    FCT_IDENTIFICATION;

    gridStatusRefreshPending = false;
    if ( !gridStatusVisible || gridStatusDxcc <= 0 || (!gridStatusSatellite && gridStatusBand.isEmpty()) )
        return;

    const QSqlDatabase database = QSqlDatabase::database(QSqlDatabase::defaultConnection, false);
    if ( !database.isOpen() )
    {
        mapController->clearGridLayers();
        return;
    }

    GridStatusTask *task = new GridStatusTask(this, database.databaseName(), gridStatusBand,
                                            gridStatusSatellite, gridStatusDxcc, gridStatusSources);
    gridStatusTask = task;
    connect(task, &QThread::finished, this, [this, task]()
    {
        gridStatusTask = nullptr;
        if ( gridStatusRefreshPending )
            startGridStatusRefresh();
        else if ( gridStatusVisible )
            mapController->setGridLayers(task->grids.confirmed, task->grids.worked);
        task->deleteLater();
    }, Qt::QueuedConnection);
    task->start();
}

void OnlineMapWidget::antPositionChanged(double in_azimuth, double in_elevation)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << in_azimuth << " " << in_elevation;

    if ( ! isRotConnected )
        return;

    lastSeenAzimuth = in_azimuth;
    lastSeenElevation = in_elevation;

    /* Draw a new path */
    const Gridsquare myGrid = Gridsquare::mapDisplayGrid(StationProfilesManager::instance()->getCurProfile1().locator);

    if ( myGrid.isValid() )
    {
        double azimuthBeamWidth = AntProfilesManager::instance()->getCurProfile1().azimuthBeamWidth;

        mapController->drawAntPath(MapCoordinate(myGrid.getLatitude(), myGrid.getLongitude()),
                                   in_azimuth,
                                   azimuthBeamWidth);
    }
    else
    {
        // clean paths
        mapController->clearAntPath();
    }
}

void OnlineMapWidget::rotConnected()
{
    FCT_IDENTIFICATION;

    isRotConnected = true;
    Rotator::instance()->sendState();
}

void OnlineMapWidget::rotDisconnected()
{
    FCT_IDENTIFICATION;

    isRotConnected = false;

    // clear the Ant Path
    mapController->clearAntPath();
}

void OnlineMapWidget::finishLoading()
{
    FCT_IDENTIFICATION;

    flyToMyQTH();
    auroraDataUpdate();

    gridStatusVisible = LogParam::getMapLayerState(QStringLiteral("onlinemap"), QStringLiteral("gridStatusLayer"));
    refreshGridStatus();

    if ( !heardMeReports.isEmpty() )
    {
        heardMeDirty = true;
        scheduleHeardMeRefresh(0);
    }
}

void OnlineMapWidget::chatCallsignTrigger(const QString &callsign)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << callsign;

    emit chatCallsignPressed(callsign);
}

void OnlineMapWidget::wsjtxCallsignTrigger(const QString &id, const QString &callsign)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << id << callsign;

    emit wsjtxCallsignPressed(id, callsign);
}

void OnlineMapWidget::IBPCallsignTrigger(const QString &callsign, double freq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << callsign << freq;

    Rig::instance()->setFrequency(MHz2Hz(freq));
    Rig::instance()->setMode("CW", QString());
}

void OnlineMapWidget::flyToMyQTH()
{
    FCT_IDENTIFICATION;

    /* focus current location */
    const Gridsquare myGrid = Gridsquare::mapDisplayGrid(StationProfilesManager::instance()->getCurProfile1().locator);

    if ( myGrid.isValid() )
    {
        mapController->flyToPoint(MapPoint(QString(),
                                           myGrid.getLatitude(),
                                           myGrid.getLongitude(),
                                           QStringLiteral("yellowIcon")),
                                  4);
    }
    antPositionChanged(lastSeenAzimuth, lastSeenElevation);
}

void OnlineMapWidget::drawChatUsers(const QList<KSTUsersInfo> &list)
{
    FCT_IDENTIFICATION;

    QList<MapPoint> chatUsers;

    for ( const KSTUsersInfo &user : list )
    {
        if ( user.grid.isValid() )
        {
            chatUsers << MapPoint(user.callsign,
                                  user.grid.getLatitude(),
                                  user.grid.getLongitude(),
                                  QStringLiteral("yellowIcon"));
        }
    }

    mapController->drawChatPoints(chatUsers);
}

void OnlineMapWidget::drawWSJTXSpot(const WsjtxEntry &spot)
{
    FCT_IDENTIFICATION;

    const Gridsquare spotGrid = Gridsquare::mapDisplayGrid(spot.grid);

    if ( spotGrid.isValid() )
    {
        const QColor background = Data::statusToColor(spot.status, spot.dupeCount, QColor(Qt::white));
        mapController->addWsjtxSpot(MapPoint(spot.callsign,
                                             spotGrid.getLatitude(),
                                             spotGrid.getLongitude()),
                                    spot.decode.id,
                                    Data::colorToHTMLColor(background),
                                    Data::colorToHTMLColor(Data::textColorForBackground(background,
                                                                                       QColor(Qt::black))),
                                    spot.decode.snr > -15);
    }
}

void OnlineMapWidget::clearWSJTXSpots(const QString &id)
{
    FCT_IDENTIFICATION;

    mapController->clearWsjtxSpots(id);
}

void OnlineMapWidget::clearHeardMeSpots()
{
    FCT_IDENTIFICATION;

    if ( !heardMeReports.isEmpty() && mapController->isLoaded() )
        mapController->drawHeardMePoints(QJsonArray());
    heardMeReports.clear();
    heardMeTimer.stop();
    heardMeDirty = false;
}

RuntimeProvider *OnlineMapWidget::getHeardMeRuntimeProvider() const
{
    FCT_IDENTIFICATION;

    return heardMeProvider;
}

void OnlineMapWidget::setHeardMeCallsign(const QString &callsign)
{
    FCT_IDENTIFICATION;

    const QString normalized = callsign.trimmed().toUpper();
    if ( heardMeCallsign == normalized )
        return;

    heardMeCallsign = normalized;
    clearHeardMeSpots();
}

void OnlineMapWidget::setHeardMeMode(const QString &mode)
{
    FCT_IDENTIFICATION;

    const QString normalized = mode.trimmed().toUpper();
    const HeardMeSpot::DisplayGroup group =
        normalized == QLatin1String("CW") ? HeardMeSpot::DisplayGroup::CW
        : normalized == QLatin1String("RTTY") ? HeardMeSpot::DisplayGroup::RTTY
                                              : HeardMeSpot::DisplayGroup::PskReporter;
    if ( heardMeGroup != group )
    {
        heardMeGroup = group;
        if ( !heardMeReports.isEmpty() )
        {
            heardMeDirty = true;
            scheduleHeardMeRefresh(0);
        }
    }
}

void OnlineMapWidget::addHeardMePoint(const PskDecode &spot,
                                      PSKReporter::Direction direction)
{
    FCT_IDENTIFICATION;

    const bool sentBy = (direction == PSKReporter::Direction::SentBy);
    HeardMeSpot heardMeSpot;
    heardMeSpot.callsign = sentBy ? spot.receiverCallsign
                                  : spot.senderCallsign;
    heardMeSpot.locator = sentBy ? spot.receiverLocator
                                 : spot.senderLocator;
    if ( sentBy )
    {
        heardMeSpot.transmitterLocator = spot.senderLocator;
        if ( spot.transmitterTimestamp.isValid() && spot.transmitterTimestamp.toSecsSinceEpoch() > 0 )
            heardMeSpot.transmittedAt = spot.transmitterTimestamp;
    }
    heardMeSpot.frequency = spot.frequency;
    heardMeSpot.mode = spot.mode;
    heardMeSpot.receiverDxcc = sentBy ? spot.receiverDxcc : spot.senderDxcc;
    if ( spot.timestamp.isValid() && spot.timestamp.toSecsSinceEpoch() > 0 )
        heardMeSpot.reportedAt = spot.timestamp;
    heardMeSpot.report = spot.report;
    heardMeSpot.hasSnr = spot.hasSnr;
    heardMeSpot.status = spot.status;
    heardMeSpot.dupeCount = spot.dupeCount;

    addHeardMeSpot(heardMeSpot);
}

void OnlineMapWidget::addHeardMeSpot(const HeardMeSpot &spot)
{
    FCT_IDENTIFICATION;

    if ( heardMeCallsign.isEmpty() )
        return;

    HeardMeSpot normalizedSpot = spot;
    normalizedSpot.callsign = spot.callsign.trimmed().toUpper();
    const Gridsquare grid = Gridsquare::mapDisplayGrid(spot.locator);
    const QString band = BandPlan::freq2Band(spot.frequency).name;
    if ( normalizedSpot.callsign.isEmpty() || !grid.isValid() || band.isEmpty() )
        return;

    const qint64 now = heardMeClock.elapsed();
    const QString key = band + QLatin1Char('/') + QString::number(static_cast<int>(spot.displayGroup))
                        + QLatin1Char('/') + normalizedSpot.callsign;
    const QMap<QString, HeardMeReport>::const_iterator previous = heardMeReports.constFind(key);
    // Replacing a report retains the original stacking order for overlapping markers.
    const quint64 paintOrder = previous == heardMeReports.cend() ? ++nextHeardMePaintOrder : previous->paintOrder;
    // Both reception sources deliver their DXCC status synchronously in this thread.
    const int ownDxcc = spot.receiverDxcc > 0 ? StationProfilesManager::instance()->getCurProfile1().dxcc : 0;
    const HeardMeReport report{normalizedSpot, band, MapCoordinate(grid.getLatitude(), grid.getLongitude()),
                               Data::colorToHTMLColor(Data::statusToColor(spot.status, spot.dupeCount, QColor(Qt::white))),
                               QDateTime::currentDateTimeUtc(), now, paintOrder,
                               ownDxcc, Data::instance()->isSatelliteDxccContext()};
    const bool markerChanged = previous == heardMeReports.cend()
                               || previous->fadeAt() <= heardMePaintedAt
                               || previous->spot.hasSnr != report.spot.hasSnr
                               || previous->spot.report != report.spot.report
                               || previous->coordinate.latitude != report.coordinate.latitude
                               || previous->coordinate.longitude != report.coordinate.longitude
                               || previous->color != report.color;
    heardMeReports.insert(key, report);
    if ( matchesHeardMeView(report) && markerChanged )
    {
        heardMeDirty = true;
        scheduleHeardMeRefresh(250);
    }
    else
        scheduleHeardMeRefresh(static_cast<int>(report.expiresAt() - now));
}

void OnlineMapWidget::scheduleHeardMeRefresh(int delayMs)
{
    FCT_IDENTIFICATION;

    if ( !heardMeTimer.isActive() || heardMeTimer.remainingTime() > delayMs )
        heardMeTimer.start(delayMs);
}

void OnlineMapWidget::refreshHeardMeMap()
{
    FCT_IDENTIFICATION;

    const qint64 now = heardMeClock.elapsed();
    bool redraw = heardMeDirty;
    heardMeDirty = false;
    qint64 nextAt = 0;
    for ( QMap<QString, HeardMeReport>::iterator it = heardMeReports.begin(); it != heardMeReports.end(); )
    {
        const HeardMeReport &report = it.value();
        const bool visible = matchesHeardMeView(report);
        const qint64 expiresAt = report.expiresAt();
        if ( expiresAt <= now )
        {
            redraw = redraw || visible;
            it = heardMeReports.erase(it);
            continue;
        }

        const qint64 fadeAt = report.fadeAt();
        if ( visible && fadeAt <= now && fadeAt > heardMePaintedAt )
            redraw = true;
        const qint64 changeAt = visible && fadeAt > now ? fadeAt : expiresAt;
        nextAt = nextAt == 0 ? changeAt : qMin(nextAt, changeAt);
        ++it;
    }

    if ( redraw && mapController->isLoaded() )
    {
        QVector<const HeardMeReport *> visibleReports;
        for ( const HeardMeReport &report : qAsConst(heardMeReports) )
            if ( matchesHeardMeView(report) )
                visibleReports.append(&report);
        std::sort(visibleReports.begin(), visibleReports.end(), [](const HeardMeReport *left, const HeardMeReport *right)
        {
            return left->paintOrder < right->paintOrder;
        });

        QJsonArray points;
        for ( const HeardMeReport *report : qAsConst(visibleReports) )
        {
            const HeardMeSpot &spot = report->spot;
            const bool psk = spot.displayGroup == HeardMeSpot::DisplayGroup::PskReporter;
            points.append(QJsonObject{{"callsign", spot.callsign},
                                     {"report", spot.hasSnr ? QJsonValue(spot.report) : QJsonValue()},
                                     {"lat", report->coordinate.latitude}, {"lng", report->coordinate.longitude},
                                     {"color", report->color}, {"opacity", 0.8}, {"faded", report->fadeAt() <= now},
                                     {"halo", spot.hasSnr && spot.report > (psk ? -15 : 15)}});
        }
        mapController->drawHeardMePoints(points);
        heardMePaintedAt = now;
    }

    if ( nextAt != 0 )
        heardMeTimer.start(static_cast<int>(nextAt - now));
}

OnlineMapWidget::~OnlineMapWidget()
{
    FCT_IDENTIFICATION;

    if ( gridStatusTask )
    {
        gridStatusTask->requestInterruption();
        gridStatusTask->wait();
    }
}

void OnlineMapWidget::assignPropConditions(PropConditions *conditions)
{
    FCT_IDENTIFICATION;

    if ( prop_cond )
        disconnect(prop_cond, &PropConditions::ibpBeaconsUpdated,
                   mapController.data(), &MapPageController::setIbpBeacons);

    prop_cond = conditions;

    if ( prop_cond )
        connect(prop_cond, &PropConditions::ibpBeaconsUpdated,
                mapController.data(), &MapPageController::setIbpBeacons);
}
