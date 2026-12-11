#include <QGraphicsScene>
#include <QApplication>
#include <QPropertyAnimation>
#include <QGraphicsTextItem>
#include <QHash>
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <QtMath>
#include <QMutableMapIterator>
#include <QMenu>
#include <QMessageBox>
#include <QTextDocument>
#include <QScrollBar>
#include <QLinearGradient>
#include <QPainterPath>
#include <algorithm>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QFontMetrics>

#include "BandmapWidget.h"
#include "BandmapRuntimeProvider.h"
#include "ui_BandmapWidget.h"
#include "data/Data.h"
#include "data/BandPlan.h"
#include "data/BandmapGuide.h"
#include "core/debug.h"
#include "rig/macros.h"
#include "core/LogParam.h"
#include "core/EmergencyFrequency.h"
#include "core/IBPBeacon.h"
#include "ui/BandmapGuideDialog.h"
#include "ui/BandmapSpotNoteDialog.h"
#include "ui/component/BandmapLabelLayout.h"

MODULE_IDENTIFICATION("qlog.ui.bandmapwidget");

class BandmapFrequencyMarker : public QGraphicsPathItem
{
public:
    using QGraphicsPathItem::QGraphicsPathItem;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    static constexpr qreal STROKE_WIDTH = 1.0;
};

void BandmapFrequencyMarker::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *)
{
    FCT_IDENTIFICATION;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    QPen outlinePen = pen();
    outlinePen.setColor(option->palette.color(QPalette::Window));
    painter->setPen(outlinePen);
    painter->setBrush(brush());
    painter->drawPath(path());

    QPen markerPen = pen();
    markerPen.setWidthF(STROKE_WIDTH);
    painter->setPen(markerPen);
    painter->drawPath(path());
    painter->restore();
}

class BandmapNoteItem : public QGraphicsRectItem
{
public:
    BandmapNoteItem(qreal size, bool notePresent, quint64 id, QGraphicsItem *parent);
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    bool hasNote;
};

BandmapNoteItem::BandmapNoteItem(qreal size, bool notePresent, quint64 id, QGraphicsItem *parent) :
    QGraphicsRectItem(0, 0, size, size, parent),
    hasNote(notePresent)
{
    FCT_IDENTIFICATION;

    setPen(QPen(Qt::NoPen));
    setAcceptedMouseButtons(Qt::NoButton);
    setAcceptHoverEvents(true);
    setCursor(Qt::PointingHandCursor);
    setData(BandmapView::NoteIdRole, id);
}

void BandmapNoteItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *)
{
    FCT_IDENTIFICATION;

    const bool dark = qApp->palette().color(QPalette::Window).lightness() < 128;
    const bool hovered = option->state & QStyle::State_MouseOver;
    QColor accent = dark ? QColor(238, 184, 73) : QColor(153, 99, 12);
    QColor background(255, 191, 64);
    background.setAlpha(hovered ? 64 : (hasNote ? 40 : 18));

    if ( !hasNote && !hovered )
        accent.setAlpha(150);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(background);
    const qreal size = rect().height();
    const qreal radius = size * 0.2;
    painter->drawRoundedRect(rect(), radius, radius);

    const QRectF icon(size * 0.32, size * 0.23, size * 0.36, size * 0.55);
    const qreal corner = size * 0.07;
    QPainterPath bookmark;
    bookmark.moveTo(icon.left(), icon.top() + corner);
    bookmark.quadTo(icon.left(), icon.top(), icon.left() + corner, icon.top());
    bookmark.lineTo(icon.right() - corner, icon.top());
    bookmark.quadTo(icon.right(), icon.top(), icon.right(), icon.top() + corner);
    bookmark.lineTo(icon.right(), icon.bottom());
    bookmark.lineTo(icon.center().x(), icon.bottom() - icon.height() * 0.2);
    bookmark.lineTo(icon.left(), icon.bottom());
    bookmark.closeSubpath();
    painter->setPen(QPen(accent, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(bookmark);
    painter->restore();
}

class BandmapSpotItem : public QGraphicsTextItem
{
public:
    static const QColor RX_COLOR;
    BandmapSpotItem(const DxSpot &spot, const QString &text, QGraphicsLineItem *connection);
    void updateSpot(const DxSpot &spot, const QString &text, qreal opacity);
    void setTuned(bool state);
    const quint64 id;

protected:
    bool sceneEvent(QEvent *event) override;

private:
    static constexpr qreal TUNED_LINE_WIDTH = 2.0;
    void updateAppearance();
    const QPen normalPen;
    qreal normalOpacity;
    BandmapNoteItem *noteButton;
    bool hovered = false;
    bool tuned = false;
};

const QColor BandmapSpotItem::RX_COLOR(30, 180, 30);

BandmapSpotItem::BandmapSpotItem(const DxSpot &spot, const QString &text, QGraphicsLineItem *connection) :
    QGraphicsTextItem(connection),
    id(spot.localId),
    normalPen(connection->pen()),
    normalOpacity(connection->opacity()),
    noteButton(nullptr)
{
    FCT_IDENTIFICATION;

    document()->setDocumentMargin(0);
    const qreal MIN_NOTE_BUTTON_SIZE = 16.0;
    const qreal buttonSize = qMax(MIN_NOTE_BUTTON_SIZE, QFontMetricsF(font()).height());
    noteButton = new BandmapNoteItem(buttonSize, !spot.localNote.isEmpty(), id, this);
    setCursor(Qt::PointingHandCursor);
    setAcceptedMouseButtons(Qt::NoButton);
    setFlags(flags() | QGraphicsItem::ItemIsFocusable | QGraphicsItem::ItemIsSelectable);
    updateSpot(spot, text, connection->opacity());
}

void BandmapSpotItem::updateSpot(const DxSpot &spot, const QString &text, qreal opacity)
{
    FCT_IDENTIFICATION;

    const bool hasNote = !spot.localNote.isEmpty();
    const bool noteChanged = noteButton->hasNote != hasNote;
    bool appearanceChanged = noteChanged || normalOpacity != opacity;

    if ( textWidth() < 0 || toPlainText() != text )
    {
        setTextWidth(-1);
        setPlainText(text);
        const qreal NOTE_BUTTON_GAP = 4.0;
        const qreal noteX = boundingRect().width() + NOTE_BUTTON_GAP;

        // Keep the note button inside the hover area.
        setTextWidth(noteX + noteButton->rect().width());
        noteButton->setPos(noteX, (boundingRect().height() - noteButton->rect().height()) / 2.0);
        appearanceChanged = true;
    }

    if ( noteChanged )
    {
        noteButton->hasNote = hasNote;
        noteButton->update();
    }
    normalOpacity = opacity;

    QString unit;
    unsigned char decimals;
    const double frequency = Data::MHz2UserFriendlyFreq(spot.freq, unit, decimals);
    QString tooltip = BandmapWidget::tr("<b>%1</b> de %2").arg(spot.callsign.toHtmlEscaped(), spot.spotter.toHtmlEscaped());
    tooltip += "<br/>" + QString::number(frequency, 'f', decimals) + " " + unit.toHtmlEscaped();
    if ( !spot.modeGroupString.isEmpty() )
        tooltip += " &middot; " + spot.modeGroupString.toHtmlEscaped();
    if ( !spot.comment.isEmpty() )
    {
        QString comment = spot.comment.toHtmlEscaped();
        comment.replace('\n', "<br/>");
        const QFontMetrics metrics(font());
        const int commentWidth = metrics.averageCharWidth() * 38;
        if ( metrics.horizontalAdvance(spot.comment) > commentWidth )
            tooltip += QString("<table width='%1' cellspacing='0' cellpadding='0'><tr><td>%2</td></tr></table>")
                       .arg(commentWidth).arg(comment);
        else
            tooltip += "<br/>" + comment;
    }
    if ( !spot.localNote.isEmpty() )
    {
        QString noteTitle = BandmapWidget::tr("My note (Band Map only)");
        if ( spot.localNoteTarget == SpotNoteTarget::MY_NOTES )
            noteTitle = BandmapWidget::tr("My note (copy to My Notes)");
        else if ( spot.localNoteTarget == SpotNoteTarget::COMMENT )
            noteTitle = BandmapWidget::tr("My note (copy to Comment)");
        tooltip += QStringLiteral("<hr/><b>%1</b><br/>%2")
                   .arg(noteTitle.toHtmlEscaped(),
                        spot.localNote.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>")));
    }
    if ( toolTip() != tooltip )
        setToolTip(tooltip);
    const QString noteTooltip = hasNote ? tooltip : BandmapWidget::tr("Add a note");
    if ( noteButton->toolTip() != noteTooltip )
        noteButton->setToolTip(noteTooltip);
    if ( appearanceChanged )
        updateAppearance();
}

bool BandmapSpotItem::sceneEvent(QEvent *event)
{
    FCT_IDENTIFICATION;

    if ( event->type() == QEvent::GraphicsSceneHoverEnter || event->type() == QEvent::GraphicsSceneHoverLeave )
    {
        hovered = event->type() == QEvent::GraphicsSceneHoverEnter;
        updateAppearance();
    }
    return QGraphicsTextItem::sceneEvent(event);
}

void BandmapSpotItem::setTuned(bool state)
{
    FCT_IDENTIFICATION;

    if ( tuned == state )
        return;
    tuned = state;
    updateAppearance();
}

void BandmapSpotItem::updateAppearance()
{
    FCT_IDENTIFICATION;

    QGraphicsLineItem *connection = static_cast<QGraphicsLineItem *>(parentItem());
    QPen pen = normalPen;
    if ( tuned )
    {
        pen.setWidthF(TUNED_LINE_WIDTH);
        pen.setColor(RX_COLOR);
    }
    connection->setPen(pen);
    connection->setOpacity((hovered || tuned) ? 1.0 : normalOpacity);
    noteButton->setVisible(noteButton->hasNote || hovered);
}

#define WIDGET_CENTER ( height()/2 - 50 )

QMap<double, DxSpot> BandmapWidget::spots;
QList<BandmapWidget *> BandmapWidget::nonVfoWidgets;
BandmapWidget::TunedFrequencies BandmapWidget::lastTunedFrequencies{};
BandmapWidget *BandmapWidget::vfoWidget = nullptr;

BandmapWidget::BandmapWidget(const QString &widgetID,
                             const Band &widgetBand,
                             QWidget *parent) :
    QWidget(parent),
    ui(new Ui::BandmapWidget),
    rx_freq(0.0),
    tx_freq(0.0),
    bandmapScene(new QGraphicsScene(this)),
    update_timer(new QTimer(this)),
    scrollAnimation(new QPropertyAnimation(this)),
    rxMark(nullptr),
    txMark(nullptr),
    keepRXCenter(true),
    focusNotesEnabled(false),
    showEmergencyMarkers(true),
    showIBPMarkers(true),
    pendingSpots(0),
    lastStationUpdate(0),
    isNonVfo(!widgetID.isEmpty()),
    isActive(false)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);
    scrollAnimation->setTargetObject(ui->graphicsView->verticalScrollBar());
    scrollAnimation->setPropertyName("value");
    scrollAnimation->setDuration(300);
    setObjectName((isNonVfo) ? widgetID : MAIN_WIDGET_OBJECT_NAME);

    if ( lastTunedFrequencies.vfo == 0.0 )
        lastTunedFrequencies = {LogParam::getNewContactFreq(), 0.0, 0.0};

    TunedFrequencies initialFrequencies = lastTunedFrequencies;
    if ( initialFrequencies.rx == 0.0 )
    {
        const RigProfile &profile = RigProfilesManager::instance()->getCurProfile1();
        initialFrequencies.rx = initialFrequencies.vfo + profile.ritOffset;
        initialFrequencies.tx = initialFrequencies.vfo + profile.xitOffset;
    }
    const QString &mode = LogParam::getNewContactMode();
    const QString &submode = LogParam::getNewContactSubMode();

    keepRXCenter = LogParam::getBandmapCenterRX(objectName());
    focusNotesEnabled = LogParam::getBandmapFocusNotes(objectName());
    showEmergencyMarkers = LogParam::getBandmapShowEmergency(objectName());
    showIBPMarkers = LogParam::getBandmapShowIBP(objectName());

    if ( isNonVfo )
    {
        ui->bottomRow->setVisible(false);
        ui->clearAllButton->setVisible(false);
        nonVfoWidgets.append(this);
    }
    else
    {
        vfoWidget = this;
        ui->clearSpotOlderSpin->setValue(LogParam::getBandmapAging(objectName()));
        statusProvider = createBandmapRuntimeProvider(this);
        connect(Rig::instance(), &Rig::rigDisconnected, this, []() {
            lastTunedFrequencies = {lastTunedFrequencies.vfo, 0.0, 0.0};
        });
    }

    setBand((widgetBand == Band()) ? BandPlan::freq2Band(initialFrequencies.rx)
                                   : widgetBand,
            false);

    bandmapScene->setFocusOnTouch(false);

    connect(ui->graphicsView, &BandmapView::spotClicked,
            this, &BandmapWidget::spotClicked);
    connect(ui->graphicsView, &BandmapView::markerClicked,
            this, &BandmapWidget::markerClicked);
    connect(ui->graphicsView, &BandmapView::noteClicked,
            this, &BandmapWidget::editSpotNote);
    connect(BandmapGuide::instance(), &BandmapGuide::changed,
            this, [this]() { update(); });

    ui->graphicsView->setScene(bandmapScene);
    ui->graphicsView->viewport()->installEventFilter(this);
    //ui->graphicsView->verticalScrollBar()->setSingleStep(5);

    connect(update_timer, &QTimer::timeout, this, &BandmapWidget::updateStationTimer);
    update_timer->start(BANDMAP_MAX_REFRESH_TIME);

    connect(Rig::instance(), &Rig::tuningToleranceChanged, this, &BandmapWidget::updateTunedSpot);
    updateMode(VFO1, QString(), mode, submode);
    applyTunedFrequencies(initialFrequencies.rx, initialFrequencies.tx);

    ui->zoomSlider->setSliderPosition(zoom);
}

RuntimeProvider *BandmapWidget::getRuntimeProvider() const
{
    FCT_IDENTIFICATION;

    return statusProvider;
}

void BandmapWidget::update()
{
    FCT_IDENTIFICATION;

    /****************
     * Restart Time *
     ****************/
    update_timer->setInterval(BANDMAP_MAX_REFRESH_TIME);

    /*************
     * Clear All *
     *************/
    clearAllCallsignFromScene();

    clearFreqMark(&rxMark);
    clearFreqMark(&txMark);

    bandmapScene->clear();

    // do not show bandmap for submm bands
    if ( rx_freq > 250000.0 || currentBand.start >= 300000.0 ) return;

    /*******************
     * Determine Scale *
     *******************/
    double step;
    int digits;

    determineStepDigits(step, digits);

    const int steps = static_cast<int>(round((currentBand.end - currentBand.start) / step));
    const QString endFreqDigits = QString::number(currentBand.end + step * steps, 'f', digits);

    minHeight = steps * PIXELSPERSTEP + 30;

    /****************/
    /* Draw bandmap */
    /****************/
    const QPen gridPen(QColor(192, 192, 192));
    const QBrush highlightBrush(QColor(102, 153, 255, 100));

    drawGuideOverlay(step, endFreqDigits);

    for ( int i = 0; i <= steps; i++ )
    {
        double plottedFreq = currentBand.start + step * i;
        const double y = i * PIXELSPERSTEP;

        // Add colored square
        if ( !currBandMode.isEmpty()
             && i < steps
             && currBandMode == BandPlan::freq2BandModeGroupString(plottedFreq) )
            bandmapScene->addRect(0, y, 10, 10, QPen(Qt::NoPen), highlightBrush);

        const int lineLength = (i % 5 == 0) ? 15 : 10;

        bandmapScene->addLine(0, y, lineLength, y, gridPen);

        if ( i % 5 == 0 )
        {
            QGraphicsTextItem* text = bandmapScene->addText(QString::number(plottedFreq, 'f', digits));
            const QRectF rect = text->boundingRect();
            text->setPos(FREQUENCY_LABEL_RIGHT - rect.width(), y - (rect.height() / 2));
        }
    }

    /************************/
    /* Draw TX and RX Marks */
    /************************/
    drawTXRXMarks(step);

    /********************************/
    /* Draw Special Frequency Marks */
    /********************************/
    drawEmergencyMarkers(step);
    drawIBPMarkers(step);

    /*****************
     * Draw Stations *
     *****************/
    updateStations();
}

void BandmapWidget::spotAging()
{
    FCT_IDENTIFICATION;

    // only master Widget removes spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    int clear_interval_sec = ui->clearSpotOlderSpin->value() * 60;

    qCDebug(function_parameters)<<clear_interval_sec;

    if ( clear_interval_sec <= 0 ) return;

    QMutableMapIterator<double, DxSpot> spotIterator(spots);

    while ( spotIterator.hasNext() )
    {
        spotIterator.next();
        //clear spots automatically
        if ( spotIterator.value().dateTime.addSecs(clear_interval_sec) <= QDateTime::currentDateTimeUtc() )
        {
            spotIterator.remove();
        }
    }
}

void BandmapWidget::updateStations()
{
    FCT_IDENTIFICATION;

    /****************
     * Restart Time *
     ****************/
    update_timer->setInterval(BANDMAP_MAX_REFRESH_TIME);

    QWidget *viewport = ui->graphicsView->viewport();
    const bool preserveView = !spotItems.isEmpty();
    const QRectF visibleRect = ui->graphicsView->mapToScene(viewport->rect()).boundingRect();
    // Rows belong to frequencies; a moving station must get a new placement.
    QHash<double, qreal> previousPositions;
    previousPositions.reserve(spotItems.size());
    for ( auto it = spotItems.cbegin(); it != spotItems.cend(); ++it )
        previousPositions.insert(it.key(), it.value()->sceneBoundingRect().center().y());

    quint64 hoveredId = 0;
    qreal hoveredY = qQNaN();
    if ( preserveView && viewport->underMouse() )
    {
        QGraphicsItem *item = ui->graphicsView->itemAt(viewport->mapFromGlobal(QCursor::pos()));
        while ( item )
        {
            const BandmapSpotItem *spot = dynamic_cast<BandmapSpotItem *>(item);
            if ( spot )
            {
                hoveredId = spot->id;
                hoveredY = spot->sceneBoundingRect().center().y();
                break;
            }
            item = item->parentItem();
        }
    }

    spotAging();

    // do not show bandmap for submm bands
    if ( !supportsSpotDisplay() )
    {
        clearAllCallsignFromScene();
        return;
    }

    for ( auto it = spotItems.begin(); it != spotItems.end(); )
    {
        const auto spot = spots.constFind(it.key());
        BandmapSpotItem *text = it.value();
        if ( spot == spots.cend() || spot.value().localId != text->id )
        {
            if ( tunedSpot == text )
                tunedSpot = nullptr;
            QGraphicsItem *connection = text->parentItem();
            bandmapScene->removeItem(connection);
            delete connection;
            it = spotItems.erase(it);
        }
        else
            ++it;
    }

    double step;
    int digits;
    const QColor lineColor(192,192,192);
    const QColor defaultTextColor = qApp->palette().color(QPalette::Text);
    const QString timeFormat = locale.formatTimeShort();

    determineStepDigits(step, digits);

    QVector<BandmapLabelLayout::Label> labels;
    labels.reserve(spotItems.size());
    int anchorIndex = -1;
    QMap<double, DxSpot>::iterator lower = spots.lowerBound(currentBand.start);
    QMap<double, DxSpot>::iterator upper = spots.upperBound(currentBand.end);

    const qreal DIMMED_SPOT_OPACITY = 0.35;
    const bool focusNotes = focusNotesEnabled
                            && std::any_of(lower, upper, [](const DxSpot &spot)
    {
        return !spot.localNote.isEmpty();
    });

    while ( lower != upper )
    {
        DxSpot &spot = lower.value();

        double freq_y = ((lower.key() - currentBand.start) / step) * PIXELSPERSTEP;

        const qreal opacity = focusNotes && spot.localNote.isEmpty() ? DIMMED_SPOT_OPACITY : 1.0;
        const QString label = spot.callsign + " @ " + locale.toString(spot.dateTime, timeFormat);
        BandmapSpotItem *text = spotItems.value(lower.key(), nullptr);
        if ( !text )
        {
            QGraphicsLineItem *connection = bandmapScene->addLine(17, freq_y, 40, freq_y, QPen(lineColor));
            connection->setOpacity(opacity);
            text = new BandmapSpotItem(spot, label, connection);
            spotItems.insert(lower.key(), text);
            text->setProperty("freq", lower.key());
        }
        else
            text->updateSpot(spot, label, opacity);

        const bool anchored = hoveredId != 0 && spot.localId == hoveredId;
        if ( anchored )
            anchorIndex = labels.size();
        labels.append({freq_y, text->boundingRect().height(),
                       anchored ? hoveredY : previousPositions.value(lower.key(), qQNaN())});
        text->setProperty("bandmode", static_cast<int>(spot.bandPlanMode));

        const QColor textColor = Data::statusToColor(spot.status, spot.dupeCount, defaultTextColor);
        if ( text->defaultTextColor() != textColor )
            text->setDefaultTextColor(textColor);

        ++lower;
    }

    BandmapLabelLayout::arrange(labels, anchorIndex);
    auto item = spotItems.cbegin();
    for ( const BandmapLabelLayout::Label &label : static_cast<const QVector<BandmapLabelLayout::Label>>(labels) )
    {
        BandmapSpotItem *text = item.value();
        text->setPos(40, label.y - text->boundingRect().height() / 2);
        QGraphicsLineItem *connection = static_cast<QGraphicsLineItem *>(text->parentItem());
        connection->setLine(17, label.idealY, 40, label.y);
        ++item;
    }

    updateNearestSpot();

    // Include all labels and spots in the native scrollable scene.
    const QRectF &itemsRect = bandmapScene->itemsBoundingRect();
    QRectF sceneRect = itemsRect.adjusted(-5, -5, 5, 10);

    double resultHeight = qMax(itemsRect.bottom(), minHeight);
    sceneRect.setBottom(resultHeight + 10);
    // Keep the visible frequency range fixed even when the mouse anchor makes
    // labels grow above the scene origin or expired spots shrink its bounds.
    if ( preserveView )
    {
        sceneRect.setTop(qMin(sceneRect.top(), visibleRect.top()));
        sceneRect.setBottom(qMax(sceneRect.bottom(), visibleRect.bottom()));
    }
    QScrollBar *horizontal = ui->graphicsView->horizontalScrollBar();
    const bool atLeftEdge = horizontal->value() == (isRightToLeft() ? horizontal->maximum() : horizontal->minimum());
    bandmapScene->setSceneRect(sceneRect);
    if ( atLeftEdge )
        horizontal->setValue(isRightToLeft() ? horizontal->maximum() : horizontal->minimum());
    if ( preserveView )
    {
        QScrollBar *vertical = ui->graphicsView->verticalScrollBar();
        vertical->setValue(vertical->value() + qRound(visibleRect.top() - ui->graphicsView->mapToScene(QPoint()).y()));
    }
    restoreZoomAnchor();

    // Refresh Qt hover tracking after adding, removing or moving spot items.
    if ( viewport->underMouse() && QApplication::mouseButtons() == Qt::NoButton )
    {
        const QPoint globalPosition = QCursor::pos();
        QMouseEvent mouseMove(QEvent::MouseMove,
                              QPointF(viewport->mapFromGlobal(globalPosition)),
                              QPointF(globalPosition), Qt::NoButton, Qt::NoButton,
                              QApplication::keyboardModifiers());
        QCoreApplication::sendEvent(viewport, &mouseMove);
    }

    pendingSpots = 0;
    lastStationUpdate = QDateTime::currentMSecsSinceEpoch();
    if ( !isNonVfo )
    {
        // signal to the non-vfo bandmaps that the spots should be redrawn
        emit spotsUpdated();
    }
}

void BandmapWidget::clearWidgetBand()
{
    FCT_IDENTIFICATION;

    auto begin = spots.lowerBound(currentBand.start);
    auto end = spots.upperBound(currentBand.end);

    while (begin != end)
        begin = spots.erase(begin);

    if ( vfoWidget )
        vfoWidget->updateStations(); // this causes that all bandmap will be updated
    else
        updateNearestSpot();
}

void BandmapWidget::finalizeBeforeAppExit()
{
    FCT_IDENTIFICATION;

    saveState();
}

void BandmapWidget::determineStepDigits(double &step, int &digits) const
{
    FCT_IDENTIFICATION;

    step = 0.01;
    digits = 2;

    switch (zoom) {
    case ZOOM_100HZ: step = 0.0001; digits = 4; break;
    case ZOOM_250HZ: step = 0.00025; digits = 4; break;
    case ZOOM_500HZ: step = 0.0005; digits = 4; break;
    case ZOOM_1KHZ: step = 0.001; digits = 3; break;
    case ZOOM_2K5HZ: step = 0.0025; digits = 3; break;
    case ZOOM_5KHZ: step = 0.005; digits = 3; break;
    case ZOOM_10KHZ: break;
    }

    /* bands below are too wide for BandMap, therefore it is needed to short them */
    if ( currentBand.start >= 28.0 && currentBand.start < 420.0 )
    {
        step = step * 10;
    }
    if ( ( currentBand.start >= 420.0 && currentBand.start < 2300.0 )
         || currentBand.start == 119980 )
    {
        step = step * 100;
    }
    else if ( currentBand.start >= 2300.0 && currentBand.start < 75500.0 )
    {
        step = step * 1000;
    }
    else if (currentBand.start == 75500.0 || currentBand.start >= 142000.0)
    {
        step = step * 10000;
    }
}

void BandmapWidget::clearAllCallsignFromScene()
{
    FCT_IDENTIFICATION;

    tunedSpot = nullptr;
    for ( auto it = spotItems.cbegin(); it != spotItems.cend(); ++it )
    {
        QGraphicsItem *connection = it.value()->parentItem();
        bandmapScene->removeItem(connection);
        delete connection;
    }
    spotItems.clear();
}

void BandmapWidget::clearFreqMark(QGraphicsPathItem **currentMarker)
{
    FCT_IDENTIFICATION;

    if ( *currentMarker != nullptr )
    {
        bandmapScene->removeItem(*currentMarker);
        delete *currentMarker;
        *currentMarker = nullptr;
    }
}

void BandmapWidget::drawFreqMark(const double freq,
                                 const double step,
                                 const QColor &color,
                                 QGraphicsPathItem **currentMarker)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << freq << step << color;

    clearFreqMark(currentMarker);

    /* do not show the freq mark if it is outside the bandmap */
    if ( !currentBand.contains(freq) )
    {
        return;
    }

    const qreal MARKER_HALF_HEIGHT = 5.5;
    const qreal MARKER_WIDTH = 7.0;
    const qreal CORNER_RADIUS = 1.5;
    const qreal EDGE_MARGIN = 2.0;
    const qreal OUTLINE_WIDTH = 2.0;
    const qreal MARKER_Z = 3.0;
    const qreal tipX = -EDGE_MARGIN;
    const qreal baseX = tipX - MARKER_WIDTH;
    const qreal shoulderX = baseX + CORNER_RADIUS;

    QPainterPath path;
    path.moveTo(tipX, 0);
    path.lineTo(shoulderX, -MARKER_HALF_HEIGHT);
    path.quadTo(baseX, -MARKER_HALF_HEIGHT, baseX, -MARKER_HALF_HEIGHT + CORNER_RADIUS);
    path.lineTo(baseX, MARKER_HALF_HEIGHT - CORNER_RADIUS);
    path.quadTo(baseX, MARKER_HALF_HEIGHT, shoulderX, MARKER_HALF_HEIGHT);
    path.closeSubpath();

    *currentMarker = new BandmapFrequencyMarker(path);
    // Include the full outline in Qt's bounds and repaint calculations.
    (*currentMarker)->setPen(QPen(color.darker(110), OUTLINE_WIDTH));
    (*currentMarker)->setBrush(QBrush(color));
    (*currentMarker)->setPos(0, Freq2ScenePos(freq).y());
    (*currentMarker)->setZValue(MARKER_Z);
    (*currentMarker)->setAcceptedMouseButtons(Qt::NoButton);
    bandmapScene->addItem(*currentMarker);
}

