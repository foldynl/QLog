#include <QCache>
#include "CallbookManager.h"
#include "core/debug.h"
#include "service/hamqth/HamQTH.h"
#include "service/qrzcom/QRZ.h"
#include "data/Callsign.h"
#include "LogParam.h"

MODULE_IDENTIFICATION("qlog.ui.callbookmanager");

CallbookManager::CallbookManager(QObject *parent)
    : QObject{parent},
    primaryCallbookAuthSuccess(false),
    secondaryCallbookAuthSuccess(false)
{
    FCT_IDENTIFICATION;

    initCallbooks();
}

void CallbookManager::queryCallsign(const QString &callsign)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << callsign;

    if ( currentQueryCallsign == callsign
         && ((primaryCallbook && primaryCallbook->hasPendingQuery())
             || (secondaryCallbook && secondaryCallbook->hasPendingQuery())) )
        return;

    if ( !currentQueryCallsign.isEmpty() )
        abortQuery();

    if ( const CallbookResponseData *cached = queryCache.object(callsign) )
    {
        emit callsignResult(*cached);
        return;
    }

    if ( !callsign.isEmpty() && !primaryCallbook.isNull() )
    {
        currentQueryCallsign = callsign;
        primaryCallbook->queryCallsign(currentQueryCallsign);
    }
    else
        emit callsignNotFound(callsign);
}

bool CallbookManager::isActive()
{
    FCT_IDENTIFICATION;

    bool ret = primaryCallbookAuthSuccess || secondaryCallbookAuthSuccess;
    qCDebug(runtime) << ret;
    return ret;
}

GenericCallbook *CallbookManager::createCallbook(const QString &callbookID)
{
    FCT_IDENTIFICATION;

    GenericCallbook *ret = nullptr;

    if (callbookID == HamQTHCallbook::CALLBOOK_NAME )
    {
        ret = new HamQTHCallbook(this);
    }
    else if ( callbookID == QRZCallbook::CALLBOOK_NAME )
    {
        ret = new QRZCallbook(this);
    }

    if ( ret )
    {
        connect(ret, &GenericCallbook::callsignResult, this, &CallbookManager::processCallsignResult);
    }

    return ret;
}

void CallbookManager::initCallbooks()
{
    FCT_IDENTIFICATION;

    for ( GenericCallbook *callbook : {primaryCallbook.data(), secondaryCallbook.data()} )
    {
        if ( !callbook )
            continue;

        disconnect(callbook, nullptr, this, nullptr);
        callbook->abortQuery();
        callbook->deleteLater();
    }

    primaryCallbookAuthSuccess = false;
    secondaryCallbookAuthSuccess = false;

    queryCache.clear();
    currentQueryCallsign = QString();

    primaryCallbook = createCallbook(LogParam::getPrimaryCallbook(GenericCallbook::CALLBOOK_NAME));
    secondaryCallbook = createCallbook(LogParam::getSecondaryCallbook(GenericCallbook::CALLBOOK_NAME));

    if ( !primaryCallbook.isNull() )
    {
        connect(primaryCallbook, &GenericCallbook::callsignNotFound, this, &CallbookManager::primaryCallbookCallsignNotFound);
        connect(primaryCallbook, &GenericCallbook::loginFailed, this, [this]()
        {
            primaryCallbookAuthSuccess = false;
            emit loginFailed(primaryCallbook->getDisplayName());
        });
        connect(primaryCallbook, &GenericCallbook::lookupError, this, [this](const QString &error)
        {
            const QPointer<GenericCallbook> callbook = primaryCallbook;
            const QString callsign = currentQueryCallsign;
            if ( callsign.isEmpty() )
                return;

            emit lookupError(callbook->getDisplayName()
                             + " - " + error
                             + ((!secondaryCallbook.isNull()) ? tr("<p>The secondary callbook will be used</p>") : ""));
            if ( callbook && callbook == primaryCallbook && !callbook->hasPendingQuery() )
                primaryCallbookCallsignNotFound(callsign);
        });
        primaryCallbookAuthSuccess = true;
    }

    if ( !secondaryCallbook.isNull() )
    {
        connect(secondaryCallbook, &GenericCallbook::callsignNotFound, this, &CallbookManager::secondaryCallbookCallsignNotFound);
        connect(secondaryCallbook, &GenericCallbook::loginFailed, this, [this]()
        {
            secondaryCallbookAuthSuccess = false;
            emit loginFailed(secondaryCallbook->getDisplayName());
        });
        connect(secondaryCallbook, &GenericCallbook::lookupError, this, [this](const QString &error)
        {
            const QPointer<GenericCallbook> callbook = secondaryCallbook;
            const QString callsign = currentQueryCallsign;
            if ( callsign.isEmpty() )
                return;

            emit lookupError(callbook->getDisplayName() + " - " + error);
            if ( callbook && callbook == secondaryCallbook && !callbook->hasPendingQuery() )
                secondaryCallbookCallsignNotFound(callsign);
        });
        secondaryCallbookAuthSuccess = true;
    }
}

