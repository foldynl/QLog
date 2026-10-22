#ifndef QLOG_DATA_STATIONPROFILE_H
#define QLOG_DATA_STATIONPROFILE_H

#include <QMetaType>
#include <QString>
#include <QObject>
#include <QDataStream>
#include <QVariant>
#include <QMap>
#include <QList>

#include "data/ProfileManager.h"

class RuntimeProvider;
class QSqlRecord;

class StationProfile
{

public:
    StationProfile() : ituz(0), cqz(0), dxcc(0) {};

    QString profileName;
    QString callsign;
    QString locator;
    QString operatorName;
    QString operatorCallsign;
    QString qthName;
    QString iota;
    QString pota;
    QString sota;
    QString sig;
    QString sigInfo;
    QString vucc;
    QString wwff;
    int ituz;
    int cqz;
    int dxcc;
    QString country;
    QString county;
    QString darcDOK;

    bool operator== (const StationProfile &profile);
    bool operator!= (const StationProfile &profile);

    QString toHTMLString() const;
    QString getContactInnerJoin() const;
    static StationProfile fromRecord(const QSqlRecord &record);

private:
    friend QDataStream& operator<<(QDataStream& out, const StationProfile& v);
    friend QDataStream& operator>>(QDataStream& in, StationProfile& v);
};

Q_DECLARE_METATYPE(StationProfile)

class StationProfilesManager : public ProfileManagerSQL<StationProfile>
{
    Q_OBJECT

public:

    explicit StationProfilesManager();
    ~StationProfilesManager() {};

    static StationProfilesManager* instance()
    {
        static StationProfilesManager instance;
        return &instance;
    };
    void save();
    RuntimeProvider *getRuntimeProvider() const;
    StationProfile findByCallsign(const QString &callsign);
    QList<StationProfile> findMatchingProfiles(const QString &callsign,
                                               const QString &locator);

private:
    RuntimeProvider *statusProvider;
};


#endif // QLOG_DATA_STATIONPROFILE_H
