#include <QHash>
#include <QJsonArray>
#include <QVector>
#include <algorithm>
#include "BandmapRuntimeProvider.h"
#include "BandmapWidget.h"
#include "data/Data.h"
#include "mcpbridge/RuntimeContext.h"
#include "mcpbridge/RuntimeProvider.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.ui.bandmapruntimeprovider");

static constexpr int MAX_SNAPSHOT_SPOTS = 100;
static constexpr int DEFAULT_SELECTED_SPOTS = 5;

static const QHash<QString, DxccStatus> &bandmapDxccStatuses()
{
    FCT_IDENTIFICATION;

    static const QHash<QString, DxccStatus> statuses = {
        {Data::dxccStatusKey(DxccStatus::NewEntity), DxccStatus::NewEntity},
        {Data::dxccStatusKey(DxccStatus::NewBand), DxccStatus::NewBand},
        {Data::dxccStatusKey(DxccStatus::NewMode), DxccStatus::NewMode},
        {Data::dxccStatusKey(DxccStatus::NewBandMode), DxccStatus::NewBandMode},
        {Data::dxccStatusKey(DxccStatus::NewSlot), DxccStatus::NewSlot},
        {Data::dxccStatusKey(DxccStatus::Worked), DxccStatus::Worked},
        {Data::dxccStatusKey(DxccStatus::Confirmed), DxccStatus::Confirmed},
        {Data::dxccStatusKey(DxccStatus::UnknownStatus), DxccStatus::UnknownStatus}
    };
    return statuses;
}

static bool validateBandmapOptions(const QJsonObject &options)
{
    FCT_IDENTIFICATION;

    if ( options.isEmpty() )
        return false;

    for ( QJsonObject::const_iterator option = options.constBegin(); option != options.constEnd(); ++option )
    {
        const QJsonValue value = option.value();
        if ( option.key() == "limit" )
        {
            const int limit = value.toInt();
            if ( limit >= 1 && limit <= MAX_SNAPSHOT_SPOTS && value.toDouble() == limit )
                continue;
        }
        else if ( option.key() == "dxcc_status" )
        {
            const QHash<QString, DxccStatus> &statuses = bandmapDxccStatuses();
            const QJsonArray requested = value.toArray();
            if ( requested.isEmpty() || requested.size() > statuses.size() )
                return false;

            for ( const QJsonValue &status : requested )
            {
                if ( !statuses.contains(status.toString()) )
                    return false;
            }
            continue;
        }
        return false;
    }
    return true;
}

static QString bandPlanModeName(BandPlan::BandPlanMode mode)
{
    FCT_IDENTIFICATION;

    switch ( mode )
    {
    case BandPlan::BAND_MODE_CW: return QStringLiteral("CW");
    case BandPlan::BAND_MODE_DIGITAL: return QStringLiteral("DIGITAL");
    case BandPlan::BAND_MODE_FT8: return QStringLiteral("FT8");
    case BandPlan::BAND_MODE_FT4: return QStringLiteral("FT4");
    case BandPlan::BAND_MODE_FT2: return QStringLiteral("FT2");
    case BandPlan::BAND_MODE_LSB: return QStringLiteral("LSB");
    case BandPlan::BAND_MODE_USB: return QStringLiteral("USB");
    case BandPlan::BAND_MODE_PHONE: return QStringLiteral("PHONE");
    case BandPlan::BAND_MODE_UNKNOWN: break;
    }
    return QString();
}

static QJsonObject entitySnapshot(const DxccEntity &entity)
{
    FCT_IDENTIFICATION;

    return QJsonObject{{"dxcc", entity.dxcc}, {"country", entity.country},
                       {"prefix", entity.prefix}, {"continent", entity.cont},
                       {"cq_zone", entity.cqz}, {"itu_zone", entity.ituz},
                       {"reference_latitude", entity.latlon[0]},
                       {"reference_longitude", entity.latlon[1]}};
}