void BandmapWidget::drawTXRXMarks(double step)
{
    FCT_IDENTIFICATION;

    // do not show bandmap for submm bands
    if ( !isActive || rx_freq > 250000.0 || currentBand.start >= 300000.0 )
    {
        return;
    }

    /**************************/
    /* Draw RX frequency mark */
    /**************************/
    drawFreqMark(rx_freq, step, BandmapSpotItem::RX_COLOR, &rxMark);

    /**************************/
    /* Draw TX frequency mark */
    /**************************/
    if ( currentBand.contains(tx_freq)
         && MHz2Hz(tx_freq) != MHz2Hz(rx_freq) )
    {
        drawFreqMark(tx_freq, step, QColor(255, 0, 0), &txMark);
    }
    else
    {
        clearFreqMark(&txMark);
    }
}

void BandmapWidget::drawLabeledFrequencyMarker(double frequency,
                                               double step,
                                               const FrequencyMarkerStyle &style,
                                               const QString &mode,
                                               const QString &submode)
{
    FCT_IDENTIFICATION;

    if ( !currentBand.contains(frequency) )
        return;

    QFont markerFont;
    markerFont.setPointSize(7);
    markerFont.setBold(true);

    const qreal pillX = 157.0;
    const qreal pillH = 14.0;
    const qreal glowH = qMin((style.glowWidthMHz / step) * PIXELSPERSTEP, 15.0);
    const qreal y = ((frequency - currentBand.start) / step) * PIXELSPERSTEP;

    QColor glowTransparent(style.glowColor);
    glowTransparent.setAlpha(0);
    QColor glowLow(style.glowColor);
    glowLow.setAlpha(70);
    QColor glowMid(style.glowColor);
    glowMid.setAlpha(115);

    QLinearGradient glow(0.0, y - glowH, 0.0, y + glowH);
    glow.setColorAt(0.0,  glowTransparent);
    glow.setColorAt(0.35, glowLow);
    glow.setColorAt(0.5,  glowMid);
    glow.setColorAt(0.65, glowLow);
    glow.setColorAt(1.0,  glowTransparent);
    bandmapScene->addRect(0, y - glowH, pillX, 2.0 * glowH,
                          QPen(Qt::NoPen), QBrush(glow));

    bandmapScene->addLine(0, y, pillX, y, QPen(style.lineColor, 2));

    QGraphicsSimpleTextItem *textItem = bandmapScene->addSimpleText(style.label, markerFont);
    textItem->setBrush(QBrush(readableMarkerTextColor(style.pillColor)));
    const QRectF textRect = textItem->boundingRect();
    const qreal pillW = textRect.width() + 10.0;
    const qreal pillY = y - pillH / 2.0;

    QPainterPath pillPath;
    pillPath.addRoundedRect(QRectF(pillX, pillY, pillW, pillH), 4, 4);
    QGraphicsPathItem *pillItem = bandmapScene->addPath(pillPath,
                                                        QPen(Qt::NoPen),
                                                        QBrush(style.pillColor));

    textItem->setPos(pillX + (pillW - textRect.width()) / 2.0,
                     pillY + (pillH - textRect.height()) / 2.0);

    pillItem->setZValue(1);
    textItem->setZValue(2);

    setMarkerTuneData(pillItem, frequency, mode, submode);
    setMarkerTuneData(textItem, frequency, mode, submode);
}

