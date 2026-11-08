#ifndef QLOG_UI_QSOVALIDATIONRULESDIALOG_H
#define QLOG_UI_QSOVALIDATIONRULESDIALOG_H

#include <QDialog>
#include <QStringList>

namespace Ui
{
class QSOValidationRulesDialog;
}

class QSOValidationRulesDialog : public QDialog
{
    Q_OBJECT
public:
    explicit QSOValidationRulesDialog(bool locked, QWidget *parent = nullptr);
    ~QSOValidationRulesDialog();
    bool settingsChanged() const { return changed; }
    void accept() override;
private:
    bool saveRules(const QStringList &ids, bool enabled);
    Ui::QSOValidationRulesDialog *ui;
    bool changed = false;
    void setAllRulesState(bool state);

private slots:
    void checkAllRules();
    void uncheckAllRules();
};

#endif
