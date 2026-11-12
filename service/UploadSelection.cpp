#include "UploadSelection.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.service.uploadselection");

QString UploadSelection::statusField(ServiceID service)
{
    FCT_IDENTIFICATION;

    switch ( service )
    {
    case LOTWID: return "lotw_qsl_sent";
    case EQSLID: return "eqsl_qsl_sent";
    case CLUBLOGID: return "clublog_qso_upload_status";
    case HRDLOGID: return "hrdlog_qso_upload_status";
    case QRZCOMID: return "qrzcom_qso_upload_status";
    case WAVELOGID: return "contacts_autovalue.wavelog_qso_upload_status";
    default: return QString();
    }
}

QString UploadSelection::serviceKey(ServiceID service)
{
    FCT_IDENTIFICATION;

    switch ( service )
    {
    case LOTWID: return "lotw";
    case EQSLID: return "eqsl";
    case CLUBLOGID: return "clublog";
    case HRDLOGID: return "hrdlog";
    case QRZCOMID: return "qrzcom";
    case WAVELOGID: return "wavelog";
    default: return QString();
    }
}

QString UploadSelection::serviceName(ServiceID service)
{
    FCT_IDENTIFICATION;

    switch ( service )
    {
    case LOTWID: return tr("LoTW");
    case EQSLID: return tr("eQSL");
    case CLUBLOGID: return tr("Club Log");
    case HRDLOGID: return tr("HRDLog");
    case QRZCOMID: return tr("QRZ.com");
    case WAVELOGID: return tr("Wavelog");
    default: return QString();
    }
}

QString UploadSelection::ownCondition(ServiceID service)
{
    FCT_IDENTIFICATION;
    return ownCondition(service, Options());
}

QString UploadSelection::ownCondition(ServiceID service, const Options &options)
{
    FCT_IDENTIFICATION;

    const QString field = statusField(service);

    if ( field.isEmpty() )
        return "0";

    QStringList statuses = {"'M'", "'R'", "'Q'"};

    if ( options.includeNo )
        statuses << "'N'";

    if ( options.includeIgnored )
        statuses << "'I'";

    if ( service == WAVELOGID )
    {
        // Wavelog imports report duplicates as errors; ordinary uploads omit M.
        if ( options.reuploadWavelog )
            statuses << "'Y'";
        else
            statuses.removeAll("'M'");
    }

    if ( service == CLUBLOGID && options.clearClublog )
        statuses << "'Y'";

    const QString extra = service == LOTWID ? "AND (UPPER(prop_mode) NOT IN ('INTERNET', 'RPT', 'ECH', 'IRL') OR prop_mode IS NULL)"
                                            : QString();
    return QString("((UPPER(%1) IN (%2) OR %1 IS NULL) %3)").arg(field, statuses.join(","), extra);
}

QString UploadSelection::callsignCondition()
{
    FCT_IDENTIFICATION;
    return "COALESCE(NULLIF(TRIM(station_callsign), ''), TRIM(operator)) = :station_callsign";
}

QSet<UploadSelection::ServiceID> UploadSelection::selectedServices(const QSet<ServiceID> &selected,
                                                                  const QSet<ServiceID> &ownEligible,
                                                                  const QSet<ServiceID> &blocked)
{
    FCT_IDENTIFICATION;

    QSet<ServiceID> result;
    const QSet<ServiceID> eligible = selected & ownEligible;

    for ( int id = LOTWID; id <= WAVELOGID; ++id )
    {
        const ServiceID service = static_cast<ServiceID>(id);
        if ( !selected.contains(service) || blocked.contains(service) )
            continue;

        // The manual queue preselects consumers even at Y. Later uploads refresh
        // shared DB states but cannot add IDs to a running queue.
        // LoTW/eQSL -> HRDLog (sent fields); LoTW/eQSL/Club Log/HRDLog -> QRZ
        // (full ADIF, including metadata not fully tracked by the DB trigger).
        // Club Log has no upload dependency: LOTW_QSL_RCVD changes on download.
        // Wavelog is last and has no outgoing dependency.
        if ( eligible.contains(service)
             || (service == HRDLOGID && (eligible.contains(LOTWID) || eligible.contains(EQSLID)))
             || (service == QRZCOMID && !result.isEmpty()) )
            result.insert(service);
    }
    return result;
}