void BandmapWidget::setMarkerTuneData(QGraphicsItem *item,
                                      double frequency,
                                      const QString &mode,
                                      const QString &submode) const
{
    FCT_IDENTIFICATION;

    if ( !item )
        return;

    item->setCursor(Qt::PointingHandCursor);
    item->setAcceptedMouseButtons(Qt::NoButton);
    item->setData(BandmapView::MarkerFrequencyRole, frequency);
    item->setData(BandmapView::MarkerModeRole, mode);
    item->setData(BandmapView::MarkerSubmodeRole, submode);
}

QColor BandmapWidget::readableMarkerTextColor(const QColor &background) const
{
    return Data::textColorForBackground(background,
                                        palette().color(QPalette::Text),
                                        palette().color(QPalette::Base));
}

void BandmapWidget::drawGuideOverlay(double step, const QString &widestFreqText)
{
    FCT_IDENTIFICATION;

    if ( !BandmapGuide::isEnabled() )
        return;

    const BandmapGuide::Profile profile = BandmapGuide::currentProfile();
    if ( profile.ranges.isEmpty() )
        return;

    QFontMetrics metrics(qApp->font());
#if (QT_VERSION >= QT_VERSION_CHECK(5, 11, 0))
    const qreal labelWidth = metrics.horizontalAdvance(widestFreqText) + 8.0;
#else
    const qreal labelWidth = metrics.width(widestFreqText) + 8.0;
#endif
    const qreal guideRight = FREQUENCY_LABEL_RIGHT;
    const qreal guideX = guideRight - labelWidth;
    const qint64 bandStartHz = MHz2Hz(currentBand.start);
    const qint64 bandEndHz = MHz2Hz(currentBand.end);

    for ( const BandmapGuide::Range &range : profile.ranges )
    {
        if ( MHz2Hz(range.to) <= bandStartHz
             || MHz2Hz(range.from) >= bandEndHz )
            continue;

        const double from = qMax(range.from, currentBand.start);
        const double to = qMin(range.to, currentBand.end);
        const qreal y1 = ((from - currentBand.start) / step) * PIXELSPERSTEP;
        const qreal y2 = ((to - currentBand.start) / step) * PIXELSPERSTEP;

        QColor color(range.color);
        color.setAlpha(100);

        QGraphicsRectItem *item = bandmapScene->addRect(guideX,
                                                        y1,
                                                        labelWidth,
                                                        qMax(y2 - y1, 1.0),
                                                        QPen(Qt::NoPen),
                                                        QBrush(color));
        item->setZValue(-20);

        if ( !range.label.isEmpty() )
        {
            item->setToolTip(QString("%1<br/>%2 - %3 MHz")
                             .arg(range.label,
                                  QString::number(range.from, 'f', 6),
                                  QString::number(range.to, 'f', 6)));
        }
    }
}

void BandmapWidget::removeDuplicates(DxSpot &spot)
{
    FCT_IDENTIFICATION;

    double closestDistance = qInf();
    QMap<double, DxSpot>::iterator lower = spots.lowerBound(spot.freq - 0.005);
    QMap<double, DxSpot>::iterator upper = spots.upperBound(spot.freq + 0.005);

    while ( lower != upper )
    {
        if ( lower.value().callsign.compare(spot.callsign, Qt::CaseInsensitive) == 0 )
        {
            const double distance = qAbs(lower.key() - spot.freq);
            if ( lower.value().band == spot.band && distance < closestDistance )
            {
                spot.localId = lower.value().localId;
                spot.localNote = lower.value().localNote;
                spot.localNoteTarget = lower.value().localNoteTarget;
                closestDistance = distance;
            }
            lower = spots.erase(lower);
        }
        else
        {
            ++lower;
        }
    }
}

void BandmapWidget::addSpot(DxSpot spot)
{
    FCT_IDENTIFICATION;

    // only master Widget adds spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    qCDebug(function_parameters) << spot.freq << spot.callsign;

    this->removeDuplicates(spot);
    if ( spot.localId == 0 )
    {
        // IDs must remain unique across Clear All while note editors may still be open.
        static quint64 nextSpotId = 0;
        spot.localId = ++nextSpotId;
    }
    spots.insert(spot.freq, spot);

    if ( spot.band == currentBand.name )
    {
        qint64 currTime = QDateTime::currentMSecsSinceEpoch();

        /* if the spots are received slowly, this will guarantee
         * that Spots will be displayed as soon as they are received.
         * QLog does not have to wait for the timer to tick to update the stations.
         */
        if ( currTime -  BANDMAP_MAX_REFRESH_TIME >= lastStationUpdate )
            updateStations();
        else
            /* If the spot are received quickly then store them and wait for QTimer tick */
            increasePendingSpots();
    }

    //update NonVFO Pending spot counters
    for ( BandmapWidget *nonVfoWidget : static_cast<const QList<BandmapWidget *>>(nonVfoWidgets) )
        if ( nonVfoWidget->getBand().name == spot.band )
            nonVfoWidget->increasePendingSpots();
}

