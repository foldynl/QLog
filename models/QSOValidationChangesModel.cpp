#include "QSOValidationChangesModel.h"
#include "QSOValidationModel.h"
#include "validationEngine/QSOValidationEngine.h"

QSOValidationChangesModel::QSOValidationChangesModel(const QSOValidationPreview &preview,
                                                   const QHash<QString, QString> &labels, QObject *parent) :
    QAbstractTableModel(parent),
    changes(preview.changes),
    labels(labels)
{
    for ( int change = 0; change < changes.size(); ++change )
        for ( int field = 0; field < changes.at(change).fields.size(); ++field )
            rows.append({change, field});

    if ( rows.isEmpty() )
        return;

    const QSqlRecord &schema = changes.at(rows.first().change).before;
    for ( const QSOValidationField &field : QSOValidationEngine::editableFields(QString(), schema) )
        types.insert(field.name(schema), field.type);
}

int QSOValidationChangesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : rows.size();
}

int QSOValidationChangesModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : COLUMN_COUNT;
}

QVariant QSOValidationChangesModel::data(const QModelIndex &index, int role) const
{
    if ( role != Qt::DisplayRole || !index.isValid() || index.row() >= rows.size() || index.column() >= COLUMN_COUNT )
        return QVariant();

    const Row &row = rows.at(index.row());
    const QSOValidationChange &change = changes.at(row.change);
    const QString &field = change.fields.at(row.field);
    switch ( index.column() )
    {
    case QSO:
        return tr("#%1 · %2 · %3 · %4 · %5").arg(change.before.value("id").toString(),
                                                 change.before.value("callsign").toString(),
                                                 QSOValidationModel::displayValue(change.before.value("start_time"), QSOValidationField::DATE_TIME, locale),
                                                 change.before.value("band").toString(),
                                                 change.before.value("mode").toString());
    case FIELD:
        return labels.value(field, field.toUpper());
    case CURRENT_VALUE:
        return QSOValidationModel::displayValue(change.before.value(field), types.value(field, QSOValidationField::TEXT), locale);
    case NEW_VALUE:
        return QSOValidationModel::displayValue(change.after.value(field), types.value(field, QSOValidationField::TEXT), locale);
    }
    return QVariant();
}

QVariant QSOValidationChangesModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if ( role == Qt::DisplayRole && orientation == Qt::Horizontal )
        switch ( section )
        {
        case QSO: return tr("QSO");
        case FIELD: return tr("Field");
        case CURRENT_VALUE: return tr("Current value");
        case NEW_VALUE: return tr("New value");
        }
    return QAbstractTableModel::headerData(section, orientation, role);
}
