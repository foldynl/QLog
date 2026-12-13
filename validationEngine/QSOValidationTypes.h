#ifndef QLOG_VALIDATIONENGINE_QSOVALIDATIONTYPES_H
#define QLOG_VALIDATIONENGINE_QSOVALIDATIONTYPES_H

#include <QObject>
#include <QSqlRecord>
#include <QVector>
#include <QHash>
#include <QSet>
#include "models/LogbookModel.h"
#include "core/XmlText.h"
#include "data/QSOFieldEnums.h"

using QSOValidationRecords = QHash<qint64, QSqlRecord>;

struct QSOValidationField
{
    enum Type
    {
        TEXT,
        DATE_TIME,
        DATE,
        ENUM,
        REFERENCE,
        FREQUENCY,
        BAND,
        MODE,
        SUBMODE,
        TEXT_REPAIR // Text corrections are restricted to fields containing invalid characters.
    };
    LogbookModel::ColumnID column = LogbookModel::COLUMN_INVALID;
    Type type = TEXT;
    const QSOFieldEnums::Binding *enumeration = nullptr;

    QString name(const QSqlRecord &schema) const
    {
        return enumeration ? enumeration->name(schema) : schema.fieldName(column);
    }
};

struct QSOValidationRuleInfo
{
    enum Severity
    {
        QLOG_SEVERITY_ERROR, // ERROR is a macro in the Windows SDK.
        QLOG_SEVERITY_WARNING,
        QLOG_SEVERITY_INFORMATION
    };
    QString id;
    QString name;
    QString description;
    Severity severity = QLOG_SEVERITY_WARNING;
    bool enabledByDefault = true;
    bool requiresBands = false;
    bool requiresModes = false;
    bool requiresSecondarySubdivisions = false;
    bool checkInDetail = true;
    QSet<int> enumDomains;
    QStringList columns;
    // Related values needed for review, without marking them as affected fields.
    QStringList snapshotColumns;
    QList<QSOValidationField> editableFields;
    void addField(LogbookModel::ColumnID column, QSOValidationField::Type type);
};

struct QSOValidationTextProblem
{
    QString field;
    QVector<XmlText::InvalidCharacter> characters;
};

struct QSOValidationFinding
{
    QString ruleId;
    QSOValidationRuleInfo::Severity severity = QSOValidationRuleInfo::QLOG_SEVERITY_WARNING;
    QString message;
    QStringList fields;
    QVector<QSOValidationTextProblem> textProblems;
    int group = -1;
};

struct QSOValidationItem
{
    QSqlRecord record;
    QList<QSOValidationFinding> findings;
};

struct QSOValidationResult
{
    QVector<QSOValidationItem> items;
    QVector<QList<qint64>> groups;
    qint64 checked = 0;
    bool cancelled = false;
    QString error;
    QStringList notices;
};

struct QSOValidationChange
{
    // A nonzero ID marks deletion and identifies the QSO retained in the group.
    qint64 duplicateOf = 0;
    QSqlRecord before;
    QSqlRecord after;
    QStringList fields;
};

struct QSOValidationPreview
{
    QVector<QSOValidationChange> changes;

    int deletionCount() const
    {
        int count = 0;
        for ( const auto &change : changes )
            count += change.duplicateOf != 0;
        return count;
    }
};

Q_DECLARE_METATYPE(QSOValidationResult)
Q_DECLARE_METATYPE(QSOValidationRecords)
Q_DECLARE_METATYPE(QSOValidationPreview)
Q_DECLARE_METATYPE(QVector<QSOValidationChange>)

#endif
