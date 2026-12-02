#include <QtSql>
#include <QSqlDriver>
#include "LogFormat.h"
#include "AdiFormat.h"
#include "AdxFormat.h"
#include "PotaAdiFormat.h"
#include "JsonFormat.h"
#include "CSVFormat.h"
#include "CabrilloFormat.h"
#include "data/Data.h"
#include "core/debug.h"
#include "data/Gridsquare.h"
#include "data/Callsign.h"
#include "data/BandPlan.h"
#include "service/lotw/Lotw.h"
#include "models/LogbookModel.h"
#include "core/QSOFilterManager.h"

MODULE_IDENTIFICATION("qlog.logformat.logformat");

LogFormat::LogFormat(QTextStream& stream) :
    QObject(nullptr),
    stream(stream),
    exportedFields("*"),
    duplicateQSOFunc(nullptr)
{
    FCT_IDENTIFICATION;
    this->defaults = nullptr;
}

LogFormat::~LogFormat() {
    FCT_IDENTIFICATION;
}

LogFormat* LogFormat::open(QString type, QTextStream& stream) {
    FCT_IDENTIFICATION;

    qCDebug(function_parameters)<<type;

    type = type.toLower();

    if (type == "adi") {
        return open(LogFormat::ADI, stream);
    }
    else if (type == "adx") {
        return open(LogFormat::ADX, stream);
    }
    else if (type == "json") {
        return open(LogFormat::JSON, stream);
    }
    else if (type == "csv") {
        return open(LogFormat::CSV, stream);
    }
    else if (type == "cabrillo") {
        return open(LogFormat::CABRILLO, stream);
    }
    else if (type == "pota") {
        return open(LogFormat::POTA, stream);
    }
    else {
        return nullptr;
    }
}

LogFormat* LogFormat::open(LogFormat::Type type, QTextStream& stream) {
    FCT_IDENTIFICATION;

    qCDebug(function_parameters)<<type;

    switch (type) {
    case LogFormat::ADI:
        return new AdiFormat(stream);

    case LogFormat::ADX:
        return new AdxFormat(stream);

    case LogFormat::JSON:
        return new JsonFormat(stream);

    case LogFormat::CSV:
        return new CSVFormat(stream);

    case LogFormat::CABRILLO:
        return new CabrilloFormat(stream);

    case LogFormat::POTA:
        return new PotaAdiFormat(stream);

    default:
        return nullptr;
    }
}

void LogFormat::setDefaults(QMap<QString, QString>& defaults) {
    FCT_IDENTIFICATION;

    this->defaults = &defaults;
}

void LogFormat::setFilterDateRange(const QDate &start, const QDate &end)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters)<<start << " " << end;
    this->filterStartDate = start;
    this->filterEndDate = end;
}

void LogFormat::setFilterMyCallsign(const QString &myCallsing)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << myCallsing;
    this->filterMyCallsign = myCallsing;
}

void LogFormat::setFilterMyGridsquare(const QString &myGridsquare)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << myGridsquare;
    this->filterMyGridsquare = myGridsquare;
}

void LogFormat::setFilterSentPaperQSL(bool includeNo, bool includeIgnore, bool includeAlreadySent)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << includeNo << includeIgnore << includeAlreadySent;

    this->filterSentPaperQSL << "'R'" << "'Q'";

    if ( includeNo )
    {
        this->filterSentPaperQSL << "'N'";
    }
    if ( includeIgnore )
    {
        this->filterSentPaperQSL << "'I'";
    }
    if ( includeAlreadySent )
    {
        this->filterSentPaperQSL << "'Y'";
    }
}

void LogFormat::setFilterSendVia(const QString &value)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << value;

    this->filterSendVia = value;
}

void LogFormat::setUserFilter(const QString &value)
{
    FCT_IDENTIFICATION;
    userFilter = value;
}

void LogFormat::setFilterStationProfile(const StationProfile &profile)
{
    FCT_IDENTIFICATION;

    filterStationProfile = profile;
    filterStationProfileSet = true;
}

void LogFormat::setPotaOnly(bool only)
{
    FCT_IDENTIFICATION;
    filterPOTAOnly = only;
}

QString LogFormat::getWhereClause()
{
    FCT_IDENTIFICATION;

    whereClause.clear();

    whereClause << "1 = 1"; //generic filter

    if ( isDateRange() )
        whereClause << "(datetime(start_time) BETWEEN datetime(:start_date) AND datetime(:end_date))";

    if ( !filterMyCallsign.isEmpty() )
        whereClause << "upper(station_callsign) = upper(:stationCallsign)";

    if ( !filterMyGridsquare.isEmpty() )
        whereClause << "upper(my_gridsquare) = upper(:myGridsquare)";

    if ( !filterSentPaperQSL.isEmpty() )
        whereClause << QString("upper(qsl_sent) in  (%1)").arg(filterSentPaperQSL.join(", "));

    if ( !filterSendVia.isEmpty() )
        whereClause << ( ( filterSendVia == " " ) ? "qsl_sent_via is NULL"
                                                  : "upper(qsl_sent_via) = upper(:qsl_sent_via)");

    if ( filterPOTAOnly )
        whereClause << QLatin1String("(my_pota_ref is not NULL OR pota_ref is not NULL OR lower(sig)='pota' OR lower(my_sig)='pota')");

    if ( filterStationProfileSet )
    {
        whereClause << QString("EXISTS ("
                               "SELECT 1 FROM station_profiles"
                               " WHERE station_profiles.profile_name = :stationProfileName"
                               " AND %1"
                               ")").arg(filterStationProfile.getContactInnerJoin());
    }

    if ( !userFilter.isEmpty() )
        whereClause << QSOFilterManager::getWhereClause(userFilter);

    return whereClause.join(" AND ");
}

void LogFormat::bindWhereClause(QSqlQuery &query)
{
    FCT_IDENTIFICATION;

    if ( isDateRange() )
    {
#if (QT_VERSION >= QT_VERSION_CHECK(5, 14, 0))
        query.bindValue(":start_date", filterStartDate.startOfDay());
        query.bindValue(":end_date", filterEndDate.endOfDay());
#else /* Due to ubuntu 20.04 where qt5.12 is present */
        query.bindValue(":start_date", QDateTime(filterStartDate));
        query.bindValue(":end_date", QDateTime(filterEndDate));
#endif
    }

    if ( !filterMyCallsign.isEmpty() )
    {
        query.bindValue(":stationCallsign", filterMyCallsign);
    }

    if ( !filterMyGridsquare.isEmpty() )
    {
        query.bindValue(":myGridsquare", filterMyGridsquare);
    }

    if ( !filterSendVia.isEmpty() )
    {
        if ( filterSendVia != " " )
        {
            query.bindValue(":qsl_sent_via", filterSendVia);
        }
    }

    if ( filterStationProfileSet )
    {
        query.bindValue(":stationProfileName", filterStationProfile.profileName);
    }
}

void LogFormat::setExportedFields(const QStringList &fieldsList)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << fieldsList;
    exportedFields = fieldsList;
}

void LogFormat::setFillMissingDxcc(bool fillMissingDxcc)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters)<<fillMissingDxcc;

    this->fillMissingDxcc = fillMissingDxcc;
}

void LogFormat::setDuplicateQSOCallback(duplicateQSOBehaviour (*func)(QSqlRecord *, QSqlRecord *))
{
    FCT_IDENTIFICATION;

    duplicateQSOFunc = func;
}

#define RECORDIDX(a) ( (a) - 1 )

