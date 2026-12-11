#ifndef QLOG_UI_BANDMAPWIDGET_H
#define QLOG_UI_BANDMAPWIDGET_H

#include <QWidget>
#include <QMap>
#include <QTimer>
#include <QGraphicsItem>
#include <QGraphicsView>
#include <QMutex>
#include <QColor>
#include <QSqlRecord>

#include "data/DxSpot.h"
#include "data/Band.h"
#include "rig/Rig.h"
#include "core/LogLocale.h"
#include "component/ShutdownAwareWidget.h"

namespace Ui {
class BandmapWidget;
}

class QGraphicsScene;
class QPropertyAnimation;
class BandmapSpotItem;
class RuntimeProvider;

class BandmapView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit BandmapView(QWidget *parent = nullptr) : QGraphicsView(parent) {};
    enum
    {
        MarkerFrequencyRole = Qt::UserRole + 1,
        MarkerModeRole,
        MarkerSubmodeRole,
        NoteIdRole
    };

signals:
    void spotClicked(QString, double, BandPlan::BandPlanMode mode);
    void markerClicked(double frequency, const QString &mode, const QString &submode);
    void noteClicked(quint64 id);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    bool viewportEvent(QEvent *event) override;

private:
    bool clickPending = false;
    QPoint pressPosition;
    QVariant pressedTargetKey;
    QVariant clickTargetKey(const QGraphicsItem *item) const;
    static QPoint mousePosition(const QMouseEvent *event);
};

class BandmapWidget : public QWidget, public ShutdownAwareWidget
{
    Q_OBJECT

public:
    explicit BandmapWidget(const QString &widgetID = QString(),
                           const Band &widgetBand = Band(),
                           QWidget *parent = nullptr);
    ~BandmapWidget();
    const Band& getBand() const {return currentBand;};
    RuntimeProvider *getRuntimeProvider() const;
    const QList<BandmapWidget *> getNonVfoWidgetList() {return nonVfoWidgets;};
    static void refreshAllBandmaps();
    enum BandmapZoom {
        ZOOM_100HZ = 6,
        ZOOM_250HZ = 5,
        ZOOM_500HZ = 4,
        ZOOM_1KHZ = 3,
        ZOOM_2K5HZ = 2,
        ZOOM_5KHZ = 1,
        ZOOM_10KHZ = 0
    };

public slots:
    void update();
    void setCurrentBand(const QString &bandName);
    void updateTunedFrequency(VFOID, double, double, double);
    void updateRigFrequency(VFOID, double, double, double);
    void updateMode(VFOID, const QString &, const QString &mode,
                    const QString &subMode);
    void addSpot(DxSpot spot);
    void spotAgingChanged(int);
    void clearSpots();
    void editNearestSpotNote();
    void setZoom(int);
    void updateSpotsStatusWhenQSOAdded(const QSqlRecord &record);
    void updateSpotsStatusWhenQSOUpdated(const QSqlRecord &);
    void updateSpotsDupeWhenQSODeleted(const QSqlRecord &record);
    void updateSpotsDxccStatus(const QSet<uint> &entities);
    void recalculateDxccStatus();
    void resetDupe();
    void recalculateDupe();
    void updateStations();
    void clearWidgetBand();
    virtual void finalizeBeforeAppExit() override;
    void increasePendingSpots() {pendingSpots++;};

signals:
    void tuneDx(DxSpot);
    void nearestSpotFound(const DxSpot &);
    void spotsUpdated();
    void requestNewNonVfoBandmapWindow(const QString &id, const QString &bandName);

private:
    friend RuntimeProvider *createBandmapRuntimeProvider(BandmapWidget *bandmap);

    // Align the labels and guide while reserving a separate lane for both tuning markers.
    static constexpr qreal FREQUENCY_LABEL_RIGHT = -12.0;

    void removeDuplicates(DxSpot &spot);
    void spotAging();
    bool supportsSpotDisplay() const { return !(rx_freq > 250000.0 || currentBand.start >= 300000.0); }

    struct FrequencyMarkerStyle
    {
        QString label;
        QColor lineColor;
        QColor pillColor;
        QColor glowColor;
        double glowWidthMHz;
    };

