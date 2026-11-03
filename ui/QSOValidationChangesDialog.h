#ifndef QLOG_UI_QSOVALIDATIONCHANGESDIALOG_H
#define QLOG_UI_QSOVALIDATIONCHANGESDIALOG_H

#include <QDialog>
#include "validationEngine/QSOValidationTypes.h"

namespace Ui
{
class QSOValidationChangesDialog;
}

class QSOValidationChangesDialog : public QDialog
{
    Q_OBJECT
public:
    explicit QSOValidationChangesDialog(const QSOValidationPreview &preview,
        const QHash<QString, QString> &labels, QWidget *parent = nullptr);
    ~QSOValidationChangesDialog();
private:
    Ui::QSOValidationChangesDialog *ui;
};
#endif
