#include <QJsonArray>
#include <QVector>
#include <algorithm>
#include "HeardMeRuntimeProvider.h"
#include "OnlineMapWidget.h"
#include "data/Data.h"
#include "data/Gridsquare.h"
#include "mcpbridge/RuntimeContext.h"
#include "mcpbridge/RuntimeProvider.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.ui.heardmeruntimeprovider");

static constexpr int MAX_SNAPSHOT_REPORTS = 100;

static bool validateHeardMeOptions(const QJsonObject &options)
{
    FCT_IDENTIFICATION;

    if ( options.isEmpty() )
        return false;

    for ( QJsonObject::const_iterator option = options.constBegin(); option != options.constEnd(); ++option )
    {
        const QJsonValue value = option.value();
        if ( option.key() == "band" && !value.toString().trimmed().isEmpty() )
            continue;
        if ( option.key() == "limit" )
        {
            const int limit = value.toInt();
            if ( limit >= 1 && limit <= MAX_SNAPSHOT_REPORTS && value.toDouble() == limit )
                continue;
        }
        return false;
    }
    return true;
}

static QString displayGroupName(HeardMeSpot::DisplayGroup group)
{
    FCT_IDENTIFICATION;

    switch ( group )
    {
    case HeardMeSpot::DisplayGroup::CW: return QStringLiteral("CW");
    case HeardMeSpot::DisplayGroup::RTTY: return QStringLiteral("RTTY");
    case HeardMeSpot::DisplayGroup::PskReporter: return QStringLiteral("PSK");
    }
    return QString();
}

static void addReceptionPath(QJsonObject &entry, const QString &locator, const MapCoordinate &receiver)
{
    FCT_IDENTIFICATION;

    const Gridsquare transmitter = Gridsquare::mapDisplayGrid(locator);
    double distanceKm;
    if ( !transmitter.distanceTo(receiver.latitude, receiver.longitude, distanceKm) )
        return;

    entry.insert("transmitter_locator", transmitter.getGrid());
    entry.insert("distance_km", distanceKm);

    double azimuth;
    if ( distanceKm > 0.0 && transmitter.bearingTo(receiver.latitude, receiver.longitude, azimuth) )
        entry.insert("azimuth_deg", azimuth);
}