    void determineStepDigits(double &step, int &digits) const;
    void clearAllCallsignFromScene();
    void clearFreqMark(QGraphicsPathItem **);
    void drawFreqMark(const double, const double, const QColor&, QGraphicsPathItem **);
    void drawTXRXMarks(double);
    void drawLabeledFrequencyMarker(double frequency,
                                    double step,
                                    const FrequencyMarkerStyle &style,
                                    const QString &mode,
                                    const QString &submode = QString());
    void setMarkerTuneData(QGraphicsItem *item,
                           double frequency,
                           const QString &mode,
                           const QString &submode) const;
    QColor readableMarkerTextColor(const QColor &background) const;
    void drawGuideOverlay(double step, const QString &widestFreqText);
    void drawEmergencyMarkers(double step);
    void drawIBPMarkers(double step);
    void drawMarkers(double frequency);
    void resizeEvent(QResizeEvent * event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    void scrollToFreq(double freq);
    QPointF Freq2ScenePos(const double) const;
    double ScenePos2Freq(const QPointF &point) const;
    DxSpot nearestSpot(const double) const;
    void updateNearestSpot(bool force = false);
    void updateTunedSpot(const DxSpot &spot);
    void applyTunedFrequencies(double ritFreq, double xitFreq);
    static QMap<double, DxSpot>::iterator findSpotById(quint64 id);
    bool setSpotNote(quint64 id, const QString &note, SpotNoteTarget target = SpotNoteTarget::LOCAL_ONLY);
    void setBand(const Band &newBand, bool savePrevBandZoom = true);
    void saveCurrentZoom();
    BandmapWidget::BandmapZoom getSavedZoom(const Band &);
    void saveCurrentScrollFreq();
    void restoreZoomAnchor();
    double getSavedScrollFreq(const Band &);
    double visibleCentreFreq() const;
    bool isAlreadyOpened(const Band &band) const;
    void saveState();

private slots:
    void centerRXActionChecked(bool);
    void focusNotesActionChecked(bool);
    void emergencyMarkersActionChecked(bool);
    void ibpMarkersActionChecked(bool);
    void editGuide();
    void spotClicked(const QString&, double, BandPlan::BandPlanMode);
    void markerClicked(double frequency, const QString &mode, const QString &submode);
    void editSpotNote(quint64 id);
    void showContextMenu(const QPoint&);
    void updateStationTimer();
    void clickNewBandmapWindow();

private:
    Ui::BandmapWidget *ui;
    RuntimeProvider *statusProvider = nullptr;

    double rx_freq;
    double tx_freq;
    Band currentBand;
    BandmapZoom zoom;
    QGraphicsScene* bandmapScene;
    static QMap<double, DxSpot> spots;
    static QList<BandmapWidget *> nonVfoWidgets;
    static BandmapWidget* vfoWidget;
    struct TunedFrequencies
    {
        double vfo;
        double rx;
        double tx;
    };
    static TunedFrequencies lastTunedFrequencies;
    QTimer *update_timer;
    QPropertyAnimation *scrollAnimation;
    QMap<double, BandmapSpotItem *> spotItems;
    BandmapSpotItem *tunedSpot = nullptr;
    QGraphicsPathItem* rxMark;
    QGraphicsPathItem* txMark;
    bool keepRXCenter;
    bool focusNotesEnabled;
    bool showEmergencyMarkers;
    bool showIBPMarkers;
    LogLocale locale;
    quint32 pendingSpots;
    qint64 lastStationUpdate;
    double zoomFreq;
    int zoomWidgetYOffset;
    QString currBandMode;
    bool isNonVfo;
    bool isActive;
    struct LastTuneDx
    {
        QString callsign;
        double freq;
    };
    LastTuneDx lastTunedDX;
    DxSpot lastNearestSpot;

    double minHeight;
    const QString MAIN_WIDGET_OBJECT_NAME = "bandmapWidget";

    //Pixel between each step in BandMap
    const int PIXELSPERSTEP = 10;

    //Maximal Aging interval is 20s
    const int BANDMAP_AGING_CHECK_TIME = 20000;

    //Maximal refresh rate for bandmap is 1s
    const int BANDMAP_MAX_REFRESH_TIME = 1000;
};

Q_DECLARE_METATYPE(BandmapWidget::BandmapZoom)

#endif // QLOG_UI_BANDMAPWIDGET_H
