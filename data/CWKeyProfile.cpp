#include <QSqlQuery>
#include <QSqlError>

#include "CWKeyProfile.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.data.cwkeyprofile");

QDataStream& operator<<(QDataStream& out, const CWKeyProfile& v)
{

    out << v.profileName
        << v.model
        << v.defaultSpeed
        << v.keyMode
        << v.portPath
        << v.baudrate
        << v.hostname
        << v.netport
        << v.paddleSwap
        << v.paddleOnlySidetone
        << v.sidetoneFrequency;

    return out;
}

QDataStream& operator>>(QDataStream& in, CWKeyProfile& v)
{
    in >> v.profileName;
    in >> v.model;
    in >> v.defaultSpeed;
    in >> v.keyMode;
    in >> v.portPath;
    in >> v.baudrate;
    in >> v.hostname;
    in >> v.netport;
    in >> v.paddleSwap;
    in >> v.paddleOnlySidetone;
    in >> v.sidetoneFrequency;

    return in;
}

CWKeyProfilesManager::CWKeyProfilesManager() :
    ProfileManagerSQL<CWKeyProfile>("cwkey_profiles")
{
    FCT_IDENTIFICATION;

    QSqlQuery profileQuery;

    if ( ! profileQuery.prepare("SELECT profile_name, model, default_speed, "
                                "       key_mode, port_pathname, baudrate, hostname, netport, paddle_swap, paddle_only_sidetone, sidetone_frequency "
                                "FROM cwkey_profiles") )
    {
        qWarning()<< "Cannot prepare select";
    }

    if ( profileQuery.exec() )
    {
        while (profileQuery.next())
        {
            CWKeyProfile profileDB;
            profileDB.profileName = profileQuery.value(0).toString();
            profileDB.model =  CWKey::intToTypeID(profileQuery.value(1).toInt());
            profileDB.defaultSpeed = profileQuery.value(2).toInt();
            profileDB.keyMode = CWKey::intToModeID(profileQuery.value(3).toInt());
            profileDB.portPath =  profileQuery.value(4).toString();
            profileDB.baudrate =  profileQuery.value(5).toUInt();
            profileDB.hostname =  profileQuery.value(6).toString();
            profileDB.netport =  profileQuery.value(7).toUInt();
            profileDB.paddleSwap = profileQuery.value(8).toBool();
            profileDB.paddleOnlySidetone = profileQuery.value(9).toBool();
            profileDB.sidetoneFrequency = profileQuery.value(10).toInt();

            addProfile(profileDB.profileName, profileDB);
        }
    }
    else
    {
        qInfo() << "CW Key Profile DB select error " << profileQuery.lastError().text();
    }
}

void CWKeyProfilesManager::save()
{
    FCT_IDENTIFICATION;

    QSqlQuery deleteQuery;
    QSqlQuery insertQuery;

    if ( ! deleteQuery.prepare("DELETE FROM cwkey_profiles") )
    {
        qWarning() << "Cannot prepare Delete statement";
        return;
    }

    if ( ! insertQuery.prepare("INSERT INTO cwkey_profiles(profile_name, model, default_speed, key_mode, port_pathname, baudrate, hostname, netport, paddle_swap, paddle_only_sidetone, sidetone_frequency) "
                        "VALUES (:profile_name, :model, :default_speed, :key_mode, :port_pathname, :baudrate, :hostname, :netport, :paddle_swap, :paddle_only_sidetone, :sidetone_frequency)") )
    {
        qWarning() << "Cannot prepare Insert statement";
        return;
    }

    if ( deleteQuery.exec() )
    {
        const QStringList &keys = profileNameList();
        for ( const QString &key: keys )
        {
            const CWKeyProfile &cwKeyProfile = getProfile(key);

            insertQuery.bindValue(":profile_name", key);
            insertQuery.bindValue(":model", cwKeyProfile.model);
            insertQuery.bindValue(":default_speed", cwKeyProfile.defaultSpeed);
            insertQuery.bindValue(":key_mode", cwKeyProfile.keyMode);
            insertQuery.bindValue(":port_pathname", cwKeyProfile.portPath);
            insertQuery.bindValue(":baudrate", cwKeyProfile.baudrate);
            insertQuery.bindValue(":hostname", cwKeyProfile.hostname);
            insertQuery.bindValue(":netport", cwKeyProfile.netport);
            insertQuery.bindValue(":paddle_swap", cwKeyProfile.paddleSwap);
            insertQuery.bindValue(":paddle_only_sidetone", cwKeyProfile.paddleOnlySidetone);
            insertQuery.bindValue(":sidetone_frequency", cwKeyProfile.sidetoneFrequency);

            if ( ! insertQuery.exec() )
            {
                qInfo() << "CW Key Profile DB insert error " << insertQuery.lastError().text() << insertQuery.lastQuery();
            }
        }
    }
    else
    {
        qInfo() << "CW Key Profile DB delete error " << deleteQuery.lastError().text();
    }

    saveCurProfile1();
}

bool CWKeyProfile::operator==(const CWKeyProfile &profile) const
{
    FCT_IDENTIFICATION;
    return (profile.profileName == this->profileName
            && profile.model == this->model
            && profile.defaultSpeed == this->defaultSpeed
            && profile.keyMode == this->keyMode
            && profile.portPath == this->portPath
            && profile.baudrate == this->baudrate
            && profile.hostname == this->hostname
            && profile.netport == this->netport
            && profile.paddleSwap == this->paddleSwap
            && profile.paddleOnlySidetone == this->paddleOnlySidetone
            && profile.sidetoneFrequency == this->sidetoneFrequency);
}

bool CWKeyProfile::operator!=(const CWKeyProfile &profile) const
{
    FCT_IDENTIFICATION;
    return !operator==(profile);
}