void CallbookManager::abortQuery()
{
    FCT_IDENTIFICATION;

    currentQueryCallsign.clear();
    if ( ! primaryCallbook.isNull() ) primaryCallbook->abortQuery();
    if ( ! secondaryCallbook.isNull() ) secondaryCallbook->abortQuery();
}

void CallbookManager::primaryCallbookCallsignNotFound(const QString &notFoundCallsign)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << notFoundCallsign;

    if ( currentQueryCallsign.isEmpty() || notFoundCallsign != currentQueryCallsign )
        return;

    if ( secondaryCallbook.isNull() )
    {
        currentQueryCallsign.clear();
        emit callsignNotFound(notFoundCallsign);
        return;
    }

    qCDebug(runtime) << "Callsign not found - primary - trying the secondary callbook";

    secondaryCallbook->queryCallsign(notFoundCallsign);
}

void CallbookManager::secondaryCallbookCallsignNotFound(const QString &notFoundCallsign)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << notFoundCallsign;

    if ( currentQueryCallsign.isEmpty() || notFoundCallsign != currentQueryCallsign )
        return;

    qCDebug(runtime) << "Callsign not found - secondary ";

    currentQueryCallsign.clear();
    emit callsignNotFound(notFoundCallsign);
}

void CallbookManager::processCallsignResult(const CallbookResponseData &data)
{
    FCT_IDENTIFICATION;

    if ( currentQueryCallsign.isEmpty() || data.call.isEmpty() )
        return;

    queryCache.insert(data.call, new CallbookResponseData(data));

    // Callbook returned queried callsign
    if ( data.call == currentQueryCallsign )
    {
        currentQueryCallsign.clear();
        emit callsignResult(data);
        return;
    }

    Callsign queryCall(currentQueryCallsign);

    if ( ! queryCall.isValid() )
    {
        qCDebug(runtime) << "Query callsign is not valid " << currentQueryCallsign;
        return;
    }

    // If not exists full match record for example for SP/OK1xxx in a callbook
    // then callbooks return a partial result (usually base callsign) OK1xxx. In this case, QLog
    // takes only selected fields from the callbook response.

    if ( queryCall.getBase() == data.call )
    {
        qCDebug(runtime) << "Partial match for result - forwarding limited set of information";

        CallbookResponseData newData;

        newData.call = currentQueryCallsign;
        newData.fname = data.fname;
        newData.lname = data.lname;
        newData.lic_year = data.lic_year;
        newData.qsl_via = data.qsl_via;
        newData.email = data.email;
        newData.born = data.born;
        newData.url = data.url;
        newData.name_fmt = data.name_fmt;
        newData.nick = data.nick;
        newData.image_url = data.image_url;

        queryCache.insert(newData.call, new CallbookResponseData(newData));
        currentQueryCallsign.clear();
        emit callsignResult(newData);
    }
}

QCache<QString, CallbookResponseData> CallbookManager::queryCache(100);