RuntimeProvider *createHeardMeRuntimeProvider(OnlineMapWidget *owner)
{
    FCT_IDENTIFICATION;

    const RuntimeProvider::OptionsGetter snapshot = [owner](const QJsonObject &options) -> QJsonValue
    {
        const OnlineMapWidget &map = *owner;
        const QDateTime capturedAt = QDateTime::currentDateTimeUtc();
        const qint64 now = map.heardMeClock.elapsed();
        const QString band = options.value("band").toString().trimmed();
        const int limit = options.value("limit").toInt(MAX_SNAPSHOT_REPORTS);
        QVector<const OnlineMapWidget::HeardMeReport *> reports;
        reports.reserve(map.heardMeReports.size());
        for ( const OnlineMapWidget::HeardMeReport &report : map.heardMeReports )
        {
            if ( report.expiresAt() > now
                 && (band.isEmpty() || report.band.compare(band, Qt::CaseInsensitive) == 0) )
                reports.append(&report);
        }
        const int count = qMin(static_cast<int>(reports.size()), limit);
        if ( reports.size() > 1 )
        {
            std::partial_sort(reports.begin(), reports.begin() + count, reports.end(),
                              [](const OnlineMapWidget::HeardMeReport *left,
                                 const OnlineMapWidget::HeardMeReport *right)
            {
                if ( left->receivedTick != right->receivedTick )
                    return left->receivedTick > right->receivedTick;
                return left->paintOrder < right->paintOrder;
            });
        }

        QJsonArray entries;
        for ( int i = 0; i < count; ++i )
        {
            const OnlineMapWidget::HeardMeReport &report = *reports.at(i);
            const HeardMeSpot &spot = report.spot;
            QJsonObject entry{{"receiver_callsign", spot.callsign}, {"receiver_locator", spot.locator},
                              {"frequency_mhz", spot.frequency}, {"band", report.band},
                              {"source", spot.displayGroup == HeardMeSpot::DisplayGroup::PskReporter
                                         ? QStringLiteral("psk_reporter") : QStringLiteral("rbn")},
                              {"display_group", displayGroupName(spot.displayGroup)},
                              {"received_at", report.receivedAt.toString(Qt::ISODateWithMs)}};
            if ( spot.hasSnr )
                entry.insert("snr_db", spot.report);
            if ( !spot.mode.isEmpty() )
                entry.insert("mode", spot.mode);
            if ( spot.receiverDxcc > 0 )
            {
                entry.insert("receiver_dxcc", spot.receiverDxcc);
                entry.insert("dxcc_status_at_receipt", Data::dxccStatusKey(spot.status));
                entry.insert("dxcc_status_satellite", report.dxccStatusSatellite);
                entry.insert("dxcc_status_own_dxcc", report.dxccStatusOwnDxcc != 0
                                                     ? QJsonValue(report.dxccStatusOwnDxcc) : QJsonValue());
            }
            if ( !spot.transmitterLocator.isEmpty() )
                addReceptionPath(entry, spot.transmitterLocator, report.coordinate);
            if ( spot.reportedAt.isValid() )
                entry.insert("reported_at", spot.reportedAt.toUTC().toString(Qt::ISODate));
            if ( spot.transmittedAt.isValid() )
                entry.insert("transmitted_at", spot.transmittedAt.toUTC().toString(Qt::ISODate));
            entries.append(entry);
        }

        return QJsonObject{{"captured_at", capturedAt.toString(Qt::ISODateWithMs)},
                           {"layer_enabled", map.isHeardMeLayerVisible()},
                           {"monitored_callsign", map.heardMeCallsign.isEmpty()
                                                  ? QJsonValue() : QJsonValue(map.heardMeCallsign)},
                           {"map_band", map.heardMeBand},
                           {"map_display_group", displayGroupName(map.heardMeGroup)},
                           {"reports", entries}, {"truncated", reports.size() > count}};
    };

    RuntimeProvider *provider = new RuntimeProvider(owner);
    provider->addObject("heard_me_snapshot",
                        QStringLiteral("Reception reports held by QLog's Online Map Heard Me layer. "
                                       "layer_enabled is the layer setting. monitored_callsign is the "
                                       "transmitting callsign QLog is monitoring, or null when none. "
                                       "map_band and map_display_group describe the map's current selection "
                                       "only. Reports cover all retained bands and display groups by default. QLog "
                                       "keeps the latest report per receiver, band and display group for "
                                       "%1 minutes for PSK Reporter and %2 minutes for RBN after receipt. "
                                       "Different PSK Reporter modes such as FT8 and FT4 can replace each other "
                                       "for the same receiver and band. New RBN reports are collected only for "
                                       "the selected CW or RTTY mode. QLog retains reports with a valid receiver "
                                       "locator. Use the heard_me selection on qlog.get_live_context to set "
                                       "a band and/or a limit. QLog filters the retained reports by band "
                                       "before taking up to %3 entries, most recently received first. "
                                       "truncated is true when the limit omitted matching reports. "
                                       "An empty list means QLog currently holds no matching reports.\n"
                                       "receiver_callsign is the receiving station or RBN node. "
                                       "receiver_locator is its reported or catalog Maidenhead locator. "
                                       "receiver_dxcc is its numeric ADIF entity code when known. "
                                       "Use catalog.query with catalog=dxcc to look up entity names and continents "
                                       "by the catalog's code field. "
                                       "dxcc_status_at_receipt is the receiver entity's logbook status "
                                       "when QLog processed the report, using the DXCC context, station profile "
                                       "and confirmation settings at that time. It is present when receiver_dxcc "
                                       "is known. Values are new_entity, new_band, new_mode, new_band_and_mode, "
                                       "new_slot (band and mode worked separately), "
                                       "worked, confirmed, or unknown. dxcc_status_satellite is true for "
                                       "satellite DXCC, where the status is for the entity across bands and modes. "
                                       "When false, worked and confirmed refer to the report's band and its "
                                       "DXCC mode group (CW for CW reports, DIGITAL for the other reports). "
                                       "dxcc_status_own_dxcc is the ADIF code used to restrict QSOs to the "
                                       "logging station's own DXCC entity, or null when there was no such restriction. "
                                       "transmitter_locator is the valid Maidenhead locator from a PSK Reporter report, "
                                       "when available. distance_km is the approximate short-path distance between "
                                       "the centres of the two locators. azimuth_deg is the initial short-path "
                                       "bearing from transmitter to receiver, clockwise from true north. "
                                       "Both require a transmitter locator. Azimuth is omitted when the centres coincide. "
                                       "frequency_mhz is the reported frequency in MHz. band is QLog's "
                                       "band for that frequency. source is psk_reporter or rbn. "
                                       "display_group is PSK, CW or RTTY. mode is the reported mode "
                                       "when available. snr_db is the receiving station's report in dB, "
                                       "included when available. "
                                       "captured_at is when QLog took the snapshot. received_at is when "
                                       "QLog accepted an entry. reported_at is the source report timestamp "
                                       "when present. transmitted_at is the estimated transmission start from "
                                       "PSK Reporter, when supplied. Use it with the band and mode to relate "
                                       "reception reports to a transmission. All timestamps are ISO 8601 UTC. A report is "
                                       "evidence of reception by that receiver. Use QSO tools for "
                                       "completed contacts.").arg(HeardMeSpot::PSK_RETENTION_MINUTES)
                                                             .arg(HeardMeSpot::RBN_RETENTION_MINUTES)
                                                             .arg(MAX_SNAPSHOT_REPORTS),
                        snapshot);
    return provider;
}

void registerHeardMeRuntimeProvider(RuntimeContext &context, OnlineMapWidget &map)
{
    FCT_IDENTIFICATION;

    if ( !context.addProvider(QStringLiteral("heard_me"),
                              QStringLiteral("Current PSK Reporter and RBN reception reports already held "
                                             "by QLog's Heard Me layer. Use for who heard the monitored "
                                             "callsign, on which bands, and for receiver DXCC status, signal "
                                             "reports and approximate distance or azimuth when available. "
                                             "Use the heard_me selection for a specific band or the latest few reports."),
                              map.getHeardMeRuntimeProvider(), validateHeardMeOptions) )
        qCWarning(runtime) << "Cannot register Heard Me runtime provider";
}
