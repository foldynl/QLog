#include "GenericQSOUploader.h"
#include <QNetworkReply>
#include <QTextStream>
#include "core/debug.h"
#include "logformat/AdiFormat.h"

MODULE_IDENTIFICATION("qlog.service.genericqsouploader");

GenericQSOUploader::GenericQSOUploader(const QStringList &uploadedFields, QObject *parent,
                                       QNetworkAccessManager *network)
    : QObject{parent},
      nam(network ? network : new QNetworkAccessManager),
      uploadedFields(uploadedFields)
{
    FCT_IDENTIFICATION;

    nam->setParent(this);
    connect(nam, &QNetworkAccessManager::finished, this, &GenericQSOUploader::processReply);
}

const QByteArray GenericQSOUploader::generateADIF(const QList<QSqlRecord> &qsos, QMap<QString, QString> *applTags)
{
    QByteArray data;
    QTextStream stream(&data, QIODevice::ReadWrite);
    AdiFormat adi(stream);

    adi.exportStart();

    for ( const QSqlRecord &qso : qsos )
        adi.exportContact(stripRecord(qso), applTags);

    adi.exportEnd();
    stream.flush();
    return data;
}

const QSqlRecord GenericQSOUploader::stripRecord(const QSqlRecord &inRecord)
{
    if ( uploadedFields.isEmpty() )
        return inRecord;

    QSqlRecord ret;

    for ( int i = 0; i < inRecord.count(); i++ )
    {
        QSqlField curr = inRecord.field(i);
        if ( uploadedFields.contains(curr.name()) )
            ret.append(curr);
    }
    return ret;
}