unsigned long LogFormat::runImport(QTextStream& importLogStream,
                                   const StationProfile *defaultStationProfile,
                                   unsigned long *warnings,
                                   unsigned long *errors,
                                   QSet<uint> *importedEntities)
{
    FCT_IDENTIFICATION;

    this->importStart();

    if ( importedEntities )
        importedEntities->clear();

    unsigned long count = 0L;
    *errors = 0L;
    *warnings = 0L;
    unsigned long processedRec = 0;

    QSqlQuery dupQuery;
    QSqlQuery insertQuery;

    // It is important to use callsign index here
    if ( ! dupQuery.prepare("SELECT * FROM contacts "
                            "WHERE callsign=upper(:callsign) "
                            "AND upper(mode)=upper(:mode) "
                            "AND upper(band)=upper(:band) "
                            "AND upper(COALESCE(sat_name, '')) = upper(COALESCE(:sat_name, '')) "
                            "AND ABS(JULIANDAY(start_time)-JULIANDAY(datetime(:startdate)))*24*60<30") )
    {
        qWarning() << "cannot prepare Dup statement";
        return 0;
    }


    QSqlDatabase::database().transaction();

    QSqlTableModel model;
    model.setTable("contacts");
    model.removeColumn(model.fieldIndex("id"));
    QSqlRecord record = model.record();
    duplicateQSOBehaviour dupSetting = LogFormat::ASK_NEXT;

    auto setIfEmpty = [&](int column, const QString &value)
    {
        if ( record.value(RECORDIDX(column)).toString().isEmpty() && !value.isEmpty() )
            record.setValue(RECORDIDX(column), value);
    };

    auto setMyDefaultProfile = [&]()
    {
        setIfEmpty(LogbookModel::COLUMN_MY_DXCC, QString::number(defaultStationProfile->dxcc));
        setIfEmpty(LogbookModel::COLUMN_STATION_CALLSIGN, defaultStationProfile->callsign);
        setIfEmpty(LogbookModel::COLUMN_MY_GRIDSQUARE, defaultStationProfile->locator);
        setIfEmpty(LogbookModel::COLUMN_MY_NAME, Data::removeAccents(defaultStationProfile->operatorName));
        setIfEmpty(LogbookModel::COLUMN_MY_NAME_INTL, defaultStationProfile->operatorName);
        setIfEmpty(LogbookModel::COLUMN_OPERATOR, defaultStationProfile->operatorCallsign);
        setIfEmpty(LogbookModel::COLUMN_MY_CITY_INTL, defaultStationProfile->qthName);
        setIfEmpty(LogbookModel::COLUMN_MY_CITY, Data::removeAccents(defaultStationProfile->qthName));
        setIfEmpty(LogbookModel::COLUMN_MY_IOTA, defaultStationProfile->iota);
        setIfEmpty(LogbookModel::COLUMN_MY_POTA_REF, defaultStationProfile->pota);
        setIfEmpty(LogbookModel::COLUMN_MY_SOTA_REF, defaultStationProfile->sota);
        setIfEmpty(LogbookModel::COLUMN_MY_SIG_INTL, defaultStationProfile->sig);
        setIfEmpty(LogbookModel::COLUMN_MY_SIG, Data::removeAccents(defaultStationProfile->sig));
        setIfEmpty(LogbookModel::COLUMN_MY_SIG_INFO_INTL, defaultStationProfile->sigInfo);
        setIfEmpty(LogbookModel::COLUMN_MY_SIG_INFO, Data::removeAccents(defaultStationProfile->sigInfo));
        setIfEmpty(LogbookModel::COLUMN_MY_VUCC_GRIDS, defaultStationProfile->vucc);
        setIfEmpty(LogbookModel::COLUMN_MY_ITU_ZONE, QString::number(defaultStationProfile->ituz));
        setIfEmpty(LogbookModel::COLUMN_MY_CQ_ZONE, QString::number(defaultStationProfile->cqz));
        setIfEmpty(LogbookModel::COLUMN_MY_COUNTRY_INTL, defaultStationProfile->country);
        setIfEmpty(LogbookModel::COLUMN_MY_COUNTRY, Data::removeAccents(defaultStationProfile->country));
        setIfEmpty(LogbookModel::COLUMN_MY_CNTY, Data::removeAccents(defaultStationProfile->county));
        setIfEmpty(LogbookModel::COLUMN_MY_DARC_DOK, Data::removeAccents(defaultStationProfile->darcDOK));
    };

    auto setMyEntity = [&](const DxccEntity &myEntity)
    {
        // force overwrite
        record.setValue(RECORDIDX(LogbookModel::COLUMN_MY_DXCC), myEntity.dxcc);
        record.setValue(RECORDIDX(LogbookModel::COLUMN_MY_COUNTRY), Data::removeAccents(myEntity.country));
        record.setValue(RECORDIDX(LogbookModel::COLUMN_MY_COUNTRY_INTL), myEntity.country);

        // other DXCC related values ​​are not closely related to DXCC value and could have been filled
        // therefore check if it is present or not.
        setIfEmpty(LogbookModel::COLUMN_MY_ITU_ZONE, QString::number(myEntity.ituz));
        setIfEmpty(LogbookModel::COLUMN_MY_CQ_ZONE, QString::number(myEntity.cqz));
    };

    auto lookupAndSetMyEntityByCallsign = [&] (const QString& recordMyDXCC)
    {
        const DxccEntity &myEntity = Data::instance()->lookupDxcc(recordMyDXCC);

        if ( myEntity.dxcc == 0 )  // My DXCC not found
        {
            writeImportLog(importLogStream,
                           WARNING_SEVERITY,
                           errors,
                           warnings,
                           processedRec,
                           record,
                           tr("Cannot find My DXCC Entity Info"));
        }
        else
        {
            setMyEntity(myEntity);
        }
    };

    if ( !insertQuery.prepare( QSqlDatabase::database().driver()->sqlStatement(QSqlDriver::InsertStatement,
                                                                               "contacts",
                                                                               record,
                                                                               true)) )
    {
        qWarning() << "cannot prepare Insert statement" << insertQuery.lastError();
        return 0;
    }

    while (true)
    {
        record.clearValues();

        if (!this->importNext(record)) break;

        processedRec++;

        for ( const QString &message : importWarnings )
            writeImportLog(importLogStream, WARNING_SEVERITY, errors, warnings,
                           processedRec, record, message);

        /* Compute the Band if missing
         *   Band is one of the mandatory fields
         */

        if ( record.value(RECORDIDX(LogbookModel::COLUMN_BAND)).toString().isEmpty()
             && !record.value(RECORDIDX(LogbookModel::COLUMN_FREQUENCY)).toString().isEmpty() )
        {
            double freq = record.value(RECORDIDX(LogbookModel::COLUMN_FREQUENCY)).toDouble();
            record.setValue(RECORDIDX(LogbookModel::COLUMN_BAND), BandPlan::freq2Band(freq).name);
        }

        // needed later
        const QVariant &call = record.value(RECORDIDX(LogbookModel::COLUMN_CALL));
        const QVariant &mycall = record.value(RECORDIDX(LogbookModel::COLUMN_STATION_CALLSIGN));
        const QVariant &band = record.value(RECORDIDX(LogbookModel::COLUMN_BAND));
        const QVariant &mode = record.value(RECORDIDX(LogbookModel::COLUMN_MODE));
        const QDateTime &start_time = record.value(RECORDIDX(LogbookModel::COLUMN_TIME_ON)).toDateTime();
        const QVariant &sota = record.value(RECORDIDX(LogbookModel::COLUMN_SOTA_REF));
        const QVariant &mysota = record.value(RECORDIDX(LogbookModel::COLUMN_MY_SOTA_REF));
        const QVariant &satName = record.value(RECORDIDX(LogbookModel::COLUMN_SAT_NAME));

        /* checking matching fields if they are not empty */
        if ( !start_time.isValid()
             || call.toString().isEmpty()
             || band.toString().isEmpty()
             || mode.toString().isEmpty())
        {
            writeImportLog(importLogStream,
                           ERROR_SEVERITY,
                           errors,
                           warnings,
                           processedRec,
                           record,
                           tr("A minimal set of fields not present (start_time, call, band, mode, station_callsign)"));
            qWarning() << "Import does not contain minimal set of fields (start_time, call, band, mode, station_callsign)";
            qCDebug(runtime) << record;
            continue;
        }

        if ( processedRec % 1000 == 0)
        {
            emit importPosition(stream.pos());
        }

        if ( isDateRange() )
        {
            if (!inDateRange(start_time.date()))
            {
                writeImportLog(importLogStream,
                               WARNING_SEVERITY,
                               errors,
                               warnings,
                               processedRec,
                               record,
                               tr("Outside the selected Date Range"));
                continue;
            }
        }

        if ( dupSetting != ACCEPT_ALL )
        {
            dupQuery.bindValue(":callsign", call);
            dupQuery.bindValue(":mode", mode);
            dupQuery.bindValue(":band", band);
            dupQuery.bindValue(":startdate", start_time.toTimeZone(QTimeZone::utc()).toString("yyyy-MM-dd hh:mm:ss"));
            dupQuery.bindValue(":sat_name", satName);

            if ( !dupQuery.exec() )
            {
                qWarning() << "Cannot exect DUP statement";
            }

            if ( dupQuery.next() )
            {
                if ( dupSetting == SKIP_ALL)
                {
                    writeImportLog(importLogStream,
                                   WARNING_SEVERITY,
                                   errors,
                                   warnings,
                                   processedRec,
                                   record,
                                   tr("Duplicate"));
                    continue;
                }

                /* Duplicate QSO found */
                if ( duplicateQSOFunc )
                {
                    QSqlRecord dupRecord;
                    dupRecord= dupQuery.record();
                    dupSetting = duplicateQSOFunc(&record, &dupRecord);
                }

                switch ( dupSetting )
                {
                case ACCEPT_ALL:
                case ACCEPT_ONE:
                case ASK_NEXT:
                    break;

                case SKIP_ONE:
                case SKIP_ALL:
                    writeImportLog(importLogStream,
                                   WARNING_SEVERITY,
                                   errors,
                                   warnings,
                                   processedRec,
                                   record,
                                   tr("Duplicate"));
                    continue;
                    break;
                }
            }
        }

        /* Adding information which are important for QLog or QLog knows/compute them */
        /************************/
        /* Add DXCC Entity Info */
        /************************/
        const int recordDXCCId = record.value(RECORDIDX(LogbookModel::COLUMN_DXCC)).toInt();  // 0 = NaN or not present
                                                                                              // otherwise = DXCC ID
        DxccEntity entity;

        if ( recordDXCCId != 0 )
        {
            // get additional DXCC info
            entity = Data::instance()->lookupDxccID(recordDXCCId, call.toString());

            // if DXCC is not present on AD1C list, try Clublog, no CQZ and ITUZ info here
            if ( entity.dxcc == 0 )
                entity = Data::instance()->lookupDxccIDClublog(recordDXCCId);

            // no record in clublog, only Warning, because DXCC number is present
            if ( entity.dxcc == 0 )
                writeImportLog(importLogStream, WARNING_SEVERITY, errors, warnings,
                               processedRec, record, tr("DXCC Info is missing"));
        }
        else if ( !fillMissingDxcc )
        {
            // DXCC info is missing in the source and fillMissingDXCC is disabled - ERROR - QLog needs DXCC
            writeImportLog(importLogStream, ERROR_SEVERITY, errors, warnings,
                           processedRec, record, tr("DXCC Info is missing"));
            continue;
        }
        else
        {
            // DXCC info is missing in the source and fillMissingDXCC is enabled, try to find on AD1C list
            entity = Data::instance()->lookupDxccAD1C(call.toString());
            if ( entity.dxcc == 0 )
                // if DXCC is not present on AD1C list, try Clublog, no CQZ and ITUZ info here
                entity = Data::instance()->lookupDxccClublog(call.toString(), start_time);

            if ( entity.dxcc == 0 )
            {
                // no record in clublog - ERROR - QLog needs DXCC
                writeImportLog(importLogStream, ERROR_SEVERITY, errors, warnings,
                               processedRec, record, tr("DXCC Info is missing"));
                continue;
            }
        }

        if ( entity.dxcc != 0 )
        {
            record.setValue(RECORDIDX(LogbookModel::COLUMN_DXCC), entity.dxcc);
            record.setValue(RECORDIDX(LogbookModel::COLUMN_COUNTRY), Data::removeAccents(entity.country));
            record.setValue(RECORDIDX(LogbookModel::COLUMN_COUNTRY_INTL), entity.country);

            // other DXCC related values ​​are not closely related to DXCC value and could have been filled
            // therefore check if it is present or not.
            setIfEmpty(LogbookModel::COLUMN_CONTINENT, entity.cont);
            setIfEmpty(LogbookModel::COLUMN_ITUZ, QString::number(entity.ituz));
            setIfEmpty(LogbookModel::COLUMN_CQZ, QString::number(entity.cqz));
        };

        /************************/
        /* Add My Station Info  */
        /************************/

        int recordMyDXCCId = record.value(RECORDIDX(LogbookModel::COLUMN_MY_DXCC)).toInt(); // 0 = NAN or not present
                                                                                            // otherwise = DXCC ID
        const QString &myCallString = mycall.toString();

        if ( defaultStationProfile )
        {
            // default is enabled

            // Case 1: Both recordMyDXCCId and myCallString are empty
            if (  recordMyDXCCId == 0 && myCallString.isEmpty()  )
            {
                setMyDefaultProfile();
            }
            // Case 2: recordMyDXCCId is empty, myCallString is not
            else if ( recordMyDXCCId == 0 )
            {
                if ( defaultStationProfile->callsign == myCallString )
                    setMyDefaultProfile();
                else
                    lookupAndSetMyEntityByCallsign(myCallString);
            }
            // Case 3: myCallString is empty, recordMyDXCCId is not
            else if ( myCallString.isEmpty() )
            {
                if ( defaultStationProfile->dxcc == recordMyDXCCId )
                    setMyDefaultProfile();
                else
                {
                    // no Station Callsign = ERROR
                    writeImportLog(importLogStream,
                                   ERROR_SEVERITY,
                                   errors,
                                   warnings,
                                   processedRec,
                                   record,
                                   tr("no Station Callsign present"));
                    continue;
                }
            }
             // Case 4: Both recordMyDXCCId and myCallString are not empty
            else
            {
                if ( defaultStationProfile->callsign == myCallString )
                {
                    if ( defaultStationProfile->dxcc == recordMyDXCCId )
                        setMyDefaultProfile();
                    else   
                    {
                        // no Station Callsign = ERROR
                        writeImportLog(importLogStream,
                                       ERROR_SEVERITY,
                                       errors,
                                       warnings,
                                       processedRec,
                                       record,
                                       tr("no Station Callsign present"));
                        continue;
                    }
                }
                else
                    lookupAndSetMyEntityByCallsign(myCallString);
            }
        }
        else
        {
            // default is disabled
            if ( myCallString.isEmpty() )
            {
                // no Station Callsign = ERROR
                writeImportLog(importLogStream,
                               ERROR_SEVERITY,
                               errors,
                               warnings,
                               processedRec,
                               record,
                               tr("no Station Callsign present"));
                continue;
            }
            else
            {
                const DxccEntity &myEntity = ( recordMyDXCCId != 0 ) ? Data::instance()->lookupDxccID(recordMyDXCCId, myCallString)
                                                                     : Data::instance()->lookupDxcc(myCallString);

                if ( myEntity.dxcc == 0 )  // My DXCC not found
                {
                    writeImportLog(importLogStream,
                                   WARNING_SEVERITY,
                                   errors,
                                   warnings,
                                   processedRec,
                                   record,
                                   tr("Cannot find My DXCC Entity Info"));
                }
                else
                    setMyEntity(myEntity);
            }
        }

        /***********/
        /* Add PFX */
        /***********/

        if ( record.value(RECORDIDX(LogbookModel::COLUMN_PREFIX)).toString().isEmpty() )
        {
            const QString &pfxRef = Callsign(call.toString()).getWPXPrefix();

            if ( !pfxRef.isEmpty() )
            {
                record.setValue(RECORDIDX(LogbookModel::COLUMN_PREFIX), pfxRef);
            }
        }

        /********************/
        /* Compute Distance */
        /********************/
        const QString &gridsquare = record.value(RECORDIDX(LogbookModel::COLUMN_GRID)).toString();
        const QString &my_gridsquare = record.value(RECORDIDX(LogbookModel::COLUMN_MY_GRIDSQUARE)).toString();

        if ( !gridsquare.isEmpty()
             && !my_gridsquare.isEmpty()
             && record.value(RECORDIDX(LogbookModel::COLUMN_DISTANCE)).toString().isEmpty() )
        {
            const Gridsquare grid(gridsquare);
            const Gridsquare my_grid(my_gridsquare);
            double distance;

            if ( my_grid.distanceTo(grid, distance) )
            {
                record.setValue(RECORDIDX(LogbookModel::COLUMN_DISTANCE), distance);
            }
        }

        /*************************/
        /* Compute Alt from SOTA */
        /*************************/
        if ( record.value(RECORDIDX(LogbookModel::COLUMN_ALTITUDE)).toString().isEmpty()
             && !sota.toString().isEmpty() )
        {
            const SOTAEntity &sotaInfo = Data::instance()->lookupSOTA(sota.toString());
            if ( sotaInfo.summitCode.compare(sota.toString(), Qt::CaseInsensitive)
                 && !sotaInfo.summitName.isEmpty() )
            {
                record.setValue(RECORDIDX(LogbookModel::COLUMN_ALTITUDE),sotaInfo.altm);
            }
        }

        /*******************************/
        /* Compute My Alt from My SOTA */
        /*******************************/
        if ( record.value(RECORDIDX(LogbookModel::COLUMN_MY_ALTITUDE)).toString().isEmpty()
             && !mysota.toString().isEmpty() )
        {
            const SOTAEntity &sotaInfo = Data::instance()->lookupSOTA(mysota.toString());
            if ( sotaInfo.summitCode.compare(sota.toString(), Qt::CaseInsensitive)
                 && !sotaInfo.summitName.isEmpty() )
            {
                record.setValue(RECORDIDX(LogbookModel::COLUMN_MY_ALTITUDE),sotaInfo.altm);
            }
        }

        /******************/
        /* PREPARE INSERT */
        /******************/
        // Bind all values
        for ( int i = 0; i < record.count(); i++ )
        {
            insertQuery.bindValue(i, record.value(i));
        }

        if ( ! insertQuery.exec() )
        {
            writeImportLog(importLogStream,
                           ERROR_SEVERITY,
                           errors,
                           warnings,
                           processedRec,
                           record,
                           tr("Cannot insert to database") + " - " + insertQuery.lastError().text());
            qWarning() << "Cannot insert a record to Contact Table - " << insertQuery.lastError();
            qCDebug(runtime) << record;
        }
        else
        {
            writeImportLog(importLogStream,
                           INFO_SEVERITY,
                           errors,
                           warnings,
                           processedRec,
                           record,
                           tr("Imported"));
            count++;

            if ( importedEntities )
                importedEntities->insert(record.value(RECORDIDX(LogbookModel::COLUMN_DXCC)).toUInt());
        }
    }

    const QString parserError = importErrorString();
    if ( !parserError.isEmpty() )
    {
        ++(*errors);
        writeImportLog(importLogStream, ERROR_SEVERITY, parserError);
    }

    emit importPosition(stream.pos());
    emit finished(count);

    QSqlDatabase::database().commit();

    this->importEnd();

    return count;
}