void BandmapWidget::updateStationTimer()
{
    FCT_IDENTIFICATION;

    /* This function handle QTime tick to update Stations */

    qint64 currTime = QDateTime::currentMSecsSinceEpoch();

    /* If there is (are) station(s) or Time to Aging occurred then update the bandmap */
    if ( pendingSpots > 0
         || currTime - BANDMAP_AGING_CHECK_TIME >= lastStationUpdate )
    {
        updateStations();
    }
}

DxSpot BandmapWidget::nearestSpot(const double freq) const
{
    FCT_IDENTIFICATION;

    QMap<double, DxSpot>::const_iterator it = spots.constFind(freq);

    if( it == spots.cend() )
    {
        QMap<double, DxSpot>::const_iterator lower = spots.lowerBound(freq - Hz2MHz(1000));
        QMap<double, DxSpot>::const_iterator upper = spots.upperBound(freq + Hz2MHz(1000));

        it = std::min_element( lower, upper,
                [freq](const DxSpot &p1,
                       const DxSpot &p2)
                {
                return
                    qAbs(p1.freq - freq) <
                    qAbs(p2.freq - freq);
                });

        if ( it != upper )
        {
            /* FOUND */
            return it.value();
        }
        else
        {
            /* Not found */
            return DxSpot();
        }
    }

    /* Exact Match */
    return it.value();
}

void BandmapWidget::updateNearestSpot(bool force)
{
    FCT_IDENTIFICATION;

    updateTunedSpot();

    // Only the main bandmap supplies the nearest-spot suggestion.
    if ( isNonVfo )
        return;

    const DxSpot currNearestSpot = nearestSpot(rx_freq);
    // Notes and comments can change without changing the nearest callsign.
    if ( force || currNearestSpot.callsign != lastNearestSpot.callsign
         || currNearestSpot.localId != lastNearestSpot.localId
         || currNearestSpot.freq != lastNearestSpot.freq
         || currNearestSpot.comment != lastNearestSpot.comment
         || currNearestSpot.localNote != lastNearestSpot.localNote
         || currNearestSpot.localNoteTarget != lastNearestSpot.localNoteTarget )
    {
        emit nearestSpotFound(currNearestSpot);
        lastNearestSpot = currNearestSpot;
    }
}

void BandmapWidget::updateTunedSpot()
{
    FCT_IDENTIFICATION;

    BandmapSpotItem *newTunedSpot = nullptr;
    if ( isActive && currentBand.contains(rx_freq) )
    {
        const qint64 rxHz = MHz2Hz(rx_freq);
        // Include keys that round into the range when converted from MHz to whole Hz.
        qint64 nearestOffsetHz = Rig::instance()->getTuningToleranceHz() + 1;
        const QMap<double, BandmapSpotItem *> &items = spotItems;
        QMap<double, BandmapSpotItem *>::const_iterator item = items.lowerBound(Hz2MHz(rxHz - nearestOffsetHz));
        for ( ; item != items.cend(); ++item )
        {
            const qint64 offsetHz = MHz2Hz(item.key()) - rxHz;
            if ( offsetHz >= nearestOffsetHz )
                break;
            if ( -offsetHz >= nearestOffsetHz )
                continue;

            // A pending redraw may still display the previous spot at this frequency.
            const QMap<double, DxSpot>::const_iterator spot = spots.constFind(item.key());
            if ( spot != spots.cend() && spot->localId == item.value()->id && !spot->callsign.isEmpty() )
            {
                newTunedSpot = item.value();
                nearestOffsetHz = qAbs(offsetHz);
            }
        }
    }
    if ( newTunedSpot == tunedSpot )
        return;

    if ( tunedSpot )
        tunedSpot->setTuned(false);
    tunedSpot = newTunedSpot;
    if ( tunedSpot )
        tunedSpot->setTuned(true);
}

QMap<double, DxSpot>::iterator BandmapWidget::findSpotById(quint64 id)
{
    FCT_IDENTIFICATION;

    if ( id == 0 )
        return spots.end();

    return std::find_if(spots.begin(), spots.end(), [id](const DxSpot &spot)
    {
        return spot.localId == id;
    });
}

void BandmapWidget::editNearestSpotNote()
{
    FCT_IDENTIFICATION;

    const DxSpot spot = nearestSpot(rx_freq);
    if ( spot.localId != 0 )
        editSpotNote(spot.localId);
}

void BandmapWidget::editSpotNote(quint64 id)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << id;

    const auto spot = findSpotById(id);
    if ( spot == spots.end() )
        return;

    for ( BandmapSpotNoteDialog *editor : findChildren<BandmapSpotNoteDialog *>(QString(), Qt::FindDirectChildrenOnly) )
    {
        if ( editor->spotId == id )
        {
            editor->show();
            editor->raise();
            editor->activateWindow();
            editor->focusNoteEnd();
            return;
        }
    }

    BandmapSpotNoteDialog *editor = new BandmapSpotNoteDialog(spot.value(), this);
    connect(editor, &BandmapSpotNoteDialog::saveRequested, this,
            [this, editor, id](const QString &note, SpotNoteTarget target, bool rememberTarget)
    {
        if ( setSpotNote(id, note, target) )
        {
            if ( rememberTarget && !LogParam::setBandmapNoteTarget(target) )
                QMessageBox::warning(editor, tr("Spot Note"),
                                     tr("The note was saved, but the default for new notes could not be saved."));
            editor->accept();
        }
        else
            editor->showUnavailableSpot();
    });
    const BandmapSpotItem *item = spotItems.value(spot.key(), nullptr);
    const QPoint anchor = item ? ui->graphicsView->viewport()->mapToGlobal(ui->graphicsView->mapFromScene(item->sceneBoundingRect().bottomRight()))
                               : QCursor::pos();
    editor->showAt(anchor);
}

bool BandmapWidget::setSpotNote(quint64 id, const QString &note, SpotNoteTarget target)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << id << static_cast<int>(target);

    const auto spot = findSpotById(id);
    if ( spot == spots.end() )
        return false;

    const QString localNote = note.trimmed().isEmpty() ? QString() : note;
    if ( localNote.isEmpty() )
        target = SpotNoteTarget::LOCAL_ONLY;
    if ( spot.value().localNote == localNote && spot.value().localNoteTarget == target )
        return true;

    spot.value().localNote = localNote;
    spot.value().localNoteTarget = target;

    // Reuse the main bandmap's notification path to refresh all views of the shared spots.
    if ( vfoWidget )
        vfoWidget->updateStations();
    else
        updateStations();
    return true;
}

void BandmapWidget::setCurrentBand(const QString &bandName)
{
    FCT_IDENTIFICATION;

    const Band &newBand = BandPlan::bandName2Band(bandName);
    if ( newBand.name.isEmpty()
         || newBand == currentBand
         || isAlreadyOpened(newBand) )
        return;

    setBand(newBand);
    update();
}

void BandmapWidget::setBand(const Band &newBand, bool savePrevBandZoom)
{
    FCT_IDENTIFICATION;

    if ( savePrevBandZoom ) saveState();

    scrollAnimation->stop();
    currentBand = newBand;
    zoom = getSavedZoom(newBand);
    zoomFreq = getSavedScrollFreq(newBand);
    zoomWidgetYOffset = WIDGET_CENTER;
    ui->zoomSlider->blockSignals(true);
    ui->zoomSlider->setSliderPosition(zoom);
    ui->zoomSlider->blockSignals(false);

    QWidget *dock = parentWidget();
    if ( dock )
        dock->setWindowTitle(tr("Bandmap") + " " + newBand.name);
}

void BandmapWidget::saveCurrentZoom()
{
    FCT_IDENTIFICATION;

    LogParam::setBandmapZoom(objectName(), currentBand.name, zoom);
}

BandmapWidget::BandmapZoom BandmapWidget::getSavedZoom(const Band &band)
{
    FCT_IDENTIFICATION;

    // if a zoom is not set, try to get it from the main Bandmap widget
    const QVariant &zoomVariantMain = LogParam::getBandmapZoom(MAIN_WIDGET_OBJECT_NAME, band.name, ZOOM_10KHZ);
    QVariant zoomVariant = LogParam::getBandmapZoom(objectName(), band.name, zoomVariantMain);
    return zoomVariant.value<BandmapWidget::BandmapZoom>();
}

void BandmapWidget::saveCurrentScrollFreq()
{
    FCT_IDENTIFICATION;

    LogParam::setBandmapScrollFreq(objectName(), currentBand.name, visibleCentreFreq());
}

