#include <QBuffer>
#include <QNetworkDatagram>
#include <QPointer>
#include <QSqlTableModel>
#include <QTextStream>
#include <QUdpSocket>

#include "FldigiUDPReceiver.h"
#include "LogParam.h"
#include "data/HostsPortString.h"
#include "debug.h"
#include "logformat/AdiFormat.h"

MODULE_IDENTIFICATION("qlog.core.fldigiudpreceiver");

FldigiUDPReceiver::FldigiUDPReceiver(QObject *parent)
    : QObject(parent)
{
    FCT_IDENTIFICATION;

    openPorts();
}

quint16 FldigiUDPReceiver::getConfigPort()
{
    FCT_IDENTIFICATION;

    return LogParam::getNetworkFldigiUDPListenerPort(DEFAULT_PORT);
}

void FldigiUDPReceiver::saveConfigPort(quint16 port)
{
    FCT_IDENTIFICATION;

    LogParam::setNetworkFldigiUDPListenerPort(port);
}

QString FldigiUDPReceiver::getConfigExtraPorts()
{
    FCT_IDENTIFICATION;

    return LogParam::getNetworkFldigiUDPListenerExtraPorts();
}

void FldigiUDPReceiver::saveConfigExtraPorts(const QString &ports)
{
    FCT_IDENTIFICATION;

    LogParam::setNetworkFldigiUDPListenerExtraPorts(ports);
}

void FldigiUDPReceiver::openPorts()
{
    FCT_IDENTIFICATION;

    const QList<quint16> ports = HostsPortString::portList(QString::number(getConfigPort())
                                                           + ' ' + getConfigExtraPorts());
    qCDebug(runtime) << "Listen ports" << ports;

    const QList<quint16> openedPorts = sockets.keys();
    for ( quint16 port : openedPorts )
    {
        if ( ports.contains(port) )
            continue;

        QUdpSocket *socket = sockets.take(port);
        socket->close();
        socket->deleteLater();
    }

    for ( quint16 port : ports )
    {
        QUdpSocket *socket = sockets.value(port);
        if ( !socket )
        {
            socket = new QUdpSocket(this);
            connect(socket, &QUdpSocket::readyRead, this, [this, port]()
            {
                readPendingDatagrams(port);
            });
            sockets.insert(port, socket);
        }
        bindSocket(socket, port);
    }
}

void FldigiUDPReceiver::bindSocket(QUdpSocket *socket, quint16 port)
{
    FCT_IDENTIFICATION;

    if ( socket->state() == QAbstractSocket::BoundState )
        socket->close();

    if ( !socket->bind(QHostAddress::Any, port) )
        qWarning() << "Cannot bind the FLDigi ADIF UDP port" << port;
    else
        qCDebug(runtime) << "Listening for FLDigi ADIF UDP on port" << port;
}

void FldigiUDPReceiver::readPendingDatagrams(quint16 localPort)
{
    FCT_IDENTIFICATION;

    // a settings reload during the processing can remove the socket
    const QPointer<QUdpSocket> socket = sockets.value(localPort);

    while ( socket && socket->hasPendingDatagrams() )
        processDatagram(socket->receiveDatagram().data());
}

void FldigiUDPReceiver::processDatagram(QByteArray data)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << data;

    if ( data.startsWith("<FLDIGI_TEST:") )
    {
        emit testMessageReceived();
        return;
    }

    QSqlTableModel model;
    model.setTable("contacts");
    model.removeColumn(model.fieldIndex("id"));

    QSqlRecord record = model.record(0);

    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);

    QTextStream in(&buffer);
    AdiFormat adif(in);

    if ( adif.importNext(record) )
        emit addContact(record);
}

void FldigiUDPReceiver::reloadSetting()
{
    FCT_IDENTIFICATION;

    openPorts();
}