#undef RECORDIDX

QStringList LogFormat::splitCreditValues(const QString &value)
{
    QStringList ret;
    const QStringList values = value.split(',',
#if (QT_VERSION >= QT_VERSION_CHECK(5, 15, 0))
                                           Qt::SkipEmptyParts);
#else
                                           QString::SkipEmptyParts);
#endif

    for ( const QString &rawValue : values )
    {
        const QString trimmed = rawValue.trimmed();
        if ( !trimmed.isEmpty() )
            ret << trimmed;
    }

    return ret;
}

QString LogFormat::mergeCreditValues(const QString &currentValue, const QString &newValue)
{
    QStringList merged;
    QSet<QString> seen;

    auto appendIfMissing = [&merged, &seen](const QString &value)
    {
        const QString key = value.toUpper();
        if ( !seen.contains(key) )
        {
            seen.insert(key);
            merged << value;
        }
    };

    const QStringList currentValues = splitCreditValues(currentValue);
    for ( const QString &value : currentValues )
        appendIfMissing(value);

    const QStringList newValues = splitCreditValues(newValue);
    for ( const QString &value : newValues )
        appendIfMissing(value);

    return merged.join(',');
}

bool LogFormat::isSatelliteDXCCCredit(const DXCCCreditRecord &credit)
{
    for ( const QString &value : splitCreditValues(credit.creditGranted) )
    {
        if ( value.section(':', 0, 0).compare(QLatin1String("DXCC_SATELLITE"),
                                             Qt::CaseInsensitive) == 0 )
            return true;
    }

    return false;
}