double BandmapWidget::getSavedScrollFreq(const Band &band)
{
    FCT_IDENTIFICATION;

    return LogParam::getBandmapScrollFreq(objectName(), band.name);
}

double BandmapWidget::visibleCentreFreq() const
{
    FCT_IDENTIFICATION;

    QPoint point(0, WIDGET_CENTER);
    double ret = ScenePos2Freq(ui->graphicsView->mapToScene(point));
    qCDebug(runtime) << "Centre freq" << ret;
    return ret;
}

bool BandmapWidget::isAlreadyOpened(const Band &band) const
{
    FCT_IDENTIFICATION;

    for ( const BandmapWidget *widget : static_cast<const QList<BandmapWidget *>>(nonVfoWidgets))
    {
        if ( widget && widget->isVisible() && widget->getBand() == band )
            return true;
    }
    return false;
}

void BandmapWidget::saveState()
{
    FCT_IDENTIFICATION;

    saveCurrentZoom();
    saveCurrentScrollFreq();
}

void BandmapWidget::spotAgingChanged(int)
{
    FCT_IDENTIFICATION;

    LogParam::setBandmapAging(objectName(), ui->clearSpotOlderSpin->value());
}

void BandmapWidget::clearSpots()
{
    FCT_IDENTIFICATION;

    spots.clear();
    updateStations();
}

void BandmapWidget::setZoom(int zoomParam)
{
    FCT_IDENTIFICATION;

    zoomWidgetYOffset = WIDGET_CENTER;
    zoomFreq = keepRXCenter ? rx_freq : visibleCentreFreq();

    zoom = static_cast<BandmapZoom>(static_cast<int>(zoomParam));
    update();
}

void BandmapWidget::updateSpotsStatusWhenQSOAdded(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    // only master Widget modifies spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    qint32 dxcc = record.value("dxcc").toInt();
    const QString &band = record.value("band").toString();
    const QString &dxccModeGroup = BandPlan::modeToDXCCModeGroup(record.value("mode").toString());
    const QString &callsign = record.value("callsign").toString();
    const bool satellite = Data::instance()->isSatelliteDxccContext();

    for ( auto it = spots.begin(); it != spots.end(); ++it )
    {
        DxSpot &spot =  it.value();
        if ( spot.dxcc.dxcc == dxcc )
        {
            const QString &spotDxccModeGroup =
                spot.modeGroupString == BandPlan::MODE_GROUP_STRING_FTx
                ? BandPlan::MODE_GROUP_STRING_DIGITAL
                : spot.modeGroupString;

            spot.status = Data::instance()->currentDxccNewStatusWhenQSOAdded(
                              spot.status,
                              spot.dxccStatusSatellite,
                              spot.dxcc.dxcc,
                              spot.band,
                              spotDxccModeGroup,
                              dxcc,
                              band,
                              dxccModeGroup,
                              record.value("prop_mode").toString());
            spot.dxccStatusSatellite = satellite;
        }
        if ( spot.callsign == callsign )
            spot.dupeCount = Data::dupeNewCountWhenQSOAdded(spot.dupeCount,
                                                            spot.band,
                                                            spot.modeGroupString,
                                                            band,
                                                            dxccModeGroup);
    }
    updateStations();
    if ( callsign == lastNearestSpot.callsign )
        updateNearestSpot(true);
}

void BandmapWidget::updateSpotsStatusWhenQSOUpdated(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    // at this point, we don't know if callsign has been changed or other field.
    // TODO: DXCC status
    // TODO: Dupe status update

    // for ( auto it = spots.begin(); it != spots.end(); ++it )
    // {
    //     DxSpot &spot =  it.value();
    //     spot.dupeCount = Data::countDupe(spot.callsign, spot.band, spot.modeGroupString);
    // }
}

void BandmapWidget::updateSpotsDupeWhenQSODeleted(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    // only master Widget updates spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    // Pay attention: this method is called before the QSO is deleted from contacts
    const QString &callsign = record.value("callsign").toString();
    const QString &band = record.value("band").toString();
    const QString &dxccModeGroup = BandPlan::modeToDXCCModeGroup(record.value("mode").toString());

    for ( auto it = spots.begin(); it != spots.end(); ++it )
    {
        DxSpot &spot =  it.value();

        if ( spot.dupeCount && spot.callsign == callsign )
            spot.dupeCount = Data::dupeNewCountWhenQSODelected(spot.dupeCount,
                                                               spot.band,
                                                               spot.modeGroupString,
                                                               band,
                                                               dxccModeGroup);
    }
    // do not call updateStation. it will be updated at the end of delete procedure
    // by updateSpotsDxccStatus;
}

void BandmapWidget::updateSpotsDxccStatus(const QSet<uint> &entities)
{
    FCT_IDENTIFICATION;

    // only master Widget updates spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    if ( entities.isEmpty() )
        return;

    for ( auto it = spots.begin(); it != spots.end(); ++it )
    {
        DxSpot &spot =  it.value();

        if ( !entities.contains(spot.dxcc.dxcc) )
            continue;

        spot.status = Data::instance()->currentDxccStatus(spot.dxcc.dxcc,
                                                          spot.band,
                                                          spot.modeGroupString);
        spot.dxccStatusSatellite = Data::instance()->isSatelliteDxccContext();
    }
    updateStations();
    updateNearestSpot(true);
}

void BandmapWidget::recalculateDxccStatus()
{
    FCT_IDENTIFICATION;

    // only master Widget updates spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    for ( auto it = spots.begin(); it != spots.end(); ++it )
    {
        DxSpot &spot = it.value();
        spot.status = Data::instance()->currentDxccStatus(spot.dxcc.dxcc,
                                                          spot.band,
                                                          spot.modeGroupString);
        spot.dxccStatusSatellite = Data::instance()->isSatelliteDxccContext();
    }
    updateStations();
    updateNearestSpot(true);
}

void BandmapWidget::resetDupe()
{
    FCT_IDENTIFICATION;

    // only master Widget updates spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    for ( auto it = spots.begin(); it != spots.end(); ++it )
        it.value().dupeCount = 0;

    updateStations();
}

void BandmapWidget::recalculateDupe()
{
    FCT_IDENTIFICATION;

    // only master Widget updates spots
    if ( isNonVfo )
    {
        qCDebug(runtime) << "NonVFO widget - skipping";
        return;
    }

    for ( auto it = spots.begin(); it != spots.end(); ++it )
    {
        DxSpot &spot = it.value();
        spot.dupeCount = Data::countDupe(spot.callsign,
                                         spot.band,
                                         spot.modeGroupString);
    }
    updateStations();
}

void BandmapWidget::restoreZoomAnchor()
{
    FCT_IDENTIFICATION;

    if ( zoomFreq > 0.0 )
    {
        scrollAnimation->stop();
        int newScrollValue = qBound(ui->graphicsView->verticalScrollBar()->minimum(),
                                    qRound(Freq2ScenePos(zoomFreq).y() - zoomWidgetYOffset),
                                    ui->graphicsView->verticalScrollBar()->maximum());
        ui->graphicsView->verticalScrollBar()->setValue(newScrollValue);
        zoomFreq = 0.0;
    }
}

void BandmapWidget::clickNewBandmapWindow()
{
    FCT_IDENTIFICATION;

    const QString widgetID = QString("bandmap%1").arg(QDateTime::currentMSecsSinceEpoch());
    saveCurrentZoom();
    emit requestNewNonVfoBandmapWindow(widgetID, currentBand.name);
}

void BandmapWidget::spotClicked(const QString &call,
                                double freq,
                                BandPlan::BandPlanMode mode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << call << freq << mode;
    qCDebug(runtime) << "Last Tuned DX" << lastTunedDX.callsign << lastTunedDX.freq;

    /* Do not emit the Spot two times - double click*/
    if ( lastTunedDX.callsign == call
         && MHz2Hz(lastTunedDX.freq) == MHz2Hz(freq) )
        return;

    emit tuneDx(spots.value(freq));

    lastTunedDX.callsign = call;
    lastTunedDX.freq = freq;

    // allow to re-click the spot.
    // I don't want to use double click here because users expect to single-clicking on the map and double click
    // can emit tuneDX two times what causes an issue in Callbooks section and other parts of QLog.
    // However, to be able to click on the callsign again, it needs to be disabled for a short while.
    // That's why there is a delay.
    QTimer::singleShot(3000, this, [this]() {
        lastTunedDX.callsign.clear();
        lastTunedDX.freq = 0.0;
    });

}

