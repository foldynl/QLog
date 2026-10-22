#ifndef QLOG_SERVICE_UPLOADSTATUSMONITOR_H
#define QLOG_SERVICE_UPLOADSTATUSMONITOR_H

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include "UploadSelection.h"

class UploadStatusMonitor : public QObject
{
    Q_OBJECT
public:
    using ServiceID = UploadSelection::ServiceID;
    enum ScopeKind { UNRESTRICTED, PROFILE, CALLSIGN };
    enum State { UPDATING, READY, UNAVAILABLE };

    struct Configuration
    {
        QSet<ServiceID> services;
        ScopeKind scope = UNRESTRICTED;
        QString profileName;
        QString callsign;
        QString gridsquare;
    };

    struct ServiceStatus
    {
        ServiceID service = UploadSelection::UNKNOWN;
        State state = UPDATING;
        qulonglong pending = 0;
        QString reason;
    };

    struct Snapshot
    {
        Configuration configuration;
        // Rich text: compact summary, then optional <br/> and shared profile details.
        QString scopeDescription;
        QList<ServiceStatus> services;
    };

    explicit UploadStatusMonitor(QObject *parent = nullptr);
    const Snapshot &snapshot() const;
    static bool loadConfiguration(Configuration &configuration);
    static bool saveConfiguration(const Configuration &configuration);
    static QString describeScope(const Configuration &configuration);

public slots:
    void reloadConfiguration();
    void requestRefresh();

signals:
    void snapshotChanged(const UploadStatusMonitor::Snapshot &snapshot);

private:
    Snapshot current;
    QTimer timer;
    bool counting = false;
    bool missingWavelogStatus = false;
    qlonglong cursor = 0;
    qlonglong upperId = 0;
    int changeCounter = 0;
    int dataVersion = 0;
    QString fromClause;
    QString scopeCondition;
    QVariantMap scopeBindings;
    QMap<ServiceID, qulonglong> counts;

    void countBatch();
    void fail(const QString &reason);
    bool readVersion(int &version) const;
    static bool readState(bool &transactionActive, int &changeCounter);
    static bool decodeConfiguration(const QVariantMap &stored, Configuration &configuration);
    static bool resolveScope(const Configuration &configuration, QString &description,
                             QString &from, QString &condition, QVariantMap &bindings);
};

#endif