bool LogFormat::isDXCCEntityCode(const QString &call)
{
    bool ok = false;
    call.trimmed().toUInt(&ok);
    return ok;
}

QString LogFormat::escapeSqlLikePattern(const QString &value)
{
    QString ret = value;
    ret.replace("\\", "\\\\");
    ret.replace("%", "\\%");
    ret.replace("_", "\\_");
    return ret;
}

QString LogFormat::formatDXCCCreditReport(const DXCCCreditRecord &credit,
                                          const QStringList &addInfo)
{
    QString bandOrPropMode = credit.band;
    if ( !credit.propMode.isEmpty() )
        bandOrPropMode = bandOrPropMode.isEmpty() ? credit.propMode : bandOrPropMode + "/" + credit.propMode;

    return QString("%1; %2; %3%4 %5")
        .arg(credit.qsoDate.isValid() ? credit.qsoDate.toString(Qt::ISODate) : "-",
             credit.call.isEmpty() ? "-" : credit.call,
             bandOrPropMode.isEmpty() ? "-" : bandOrPropMode,
             addInfo.isEmpty() ? "" : ";",
             addInfo.join(", "));
}

bool LogFormat::selectDXCCCreditMatches(const DXCCCreditRecord &credit,
                                        const DXCCCreditCallMatch callMatch,
                                        const bool matchMode,
                                        QList<DXCCCreditMatch> &matches,
                                        QString &error)
{
    matches.clear();
    error.clear();

    QStringList where =
    {
        "ABS(JULIANDAY(date(start_time)) - JULIANDAY(date(:qso_date))) <= 1"
    };

    // DXCC credits can come from LoTW or paper cards, and users may import
    // credits before importing QSL state. Do not require local QSL received flags.

    if ( !credit.band.isEmpty() )
        where << "upper(band) = upper(:band)";

    if ( !credit.propMode.isEmpty() )
    {
        where << "upper(prop_mode) = upper(:prop_mode)";
    }
    else
    {
        // LoTW reports satellite credits with PROP_MODE=SAT/DXCC_SATELLITE.
        // Keep normal DXCC credits from matching satellite QSOs by date/call/band.
        where << "(prop_mode IS NULL OR upper(prop_mode) <> 'SAT')";
    }

    if ( !credit.dxcc.isEmpty() )
        where << "dxcc = :dxcc";

    if ( !credit.awardEntity.isEmpty() )
        where << "my_dxcc = :award_entity";

    switch ( callMatch )
    {
    case EXACT_CALL_MATCH:
        where << "callsign = upper(:call)";
        break;

    case PREFIX_CALL_MATCH:
        where << "upper(callsign) LIKE upper(:call_prefix) ESCAPE '\\'";
        break;

    case NO_CALL_MATCH:
        break;
    }

    if ( matchMode )
    {
        if ( !credit.dxccModeGroup.isEmpty() )
        {
            QString modeCondition = "(SELECT dxcc FROM modes WHERE upper(name) = upper(contacts.mode) LIMIT 1) = :dxcc_mode_group";
            if ( !credit.mode.isEmpty() )
                modeCondition = "(" + modeCondition + " OR upper(mode) = upper(:mode))";
            where << modeCondition;
        }
        else if ( !credit.mode.isEmpty() )
        {
            where << "upper(mode) = upper(:mode)";
        }
    }

    QSqlQuery query;
    const QString sql = QString("SELECT id, callsign, band, mode, start_time, prop_mode, credit_granted "
                                "FROM contacts WHERE %1 ORDER BY start_time, id").arg(where.join(" AND "));

    if ( !query.prepare(sql) )
    {
        error = query.lastError().text();
        return false;
    }

    query.bindValue(":qso_date", credit.qsoDate.toString(Qt::ISODate));

    if ( !credit.band.isEmpty() )
        query.bindValue(":band", credit.band);

    if ( !credit.propMode.isEmpty() )
        query.bindValue(":prop_mode", credit.propMode);

    if ( !credit.dxcc.isEmpty() )
        query.bindValue(":dxcc", credit.dxcc);

    if ( !credit.awardEntity.isEmpty() )
        query.bindValue(":award_entity", credit.awardEntity);

    switch ( callMatch )
    {
    case EXACT_CALL_MATCH:
        query.bindValue(":call", credit.call);
        break;

    case PREFIX_CALL_MATCH:
        query.bindValue(":call_prefix", escapeSqlLikePattern(credit.call) + "%");
        break;

    case NO_CALL_MATCH:
        break;
    }

    if ( matchMode )
    {
        if ( !credit.dxccModeGroup.isEmpty() )
            query.bindValue(":dxcc_mode_group", credit.dxccModeGroup);
        if ( !credit.mode.isEmpty() )
            query.bindValue(":mode", credit.mode);
    }

    if ( !query.exec() )
    {
        error = query.lastError().text();
        return false;
    }

    while ( query.next() )
    {
        DXCCCreditMatch match;
        match.id = query.value(0).toULongLong();
        match.callsign = query.value(1).toString();
        match.band = query.value(2).toString();
        match.mode = query.value(3).toString();
        match.startTime = query.value(4).toDateTime();
        match.propMode = query.value(5).toString();
        match.creditGranted = query.value(6).toString();
        matches << match;
    }

    return true;
}

