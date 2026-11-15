#include <QTest>
#include "core/CredentialStore.h"
#include "core/LogParam.h"
#include "core/QSLStorage.h"
#include "data/Data.h"
#include "logformat/LogFormat.h"

QTemporaryDir tempDir;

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

QString LogParam::getEQSLLogbookUsername()
{
    return QStringLiteral("TESTCALL");
}

void LogParam::setEQSLLogbookUsername(const QString &)
{
}

QString Data::safeQueryString(const QUrlQuery &)
{
    return QString();
}

void LogFormat::runQSLImport(QSLFrom, const bool *)
{
    QFAIL("The upload fixture must not invoke the downloader");
}

void LogFormat::setFilterMyCallsign(const QString &)
{
    QFAIL("The upload fixture must not invoke the downloader");
}

QSLStorage::QSLStorage(QObject *parent) : QObject(parent)
{
}

bool QSLStorage::add(const QSLObject &)
{
    return false;
}

QSLObject QSLStorage::getQSL(const QSqlRecord &, QSLObject::SourceType, const QString &) const
{
    return QSLObject(qulonglong(0), QSLObject::EQSL, QString(), QByteArray(), QSLObject::RAWBYTES);
}