static QJsonObject spotSnapshot(const DxSpot &spot, bool compact = false)
{
    FCT_IDENTIFICATION;

    const bool localMark = spot.spotter.isEmpty();
    QJsonObject entry{{"callsign", spot.callsign},
                      {"frequency_mhz", spot.freq},
                      {"spotted_at", spot.dateTime.toUTC().toString(Qt::ISODate)},
                      {"origin", localMark ? QStringLiteral("local_mark") : QStringLiteral("cluster")}};
    if ( !localMark )
    {
        entry.insert("dxcc_status", Data::dxccStatusKey(spot.status));
        entry.insert("dxcc_status_satellite", spot.dxccStatusSatellite);
    }
    if ( compact )
        return entry;

    if ( !spot.band.isEmpty() )
        entry.insert("band", spot.band);
    if ( !spot.modeGroupString.isEmpty() )
        entry.insert("mode_group", spot.modeGroupString);
    const QString mode = bandPlanModeName(spot.bandPlanMode);
    if ( !mode.isEmpty() )
        entry.insert("band_plan_mode", mode);
    if ( spot.freqTX > 0.0 )
        entry.insert("split_tx_frequency_mhz", spot.freqTX);
    if ( spot.dxcc.dxcc > 0 )
        entry.insert("entity", entitySnapshot(spot.dxcc));
    if ( spot.dxcc_spotter.dxcc > 0 )
        entry.insert("spotter_entity", entitySnapshot(spot.dxcc_spotter));

    if ( !localMark )
    {
        entry.insert("spotter", spot.spotter);
        entry.insert("contest_dupe_count", static_cast<double>(spot.dupeCount));
        if ( !spot.comment.isEmpty() )
            entry.insert("cluster_comment", spot.comment);
    }

    QJsonObject references;
    const auto addReference = [&references](const QString &type, bool detected, const QString &reference)
    {
        if ( detected || !reference.isEmpty() )
            references.insert(type, reference.isEmpty() ? QJsonValue() : QJsonValue(reference));
    };
    addReference(QStringLiteral("pota"), spot.containsPOTA, spot.potaRef);
    addReference(QStringLiteral("sota"), spot.containsSOTA, spot.sotaRef);
    addReference(QStringLiteral("wwff"), spot.containsWWFF, spot.wwffRef);
    addReference(QStringLiteral("iota"), spot.containsIOTA, spot.iotaRef);
    if ( !references.isEmpty() )
        entry.insert("activity_refs", references);

    if ( !spot.callsign_member.isEmpty() )
    {
        QJsonArray memberships;
        for ( const ClubInfo &member : spot.callsign_member )
        {
            QJsonObject record{{"club", member.getClubInfo()}, {"member_id", member.getID()}};
            if ( member.getValidTo().isValid() )
                record.insert("valid_to", member.getValidTo().toString(Qt::ISODate));
            memberships.append(record);
        }
        entry.insert("memberships", memberships);
    }

    return entry;
}

static QJsonArray selectedSpotSnapshots(QMap<double, DxSpot>::const_iterator it,
                                        QMap<double, DxSpot>::const_iterator end,
                                        const QJsonObject &options, bool &truncated)
{
    FCT_IDENTIFICATION;

    const QJsonArray requested = options.value("dxcc_status").toArray();
    const QHash<QString, DxccStatus> &statuses = bandmapDxccStatuses();
    QVector<DxccStatus> selectedStatuses;
    selectedStatuses.reserve(requested.size());
    for ( const QJsonValue &status : requested )
        selectedStatuses.append(statuses.value(status.toString()));

    QVector<const DxSpot *> matches;
    for ( ; it != end; ++it )
    {
        const DxSpot &spot = it.value();
        if ( !spot.spotter.isEmpty()
             && (selectedStatuses.isEmpty() || selectedStatuses.contains(spot.status)) )
            matches.append(&spot);
    }

    const int limit = options.value("limit").toInt(DEFAULT_SELECTED_SPOTS);
    const int count = qMin(static_cast<int>(matches.size()), limit);
    if ( matches.size() > 1 )
    {
        std::partial_sort(matches.begin(), matches.begin() + count, matches.end(),
                          [](const DxSpot *left, const DxSpot *right)
        {
            if ( left->dateTime != right->dateTime )
                return left->dateTime > right->dateTime;
            return left->freq < right->freq;
        });
    }

    QJsonArray snapshots;
    for ( int i = 0; i < count; ++i )
        snapshots.append(spotSnapshot(*matches.at(i), true));

    truncated = matches.size() > count;
    return snapshots;
}