void LogFormat::runDXCCCreditImport()
{
    FCT_IDENTIFICATION;

    QSLMergeStat stats = {QStringList(), QStringList(), QStringList(), QStringList(), 0};

    this->importStart();

    while ( true )
    {
        DXCCCreditRecord credit;

        if ( !this->importNextDXCCCredit(credit) ) break;

        stats.qsosDownloaded++;

        if ( stats.qsosDownloaded % 100 == 0 )
            emit importPosition(stream.pos());

        credit.dxccModeGroup = LotwDXCCCreditDownloader::dxccModeGroupFromLotw(credit.dxccModeGroup);

        if ( credit.propMode.isEmpty() && isSatelliteDXCCCredit(credit) )
            credit.propMode = "SAT";

        const bool callIsDXCCEntityCode = isDXCCEntityCode(credit.call);

        if ( credit.dxcc.isEmpty() && callIsDXCCEntityCode )
            credit.dxcc = credit.call;

        QStringList validationErrors;

        if ( !credit.qsoDate.isValid() )                      validationErrors << tr("missing QSO_DATE");
        if ( credit.creditGranted.isEmpty() )                 validationErrors << tr("missing CREDIT_GRANTED");
        if ( credit.call.isEmpty() && credit.dxcc.isEmpty() ) validationErrors << tr("missing CALL/DXCC");

        if ( !validationErrors.isEmpty() )
        {
            stats.errorQSLs.append(formatDXCCCreditReport(credit, validationErrors));
            continue;
        }

        const bool hasExactCall = !credit.call.isEmpty() && !callIsDXCCEntityCode;
        const bool canUseDXCCOnlyMatch = !hasExactCall;
        const bool hasMode = !credit.dxccModeGroup.isEmpty() || !credit.mode.isEmpty();
        QList<DXCCCreditMatch> matches;
        QString sqlError;

        if ( hasExactCall )
        {
            if ( !selectDXCCCreditMatches(credit, EXACT_CALL_MATCH, hasMode, matches, sqlError) )
            {
                stats.errorQSLs.append(formatDXCCCreditReport(credit, {sqlError}));
                continue;
            }

            if ( matches.isEmpty() && hasMode )
            {
                if ( !selectDXCCCreditMatches(credit, EXACT_CALL_MATCH, false, matches, sqlError) )
                {
                    stats.errorQSLs.append(formatDXCCCreditReport(credit, {sqlError}));
                    continue;
                }
            }

            if ( matches.isEmpty() )
            {
                if ( !selectDXCCCreditMatches(credit, PREFIX_CALL_MATCH, hasMode, matches, sqlError) )
                {
                    stats.errorQSLs.append(formatDXCCCreditReport(credit, {sqlError}));
                    continue;
                }

                if ( matches.isEmpty() && hasMode )
                {
                    if ( !selectDXCCCreditMatches(credit, PREFIX_CALL_MATCH, false, matches, sqlError) )
                    {
                        stats.errorQSLs.append(formatDXCCCreditReport(credit, {sqlError}));
                        continue;
                    }
                }
            }
        }

        if ( matches.isEmpty() && !credit.dxcc.isEmpty() && canUseDXCCOnlyMatch )
        {
            if ( !selectDXCCCreditMatches(credit, NO_CALL_MATCH, hasMode, matches, sqlError) )
            {
                stats.errorQSLs.append(formatDXCCCreditReport(credit, {sqlError}));
                continue;
            }

            if ( matches.isEmpty() && hasMode )
            {
                if ( !selectDXCCCreditMatches(credit, NO_CALL_MATCH, false, matches, sqlError) )
                {
                    stats.errorQSLs.append(formatDXCCCreditReport(credit, {sqlError}));
                    continue;
                }
            }
        }

        if ( matches.isEmpty() )
        {
            stats.unmatchedQSLs.append(formatDXCCCreditReport(credit, {tr("no matching QSO")}));
            continue;
        }

        QSqlQuery updateQuery;
        if ( !updateQuery.prepare("UPDATE contacts SET credit_granted = :credit_granted WHERE id = :id") )
        {
            stats.errorQSLs.append(formatDXCCCreditReport(credit, {updateQuery.lastError().text()}));
            continue;
        }

        for ( const DXCCCreditMatch &match : static_cast<const QList<DXCCCreditMatch>&>(matches) )
        {
            const QString mergedCredits = mergeCreditValues(match.creditGranted, credit.creditGranted);
            const QString normalizedCurrentCredits = splitCreditValues(match.creditGranted).join(',');

            if ( mergedCredits == normalizedCurrentCredits )
                continue;

            updateQuery.bindValue(":credit_granted", mergedCredits);
            updateQuery.bindValue(":id", match.id);

            if ( !updateQuery.exec() )
            {
                stats.errorQSLs.append(formatDXCCCreditReport(credit,
                                                              {tr("cannot update QSO %1: %2")
                                                                   .arg(match.id)
                                                                   .arg(updateQuery.lastError().text())}));
                continue;
            }

            QStringList details;
            if ( matches.size() > 1 && match.startTime.isValid() )
            {
                details << tr("matched QSO:") + " "
                           + match.startTime.toTimeZone(QTimeZone::utc()).toString("yyyy-MM-dd hh:mm:ss");
            }
            details << tr("credit_granted:") + " " + credit.creditGranted;

            stats.updatedQSOs.append(formatDXCCCreditReport(credit, details));
        }
    }

    emit importPosition(stream.pos());

    this->importEnd();

    emit QSLMergeFinished(stats);
}

