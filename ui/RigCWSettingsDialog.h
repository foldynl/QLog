#ifndef QLOG_UI_RIGCWSETTINGSDIALOG_H
#define QLOG_UI_RIGCWSETTINGSDIALOG_H

#include <QDialog>
#include "data/RigProfile.h"

namespace Ui { class RigCWSettingsDialog; }

class RigCWSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit RigCWSettingsDialog(const RigProfile &profile, CWKey::CWKeyTypeID keyType,
                                 QWidget *parent = nullptr);
    ~RigCWSettingsDialog();
    bool applyToProfile(RigProfile &profile) const;
    void accept() override;
private:
    void updateTimingEnabled();
    Ui::RigCWSettingsDialog *ui;
    CWKey::CWKeyTypeID keyType;
};
#endif
