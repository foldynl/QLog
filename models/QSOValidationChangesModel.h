#ifndef QLOG_MODELS_QSOVALIDATIONCHANGESMODEL_H
#define QLOG_MODELS_QSOVALIDATIONCHANGESMODEL_H

#include <QAbstractTableModel>
#include "core/LogLocale.h"
#include "validationEngine/QSOValidationTypes.h"

class QSOValidationChangesModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        QSO,
        FIELD,
        CURRENT_VALUE,
        NEW_VALUE,
        COLUMN_COUNT
    };

    explicit QSOValidationChangesModel(const QSOValidationPreview &preview,
                                      const QHash<QString, QString> &labels, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    struct Row
    {
        int change;
        int field;
    };
    const QVector<QSOValidationChange> changes;
    const QHash<QString, QString> labels;
    QHash<QString, QSOValidationField::Type> types;
    QVector<Row> rows;
    LogLocale locale;
};

#endif
