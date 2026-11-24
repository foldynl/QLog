#ifndef QLOG_UI_ONLINEMAPWIDGET_H
#define QLOG_UI_ONLINEMAPWIDGET_H

#include <QWidget>
#include <QWebEngineView>
#include <QPointer>
#include <QElapsedTimer>
#include <QMap>
#include <QTimer>
#include "ui/MapPageController.h"
#include "core/PropConditions.h"
#include "data/Dxcc.h"
#include "rig/Rig.h"
#include "service/kstchat/KSTChat.h"
#include "service/pskreporter/PSKReporter.h"
#include "data/HeardMeSpot.h"
#include "data/PskDecode.h"
#include "data/WsjtxEntry.h"

namespace Ui {
class OnlineMapWidget;
}

class RuntimeProvider;

class OnlineMapWidget : public QWebEngineView
{
    Q_OBJECT

public:
    explicit OnlineMapWidget(QWidget* parent = nullptr);
    ~OnlineMapWidget();

    void assignPropConditions(PropConditions *);
    bool isHeardMeLayerVisible() const;
    RuntimeProvider *getHeardMeRuntimeProvider() const;
    void setHeardMeCallsign(const QString &callsign);

signals:
    void chatCallsignPressed(QString);
    void wsjtxCallsignPressed(QString id, QString callsign);
    void heardMeLayerVisibilityChanged(bool visible);
    void antennaAzimuthRequested(double azimuth);

public slots:
    void setTarget(double lat, double lon);
    void changeTheme(int, bool isDark);
    void auroraDataUpdate();
    void mufDataUpdate();
    void setCurrentBand(const QString &band);
    void refreshGridStatus();
    void setIBPBand(VFOID, double, double, double);
    void setAntennaTarget(double azimuth);
    void antPositionChanged(double in_azimuth, double in_elevation);
    void rotConnected();
    void rotDisconnected();
    void flyToMyQTH();
    void drawChatUsers(const QList<KSTUsersInfo> &list);
    void drawWSJTXSpot(const WsjtxEntry &spot);
    void clearWSJTXSpots(const QString &id);
    void clearHeardMeSpots();
    void setHeardMeMode(const QString &mode);
    void addHeardMePoint(const PskDecode &spot,
                         PSKReporter::Direction direction);
    void addHeardMeSpot(const HeardMeSpot &spot);

protected slots:
    void finishLoading();
    void chatCallsignTrigger(const QString&);
    void wsjtxCallsignTrigger(const QString &id, const QString &callsign);
    void IBPCallsignTrigger(const QString&, double);

private:
    friend RuntimeProvider *createHeardMeRuntimeProvider(OnlineMapWidget *map);

    struct HeardMeReport
    {
        HeardMeSpot spot;
        QString band;
        MapCoordinate coordinate;
        QString color;
        QDateTime receivedAt;
        qint64 receivedTick;
        quint64 paintOrder;
        int dxccStatusOwnDxcc;
        bool dxccStatusSatellite;

        qint64 fadeAt() const
        {
            return receivedTick + (spot.displayGroup == HeardMeSpot::DisplayGroup::PskReporter ? 30 : 5) * 60000;
        }

        qint64 expiresAt() const
        {
            return receivedTick + (spot.displayGroup == HeardMeSpot::DisplayGroup::PskReporter
                                    ? HeardMeSpot::PSK_RETENTION_MINUTES : HeardMeSpot::RBN_RETENTION_MINUTES) * 60000;
        }
    };

    class GridStatusTask;
    void startGridStatusRefresh();
    void setMapBand(const QString &band);
    bool matchesHeardMeView(const HeardMeReport &report) const
    {
        return report.band == heardMeBand && report.spot.displayGroup == heardMeGroup;
    }
    void scheduleHeardMeRefresh(int delayMs);
    void refreshHeardMeMap();

    QPointer<MapPageController> mapController;
    GridStatusTask *gridStatusTask = nullptr;
    QString gridStatusBand;
    int gridStatusDxcc = 0;
    DxccConfirmationSources gridStatusSources;
    bool gridStatusSatellite = false;
    bool gridStatusVisible = false;
    bool gridStatusRefreshPending = false;
    RuntimeProvider *heardMeProvider = nullptr;
    QMap<QString, HeardMeReport> heardMeReports;
    QElapsedTimer heardMeClock;
    QTimer heardMeTimer;
    QString heardMeCallsign;
    QString heardMeBand;
    HeardMeSpot::DisplayGroup heardMeGroup = HeardMeSpot::DisplayGroup::PskReporter;
    quint64 nextHeardMePaintOrder = 0;
    qint64 heardMePaintedAt = -1;
    bool heardMeDirty = false;
    PropConditions *prop_cond;
    double lastSeenAzimuth, lastSeenElevation;
    bool isRotConnected;
};

#endif // QLOG_UI_ONLINEMAPWIDGET_H
