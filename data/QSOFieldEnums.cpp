#include "QSOFieldEnums.h"
#include "core/debug.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

MODULE_IDENTIFICATION("qlog.data.qsofieldenums");

QSOFieldEnums::Definition QSOFieldEnums::definition(Domain domain)
{
    FCT_IDENTIFICATION;

    switch ( domain )
    {
    case QSL_SENT: return {"adif_enum_qsl_sent", "value", false};
    case QSL_RCVD: return {"adif_enum_qsl_rcvd", "value", false};
    case QSL_VIA: return {"adif_enum_qsl_via", "value", false};
    case QSO_COMPLETE: return {"adif_enum_qso_complete", "value", false};
    case UPLOAD_STATUS: return {"adif_enum_qso_upload_status", "value", false};
    case ANT_PATH: return {"adif_enum_ant_path", "value", false};
    case BOOLEAN: return {"adif_enum_boolean", "value", false};
    case POTA: return {"pota_directory", "reference", true};
    case SOTA: return {"sota_summits", "summit_code", true};
    case WWFF: return {"wwff_directory", "reference", true};
    case IOTA: return {"iota", "iotaid", true};
    default: return {nullptr, nullptr, false};
    }
}

const QVector<QSOFieldEnums::Binding> &QSOFieldEnums::bindings()
{
    FCT_IDENTIFICATION;

    using Column = LogbookModel;
    static const QVector<Binding> fields =
    {
        {Column::COLUMN_QSL_SENT, QSL_SENT, false, Column::COLUMN_QSL_SENT_DATE, nullptr},
        {Column::COLUMN_LOTW_SENT, QSL_SENT, false, Column::COLUMN_LOTW_SENT_DATE, nullptr},
        {Column::COLUMN_EQSL_QSL_SENT, QSL_SENT, false, Column::COLUMN_EQSL_QSLSDATE, nullptr},
        {Column::COLUMN_DCL_QSL_SENT, QSL_SENT, false, Column::COLUMN_DCL_QSLSDATE, nullptr},
        {Column::COLUMN_QSL_RCVD, QSL_RCVD, false, Column::COLUMN_QSL_RCVD_DATE, nullptr},
        {Column::COLUMN_LOTW_RCVD, QSL_RCVD, false, Column::COLUMN_LOTW_RCVD_DATE, nullptr},
        {Column::COLUMN_EQSL_QSL_RCVD, QSL_RCVD, false, Column::COLUMN_EQSL_QSLRDATE, nullptr},
        {Column::COLUMN_DCL_QSL_RCVD, QSL_RCVD, false, Column::COLUMN_DCL_QSLRDATE, nullptr},
        {Column::COLUMN_QSL_SENT_VIA, QSL_VIA, true, Column::COLUMN_QSL_SENT, nullptr},
        {Column::COLUMN_QSL_RCVD_VIA, QSL_VIA, true, Column::COLUMN_QSL_RCVD, nullptr},
        {Column::COLUMN_QSO_COMPLETE, QSO_COMPLETE, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_PROP_MODE, PROP_MODE, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_ANT_PATH, ANT_PATH, true, Column::COLUMN_DISTANCE, nullptr},
        {Column::COLUMN_CONTINENT, CONTINENT, true, Column::COLUMN_DXCC, nullptr},
        {Column::COLUMN_REGION, REGION, true, Column::COLUMN_DXCC, nullptr},
        {Column::COLUMN_MORSE_KEY_TYPE, MORSE_KEY_TYPE, true, Column::COLUMN_MORSE_KEY_INFO, nullptr},
        {Column::COLUMN_MY_MORSE_KEY_TYPE, MORSE_KEY_TYPE, true, Column::COLUMN_MY_MORSE_KEY_INFO, nullptr},
        {Column::COLUMN_EQSL_AG, EQSL_AG, true, Column::COLUMN_EQSL_QSL_RCVD, nullptr},
        {Column::COLUMN_CLUBLOG_QSO_UPLOAD_STATUS, UPLOAD_STATUS, true, Column::COLUMN_CLUBLOG_QSO_UPLOAD_DATE, nullptr},
        {Column::COLUMN_HRDLOG_QSO_UPLOAD_STATUS, UPLOAD_STATUS, true, Column::COLUMN_HRDLOG_QSO_UPLOAD_DATE, nullptr},
        {Column::COLUMN_QRZCOM_QSO_UPLOAD_STATUS, UPLOAD_STATUS, true, Column::COLUMN_QRZCOM_QSO_UPLOAD_DATE, nullptr},
        {Column::COLUMN_HAMLOGEU_QSO_UPLOAD_STATUS, UPLOAD_STATUS, true, Column::COLUMN_HAMLOGEU_QSO_UPLOAD_DATE, nullptr},
        {Column::COLUMN_HAMQTH_QSO_UPLOAD_STATUS, UPLOAD_STATUS, true, Column::COLUMN_HAMQTH_QSO_UPLOAD_DATE, nullptr},
        {Column::COLUMN_INVALID, UPLOAD_STATUS, true, Column::COLUMN_INVALID, "wavelog_qso_upload_status"},
        {Column::COLUMN_QRZCOM_QSO_DOWNLOAD_STATUS, DOWNLOAD_STATUS, true, Column::COLUMN_QRZCOM_QSO_DOWNLOAD_DATE, nullptr},
        {Column::COLUMN_FORCE_INIT, BOOLEAN, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_QSO_RANDOM, BOOLEAN, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_SILENT_KEY, BOOLEAN, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_SWL, BOOLEAN, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_POTA_REF, POTA, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_MY_POTA_REF, POTA, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_SOTA_REF, SOTA, true, Column::COLUMN_ALTITUDE, nullptr},
        {Column::COLUMN_MY_SOTA_REF, SOTA, true, Column::COLUMN_MY_ALTITUDE, nullptr},
        {Column::COLUMN_WWFF_REF, WWFF, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_MY_WWFF_REF, WWFF, true, Column::COLUMN_INVALID, nullptr},
        {Column::COLUMN_IOTA, IOTA, true, Column::COLUMN_IOTA_ISLAND_ID, nullptr},
        {Column::COLUMN_MY_IOTA, IOTA, true, Column::COLUMN_MY_IOTA_ISLAND_ID, nullptr}
    };
    return fields;
}