void BandmapWidget::showContextMenu(const QPoint &point)
{
    FCT_IDENTIFICATION;

    QGraphicsItem *item = ui->graphicsView->itemAt(point);
    BandmapSpotItem *spotItem = nullptr;
    for ( QGraphicsItem *parent = item; parent && !spotItem; parent = parent->parentItem() )
        spotItem = dynamic_cast<BandmapSpotItem *>(parent);
    if ( item && !spotItem )
        return;

    QMenu contextMenu(this);
    QAction *focusNotesAction = new QAction(tr("Focus on Notes"), &contextMenu);
    focusNotesAction->setCheckable(true);
    focusNotesAction->setChecked(focusNotesEnabled);
    focusNotesAction->setToolTip(tr("Dim spots without notes. All spots remain visible."));
    connect(focusNotesAction, &QAction::triggered, this, &BandmapWidget::focusNotesActionChecked);

    if ( spotItem )
    {
        const quint64 id = spotItem->id;
        const auto spot = findSpotById(id);
        if ( spot == spots.end() )
            return;

        QAction *editNote = contextMenu.addAction(spot.value().localNote.isEmpty()
                                                ? tr("Add note") : tr("Edit note"));
        connect(editNote, &QAction::triggered, this, [this, id]() { editSpotNote(id); });
        if ( !spot.value().localNote.isEmpty() )
        {
            QAction *removeNote = contextMenu.addAction(tr("Remove note"));
            connect(removeNote, &QAction::triggered, this, [this, id]() { setSpotNote(id, QString()); });
        }
        contextMenu.addSeparator();
        contextMenu.addAction(focusNotesAction);
        contextMenu.exec(ui->graphicsView->viewport()->mapToGlobal(point));
        return;
    }

    QMenu bandsMenu(tr("Show Band"), &contextMenu);

    for ( const Band &enabledBand : BandPlan::bandsList(false, true))
    {
        QAction* action = new QAction(enabledBand.name);
        connect(action, &QAction::triggered, this, [this, enabledBand]()
        {
            setBand(enabledBand);
            update();
        });
        if ( enabledBand == currentBand )
        {
            action->setCheckable(true);
            action->setChecked(true);
        }
        bandsMenu.addAction(action);
    }

    QAction* centerRXAction = new QAction(tr("Center RX"), &contextMenu);
    centerRXAction->setCheckable(true);
    centerRXAction->setChecked(keepRXCenter);
    connect(centerRXAction, &QAction::triggered, this, &BandmapWidget::centerRXActionChecked);

    QAction* emergencyAction = new QAction(tr("Show Emergency Frequencies"), &contextMenu);
    emergencyAction->setCheckable(true);
    emergencyAction->setChecked(showEmergencyMarkers);
    connect(emergencyAction, &QAction::triggered, this, &BandmapWidget::emergencyMarkersActionChecked);

    QAction* ibpAction = new QAction(tr("Show IBP Frequencies"), &contextMenu);
    ibpAction->setCheckable(true);
    ibpAction->setChecked(showIBPMarkers);
    connect(ibpAction, &QAction::triggered, this, &BandmapWidget::ibpMarkersActionChecked);

    QMenu guideMenu(tr("Show Guide"), &contextMenu);

    QAction* guideOffAction = new QAction(tr("Off"), &guideMenu);
    guideOffAction->setCheckable(true);
    guideOffAction->setChecked(!BandmapGuide::isEnabled());
    connect(guideOffAction, &QAction::triggered, this, []()
    {
        BandmapGuide::setEnabled(false);
        refreshAllBandmaps();
    });
    guideMenu.addAction(guideOffAction);

    const QList<BandmapGuide::Profile> guides = BandmapGuide::profiles();
    QString currentGuideId = BandmapGuide::currentProfileId();
    if ( currentGuideId.isEmpty() && !guides.isEmpty() )
        currentGuideId = guides.first().id;

    if ( guides.isEmpty() )
    {
        QAction* noGuideAction = new QAction(tr("No Guide"), &guideMenu);
        noGuideAction->setEnabled(false);
        guideMenu.addAction(noGuideAction);
    }
    else
    {
        guideMenu.addSeparator();
        for ( const BandmapGuide::Profile &guide : guides )
        {
            QAction* action = new QAction(guide.name, &guideMenu);
            action->setCheckable(true);
            action->setChecked(BandmapGuide::isEnabled() && guide.id == currentGuideId);
            connect(action, &QAction::triggered, this, [guide]()
            {
                BandmapGuide::setCurrentProfileId(guide.id);
                BandmapGuide::setEnabled(true);
                refreshAllBandmaps();
            });
            guideMenu.addAction(action);
        }
    }

    QAction* editGuideAction = new QAction(tr("Edit Guide"), &contextMenu);
    connect(editGuideAction, &QAction::triggered, this, &BandmapWidget::editGuide);

    contextMenu.addMenu(&bandsMenu);
    contextMenu.addAction(centerRXAction);
    contextMenu.addAction(focusNotesAction);
    contextMenu.addAction(emergencyAction);
    contextMenu.addAction(ibpAction);
    contextMenu.addSeparator();
    contextMenu.addMenu(&guideMenu);
    contextMenu.addAction(editGuideAction);

    contextMenu.exec(ui->graphicsView->mapToGlobal(point));
}

void BandmapWidget::updateTunedFrequency(VFOID vfoid, double vfoFreq, double ritFreq, double xitFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << vfoid << vfoFreq << ritFreq << xitFreq;

    // Bandmap tracks the RX frequency only
    if ( vfoid == VFO2 )
        return;

    // Opening another map uses the profile offsets unless the latest tuning came from CAT.
    if ( !isNonVfo )
        lastTunedFrequencies = {vfoFreq, 0.0, 0.0};
    applyTunedFrequencies(ritFreq, xitFreq);
}

void BandmapWidget::updateRigFrequency(VFOID vfoid, double vfoFreq, double ritFreq, double xitFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << vfoid << vfoFreq << ritFreq << xitFreq;

    if ( vfoid == VFO2 )
        return;

    if ( !isNonVfo )
        lastTunedFrequencies = {vfoFreq, ritFreq, xitFreq};
    applyTunedFrequencies(ritFreq, xitFreq);
}

void BandmapWidget::applyTunedFrequencies(double ritFreq, double xitFreq)
{
    FCT_IDENTIFICATION;

    isActive = currentBand.contains(ritFreq);

    if ( isNonVfo )
    {
        if ( isActive )
        {
            rx_freq = ritFreq;
            tx_freq = xitFreq;
            // bandmap is showing the tuned frequency, so show the marker
            drawMarkers(rx_freq);
        }
        else
        {
            rx_freq = (rx_freq == 0.0) ? getSavedScrollFreq(currentBand) : rx_freq;
            tx_freq = (tx_freq == 0.0) ? getSavedScrollFreq(currentBand) : tx_freq;
        }
    }
    else
    {
        if ( !isActive )
        {
            /* Operator switched a band */
            const Band& newBand = BandPlan::freq2Band(ritFreq);
            if ( !newBand.name.isEmpty() && !isAlreadyOpened(newBand) )
            {
                rx_freq = ritFreq;
                tx_freq = xitFreq;
                isActive = true;
                setBand(newBand);
                /**********************/
                /* Redraw all bandmap */
                /**********************/
                update();
            }
            else
            {
                rx_freq = (rx_freq == 0.0) ? getSavedScrollFreq(currentBand) : rx_freq;
                tx_freq = (tx_freq == 0.0) ? getSavedScrollFreq(currentBand) : tx_freq;
            }
        }
        else
        {
            rx_freq = ritFreq;
            tx_freq = xitFreq;
            drawMarkers(rx_freq);
        }
    }

    updateNearestSpot();

    if ( !isActive )
    {
        clearFreqMark(&txMark);
        clearFreqMark(&rxMark);
    }
}

void BandmapWidget::drawEmergencyMarkers(double step)
{
    FCT_IDENTIFICATION;

    if ( !showEmergencyMarkers )
        return;

    const EmergencyFreqEntry *entry = EmergencyFrequency::inBand(currentBand.start,
                                                                 currentBand.end);

    if ( !entry ) return;

    const FrequencyMarkerStyle style =
    {
        tr("SOS"),
        QColor(220, 40, 40),
        QColor(185, 28, 28),
        QColor(220, 30, 30),
        EmergencyFrequency::TOLERANCE_MHZ
    };

    const QString mode = (entry->mode == QLatin1String("LSB")
                          || entry->mode == QLatin1String("USB"))
                         ? QStringLiteral("SSB")
                         : entry->mode;
    const QString submode = (mode == QLatin1String("SSB")) ? entry->mode : QString();
    drawLabeledFrequencyMarker(entry->frequency, step, style, mode, submode);
}

void BandmapWidget::drawIBPMarkers(double step)
{
    FCT_IDENTIFICATION;

    if ( !showIBPMarkers )
        return;

    const FrequencyMarkerStyle style =
    {
        tr("IBP"),
        QColor(80, 170, 255),
        QColor(30, 136, 229),
        QColor(80, 170, 255),
        0.001
    };

    for ( const IBPBeacon::Band &band : IBPBeacon::bands() )
    {
        if ( currentBand.contains(band.frequency) )
            drawLabeledFrequencyMarker(band.frequency,
                                       step,
                                       style,
                                       QStringLiteral("CW"));
    }
}

void BandmapWidget::markerClicked(double frequency, const QString &mode, const QString &submode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << frequency << mode << submode;

    Rig::instance()->setFrequency(MHz2Hz(frequency));
    Rig::instance()->setMode(mode, submode);
}

