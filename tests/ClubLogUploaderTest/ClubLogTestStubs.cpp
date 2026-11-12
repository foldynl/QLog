#include "core/CredentialStore.h"
#include "core/LogParam.h"
#include "data/Data.h"

bool instantUploadEnabled = true;

CredentialRegistry &CredentialRegistry::instance()
{
    static CredentialRegistry registry;
    return registry;
}

void CredentialRegistry::add(const QString &, const std::function<QList<CredentialDescriptor>()> &)
{
}

CredentialStore::CredentialStore(QObject *parent) : QObject(parent)
{
}

QString CredentialStore::getPassword(const QString &, const QString &, bool *)
{
    return QStringLiteral("test-password");
}

int CredentialStore::savePassword(const QString &, const QString &, const QString &)
{
    return 0;
}

bool CredentialStore::deletePassword(const QString &, const QString &)
{
    return true;
}

QString LogParam::getClublogLogbookReqEmail()
{
    return QStringLiteral("test@example.com");
}

void LogParam::setClublogLogbookReqEmail(const QString &)
{
}

bool LogParam::getClublogUploadImmediatelyEnabled()
{
    return instantUploadEnabled;
}

void LogParam::setClublogUploadImmediatelyEnabled(bool enabled)
{
    instantUploadEnabled = enabled;
}

QString Data::safeQueryString(const QUrlQuery &)
{
    return QString();
}
