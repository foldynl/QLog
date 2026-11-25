#ifndef NETWORKREPLYERROR_H
#define NETWORKREPLYERROR_H

#include <QMetaEnum>
#include <QNetworkReply>

inline QString formatNetworkReplyError(const QNetworkReply *reply, int statusCode)
{
    // Qt can embed the full request URL, including credentials, in errorString().
    QString reason;
    if ( statusCode < 200 || statusCode >= 300 )
        reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
    if ( reason.isEmpty() && reply->error() != QNetworkReply::NoError )
        reason = QString::fromLatin1(QMetaEnum::fromType<QNetworkReply::NetworkError>().valueToKey(reply->error()));

    if ( statusCode > 0 )
        return reason.isEmpty() ? QObject::tr("HTTP %1").arg(statusCode)
                                : QObject::tr("HTTP %1: %2").arg(QString::number(statusCode), reason);
    return reason.isEmpty() ? QObject::tr("Missing HTTP status code")
                            : QObject::tr("Network error: %1").arg(reason);
}

#endif // NETWORKREPLYERROR_H