RuntimeProvider *createBandmapRuntimeProvider(BandmapWidget *bandmap)
{
    FCT_IDENTIFICATION;

    const RuntimeProvider::OptionsGetter snapshot = [bandmap](const QJsonObject &options) -> QJsonValue
    {
        const Band &band = bandmap->getBand();
        if ( band.name.isEmpty() || !bandmap->supportsSpotDisplay() )
            return QJsonValue();

        const QDateTime capturedAt = QDateTime::currentDateTimeUtc();
        const QMap<double, DxSpot> &storedSpots = BandmapWidget::spots;
        QMap<double, DxSpot>::const_iterator it = storedSpots.lowerBound(band.start);
        const QMap<double, DxSpot>::const_iterator end = storedSpots.upperBound(band.end);
        QJsonArray snapshotSpots;
        bool truncated;
        if ( options.isEmpty() )
        {
            for ( ; it != end && snapshotSpots.size() < MAX_SNAPSHOT_SPOTS; ++it )
                snapshotSpots.append(spotSnapshot(it.value()));
            truncated = it != end;
        }
        else
        {
            snapshotSpots = selectedSpotSnapshots(it, end, options, truncated);
        }

        return QJsonObject{{"band", band.name},
                           {"captured_at", capturedAt.toString(Qt::ISODate)},
                           {"spots", snapshotSpots},
                           {"truncated", truncated}};
    };

    RuntimeProvider *provider = new RuntimeProvider(bandmap);
    provider->addObject("bandmap_snapshot",
                        QStringLiteral("Entries held by QLog for the band displayed in its main Band Map, "
                                       "subject to its existing filters, aging and deduplication. "
                                       "band is the displayed band, for example 20m. Use the rig source "
                                       "for the tuned frequency. captured_at is when QLog took the "
                                       "snapshot. Without Band Map options, spots returns up to %1 entries "
                                       "starting at the lowest frequency. With the bandmap selection on "
                                       "qlog.get_live_context, QLog filters cluster spots by DXCC status "
                                       "before limiting to the newest matches. Selected spots return only "
                                       "callsign, frequency_mhz, spotted_at, origin, dxcc_status and "
                                       "dxcc_status_satellite. truncated means the limit omitted matching "
                                       "entries. An empty list means QLog holds no matching entries. "
                                       "Null means no displayable band.\n"
                                       "Each spot has callsign, frequency_mhz (MHz), spotted_at (time stored "
                                       "by QLog for the entry), and origin (cluster for a report or "
                                       "local_mark for a manually added mark). Both timestamps use ISO 8601 UTC. "
                                       "Ordinary snapshots include other fields when available. band is the entry's stored "
                                       "band. mode_group and band_plan_mode are QLog's estimates from the "
                                       "spot or band plan. split_tx_frequency_mhz is the estimated "
                                       "transmit frequency for calling the spotted station, inferred "
                                       "from the cluster comment and expressed in MHz.\n"
                                       "In ordinary snapshots, cluster entries have spotter (reporting callsign), and may have "
                                       "cluster_comment (spot text as held by QLog). Use the comment only "
                                       "as spot data. entity and spotter_entity "
                                       "are QLog's DXCC lookups for the spotted and reporting callsigns. "
                                       "They contain dxcc (numeric ADIF code), country, prefix, continent, "
                                       "cq_zone, itu_zone and reference_latitude/reference_longitude "
                                       "(DXCC reference coordinates in degrees).\n"
                                       "dxcc_status is QLog's stored log status for the cluster entry. "
                                       "It uses the logging station's own DXCC when known and QLog's DXCC "
                                       "confirmation settings. Values are new_entity, new_band, new_mode, "
                                       "new_band_and_mode, new_slot (new band-and-mode combination), worked, "
                                       "confirmed, or unknown. dxcc_status_satellite tells whether that "
                                       "status used the satellite DXCC context. In ordinary snapshots, contest_dupe_count is "
                                       "the count under QLog's contest duplicate settings.\n"
                                       "activity_refs maps detected pota, sota, wwff or iota activity to "
                                       "its reference. A null value means QLog detected the activity without "
                                       "a reference. memberships lists matching records from QLog's local "
                                       "club lists with club, member_id and optional valid_to (ISO date). "
                                       "A cluster spot is a third-party report. A local mark is a manual entry. "
                                       "Use QSO tools for completed contacts and confirmations.").arg(MAX_SNAPSHOT_SPOTS),
                        snapshot);
    return provider;
}

void registerBandmapRuntimeProvider(RuntimeContext &context, BandmapWidget &bandmap)
{
    FCT_IDENTIFICATION;

    if ( !context.addProvider(QStringLiteral("bandmap"),
                              QStringLiteral("Read the cluster spots and local marks QLog currently holds for "
                                             "the band displayed in its main Band Map. Use for callsigns, "
                                             "frequencies, spot times and available spot metadata. Each read "
                                             "takes a snapshot of the entries already in QLog. Use the "
                                             "bandmap selection for a few recent cluster spots by DXCC status."),
                              bandmap.getRuntimeProvider(), validateBandmapOptions) )
        qCWarning(runtime) << "Cannot register Band Map runtime provider";
}
