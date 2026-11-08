#include "QSOValidationRulesDialog.h"
#include "ui_QSOValidationRulesDialog.h"
#include "ui_QSOValidationRuleRow.h"
#include "validationEngine/QSOValidationEngine.h"
#include "core/debug.h"
#include <QCheckBox>
#include <QPushButton>

MODULE_IDENTIFICATION("qlog.ui.qsovalidationrulesdialog");

QSOValidationRulesDialog::QSOValidationRulesDialog(bool locked, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::QSOValidationRulesDialog)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    ui->buttonBox->addButton(ui->saveButton, QDialogButtonBox::AcceptRole);
    ui->lockedLabel->setVisible(locked); // If checking is running, no change is possible
    ui->errorLabel->hide();
    const QStringList enabled = QSOValidationEngine::enabledRules();
    QWidget *previous = ui->rulesScroll;

    for ( const auto &rule : QSOValidationEngine::rules() )
    {
        auto row = new QWidget(ui->rulesContent);
        Ui::QSOValidationRuleRow ruleUi;
        ruleUi.setupUi(row);
        ruleUi.enabledBox->setText(rule.name);
        ruleUi.enabledBox->setProperty("ruleId", rule.id);
        ruleUi.enabledBox->setAccessibleDescription(rule.description);
        ruleUi.enabledBox->setChecked(enabled.contains(rule.id));
        ruleUi.enabledBox->setEnabled(!locked);
        ruleUi.descriptionLabel->setText(rule.description);
        ui->rulesLayout->insertWidget(ui->rulesLayout->count() - 1, row);
        setTabOrder(previous, ruleUi.enabledBox);
        previous = ruleUi.enabledBox;
    }
    setTabOrder(previous, ui->saveButton);

    ui->saveButton->setEnabled(!locked);
    ui->selectAllButton->setEnabled(!locked);
    ui->unselectAllButton->setEnabled(!locked);

    if ( locked )
        ui->buttonBox->button(QDialogButtonBox::Cancel)->setText(tr("Close"));
}

QSOValidationRulesDialog::~QSOValidationRulesDialog()
{
    FCT_IDENTIFICATION;
    delete ui;
}

void QSOValidationRulesDialog::accept()
{
    FCT_IDENTIFICATION;

    if ( !ui->saveButton->isEnabled() )
        return;

    const auto checkBoxes = ui->rulesContent->findChildren<QCheckBox *>();
    const QStringList enabled = QSOValidationEngine::enabledRules();
    QStringList toEnable, toDisable;
    bool anyEnabled = false;

    for ( QCheckBox *checkBox : checkBoxes )
    {
        const QString id = checkBox->property("ruleId").toString();
        const bool checked = checkBox->isChecked();
        anyEnabled |= checked;
        if ( checked == enabled.contains(id) )
            continue;

        if ( checked )
            toEnable.append(id);
        else
            toDisable.append(id);
    }

    if ( !anyEnabled )
    {
        ui->errorLabel->setText(tr("Enable at least one rule before starting the check."));
        ui->errorLabel->show();
        return;
    }

    // Enable replacements first so a partial write cannot disable every rule.
    if ( !saveRules(toEnable, true) || !saveRules(toDisable, false) )
    {
        const QStringList actual = QSOValidationEngine::enabledRules();
        for ( QCheckBox *checkBox : checkBoxes )
            checkBox->setChecked(actual.contains(checkBox->property("ruleId").toString()));
        ui->errorLabel->setText(tr("Cannot save the rule preferences. Saved preferences are shown below."));
        ui->errorLabel->show();
        return;
    }
    QDialog::accept();
}

bool QSOValidationRulesDialog::saveRules(const QStringList &ids, bool enabled)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << ids << enabled;

    for ( const QString &id : ids )
    {
        if ( !QSOValidationEngine::setRuleEnabled(id, enabled) )
            return false;
        changed = true;
    }
    return true;
}

void QSOValidationRulesDialog::setAllRulesState(bool state)
{
    FCT_IDENTIFICATION;

    const QList<QCheckBox *> checkBoxes = ui->rulesContent->findChildren<QCheckBox *>();

    for ( QCheckBox *checkBox : checkBoxes )
        checkBox->setChecked(state);

}

void QSOValidationRulesDialog::checkAllRules()
{
    FCT_IDENTIFICATION;

    setAllRulesState(true);
}

void QSOValidationRulesDialog::uncheckAllRules()
{
    FCT_IDENTIFICATION;

    setAllRulesState(false);
}