QString QSOFieldEnums::Binding::name(const QSqlRecord &schema) const
{
    FCT_IDENTIFICATION;

    return auxiliaryName ? QLatin1String(auxiliaryName) : schema.fieldName(column);
}

QStringList QSOFieldEnums::Binding::relatedNames(const QSqlRecord &schema) const
{
    FCT_IDENTIFICATION;

    QStringList names;
    if ( related != LogbookModel::COLUMN_INVALID )
    {
        names.append(schema.fieldName(related));
        const Binding *status = QSOFieldEnums::binding(related);
        if ( status && (status->domain == QSL_SENT || status->domain == QSL_RCVD) )
            names.append(schema.fieldName(status->related));
    }
    if ( domain == PROP_MODE )
        names << "sat_name" << "sat_mode";
    if ( domain == CONTINENT )
        names << schema.fieldName(LogbookModel::COLUMN_COUNTRY);
    if ( auxiliaryName )
        names << "wavelog_qso_upload_date";
    names.removeAll(QString());
    return names;
}

const QSOFieldEnums::Binding *QSOFieldEnums::binding(LogbookModel::ColumnID column)
{
    FCT_IDENTIFICATION;

    if ( column != LogbookModel::COLUMN_INVALID )
        for ( const Binding &field : bindings() )
            if ( field.column == column )
                return &field;
    return nullptr;
}

