#include "QSOValidationChangesDialog.h"
#include "ui_QSOValidationChangesDialog.h"
#include "core/debug.h"
#include "models/QSOValidationModel.h"
#include "validationEngine/QSOValidationEngine.h"
#include <QHeaderView>

MODULE_IDENTIFICATION("qlog.ui.qsovalidationchangesdialog");

QSOValidationChangesDialog::QSOValidationChangesDialog(const QSOValidationPreview &preview,
                                                       const QHash<QString, QString> &labels, QWidget *parent) :
    QDialog(parent), ui(new Ui::QSOValidationChangesDialog)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    const LogLocale locale;
    QHash<QString, QSOValidationField::Type> types;
    if ( !preview.changes.isEmpty() )
    {
        const QSqlRecord &schema = preview.changes.first().before;
        for ( const QSOValidationField &field : QSOValidationEngine::editableFields(QString(), schema) )
            types.insert(field.name(schema), field.type);
    }

    int rowCount = 0;

    for ( const auto &change : preview.changes )
        rowCount += change.fields.size();

    ui->changesView->setRowCount(rowCount);
    int row = 0;

    for ( const auto &change : preview.changes )
    {
        const QString qso = tr("#%1 · %2 · %3 · %4 · %5").arg(change.before.value("id").toString(),
                                                             change.before.value("callsign").toString(),
                                                             QSOValidationModel::displayValue(change.before.value("start_time"), QSOValidationField::DATE_TIME, locale),
                                                             change.before.value("band").toString(),
                                                             change.before.value("mode").toString());
        for ( const auto &field : change.fields )
        {
            const auto type = types.value(field, QSOValidationField::TEXT);
            const QStringList values = {qso,
                                        labels.value(field, field.toUpper()),
                                        QSOValidationModel::displayValue(change.before.value(field), type, locale),
                                        QSOValidationModel::displayValue(change.after.value(field), type, locale)};

            for ( int column = 0; column < values.size(); ++column )
                ui->changesView->setItem(row, column, new QTableWidgetItem(values.at(column)));
            ++row;
        }
    }
    ui->summaryLabel->setText(tr("%1 QSO(s) will be changed. Review the current and new values before saving.").arg(preview.changes.size()));
    ui->changesView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
}

QSOValidationChangesDialog::~QSOValidationChangesDialog()
{
    FCT_IDENTIFICATION;
    delete ui;
}