void BandmapWidget::drawMarkers(double frequency)
{
    FCT_IDENTIFICATION;

    double step;
    int digits;

    determineStepDigits(step, digits);

    /************************/
    /* Draw TX and RX Marks */
    /************************/
    drawTXRXMarks(step);
    scrollToFreq(frequency);
}
void BandmapWidget::updateMode(VFOID, const QString &, const QString &mode,
                               const QString &subMode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << mode << subMode;

    const QString &newMode = BandPlan::modeToModeGroup(mode);

    if ( currBandMode != newMode )
    {
        currBandMode = newMode;
        update();
    }
}

BandmapWidget::~BandmapWidget()
{
    FCT_IDENTIFICATION;

    if ( update_timer )
    {
        update_timer->stop();
        update_timer->deleteLater();
    }

    nonVfoWidgets.removeAll(this);

    delete ui;
}

void BandmapWidget::resizeEvent(QResizeEvent *event)
{
    FCT_IDENTIFICATION;

    QWidget::resizeEvent(event);

    scrollToFreq(rx_freq);
}

bool BandmapWidget::eventFilter(QObject *, QEvent *event)
{
    FCT_IDENTIFICATION;

    if ( event->type() == QEvent::MouseButtonPress
         && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton )
        scrollAnimation->stop();

    if ( event->type() != QEvent::Wheel )
        return false;
    QWheelEvent *wheelEvent = static_cast<QWheelEvent *>(event);
    if ( wheelEvent->modifiers() != Qt::ControlModifier )
        return false;

    event->accept();
    const int delta = wheelEvent->angleDelta().y();
    if ( delta == 0 )
        return true;
    const int currentZoom = ui->zoomSlider->value();
    const int nextZoom = qBound(ui->zoomSlider->minimum(),
                                currentZoom + (delta > 0 ? 1 : -1) * ui->zoomSlider->singleStep(),
                                ui->zoomSlider->maximum());
    if ( nextZoom == currentZoom )
        return true;

    ui->zoomSlider->setValue(nextZoom);
    return true;
}

void BandmapWidget::scrollToFreq(double freq)
{
    FCT_IDENTIFICATION;

    qreal freqScenePos = Freq2ScenePos(freq).y();

    scrollAnimation->stop();
    scrollAnimation->setStartValue(ui->graphicsView->verticalScrollBar()->value());

    if ( keepRXCenter )
    {
        /* If RX freq should be center then center it */
        scrollAnimation->setEndValue(freqScenePos - (WIDGET_CENTER));
    }
    else
    {
        /* If RX freq is out-of-scene then keep the RX mark visible - this is not centering !!! */
        int sceneSize = ui->graphicsView->viewport()->height();
        int sliderSceneMin = ui->graphicsView->verticalScrollBar()->value();
        int sliderSceneMax = ui->graphicsView->verticalScrollBar()->value() + sceneSize;

        if ( freqScenePos < sliderSceneMin )
        {
            scrollAnimation->setEndValue(sliderSceneMin - (sliderSceneMin - freqScenePos) - 40);
        }
        else if ( freqScenePos > sliderSceneMax - 20 ) //asymetric becuase possible slider below
        {
            scrollAnimation->setEndValue(sliderSceneMin + (freqScenePos - sliderSceneMax) + 60);
        }
        else
        {
            scrollAnimation->setEndValue(ui->graphicsView->verticalScrollBar()->value());
        }
    }
    scrollAnimation->start();
}

QPointF BandmapWidget::Freq2ScenePos(const double freq) const
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << freq;

    if ( !currentBand.contains(freq) )
    {
        return QPointF();
    }

    double step;
    int digits;

    determineStepDigits(step, digits);

    QPointF ret(0, ((freq - currentBand.start) / step) * PIXELSPERSTEP);

    qCDebug(runtime) << ret;

    return ret;
}

double BandmapWidget::ScenePos2Freq(const QPointF &point) const
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << point;

    double step;
    int digits;

    determineStepDigits(step, digits);

    double ret = currentBand.start + (point.y() / PIXELSPERSTEP) * step;

    if ( ret > currentBand.end )
    {
        ret = currentBand.end;
    }

    if ( ret < currentBand.start )
    {
        ret = currentBand.start;
    }

    qCDebug(runtime) << ret;

    return ret;
}

void BandmapWidget::centerRXActionChecked(bool state)
{
    FCT_IDENTIFICATION;

    keepRXCenter = state;
    zoomFreq = 0.0;
    LogParam::setBandmapCenterRX(objectName(), keepRXCenter);

    if ( keepRXCenter )
        scrollToFreq(rx_freq);
}

void BandmapWidget::focusNotesActionChecked(bool state)
{
    FCT_IDENTIFICATION;

    focusNotesEnabled = state;
    LogParam::setBandmapFocusNotes(objectName(), focusNotesEnabled);
    updateStations();
}

void BandmapWidget::emergencyMarkersActionChecked(bool state)
{
    FCT_IDENTIFICATION;

    showEmergencyMarkers = state;
    LogParam::setBandmapShowEmergency(objectName(), showEmergencyMarkers);
    update();
}

void BandmapWidget::ibpMarkersActionChecked(bool state)
{
    FCT_IDENTIFICATION;

    showIBPMarkers = state;
    LogParam::setBandmapShowIBP(objectName(), showIBPMarkers);
    update();
}

void BandmapWidget::editGuide()
{
    FCT_IDENTIFICATION;

    BandmapGuideDialog dialog(this);
    if ( dialog.exec() == QDialog::Accepted )
        refreshAllBandmaps();
}

void BandmapWidget::refreshAllBandmaps()
{
    FCT_IDENTIFICATION;

    if ( vfoWidget )
        vfoWidget->update();

    for ( BandmapWidget *widget : static_cast<const QList<BandmapWidget *>>(nonVfoWidgets) )
        if ( widget )
            widget->update();
}


QPoint BandmapView::mousePosition(const QMouseEvent *event)
{
    FCT_IDENTIFICATION;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position().toPoint();
#else
    return event->pos();
#endif
}

void BandmapView::mousePressEvent(QMouseEvent *event)
{
    FCT_IDENTIFICATION;

    clickPending = event->button() == Qt::LeftButton;
    if ( clickPending )
    {
        pressPosition = mousePosition(event);
        pressedTargetKey = clickTargetKey(itemAt(pressPosition));
    }
    QGraphicsView::mousePressEvent(event);
}

void BandmapView::mouseMoveEvent(QMouseEvent *event)
{
    FCT_IDENTIFICATION;

    if ( clickPending )
    {
        if ( (mousePosition(event) - pressPosition).manhattanLength() < qMax(1, QApplication::startDragDistance()) )
        {
            event->accept();
            return;
        }
        clickPending = false;
    }
    QGraphicsView::mouseMoveEvent(event);
}

void BandmapView::mouseReleaseEvent(QMouseEvent *event)
{
    FCT_IDENTIFICATION;

    const QPoint position = mousePosition(event);
    const bool clicked = clickPending && event->button() == Qt::LeftButton
                         && (position - pressPosition).manhattanLength() < qMax(1, QApplication::startDragDistance());
    clickPending = false;
    QGraphicsView::mouseReleaseEvent(event);
    if ( !clicked )
        return;

    // A refresh may replace or move scene items between press and release.
    QGraphicsItem *item = itemAt(position);
    if ( clickTargetKey(item) != pressedTargetKey )
        return;
    if ( item && item->data(NoteIdRole).isValid() )
    {
        emit noteClicked(item->data(NoteIdRole).toULongLong());
    }
    else if ( item && item->data(MarkerFrequencyRole).isValid() )
    {
        emit markerClicked(item->data(MarkerFrequencyRole).toDouble(),
                           item->data(MarkerModeRole).toString(),
                           item->data(MarkerSubmodeRole).toString());
    }
    else
    {
        QGraphicsTextItem *spot = dynamic_cast<QGraphicsTextItem *>(item);
        if ( spot && spot->property("freq").isValid() )
            emit spotClicked(spot->toPlainText().split(" ").first(),
                             spot->property("freq").toDouble(),
                             static_cast<BandPlan::BandPlanMode>(spot->property("bandmode").toInt()));
    }
}

QVariant BandmapView::clickTargetKey(const QGraphicsItem *item) const
{
    FCT_IDENTIFICATION;

    if ( !item )
        return QVariant();
    const QVariant noteId = item->data(NoteIdRole);
    if ( noteId.isValid() )
        return QVariantList{noteId};
    const QVariant markerFrequency = item->data(MarkerFrequencyRole);
    if ( markerFrequency.isValid() )
        return markerFrequency;

    const QGraphicsTextItem *spot = dynamic_cast<const QGraphicsTextItem *>(item);
    if ( spot && spot->property("freq").isValid() )
        return QVariantList{spot->toPlainText().split(" ").first(), spot->property("freq")};
    return QVariant();
}

void BandmapView::mouseDoubleClickEvent(QMouseEvent *event)
{
    FCT_IDENTIFICATION;

    clickPending = false;
    event->accept();
}

bool BandmapView::viewportEvent(QEvent *event)
{
    FCT_IDENTIFICATION;

    if ( event->type() == QEvent::UngrabMouse )
        clickPending = false;
    return QGraphicsView::viewportEvent(event);
}

#undef WIDGET_CENTER
