#ifndef QLOG_CORE_PORTABLEMODE_H
#define QLOG_CORE_PORTABLEMODE_H

#include <QCoreApplication>
#include <QString>

// Portable mode is enabled by the portable.ini file next to the QLog executable.
// The database and settings are then stored in the "data" subdirectory or in
// the directory given by the line "data=<path>" in that file. The structure below
// it is the same as in the user's profile: hamradio/<application name>.
class PortableMode
{
    Q_DECLARE_TR_FUNCTIONS(PortableMode)

public:
    // Call after the organization and application names are set and before the first use of QSettings
    static bool initialize(QString *error);

    static bool canImportProfile(const QString &databaseName);
    static bool importProfile(const QString &databaseName, QString *error);

private:
    static QString configuredRoot(const QString &iniFile);
    static bool importSettings();
};

#endif // QLOG_CORE_PORTABLEMODE_H