void LogFormat::runQSLImport(QSLFrom fromService, const bool *canceled)
{
    FCT_IDENTIFICATION;

    auto reportFormatter = [&](const QDateTime &qsoTime,
                               const QString &callsign,
                               const QString &band,
                               const QString &mode,
                               QStringList addInfo = QStringList(),
                               const QString &stationCallsign = QString())
    {
        if ( !stationCallsign.isEmpty() )
            addInfo.prepend(tr("Station Callsign:") + " " + stationCallsign);

        const QString time = qsoTime.isValid()
                ? qsoTime.toTimeZone(QTimeZone::utc()).toString(locale.formatDateShortWithYYYY()
                                                               + " HH:mm:ss 'UTC'")
                : "-";
        return QString("%1; %2; %3; %4%5 %6").arg(time,
                                                callsign,
                                                band,
                                                mode,
                                                (addInfo.size() > 0 ) ? ";" : "",
                                                addInfo.join(", "));
    };

    auto dxccStateDetails = [&](const QSqlRecord &record,
                                const QString &band,
                                const QString &mode)
    {
        Data *data = Data::instance();

        const bool satellite = record.value("prop_mode").toString().compare(
                                   QLatin1String("SAT"), Qt::CaseInsensitive) == 0;
        const DxccStatus status = satellite
                                  ? data->satelliteDxccStatus(record.value("dxcc").toInt())
                                  : data->dxccStatus(record.value("dxcc").toInt(), band, mode);
        return QStringList{
            satellite ? Data::satelliteDxccStatusToText(status)
                      : tr("DXCC State:") + " " + Data::statusToText(status)
        };
    };

    static QRegularExpression reLeadingZero("^0+");
    QSLMergeStat stats = {QStringList(), QStringList(), QStringList(), QStringList(), 0};
    this->importStart();

    QSqlTableModel model;
    model.setTable("contacts");
    QSqlRecord QSLRecord = model.record(0);
    QSqlDatabase database = QSqlDatabase::database();

    if ( !database.transaction() )
    {
        const QString error = tr("Cannot start QSL import transaction: ")
                + database.lastError().text();
        qWarning() << error;
        this->importEnd();
        emit QSLMergeFailed(error);
        return;
    }

    auto failImport = [&](const QString &error)
    {
        qWarning() << error;
        model.revertAll();
        if ( !database.rollback() )
            qWarning() << "Cannot rollback QSL import transaction:" << database.lastError();
        Data::instance()->clearDXCCStatusCache();
        this->importEnd();
        emit QSLMergeFailed(error);
    };

    // Cache for mode to dxcc group lookups; avoids repeated DB queries for the same
    // mode value when processing large imports (LoTW fallback path only).
    QMap<QString, QString> modeGroupCache;

    while ( true )
    {
        if ( canceled && *canceled )
        {
            failImport(tr("QSL import canceled"));
            return;
        }

        QSLRecord.clearValues();

        if ( !this->importNext(QSLRecord) ) break;

        stats.qsosDownloaded++;

        if ( stats.qsosDownloaded % 100 == 0 )
        {
            emit importPosition(stream.pos());
        }

        // needed later
        const QVariant &call = QSLRecord.value("callsign");
        const QVariant &band = QSLRecord.value("band");
        const QVariant &mode = QSLRecord.value("mode");
        const QVariant &start_time = QSLRecord.value("start_time");
        const QVariant &satName = QSLRecord.value("sat_name");
        const QString stationCallsign = ( fromService == EQSL
                                        ? filterMyCallsign
                                        : QSLRecord.value("station_callsign").toString() ).trimmed();

        /* checking matching fields if they are not empty */
        if ( !start_time.toDateTime().isValid()
             || call.toString().isEmpty()
             || band.toString().isEmpty()
             || mode.toString().isEmpty()
             || ( ( fromService == LOTW || fromService == EQSL ) && stationCallsign.isEmpty() ) )
        {
            qWarning() << "QSL import does not contain all required matching fields";
            qCDebug(runtime) << QSLRecord;
            stats.errorQSLs.append(
                        reportFormatter(start_time.toDateTime(),
                                        call.toString(),
                                        band.toString(),
                                        mode.toString(),
                                        QStringList(),
                                        fromService == LOTW ? stationCallsign : QString()));
            continue;
        }

        const QString startTimeStr = start_time.toDateTime().toTimeZone(QTimeZone::utc()).toString("yyyy-MM-dd hh:mm:ss");

        // Common filter conditions — shared by all match attempts
        QString baseFilter = QString(
            "callsign=upper('%1') AND upper(band)=upper('%2') AND "
            "upper(COALESCE(sat_name, '')) = upper('%3') AND "
            "ABS(STRFTIME('%s', start_time)-"
            "STRFTIME('%s', datetime('%4'))) <= %5 "
        ).arg(call.toString(),
              band.toString(),
              satName.toString(),
              startTimeStr,
              QString::number(fromService == EQSL ? 3600 : 1800));

        if ( fromService == LOTW || fromService == EQSL )
        {
            QString escapedStationCallsign = stationCallsign;
            escapedStationCallsign.replace('\'', QStringLiteral("''"));
            baseFilter += QString(
                " AND upper(COALESCE(NULLIF(TRIM(station_callsign), ''), TRIM(operator))) "
                "= upper('%1')"
            ).arg(escapedStationCallsign);
        }

        // First attempt: exact mode match (used for eQSL; also the fast path for LoTW)
        QString modeFilter = baseFilter + QString(" AND upper(mode)=upper('%1')").arg(mode.toString());
        if ( fromService == EQSL )
        {
            const QString submode = database.driver()->formatValue(QSLRecord.field("submode"));
            modeFilter += QString(" AND upper(COALESCE(submode, '')) = upper(COALESCE(%1, ''))")
                    .arg(submode);
        }
        model.setFilter(modeFilter);
        if ( !model.select() )
        {
            failImport(tr("Cannot match QSL in logbook: ") + model.lastError().text());
            return;
        }

        // eQSL SSB fallback: a missing sideband is compatible with USB or LSB,
        // but explicit sidebands must agree. Keep exact and ambiguous matches intact.
        if ( fromService == EQSL && model.rowCount() == 0
             && mode.toString().compare(QLatin1String("SSB"), Qt::CaseInsensitive) == 0 )
        {
            const QString submode = QSLRecord.value("submode").toString().toUpper();
            QString ssbSubmodeFilter;
            if ( submode.isEmpty() )
                ssbSubmodeFilter = " AND upper(submode) IN ('USB', 'LSB')";
            else if ( submode == QLatin1String("USB") || submode == QLatin1String("LSB") )
                ssbSubmodeFilter = " AND COALESCE(submode, '') = ''";

            if ( !ssbSubmodeFilter.isEmpty() )
            {
                // The successful exact select leaves an active query, so setFilter re-selects it.
                model.setFilter(baseFilter + " AND upper(mode) = 'SSB'" + ssbSubmodeFilter);
                if ( model.lastError().isValid() )
                {
                    failImport(tr("Cannot match QSL in logbook: ") + model.lastError().text());
                    return;
                }
            }
        }

        // LoTW fallback: LoTW confirms QSOs when both sides specify modes in the same
        // group (CW / PHONE / DATA).

        // Two submitted descriptions of a QSO match if

        // https://lotw.arrl.org/lotw-help/frequently-asked-questions/#datamatch
        // your QSO description specifies a callsign that matches the Callsign Certificate specified by the Station Location your QSO partner used to digitally sign the QSO
        // your QSO partner's QSO description specifies a callsign that matches the Callsign Certificate specified by the Station Location you used to digitally sign the QSO
        // both QSO descriptions specify start times within 30 minutes of each other
        // both QSO descriptions specify the same band
        // both QSO descriptions specify the same mode (an exact mode match), or must specify modes belonging to the same Mode Group
        // for satellite QSOs, both QSO descriptions must specify the same satellite, and a propagation mode of SAT
        if ( model.rowCount() != 1 && fromService == LOTW )
        {
            const QString modeStr = mode.toString();
            QString dxccGroup = LotwBase::lotwGroupNameToDxcc(modeStr);

            if ( dxccGroup.isEmpty() )
            {
                if ( !modeGroupCache.contains(modeStr) )
                    modeGroupCache.insert(modeStr, BandPlan::modeToDXCCModeGroup(modeStr));
                dxccGroup = modeGroupCache.value(modeStr);
            }

            if ( !dxccGroup.isEmpty() )
            {
                qCDebug(runtime) << "LoTW: mode group fallback" << mode << "->" << dxccGroup;
                model.setFilter(baseFilter + QString(
                    " AND (SELECT dxcc FROM modes WHERE upper(name)=upper(mode) LIMIT 1) = '%1'"
                ).arg(dxccGroup));
                model.select();
            }
        }

        const bool multipleMatches = model.rowCount() > 1;

        // A LoTW report contains the timestamp of the user's submitted QSO.
        // Use it to disambiguate otherwise valid candidates.
        if ( multipleMatches && fromService == LOTW )
        {
            model.setFilter(model.filter() + QString(
                " AND STRFTIME('%s', start_time) = "
                "STRFTIME('%s', datetime('%1'))"
            ).arg(startTimeStr));
            model.select();
        }
        else if ( multipleMatches && fromService == EQSL )
        {
            // Resolve ambiguous eQSL matches only when one candidate is within 60 seconds.
            // setFilter re-selects the active query without a second explicit select.
            model.setFilter(model.filter() + QString(
                " AND ABS(STRFTIME('%s', start_time) - "
                "STRFTIME('%s', datetime('%1'))) <= 60"
            ).arg(startTimeStr));
            if ( model.lastError().isValid() )
            {
                failImport(tr("Cannot match QSL in logbook: ") + model.lastError().text());
                return;
            }
        }

        if ( model.rowCount() != 1 )
        {
            const QString unmatchedReason = multipleMatches
                    ? tr("Reason: multiple matches")
                    : tr("Reason: no match");

            stats.unmatchedQSLs.append(
                        reportFormatter(start_time.toDateTime(),
                                        call.toString(),
                                        band.toString(),
                                        mode.toString(),
                                        {unmatchedReason},
                                        fromService == LOTW ? stationCallsign : QString()));
            continue;
        }

        /* we have one row for updating */
        /* lets update it */
        QSqlRecord originalRecord = model.record(0);

        switch ( fromService )
        {
        case LOTW:
        {
            /* https://lotw.arrl.org/lotw-help/developer-query-qsos-qsls/?lang=en */
            // always try to update contact from received QSL
            if ( QSLRecord.value("qsl_rcvd").toString() == 'Y' ) // qsl_rcvd is OK because LoTW sends lotw_qsl_rcvd value in qsl_rcvd
            {
                const uint previousDxcc = originalRecord.value("dxcc").toUInt();
                QStringList updatedFields;
                bool callUpdate = false;
                bool newlyReceived = (QSLRecord.value("qsl_rcvd").toString() != originalRecord.value("lotw_qsl_rcvd").toString());

                qCDebug(runtime) << "Attempt to" << (newlyReceived ? "force " : "") << "update QSO" << call.toString()
                                 << band.toString() << start_time.toString();

                auto conditionUpdate = [&](const QString &contactKey,
                                           const QString &qslKey,
                                           bool forceUpdate = false)
                {
                    if ( !QSLRecord.value(qslKey).toString().isEmpty()
                        && ( forceUpdate || originalRecord.value(contactKey).toString().isEmpty() ) )
                    {
                        qCDebug(runtime) << "Updating:" << contactKey
                                         << "to" << QSLRecord.value(qslKey).toString()
                                         << (forceUpdate ? "force update" : "");
                        updatedFields.append(contactKey + "(" + QSLRecord.value(qslKey).toString()  +")");
                        originalRecord.setValue(contactKey, QSLRecord.value(qslKey));
                        return true;
                    }
                    return false;
                };

                auto conditionUpdateSpecial = [&](const QString &contactKey,
                                                  const QString &qslKey,
                                                  bool forceUpdate = false)
                {
                    QString contactValue = originalRecord.value(contactKey).toString();
                    QString QSLValue = QSLRecord.value(qslKey).toString();
                    contactValue.remove(reLeadingZero);
                    QSLValue.remove(reLeadingZero);

                    if ( !QSLValue.isEmpty()
                        && ( forceUpdate || contactValue != QSLValue ) )
                    {
                        qCDebug(runtime) << "Updating:" << contactKey
                                         << "from" << originalRecord.value(contactKey).toString()
                                         << "to" << QSLValue
                                         << (forceUpdate ? "force update" : "");
                        updatedFields.append(contactKey + "(" + QSLRecord.value(qslKey).toString()  +")");
                        originalRecord.setValue(contactKey, QSLValue);
                        return true;
                    }
                    return false;
                };

                auto conditionUpdateChanged = [&](const QString &contactKey,
                                                  const QVariant &qslValue)
                {
                    if ( qslValue.toString().isEmpty()
                         || originalRecord.value(contactKey).toString().compare(
                                qslValue.toString(), Qt::CaseInsensitive) == 0 )
                        return false;

                    qCDebug(runtime) << "Updating:" << contactKey
                                     << "from" << originalRecord.value(contactKey).toString()
                                     << "to" << qslValue.toString();
                    updatedFields.append(contactKey + "(" + qslValue.toString() + ")");
                    originalRecord.setValue(contactKey, qslValue);
                    return true;
                };

                auto mergeCreditUpdate = [&](const QString &contactKey,
                                             const QString &qslKey)
                {
                    const QString qslCredits = QSLRecord.value(qslKey).toString();
                    if ( qslCredits.isEmpty() )
                        return false;

                    const QString currentCredits = originalRecord.value(contactKey).toString();
                    const QString mergedCredits = mergeCreditValues(currentCredits, qslCredits);
                    const QString normalizedCurrentCredits = splitCreditValues(currentCredits).join(',');

                    if ( mergedCredits == normalizedCurrentCredits )
                        return false;

                    qCDebug(runtime) << "Merging:" << contactKey
                                     << "from" << currentCredits
                                     << "with" << qslCredits
                                     << "to" << mergedCredits;
                    updatedFields.append(contactKey + "(" + mergedCredits + ")");
                    originalRecord.setValue(contactKey, mergedCredits);
                    return true;
                };

                callUpdate |= conditionUpdate("lotw_qsl_rcvd", "qsl_rcvd", newlyReceived);
                callUpdate |= conditionUpdate("lotw_qslrdate", "qsl_rdate", newlyReceived);
                callUpdate |= conditionUpdateChanged("dxcc", QSLRecord.value("dxcc"));

                const QString lotwCountry = QSLRecord.value("country").toString();
                callUpdate |= conditionUpdateChanged("country", Data::removeAccents(lotwCountry));
                callUpdate |= conditionUpdateChanged("country_intl", lotwCountry);
                callUpdate |= conditionUpdateChanged("cont", QSLRecord.value("cont"));

                callUpdate |= mergeCreditUpdate("credit_granted", "credit_granted");
                callUpdate |= mergeCreditUpdate("credit_submitted", "credit_submitted");
                callUpdate |= conditionUpdate("pfx", "pfx", newlyReceived);
                callUpdate |= conditionUpdate("iota", "iota", newlyReceived);
                callUpdate |= conditionUpdate("vucc_grids", "vucc_grids", newlyReceived);
                callUpdate |= conditionUpdate("state", "state", newlyReceived);
                callUpdate |= conditionUpdate("cnty", "cnty", newlyReceived);
                callUpdate |= conditionUpdateSpecial("ituz", "ituz", newlyReceived);
                callUpdate |= conditionUpdateSpecial("cqz", "cqz", newlyReceived);

                const QString origGrig = originalRecord.value("gridsquare").toString();
                const Gridsquare dxNewGrid(QSLRecord.value("gridsquare").toString());

                if ( ( newlyReceived
                       ||  origGrig.isEmpty()
                       || ( origGrig.length() < QSLRecord.value("gridsquare").toString().length()
                            && dxNewGrid.isValid()
                            && dxNewGrid.getGrid().contains(origGrig) ) )
                    && !dxNewGrid.getGrid().isEmpty() )
                {
                    const Gridsquare myGrid(originalRecord.value("my_gridsquare").toString());

                    originalRecord.setValue("gridsquare", dxNewGrid.getGrid());

                    double distance;

                    if ( myGrid.distanceTo(dxNewGrid, distance) )
                    {
                        originalRecord.setValue("distance", QVariant(distance));
                    }
                    qCDebug(runtime) << "Updating: grid from " << origGrig << "to" << dxNewGrid.getGrid();
                    updatedFields.append("gridsquare (" + dxNewGrid.getGrid()  +")");
                    callUpdate |= true;
                }

                if ( callUpdate )
                {
                    qCDebug(runtime) << "Calling update for" << call << band << mode << start_time << satName;
                    if ( !model.setRecord(0, originalRecord) )
                    {
                        qCDebug(runtime) << originalRecord;
                        failImport(tr("Cannot update QSO in logbook: ")
                                   + model.lastError().text());
                        return;
                    }

                    if ( !model.submitAll() )
                    {
                        failImport(tr("Cannot update QSO in logbook: ")
                                   + model.lastError().text());
                        return;
                    }
                    Data::instance()->invalidateQSLDXCCStatusCache(
                                {previousDxcc, originalRecord.value("dxcc").toUInt()},
                                originalRecord.value("prop_mode").toString());
                    if ( newlyReceived )
                    {
                        stats.newQSLs.append(
                                    reportFormatter(start_time.toDateTime(),
                                                    call.toString(),
                                                    band.toString(),
                                                    mode.toString(),
                                                    dxccStateDetails(originalRecord,
                                                                     band.toString(),
                                                                     mode.toString()),
                                                    stationCallsign));
                    }
                    else
                        stats.updatedQSOs.append(
                                    reportFormatter(start_time.toDateTime(),
                                                    call.toString(),
                                                    band.toString(),
                                                    mode.toString(),
                                                    updatedFields,
                                                    stationCallsign));
                }
            }
            break;
        }

        case EQSL:
        {
            /* http://www.eqsl.cc/qslcard/DownloadInBox.txt */
            /*   CALL
                 QSO_DATE
                 TIME_ON
                 BAND
                 MODE
                 SUBMODE (tag only present if non-blank)
                 PROP_MODE (tag only present if non-blank)
                 RST_SENT (will be the sender's RST Sent, not yours)
                 RST_RCVD (we do not capture this in uploads, so will normally be 0 length)
                 QSL_SENT (always Y)
                 QSL_SENT_VIA (always E)
                 QSLMSG (if non-null and containing only valid printable ASCII characters)
                 QSLMSG_INTL (if non-null and containing international characters - see ADIF V3 specs)
                 APP_EQSL_SWL (tag only present if sender is SWL and then always Y)
                 APP_EQSL_AG (tag only present if sender has Authenticity Guaranteed status and then always Y)
                 EQSL_AG (current Authenticity Guaranteed status)
                 GRIDSQUARE (tag only present if non-blank and at least 4 long)
            */
            // Unlike LoTW, eQSL data does not refresh other contact fields after
            // the confirmation is received. EQSL_AG is updated whenever provided.
            const bool newlyReceived = originalRecord.value("eqsl_qsl_rcvd").toString() != 'Y';
            const QString eqslAg = QSLRecord.value("eqsl_ag").toString();
            const bool eqslAgChanged = !eqslAg.isEmpty()
                    && originalRecord.value("eqsl_ag").toString() != eqslAg;

            if ( eqslAgChanged )
                originalRecord.setValue("eqsl_ag", eqslAg);

            if ( newlyReceived )
            {
                originalRecord.setValue("eqsl_qsl_rcvd", QSLRecord.value("qsl_sent"));

                originalRecord.setValue("eqsl_qslrdate", QDateTime::currentDateTimeUtc().date().toString("yyyy-MM-dd"));

                Gridsquare dxNewGrid(QSLRecord.value("gridsquare").toString());

                if ( dxNewGrid.isValid()
                     && ( originalRecord.value("gridsquare").toString().isEmpty()
                          ||
                          dxNewGrid.getGrid().contains(originalRecord.value("gridsquare").toString()))
                     )
                {
                    Gridsquare myGrid(originalRecord.value("my_gridsquare").toString());

                    originalRecord.setValue("gridsquare", dxNewGrid.getGrid());

                    double distance;

                    if ( myGrid.distanceTo(dxNewGrid, distance) )
                    {
                        originalRecord.setValue("distance", QVariant(distance));
                    }
                }

                const QString &prevValue = originalRecord.value("qslmsg_rcvd").toString();
                const QString &newValue = QSLRecord.value("qslmsg").toString();

                if ( !newValue.isEmpty() )
                    originalRecord.setValue("qslmsg_rcvd", prevValue.isEmpty() ? "eQSL: " + newValue : prevValue + "| eQSL: " + newValue);

                // temporary removed - ADIF 3.1.5 has no INTL equivalent for qslmsg_rcvd
                //originalRecord.setValue("qslmsg_int", QSLRecord.value("qslmsg_int"));

                // QSL_RCVD_VIA belongs to the paper QSL_RCVD status. eQSL
                // confirmations are tracked separately in EQSL_QSL_RCVD.
            }

            if ( !newlyReceived && !eqslAgChanged )
                break;

            if ( !model.setRecord(0, originalRecord) )
            {
                qCDebug(runtime) << originalRecord;
                failImport(tr("Cannot update QSO in logbook: ")
                           + model.lastError().text());
                return;
            }

            if ( !model.submitAll() )
            {
                failImport(tr("Cannot update QSO in logbook: ")
                           + model.lastError().text());
                return;
            }

            Data::instance()->invalidateQSLDXCCStatusCache(
                        {originalRecord.value("dxcc").toUInt()},
                        originalRecord.value("prop_mode").toString());
            if ( newlyReceived )
            {
                stats.newQSLs.append(reportFormatter(start_time.toDateTime(),
                                                     call.toString(),
                                                     band.toString(),
                                                     mode.toString(),
                                                     dxccStateDetails(originalRecord,
                                                                      band.toString(),
                                                                      mode.toString())));
            }
            else
            {
                stats.updatedQSOs.append(
                            reportFormatter(start_time.toDateTime(),
                                            call.toString(),
                                            band.toString(),
                                            mode.toString(),
                                            {QStringLiteral("EQSL_AG: ") + eqslAg}));
            }

            break;
        }

        default:
            qCDebug(runtime) << "Unknown QSL import";
        }
    }

    emit importPosition(stream.pos());

    if ( canceled && *canceled )
    {
        failImport(tr("QSL import canceled"));
        return;
    }

    if ( !database.commit() )
    {
        const QString error = tr("Cannot commit QSL updates: ")
                + database.lastError().text();
        failImport(error);
        return;
    }

    this->importEnd();

    emit QSLMergeFinished(stats);
}

