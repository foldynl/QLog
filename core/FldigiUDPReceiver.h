#ifndef QLOG_CORE_FLDIGIUDPRECEIVER_H
#define QLOG_CORE_FLDIGIUDPRECEIVER_H

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QSqlRecord>

class QUdpSocket;

class FldigiUDPReceiver : public QObject
{
    Q_OBJECT

public:
    explicit FldigiUDPReceiver(QObject *parent = nullptr);

    static quint16 getConfigPort();
    static void saveConfigPort(quint16 port);
    static QString getConfigExtraPorts();
    static void saveConfigExtraPorts(const QString &ports);

signals:
    void addContact(QSqlRecord);
    void testMessageReceived();

public slots:
    void reloadSetting();

private:
    void openPorts();
    void bindSocket(QUdpSocket *socket, quint16 port);
    void readPendingDatagrams(quint16 localPort);
    void processDatagram(QByteArray data);

    QHash<quint16, QUdpSocket *> sockets; // listening port -> socket

    static const int DEFAULT_PORT = 9876;
};

#endif // QLOG_CORE_FLDIGIUDPRECEIVER_H
