#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryFile>

#include "PortableMode.h"
#include "AppPaths.h"
#include "debug.h"

MODULE_IDENTIFICATION("qlog.core.portablemode");

bool PortableMode::initialize(QString *error)
{
    FCT_IDENTIFICATION;

    const QString iniFile = QDir(QCoreApplication::applicationDirPath()).filePath("portable.ini");

    if ( !QFile::exists(iniFile) )
        return true;

    const QString root = configuredRoot(iniFile);
    const QString directory = QDir(root).filePath(QCoreApplication::organizationName()
                                                  + '/' + QCoreApplication::applicationName());
    qCDebug(runtime) << "Portable mode" << directory;

    // Never fall back to the user's profile, the operator would log to another database.
    QTemporaryFile probe(QDir(directory).filePath("write-test-XXXXXX"));
    if ( !QDir().mkpath(directory) || !probe.open() )
    {
        *error = tr("The portable data folder is not writable:\n%1").arg(QDir::toNativeSeparators(directory));
        return false;
    }

    AppPaths::setPortableDirectory(directory);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root);
    return true;
}

QString PortableMode::configuredRoot(const QString &iniFile)
{
    FCT_IDENTIFICATION;

    const QDir applicationDir(QCoreApplication::applicationDirPath());
    QString path = QStringLiteral("data");
    QFile file(iniFile);

    // QSettings is not used because it treats backslashes in Windows paths as escape characters
    if ( file.open(QIODevice::ReadOnly) )
    {
        const QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
        for ( const QString &line : lines )
        {
            const int separator = line.indexOf('=');
            if ( separator < 0 || line.left(separator).trimmed().compare("data", Qt::CaseInsensitive) != 0 )
                continue;

            const QString value = line.mid(separator + 1).trimmed();
            if ( !value.isEmpty() )
                path = QDir::fromNativeSeparators(value);
        }
    }

    return QDir::cleanPath(applicationDir.absoluteFilePath(path));
}

QStringList PortableMode::importableProfiles(const QString &databaseName)
{
    FCT_IDENTIFICATION;

    QStringList profiles;

    if ( !AppPaths::isPortable()
         || QFile::exists(QDir(AppPaths::dataDirectory()).filePath(databaseName)) )
        return profiles;

    // Every namespace (parameter -n) has its own directory next to the default one
    const QStringList names = QFileInfo(AppPaths::profileDirectory()).dir()
                              .entryList({"QLog", "QLog-*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for ( const QString &name : names )
    {
        if ( !QFile::exists(QDir(profileDirectory(name)).filePath(databaseName)) )
            continue;

        if ( name == QCoreApplication::applicationName() )
            profiles.prepend(name);
        else
            profiles.append(name);
    }

    return profiles;
}

QString PortableMode::profileDirectory(const QString &profile)
{
    FCT_IDENTIFICATION;

    return QFileInfo(AppPaths::profileDirectory()).dir().filePath(profile);
}

bool PortableMode::importProfile(const QString &profile, const QString &databaseName, QString *error)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << profile << databaseName;

    const QDir source(profileDirectory(profile));
    const QDir target(AppPaths::dataDirectory());
    const QString importSuffix = QStringLiteral(".import");

    // The write-ahead log can hold QSOs which are not in the main file yet.
    // The main file is published last, therefore an interrupted import is offered again.
    QStringList names;
    if ( source.exists(databaseName + "-wal") )
        names << databaseName + "-wal";
    names << databaseName;

    bool imported = true;
    for ( const QString &name : static_cast<const QStringList&>(names) )
    {
        QFile::remove(target.filePath(name + importSuffix));

        QFile file(source.filePath(name));
        if ( !file.copy(target.filePath(name + importSuffix)) )
        {
            *error = tr("Cannot copy %1:\n%2").arg(QDir::toNativeSeparators(file.fileName()), file.errorString());
            imported = false;
            break;
        }
    }

    if ( imported && !importSettings(profile) )
    {
        *error = tr("Cannot save the imported settings.");
        imported = false;
    }

    if ( imported )
    {
        QFile::remove(target.filePath(databaseName + "-wal"));
        QFile::remove(target.filePath(databaseName + "-shm"));

        for ( const QString &name : static_cast<const QStringList&>(names) )
        {
            QFile file(target.filePath(name + importSuffix));
            if ( !file.rename(target.filePath(name)) )
            {
                *error = tr("Cannot save %1:\n%2").arg(QDir::toNativeSeparators(target.filePath(name)), file.errorString());
                imported = false;
                break;
            }
        }
    }

    if ( !imported )
    {
        qCWarning(runtime) << "Profile import failed" << *error;
        for ( const QString &name : static_cast<const QStringList&>(names) )
            QFile::remove(target.filePath(name + importSuffix));
        QFile::remove(target.filePath(databaseName + "-wal"));
    }

    return imported;
}

bool PortableMode::importSettings(const QString &profile)
{
    FCT_IDENTIFICATION;

    QSettings source(QSettings::NativeFormat, QSettings::UserScope,
                     QCoreApplication::organizationName(), profile);
    source.setFallbacksEnabled(false);
    QSettings target;

    const QStringList keys = source.allKeys();
    for ( const QString &key : keys )
        target.setValue(key, source.value(key));

    target.sync();
    return target.status() == QSettings::NoError;
}
