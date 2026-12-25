#include <QRegularExpression>
#include <QNetworkInterface>
#include "HostsPortString.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.core.hostsportstring");

const QRegularExpression HostsPortString::hostsPortRegEx()
{
    return QRegularExpression("^((((25[0-5]|(2[0-4]|1[0-9]|[1-9]|)[0-9])\\.?\\b){4}):[0-9]{1,5}\\s*)+$");
}

QList<quint16> HostsPortString::portList(const QString &portsString)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << portsString;

    QList<quint16> ports;
    const QStringList portTokens = portsString.simplified().split(' ');

    for ( const QString &portToken : portTokens )
    {
        bool isPortOK = false;
        const quint16 port = portToken.toUShort(&isPortOK);

        if ( isPortOK && port > 0 && !ports.contains(port) )
            ports << port;
    }

    return ports;
}

HostsPortString::HostsPortString(const QString &addressesString, QObject *parent) :
    QObject(parent)
{
    FCT_IDENTIFICATION;

    qDebug(function_parameters) << addressesString;

    if ( addressesString.isEmpty() )
    {
        return;
    }

    const QStringList &addressTokens = addressesString.split(" ");

    for ( const QString &addrToken : addressTokens )
    {
        qCDebug(runtime) << "Processing address " << addrToken;

        QStringList addressPair = addrToken.split(":");

        if ( addressPair.size() == 2 )
        {
            bool isPortOK = false;
            uint port = addressPair.at(1).toUInt(&isPortOK);

            if ( isPortOK && port < 65536 )
            {
                qCDebug(runtime) << "Adding address" << addrToken;
                addressList << HostPortAddress(addressPair.at(0), port);
            }
            else
            {
                qCInfo(runtime) << "Malformed port "<< addressPair.at(1) << "for address " << addrToken << " - skipping";
            }
        }
        else
        {
            qCInfo(runtime) << "Malformed address " << addrToken << " - skipping";
        }
    }
}

bool HostsPortString::hasLocalIPWithPort(int port) const
{
    FCT_IDENTIFICATION;

    qDebug(function_parameters) << port;

    QList<QHostAddress> localAddresses = QNetworkInterface::allAddresses();
    localAddresses.append(QHostAddress("0.0.0.0"));

    qCDebug(runtime) << "My IPs:" << localAddresses;

    for ( const QHostAddress& addr : static_cast<const QList<QHostAddress>&>(localAddresses) )
        if ( addressList.contains(HostPortAddress(addr, port)) )
            return true;

    return false;
}

QList<HostPortAddress> HostsPortString::getAddrList() const
{
    FCT_IDENTIFICATION;

    return addressList;
}

HostPortAddress::HostPortAddress(const QString &hostAddress, quint16 hostPort) :
    QHostAddress(hostAddress),
    port(hostPort)
{
    FCT_IDENTIFICATION;

}

HostPortAddress::HostPortAddress(const QHostAddress &host, quint16 port) :
    QHostAddress(host),
    port(port)
{
    FCT_IDENTIFICATION;
}

void HostPortAddress::setPort(quint16 hostPort)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << hostPort;

    port = hostPort;
}

quint16 HostPortAddress::getPort() const
{
    FCT_IDENTIFICATION;

    return port;
}

bool HostPortAddress::operator==(const HostPortAddress &other) const
{
    return QHostAddress::operator==(other) && port == other.port;
}