QMap<QString, QString> QSOFieldEnums::choices(Domain domain, bool includeBlank, bool includeHistorical)
{
    FCT_IDENTIFICATION;

    QMap<QString, QString> choices;
    switch ( domain )
    {
    case QSL_SENT:
        choices = {{"Y", tr("Yes")}, {"N", tr("No")}, {"R", tr("Requested")}, {"Q", tr("Queued")}, {"I", tr("Invalid")}};
        break;
    case QSL_VIA:
        choices = {{"B", tr("Bureau")}, {"D", tr("Direct")}, {"E", tr("Electronic")}};
        if ( includeHistorical )
            choices.insert("M", tr("Manager (historical)"));
        break;
    case QSL_RCVD:
        choices = {{"Y", tr("Yes")}, {"N", tr("No")}, {"R", tr("Requested")}, {"I", tr("Invalid")}};
        if ( includeHistorical )
            choices.insert("V", tr("Verified (historical)"));
        break;
    case UPLOAD_STATUS:
        choices = {{"Y", tr("Yes")}, {"N", tr("No")}, {"M", tr("Modified")}};
        break;
    case ANT_PATH:
        choices = {{"G", tr("Grayline")}, {"O", tr("Other")}, {"S", tr("Short Path")}, {"L", tr("Long Path")}};
        break;
    case BOOLEAN:
        choices = {{"Y", tr("Yes")}, {"N", tr("No")}};
        break;
    case QSO_COMPLETE:
        choices = {{"Y", tr("Yes")}, {"N", tr("No")}, {"Nil", tr("Not Heard")}, {"?", tr("Uncertain")}};
        break;
    case PROP_MODE:
    {
        QFile file(":/res/data/propagation_modes.json");
        if ( !file.open(QIODevice::ReadOnly) )
        {
            qCWarning(runtime) << file.errorString();
            return {};
        }
        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
        if ( error.error != QJsonParseError::NoError || !document.isArray() )
        {
            qCWarning(runtime) << "Cannot read the propagation modes" << error.errorString();
            return {};
        }
        for ( const QJsonValue &entry : document.array() )
        {
            const QJsonObject object = entry.toObject();
            choices.insert(object.value("id").toString(), tr(object.value("name").toString().toUtf8().constData()));
        }
        break;
    }
    case MORSE_KEY_TYPE:
        choices = {{"SK", tr("Straight Key")}, {"SS", tr("Sideswiper")},
                {"BUG", tr("Mechanical semi-automatic keyer or Bug")},
                {"FAB", tr("Mechanical fully-automatic keyer or Bug")},
                {"SP", tr("Single Paddle")}, {"DP", tr("Dual Paddle")}, {"CPU", tr("Computer Driven")}};
        break;
    case DOWNLOAD_STATUS:
        choices = {{"Y", tr("Yes")}, {"N", tr("No")}, {"I", tr("Invalid")}};
        break;
    case EQSL_AG:
        choices = {{"Y", tr("Confirmed (AG)")}, {"N", tr("Confirmed (no AG)")}, {"U", tr("Unknown")}};
        break;
    case CONTINENT:
        choices = {{"AF", tr("Africa")}, {"AN", tr("Antarctica")}, {"AS", tr("Asia")},
                {"EU", tr("Europe")}, {"NA", tr("North America")}, {"OC", tr("Oceania")}, {"SA", tr("South America")}};
        break;
    case REGION:
        choices = {{"NONE", tr("Outside a WAE or CQ region")}, {"IV", tr("ITU Vienna")},
                {"AI", tr("African Italy")}, {"SY", tr("Sicily")}, {"BI", tr("Bear Island")},
                {"SI", tr("Shetland Islands")}, {"KO", tr("Kosovo")}, {"ET", tr("European Turkey")}};
        break;
    default:
        break;
    }
    if ( includeBlank )
        choices.insert(" ", tr("Blank"));
    return choices;
}

QString QSOFieldEnums::referenceName(Domain domain)
{
    FCT_IDENTIFICATION;

    switch ( domain )
    {
    case POTA: return QStringLiteral("POTA");
    case SOTA: return QStringLiteral("SOTA");
    case WWFF: return QStringLiteral("WWFF");
    case IOTA: return QStringLiteral("IOTA");
    default: return QString();
    }
}