long LogFormat::runExport()
{
    FCT_IDENTIFICATION;

    this->exportStart();

    QSqlQuery query;

    QString queryStmt = QString("SELECT %1 FROM contacts WHERE %2 ORDER BY start_time ASC").arg(exportedFields.join(", "), getWhereClause());

    qCDebug(runtime) << queryStmt;

    if ( ! query.prepare(queryStmt) )
    {
        qWarning() << "Cannot prepare select statement";
        return 0;
    }

    bindWhereClause(query);

    if ( ! query.exec() )
    {
        qWarning() << "Cannot execute select statement" << query.lastError();
        return 0;
    }

    long count = 0L;

    /* following 3 lines are a workaround - SQLite does not
     * return a correct value for QSqlQuery.size
     */
    int rows = (query.last()) ? query.at() + 1 : 0;
    query.first();
    query.previous();

    while (query.next())
    {
        this->exportContact(query.record());
        count++;
        if (count % 100 == 0)
        {
            emit exportProgress((int)(count * 100 / rows));
        }
    }

    emit exportProgress(100);

    this->exportEnd();
    return count;
}

long LogFormat::runExport(const QList<QSqlRecord> &selectedQSOs)
{
    FCT_IDENTIFICATION;

    this->exportStart();

    long count = 0L;
    for (const QSqlRecord &qso: selectedQSOs)
    {
        QSqlRecord contactRecord;

        if ( exportedFields.first() != "*" )
        {
            for ( const QString& fieldName : static_cast<const QStringList&>(exportedFields) )
            {
                contactRecord.append(qso.field(fieldName));
            }
        }
        else
        {
            contactRecord = qso;
        }
        this->exportContact(contactRecord);
        count++;
        if ( count % 10 == 0 )
        {
            emit exportProgress((int)(count * 100 / selectedQSOs.size()));
        }
    }

    emit exportProgress(100);
    emit finished(count);
    this->exportEnd();
    return count;
}

