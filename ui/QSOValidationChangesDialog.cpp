#include "QSOValidationChangesDialog.h"
#include "ui_QSOValidationChangesDialog.h"
#include "core/debug.h"
#include "models/QSOValidationChangesModel.h"

MODULE_IDENTIFICATION("qlog.ui.qsovalidationchangesdialog");

QSOValidationChangesDialog::QSOValidationChangesDialog(const QSOValidationPreview &preview,
                                                       const QHash<QString, QString> &labels, QWidget *parent) :
    QDialog(parent), ui(new Ui::QSOValidationChangesDialog)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    ui->changesView->setModel(new QSOValidationChangesModel(preview, labels, this));
    ui->summaryLabel->setText(tr("%1 QSO(s) will be changed. Review the current and new values before saving.").arg(preview.changes.size()));
    ui->changesView->resizeColumnsToContents();
}

QSOValidationChangesDialog::~QSOValidationChangesDialog()
{
    FCT_IDENTIFICATION;
    delete ui;
}
