#ifndef QLOG_DATA_QSOFIELDENUMS_H
#define QLOG_DATA_QSOFIELDENUMS_H

#include <QCoreApplication>
#include <QMap>
#include <QSqlRecord>
#include <QStringList>
#include <QVector>
#include "models/LogbookModel.h"

// Value-only metadata; SQL catalogs belong to the invocation, translated choices to the GUI.
class QSOFieldEnums
{
    // Preserve existing Data translations when sharing its catalog definitions.
    Q_DECLARE_TR_FUNCTIONS(Data)
public:
    enum Domain
    {
        QSL_SENT, QSL_RCVD, QSL_VIA, QSO_COMPLETE, UPLOAD_STATUS, ANT_PATH,
        BOOLEAN, PROP_MODE, CONTINENT, REGION, MORSE_KEY_TYPE, DOWNLOAD_STATUS, EQSL_AG,
        POTA, SOTA, WWFF, IOTA
    };
    struct Definition
    {
        const char *table;
        const char *key;
        bool reference;
    };
    struct Binding
    {
        LogbookModel::ColumnID column;
        Domain domain;
        bool allowEmpty;
        LogbookModel::ColumnID related;
        const char *auxiliaryName;

        QString name(const QSqlRecord &schema) const;
        QStringList relatedNames(const QSqlRecord &schema) const;
    };
    static Definition definition(Domain domain);
    static const QVector<Binding> &bindings();
    static const Binding *binding(LogbookModel::ColumnID column);
    // Translated choices; normal editors keep historical-only values hidden.
    static QMap<QString, QString> choices(Domain domain, bool includeBlank = false, bool includeHistorical = false);
    static QString referenceName(Domain domain);
};

#endif