bool LogFormat::isDateRange() {
    FCT_IDENTIFICATION;

    return !filterStartDate.isNull() && !filterEndDate.isNull();
}

bool LogFormat::inDateRange(QDate date) {
    FCT_IDENTIFICATION;

    qCDebug(function_parameters)<<date;

    return date >= filterStartDate && date <= filterEndDate;
}

QString LogFormat::importLogSeverityToString(ImportLogSeverity severity)
{
    switch ( severity )
    {
    case ERROR_SEVERITY:
        return tr("Error") + " - ";
        break;
    case WARNING_SEVERITY:
        return tr("Warning") + " - ";
        break;
    case INFO_SEVERITY:
    default: //NOTHING
        ;
    }

    return QString();
}

void LogFormat::writeImportLog(QTextStream &errorLogStream, ImportLogSeverity severity, const QString &msg)
{
    FCT_IDENTIFICATION;

    errorLogStream << importLogSeverityToString(severity) << msg << "\n";
}

void LogFormat::writeImportLog(QTextStream& errorLogStream,
                               ImportLogSeverity severity,
                               unsigned long *error,
                               unsigned long *warning,
                               const unsigned long recordNo,
                               const QSqlRecord &record,
                               const QString &msg)
{
    FCT_IDENTIFICATION;

    errorLogStream << QString("[QSO#%1]: ").arg(recordNo)
                   << importLogSeverityToString(severity)
                   << msg
                   << QString(" (%1; %2; %3)").arg(record.value("start_time").toDateTime().toTimeZone(QTimeZone::utc()).toString(locale.formatDateShortWithYYYY()),
                                                   record.value("callsign").toString(),
                                                   record.value("mode").toString())
                   << "\n";
    switch (severity)
    {
    case WARNING_SEVERITY: (*warning)++; break;
    case ERROR_SEVERITY: (*error)++; break;
    case INFO_SEVERITY: break;
    }
}
