#ifndef QLOG_CORE_APPPATHS_H
#define QLOG_CORE_APPPATHS_H

#include <QStandardPaths>
#include <QString>

// Location of the database and other runtime files.
class AppPaths
{
public:
    static QString dataDirectory()
    {
        return portableDirectory().isEmpty() ? profileDirectory()
                                             : portableDirectory();
    }

    // The directory in the user's profile, also when QLog runs in the portable mode
    static QString profileDirectory()
    {
        return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    }

    static bool isPortable()
    {
        return !portableDirectory().isEmpty();
    }

    static void setPortableDirectory(const QString &directory)
    {
        portableDirectory() = directory;
    }

private:
    static QString &portableDirectory()
    {
        static QString directory;
        return directory;
    }
};

#endif // QLOG_CORE_APPPATHS_H
