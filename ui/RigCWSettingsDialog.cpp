#include "RigCWSettingsDialog.h"
#include "ui_RigCWSettingsDialog.h"
#include "core/debug.h"
#include <QMessageBox>
#include <QPushButton>

MODULE_IDENTIFICATION("qlog.ui.rigcwsettingsdialog");

RigCWSettingsDialog::RigCWSettingsDialog(const RigProfile &profile,
                                         CWKey::CWKeyTypeID keyType,
                                         QWidget *parent) :
    QDialog(parent),
    ui(new Ui::RigCWSettingsDialog),
    keyType(keyType)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    RigProfile normalizedProfile = profile;
    CWKey::normalizePTTTiming(keyType, normalizedProfile.cwPTTTimingEnabled,
                             normalizedProfile.cwPTTLeadInMs, normalizedProfile.cwPTTTailMs);

    setWindowTitle(tr("CW Settings — %1").arg(profile.profileName.isEmpty() ? tr("New Rig")
                                                                            : profile.profileName));
    ui->keyerLabel->setText(profile.assignedCWKey);
    ui->outputCombo->setCurrentIndex(CWKey::intToOutputID(profile.cwKeyOutput));
    ui->outputCombo->setEnabled(CWKey::supportsOutputSelection(keyType));
    const CWKey::PTTTimingLimits limits = CWKey::pttTimingLimits(keyType);
    ui->validationLabel->setText(tr("The current PTT timing is not supported by this keyer. "
                                    "Enter values from 0 to %1 ms in steps of %2 ms "
                                    "(for example: 0, %2, %3 ms), or turn off PTT timing.")
                                     .arg(qMax(0, limits.maxLeadInMs))
                                     .arg(limits.stepMs)
                                     .arg(2 * limits.stepMs));

    // Preserve incompatible stored values for explicit correction instead of clamping on load.
    ui->leadSpin->setMaximum(qMax(qMax(0, limits.maxLeadInMs), normalizedProfile.cwPTTLeadInMs.toInt()));
    ui->tailSpin->setMaximum(qMax(qMax(0, limits.maxTailMs), normalizedProfile.cwPTTTailMs.toInt()));
    ui->leadSpin->setSingleStep(limits.stepMs);
    ui->tailSpin->setSingleStep(limits.stepMs);
    ui->leadSpin->setToolTip(tr("Enter 0–%1 ms in steps of %2 ms.")
                                .arg(qMax(0, limits.maxLeadInMs))
                                .arg(limits.stepMs));
    ui->leadSpin->setValue(normalizedProfile.cwPTTLeadInMs.toInt());
    ui->tailSpin->setValue(normalizedProfile.cwPTTTailMs.toInt());
    ui->timingCheck->setChecked(normalizedProfile.cwPTTTimingEnabled);
    ui->timingCheck->setEnabled(limits.maxLeadInMs >= 0);

    if ( keyType == CWKey::WINKEY_KEYER )
        ui->tailSpin->setToolTip(tr("WinKey adds three dot lengths at the current CW speed to this value. "
                                  "This setting applies to CW messages, not paddle hang time.\n")
                                 + tr("Enter 0–%1 ms in steps of %2 ms.")
                                       .arg(limits.maxTailMs).arg(limits.stepMs));
    else if ( keyType == CWKey::CWDAEMON_KEYER )
    {
        ui->leadSpin->setToolTip(tr("CWDaemon accepts 0–50 ms. Zero disables automatic PTT."));
        ui->tailSpin->setToolTip(tr("Not supported by CWDaemon"));
    }

    if ( keyType == CWKey::FLDIGI_KEYER )
        ui->backendLabel->setText(tr("Configure PTT timing in FLDigi"));
    else if ( keyType == CWKey::MORSEOVERCAT )
        ui->backendLabel->setText(tr("PTT timing is controlled by the transceiver"));
    else if ( keyType == CWKey::CWDAEMON_KEYER )
        ui->backendLabel->setText(tr("PTT tail is not supported by CWDaemon"));
    else if ( limits.maxLeadInMs < 0 )
        ui->backendLabel->setText(tr("PTT timing is not supported by this keyer"));

    ui->backendLabel->setVisible(!ui->backendLabel->text().isEmpty());

    connect(ui->timingCheck, &QCheckBox::toggled, this, &RigCWSettingsDialog::updateTimingEnabled);
    connect(ui->leadSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, &RigCWSettingsDialog::updateTimingEnabled);
    connect(ui->tailSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, &RigCWSettingsDialog::updateTimingEnabled);
    updateTimingEnabled();
}

RigCWSettingsDialog::~RigCWSettingsDialog()
{
    FCT_IDENTIFICATION;
    delete ui;
}

void RigCWSettingsDialog::updateTimingEnabled()
{
    FCT_IDENTIFICATION;

    const CWKey::PTTTimingLimits limits = CWKey::pttTimingLimits(keyType);

    RigProfile profile;

    const bool valid = applyToProfile(profile);
    const bool enabled = profile.cwPTTTimingEnabled;
    const QSignalBlocker leadBlocker(ui->leadSpin);
    const QSignalBlocker tailBlocker(ui->tailSpin);
    ui->leadSpin->setValue(profile.cwPTTLeadInMs.toInt());
    ui->tailSpin->setValue(profile.cwPTTTailMs.toInt());
    ui->leadSpin->setEnabled(enabled);
    ui->tailSpin->setEnabled(enabled && limits.maxTailMs >= 0);
    ui->inheritLabel->setVisible(!enabled);
    ui->validationLabel->setVisible(!valid);
    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(valid);
}

void RigCWSettingsDialog::accept()
{
    FCT_IDENTIFICATION;

    RigProfile profile;

    if ( !applyToProfile(profile) )
    {
        QMessageBox::warning(this, tr("CW Settings"), ui->validationLabel->text());
        return;
    }
    QDialog::accept();
}

bool RigCWSettingsDialog::applyToProfile(RigProfile &profile) const
{
    FCT_IDENTIFICATION;

    profile.cwKeyOutput = ui->outputCombo->isEnabled() ? ui->outputCombo->currentIndex() : CWKey::CWKEY_OUTPUT_DEFAULT;
    profile.cwPTTTimingEnabled = ui->timingCheck->isChecked();
    profile.cwPTTLeadInMs = ui->leadSpin->value();
    profile.cwPTTTailMs = ui->tailSpin->value();
    return CWKey::normalizePTTTiming(keyType, profile.cwPTTTimingEnabled,
                                     profile.cwPTTLeadInMs, profile.cwPTTTailMs);
}
