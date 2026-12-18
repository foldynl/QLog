#include <qpushbutton.h>
#include <QProgressDialog>
#include <QMessageBox>
#include <QWidgetAction>
#include <QTimer>
#include <QStyle>
#include <QDate>
#include <QDateEdit>
#include <QDateTime>
#include <QTimeZone>
#include "UploadQSODialog.h"
#include "ui_UploadQSODialog.h"
#include "core/debug.h"
#include "models/SqlListModel.h"
#include "core/LogParam.h"
#include "data/StationProfile.h"
#include "service/clublog/ClubLog.h"
#include "service/eqsl/Eqsl.h"
#include "service/lotw/Lotw.h"
#include "service/qrzcom/QRZ.h"
#include "service/hrdlog/HRDLog.h"
#include "service/cloudlog/Cloudlog.h"
#include "service/UploadStatusMonitor.h"

MODULE_IDENTIFICATION("qlog.ui.uploadqsodialog");

UploadQSODialog::UploadQSODialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::UploadQSODialog),
    detailQSOsModel(new QStandardItemModel(this)),
    executeQueryEnabled(false)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    monitoringMenu = new QMenu(ui->monitoringButton);
    ui->monitoringButton->setMenu(monitoringMenu);
    // QWidgetAction content cannot be expressed by Designer. Keep the commands
    // in .ui and wrap only the runtime saved-scope description here.
    auto summaryAction = new QWidgetAction(monitoringMenu);
    monitoringSummary = new QLabel(monitoringMenu);
    monitoringSummary->setTextFormat(Qt::RichText);
    monitoringSummary->setWordWrap(true);
    monitoringSummary->setMargin(style()->pixelMetric(QStyle::PM_LayoutLeftMargin));
    monitoringSummary->setMaximumWidth(fontMetrics().averageCharWidth() * 60);
    summaryAction->setDefaultWidget(monitoringSummary);
    monitoringMenu->addAction(summaryAction);
    monitoringMenu->addSeparator();
    monitoringMenu->addAction(ui->actionWatchUnrestricted);
    monitoringMenu->addAction(ui->actionWatchSelection);
    monitoringMenu->addAction(ui->actionStopWatching);
    connect(monitoringMenu, &QMenu::aboutToShow, this, &UploadQSODialog::updateMonitoringMenu);
    connect(ui->actionWatchSelection, &QAction::triggered, this, [this]() { saveMonitoring(false, false); });
    connect(ui->actionWatchUnrestricted, &QAction::triggered, this, [this]() { saveMonitoring(true, false); });
    connect(ui->actionStopWatching, &QAction::triggered, this, [this]() { saveMonitoring(false, true); });

    onlineServices.insert(ServiceID::LOTWID, UploadTask(ServiceID::LOTWID,
                                       tr("LoTW"),
                                       new LotwUploader(this),
                                       "lotw_qsl_sent",
                                       "lotw_qslsdate",
                                       ui->lotwCheckbox,
                                       ui->lotwNumberLabel,
                                       !LotwBase::getUsername().isEmpty()));

    onlineServices.insert(ServiceID::EQSLID, UploadTask(ServiceID::EQSLID,
                                       tr("eQSL"),
                                       new EQSLUploader(this),
                                       "eqsl_qsl_sent",
                                       "eqsl_qslsdate",
                                       ui->eqslCheckbox,
                                       ui->eqslNumberLabel,
                                       !EQSLBase::getUsername().isEmpty()));

    onlineServices.insert(ServiceID::CLUBLOGID, UploadTask(ServiceID::CLUBLOGID,
                                          tr("Clublog"),
                                          new ClubLogUploader(this),
                                          "clublog_qso_upload_status",
                                          "clublog_qso_upload_date",
                                          ui->clublogCheckbox,
                                          ui->clublogNumberLabel,
                                          !ClubLogBase::getEmail().isEmpty()));

    onlineServices.insert(ServiceID::HRDLOGID, UploadTask(ServiceID::HRDLOGID,
                                         tr("HRDLog"),
                                         new HRDLogUploader(this),
                                         "hrdlog_qso_upload_status",
                                         "hrdlog_qso_upload_date",
                                         ui->hrdlogCheckbox,
                                         ui->hrdlogNumberLabel,
                                         !HRDLogBase::getRegisteredCallsign().isEmpty()));

    onlineServices.insert(ServiceID::QRZCOMID, UploadTask(ServiceID::QRZCOMID,
                                         tr("QRZ.com"),
                                         new QRZUploader(this),
                                         "qrzcom_qso_upload_status",
                                         "qrzcom_qso_upload_date",
                                         ui->qrzCheckbox,
                                         ui->qrzNumberLabel,
                                        !QRZBase::getLogbookAPIKey(QRZBase::getInternalAPIUsername()).isEmpty()));

    onlineServices.insert(ServiceID::WAVELOGID, UploadTask(ServiceID::WAVELOGID,
                                         tr("Wavelog"),
                                         new CloudlogUploader(this),
                                         "contacts_autovalue.wavelog_qso_upload_status",
                                         "contacts_autovalue.wavelog_qso_upload_date",
                                         ui->wavelogCheckbox,
                                         ui->wavelogNumberLabel,
                                        !CloudlogBase::getLogbookAPIKey().isEmpty()));

    ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("&Upload"));

    ui->myCallsignCombo->blockSignals(true);
    ui->myGridCombo->blockSignals(true);

    // based on LoTW source code and ADIF spec - priority STATION_CALLSIGN, OPERATOR
    ui->myCallsignCombo->setModel(new SqlListModel("SELECT DISTINCT UPPER(COALESCE(NULLIF(TRIM(station_callsign), ''), TRIM(operator))) "
                                                   "FROM contacts "
                                                   "WHERE station_callsign IS NOT NULL OR operator IS NOT NULL "
                                                   "ORDER BY station_callsign", "", ui->myCallsignCombo));
    ui->myStationProfileCombo->setModel(new SqlListModel("SELECT DISTINCT profile_name FROM station_profiles ORDER BY profile_name", "", ui->myStationProfileCombo));

    setEQSLSettingVisible(false);
    setClublogSettingVisible(false);
    setLotwSettingVisible(false);
    setQSODetailVisible(false);
    setWavelogSettingVisible(false);

    // First entry is empty (no -l argument will be passed to TQSL).
    tqslLocations = LotwBase::getTQSLStationLocations();
    ui->lotwLocationCombo->addItem(tr("Unspecified"), QString());
    for ( const TQSLStationLocation &loc : static_cast<const QList<TQSLStationLocation>>(tqslLocations) )
    {
        QString displayText = loc.name;
        QStringList details;
        if ( !loc.callsign.isEmpty() )
            details << loc.callsign;
        if ( !loc.grid.isEmpty() )
            details << loc.grid.toUpper();
        if ( !details.isEmpty() )
            displayText += " (" + details.join(", ") + ")";
        ui->lotwLocationCombo->addItem(displayText, loc.name);
    }

    connect(ui->lotwLocationCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &UploadQSODialog::updateLotwLocationWarning);

    loadDialogState();
    getWavelogStationID();

    // QLog stores QSO times in UTC - keep the date range defaults and bounds in UTC as well.
    const QDate todayUtc = QDateTime::currentDateTimeUtc().date();
    ui->startDateEdit->setDisplayFormat(locale.formatDateShortWithYYYY());
    ui->startDateEdit->setDate(todayUtc.addYears(-1));
    ui->endDateEdit->setDisplayFormat(locale.formatDateShortWithYYYY());
    ui->endDateEdit->setDate(todayUtc);

    ui->myCallsignCombo->blockSignals(false);
    ui->myGridCombo->blockSignals(false);
    executeQueryEnabled = true;
    executeQuery();
}

UploadQSODialog::~UploadQSODialog()
{
    FCT_IDENTIFICATION;

    allSelectedQSOs.clear();
    detailQSOsModel->deleteLater();
    delete ui;
}

void UploadQSODialog::updateMonitoringMenu()
{
    FCT_IDENTIFICATION;

    UploadStatusMonitor::Configuration saved;
    UploadStatusMonitor::loadConfiguration(saved);
    QStringList names;
    bool selected = false;

    for ( auto it = onlineServices.begin(); it != onlineServices.end(); ++it )
    {
        selected = selected || it->isChecked();
        if ( saved.services.contains(it.key()) )
            names << UploadSelection::serviceName(it.key());
    }

    QString summary = saved.services.isEmpty() ? tr("Monitoring is off").toHtmlEscaped()
                                               : UploadStatusMonitor::describeScope(saved);
    if ( !names.isEmpty() )
        summary += "<p>" + names.join(QString::fromUtf8(" · ")).toHtmlEscaped() + "</p>";

    if ( !monitoringError.isEmpty() )
        summary += "<p><b>" + monitoringError.toHtmlEscaped() + "</b></p>";

    monitoringSummary->setText(summary);
    const bool stationSelected = ui->myStationProfileCheckbox->isChecked()
            ? !StationProfilesManager::instance()->getProfile(ui->myStationProfileCombo->currentText()).profileName.isEmpty()
            : !ui->myCallsignCombo->currentText().trimmed().isEmpty();
    ui->actionWatchSelection->setEnabled(selected && stationSelected);
    ui->actionWatchUnrestricted->setEnabled(selected);
    ui->actionStopWatching->setEnabled(!saved.services.isEmpty());
}

void UploadQSODialog::saveMonitoring(bool unrestricted, bool stop)
{
    FCT_IDENTIFICATION;

    UploadStatusMonitor::Configuration configuration;

    if ( !stop )
    {
        for ( auto it = onlineServices.begin(); it != onlineServices.end(); ++it )
            if ( it->isChecked() )
                configuration.services.insert(it.key());

        if ( !unrestricted )
        {
            if ( ui->myStationProfileCheckbox->isChecked() )
            {
                configuration.scope = UploadStatusMonitor::PROFILE;
                configuration.profileName = ui->myStationProfileCombo->currentText();
            }
            else
            {
                configuration.scope = UploadStatusMonitor::CALLSIGN;
                configuration.callsign = ui->myCallsignCombo->currentText().trimmed();

                if ( ui->myGridCombo->currentIndex() > 0 )
                    configuration.gridsquare = ui->myGridCombo->currentText().trimmed();
            }
        }
    }
    monitoringError.clear();

    if ( UploadStatusMonitor::saveConfiguration(configuration) )
    {
        emit monitoringConfigurationChanged();
        return;
    }

    monitoringError = tr("Monitoring could not be saved. The previous selection is still active.");
    // QAction closes its menu. Reopen the same menu to keep failure feedback
    // beside the saved selection without changing the manual upload layout.
    QTimer::singleShot(0, this, [this]()
    {
        monitoringMenu->popup(ui->monitoringButton->mapToGlobal(QPoint(0, ui->monitoringButton->height())));
    });
}

void UploadQSODialog::showQSODetails()
{
    FCT_IDENTIFICATION;

    setQSODetailVisible(!ui->detailQSOView->isVisible());
}

void UploadQSODialog::setEQSLSettingVisible(bool visible)
{
    FCT_IDENTIFICATION;

    ui->eqslGroup->setVisible(visible);
    adjustSize();
}

void UploadQSODialog::setClublogSettingVisible(bool visible)
{
    FCT_IDENTIFICATION;

    ui->clublogGroup->setVisible(visible);
    adjustSize();
}

void UploadQSODialog::setLotwSettingVisible(bool visible)
{
    FCT_IDENTIFICATION;

    ui->lotwGroup->setVisible(visible);
    adjustSize();
}

void UploadQSODialog::setWavelogSettingVisible(bool visible)
{
    FCT_IDENTIFICATION;

    ui->wavelogGroup->setVisible(visible);
    adjustSize();
}

void UploadQSODialog::setQSODetailVisible(bool visible)
{
    FCT_IDENTIFICATION;

    ui->detailQSOView->setVisible(visible);
    ui->line->setVisible(visible);
    ui->showQSOButton->setText(visible ? tr("Hide QSOs...") : tr("Show QSOs..."));
    adjustSize();
}

void UploadQSODialog::loadDialogState()
{
    FCT_IDENTIFICATION;

    const StationProfile &profile = StationProfilesManager::instance()->getCurProfile1();

    ui->clublogCheckbox->setChecked(ui->clublogCheckbox->isEnabled() && LogParam::getUploadServiceState("clublog"));
    ui->eqslCheckbox->setChecked(ui->eqslCheckbox->isEnabled() && LogParam::getUploadServiceState("eqsl"));
    ui->lotwCheckbox->setChecked(ui->lotwCheckbox->isEnabled() && LogParam::getUploadServiceState("lotw"));
    ui->hrdlogCheckbox->setChecked(ui->hrdlogCheckbox->isEnabled() && LogParam::getUploadServiceState("hrdlog"));
    ui->qrzCheckbox->setChecked(ui->qrzCheckbox->isEnabled() && LogParam::getUploadServiceState("qrzcom"));
    ui->wavelogCheckbox->setChecked(ui->wavelogCheckbox->isEnabled() && LogParam::getUploadServiceState("wavelog"));

    int index = ui->myCallsignCombo->findText(profile.callsign);

    if ( index >= 0 )
        ui->myCallsignCombo->setCurrentIndex(index);
    else
        ui->myCallsignCombo->setCurrentText(LogParam::getUploadQSOLastCall());

    handleCallsignChange(ui->myCallsignCombo->currentText());

    ui->myGridCombo->setCurrentIndex(0); // ANY value

    index = ui->myStationProfileCombo->findText(profile.profileName);
    ui->myStationProfileCombo->setCurrentIndex( ( index >= 0 ) ? index : -1);

    ui->eqslQSLComment->setChecked(LogParam::getUploadeqslQSLComment());
    ui->eqslQSLMessage->setChecked(LogParam::getUploadeqslQSLMessage());
    ui->eqslQTHProfileEdit->setText(LogParam::getUploadeqslQTHProfile());
    ui->myStationProfileCheckbox->setChecked(LogParam::getUploadQSOFilterType() == 1);
    ui->wavelogStationIDSpin->setValue(LogParam::getCloudlogStationID());

    const int locIdx = ui->lotwLocationCombo->findData(LogParam::getUploadLoTWLocation());
    ui->lotwLocationCombo->setCurrentIndex(locIdx >= 0 ? locIdx : 0);

    updateLotwLocationWarning();
}

void UploadQSODialog::saveDialogState()
{
    FCT_IDENTIFICATION;

    LogParam::setUploadServiceState("clublog", ui->clublogCheckbox->isChecked());
    LogParam::setUploadServiceState("eqsl", ui->eqslCheckbox->isChecked());
    LogParam::setUploadServiceState("lotw", ui->lotwCheckbox->isChecked());
    LogParam::setUploadServiceState("hrdlog", ui->hrdlogCheckbox->isChecked());
    LogParam::setUploadServiceState("qrzcom", ui->qrzCheckbox->isChecked());
    LogParam::setUploadServiceState("wavelog", ui->wavelogCheckbox->isChecked());
    LogParam::setUploadQSOLastCall(ui->myCallsignCombo->currentText());
    LogParam::setUploadeqslQSLComment(ui->eqslQSLComment->isChecked());
    LogParam::setUploadeqslQSLMessage(ui->eqslQSLMessage->isChecked());
    LogParam::setUploadeqslQTHProfile(ui->eqslQTHProfileEdit->text());
    LogParam::setUploadQSOFilterType(ui->myCallsignCheckbox->isChecked() ? 0 : 1);
    LogParam::setCloudlogStationID(ui->wavelogStationIDSpin->value());
    LogParam::setUploadLoTWLocation(ui->lotwLocationCombo->currentData().toString());
}

void UploadQSODialog::processNextUploader()
{
    FCT_IDENTIFICATION;

    if ( uploadTaskQueue.isEmpty() )
    {
        uploadFinished();
        return;
    }

    currentTask = uploadTaskQueue.takeFirst();
    GenericQSOUploader *uploader = currentTask.getUploader();

    if ( !uploader )
    {
        qCWarning(runtime) << "Uploader is null - skipping";
        uploadErrors.append(tr("%1: uploader is unavailable").arg(currentTask.getServiceName()));
        processNextUploader();
        return;
    }

    qCDebug(runtime) << "Uploading to" << currentTask.getServiceName();

    QProgressDialog* dialog = new QProgressDialog(tr("Uploading to %1").arg(currentTask.getServiceName()),
                                                  tr("Cancel"), 0, 0, this);
    dialog->setWindowTitle(tr("QSO Upload Progress"));
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setValue(0);
    dialog->setAttribute(Qt::WA_DeleteOnClose, true);
    dialog->show();

    connect(uploader, &GenericQSOUploader::uploadedQSO, dialog, [this, dialog, uploader](qulonglong qsoID, bool updateUploadDate)
    {
        // this part updates one QSO - it is use in case of services when a batch upload
        // is not supported
        qCDebug(runtime) << "signal uploadedQSO";

        QString contactIDField("id");
        QString tableName("contacts");
        QString statusField = currentTask.getDBUploadStatusFieldName();
        QString dateField = currentTask.getDBUploadDateFieldName();

        if ( currentTask.getServiceID() == ServiceID::WAVELOGID )
        {
             statusField.remove("contacts_autovalue."); // sqlite does not support aliases in the Update statement.
             dateField.remove("contacts_autovalue.");
             contactIDField = "contactid";
             tableName = "contacts_autovalue";
        }

        const QString &statement = QString("UPDATE %1 "
                                          "SET %2='Y', %3 = CASE WHEN :updateUploadDate THEN strftime('%Y-%m-%d',DATETIME('now', 'utc')) ELSE %3 END "
                                          "WHERE %4 = :qsoID").arg(tableName, statusField, dateField, contactIDField);

        qCDebug(runtime) << statement;

        // update in-DB record
        QSqlQuery updateQuery;
        bool updated = updateQuery.prepare(statement);
        if ( updated )
        {
            updateQuery.bindValue(":qsoID", qsoID);
            updateQuery.bindValue(":updateUploadDate", updateUploadDate);
            updated = updateQuery.exec() && updateQuery.numRowsAffected() == 1;
        }

        if ( updated )
            updated = refreshUploadStates({qsoID});

        if ( !updated )
        {
            const QString taskName = currentTask.getServiceName();
            qCWarning(runtime) << "Cannot update" << taskName << "upload status for QSO" << qsoID << updateQuery.lastError();
            uploadErrors.append(tr("Cannot update %1 status for QSO %2").arg(taskName).arg(qsoID));
            disconnect(uploader, nullptr, dialog, nullptr);
            uploader->abortRequest();
            dialog->done(QDialog::Accepted);
            uploadTaskQueue.clear();
            uploadFinished();
            return;
        }

        if ( currentTask.getServiceID() != ServiceID::EQSLID )
            dialog->setValue(dialog->value() + 1);
    });

    connect(uploader, &GenericQSOUploader::uploadFinished, dialog, [dialog, this, uploader]()
    {
        qCDebug(runtime) << "signal uploadFinished";

        // this part updates all uploaded QSOs - it is use in case of services when a batch upload
        // is supported

        disconnect(uploader, nullptr, dialog, nullptr);
        dialog->done(QDialog::Accepted);
        if ( currentTask.getServiceID() != ServiceID::HRDLOGID
             && currentTask.getServiceID() != ServiceID::QRZCOMID
             && currentTask.getServiceID() != ServiceID::EQSLID
             && currentTask.getServiceID() != ServiceID::WAVELOGID )
        {

            const QString statusField = currentTask.getDBUploadStatusFieldName();
            const QString dateField = currentTask.getDBUploadDateFieldName();
            const QList<qulonglong> idsToUpdate = currentTask.getQSOIDs();

            QStringList idStrings;

            for ( qulonglong id : idsToUpdate )
                idStrings.append(QString::number(id));

            QString statement = QString("UPDATE contacts "
                                        "SET %1='Y', %2 = strftime('%Y-%m-%d',DATETIME('now', 'utc')) "
                                        "WHERE id IN (%3) ").arg(statusField, dateField, idStrings.join(","));

            QSqlQuery updateQuery;
            if ( !updateQuery.prepare(statement) || !updateQuery.exec()
                 || !refreshUploadStates(idsToUpdate) )
            {
                qCWarning(runtime) << "Cannot update" << currentTask.getServiceName()
                                   << "upload status in DB" << updateQuery.lastError();
                uploadErrors.append(tr("Cannot update %1 upload status").arg(currentTask.getServiceName()));
                uploadTaskQueue.clear();
                uploadFinished();
                return;
            }
        }
        processNextUploader();
    });

    connect(uploader, &GenericQSOUploader::uploadError, dialog, [this, dialog, uploader](const QString &msg)
    {
        qCWarning(runtime) << currentTask.getServiceName() << "Upload error:" << msg;
        uploadErrors.append(tr("%1: %2").arg(currentTask.getServiceName(), msg));
        disconnect(uploader, nullptr, dialog, nullptr);
        dialog->done(QDialog::Accepted);
        processNextUploader();
    });

    connect(dialog, &QProgressDialog::canceled, this, [this, uploader]()
    {
        qCDebug(runtime)<< "Operation canceled";
        disconnect(uploader, nullptr, nullptr, nullptr);
        uploader->abortRequest();
        reject();
    });

    QVariantMap uploadConfig;

    // Special params for selected services
    switch ( currentTask.getServiceID() )
    {
    case ServiceID::LOTWID:
    {
        // Pass the selected TQSL location as -l argument; index 0 = let TQSL choose
        if ( ui->lotwLocationCombo->currentIndex() > 0)
            uploadConfig = LotwUploader::generateUploadConfigMap(ui->lotwLocationCombo->currentData().toString());
        break;
    }
    case ServiceID::EQSLID:
        dialog->setAutoClose(false);
        dialog->setAutoReset(false);
        connect(qobject_cast<EQSLUploader *>(uploader), &EQSLUploader::uploadProgress, dialog, &QProgressDialog::setValue);
        uploadConfig = EQSLUploader::generateUploadConfigMap(ui->eqslQTHProfileEdit->text(),
                                                             ui->eqslQSLNone->isChecked(),
                                                             ui->eqslQSLComment->isChecked());
        break;
    case ServiceID::CLUBLOGID:
        uploadConfig = ClubLogUploader::generateUploadConfigMap(ui->myCallsignCheckbox->isChecked()
                                                                ? ui->myCallsignCombo->currentText()
                                                                : StationProfilesManager::instance()->getProfile(ui->myStationProfileCombo->currentText()).callsign,
                                                                ui->clublogClearCheckbox->isChecked());
        break;
    case ServiceID::WAVELOGID:
        uploadConfig = CloudlogUploader::generateUploadConfigMap(ui->wavelogStationIDSpin->value());
        break;
    default:
        break;
    }

    const QList<QSqlRecord> &list = currentTask.getQSOList();

    // set progress bar range for services that do not support the batch upload
    if ( currentTask.getServiceID() == ServiceID::HRDLOGID
         || currentTask.getServiceID() == ServiceID::QRZCOMID
         || currentTask.getServiceID() == ServiceID::EQSLID
         || currentTask.getServiceID() == ServiceID::WAVELOGID )
        dialog->setRange(0, list.size());

    uploader->uploadQSOList(list, uploadConfig);
}

bool UploadQSODialog::refreshUploadStates(const QList<qulonglong> &qsoIDs)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << qsoIDs.size();

    if ( qsoIDs.isEmpty() )
        return true;

    const auto firstRecord = allSelectedQSOs.value(qsoIDs.first());
    if ( firstRecord.isNull() )
    {
        qCWarning(runtime) << "Cannot find QSO for upload state refresh" << qsoIDs.first();
        return false;
    }

    QStringList fields;
    QList<int> fieldIndexes;
    for ( const UploadTask &task : onlineServices )
    {
        const QStringList taskFields = {task.getDBUploadStatusFieldName(), task.getDBUploadDateFieldName()};
        for ( const QString &field : taskFields )
        {
            const int index = firstRecord->indexOf(field.section('.', -1));
            if ( index < 0 )
            {
                qCWarning(runtime) << "Missing upload state field in selected QSO" << field;
                return false;
            }
            fields.append(field);
            fieldIndexes.append(index);
        }
    }

    const int qsoCount = qsoIDs.size();
    const int batchSize = qMin(500, qsoCount);
    QString placeholders = QString("?,").repeated(batchSize);
    placeholders.chop(1);

    QSqlQuery query;
    query.setForwardOnly(true);
    // Read AFTER-trigger results by primary key without repeating the dialog filters.
    if ( !query.prepare(QString("SELECT contacts.id, %1 FROM contacts "
                                "INNER JOIN contacts_autovalue ON contacts.id = contacts_autovalue.contactid "
                                "WHERE contacts.id IN (%2)").arg(fields.join(','), placeholders)) )
    {
        qCWarning(runtime) << "Cannot prepare upload state refresh" << query.lastError();
        return false;
    }

    for ( int offset = 0; offset < qsoCount; offset += batchSize )
    {
        const int count = qMin(batchSize, qsoCount - offset);
        for ( int i = 0; i < batchSize; ++i )
            query.bindValue(i, i < count ? QVariant::fromValue(qsoIDs.at(offset + i)) : QVariant());

        if ( !query.exec() )
        {
            qCWarning(runtime) << "Cannot refresh upload states" << query.lastError();
            return false;
        }

        int received = 0;
        while ( query.next() )
        {
            const auto record = allSelectedQSOs.constFind(query.value(0).toULongLong());
            if ( record == allSelectedQSOs.constEnd() || record.value().isNull() )
            {
                qCWarning(runtime) << "Cannot find selected QSO during upload state refresh" << query.value(0);
                return false;
            }

            // Selected records share one column layout; resolve field positions once per refresh.
            for ( int i = 0; i < fieldIndexes.size(); ++i )
                record.value()->setValue(fieldIndexes.at(i), query.value(i + 1));
            ++received;
        }

        if ( query.lastError().isValid() || received != count )
        {
            qCWarning(runtime) << "Incomplete upload state refresh" << received << "of" << count << query.lastError();
            return false;
        }
    }
    return true;
}

void UploadQSODialog::startUploadQueue()
{
    FCT_IDENTIFICATION;

    if ( ui->dateRangeCheckBox->isChecked()
         && ui->startDateEdit->date() > ui->endDateEdit->date() )
    {
        ui->dateRangeError->setVisible(true);
        QMessageBox::warning(this, tr("QLog Warning"), tr("The end date must be on or after the start date."));
        return;
    }

    saveDialogState();
    uploadErrors.clear();

    for ( auto it = onlineServices.begin(); it != onlineServices.end(); ++it )
        if ( !it.value().isQSOListEmpty() )
            uploadTaskQueue.append(it.value());

    if ( uploadTaskQueue.isEmpty() )
    {
         QMessageBox::information(this, tr("QLog Information"), tr("No QSO found to upload."));
         return;
    }

    processNextUploader();
}

void UploadQSODialog::uploadFinished()
{
    FCT_IDENTIFICATION;

    QString text = uploadErrors.isEmpty() ? tr("QSO(s) were uploaded to the selected services")
                                         : tr("QSO upload completed with errors. Some QSOs may not have been uploaded.");
    QStringList details(uploadErrors);
    const EQSLUploader *eqsl = qobject_cast<EQSLUploader *>(onlineServices.value(ServiceID::EQSLID).getUploader());
    if ( eqsl && !eqsl->getUploadSummary().isEmpty() )
    {
        text += "\n\n" + eqsl->getUploadSummary();
        details.append(eqsl->getUploadDetails());
    }

    QMessageBox result(uploadErrors.isEmpty() ? QMessageBox::Information : QMessageBox::Warning,
                       uploadErrors.isEmpty() ? tr("QLog Information") : tr("QLog Warning"),
                       text, QMessageBox::Ok, this);
    result.setTextFormat(Qt::PlainText);
    if ( !details.isEmpty() )
        result.setDetailedText(details.join("\n\n"));
    result.exec();
    accept();
}

void UploadQSODialog::updateQSONumbers()
{
    FCT_IDENTIFICATION;

    for ( auto it = onlineServices.begin(); it != onlineServices.end(); ++it )
        it->updateQSONumberLabel();
}

void UploadQSODialog::getWavelogStationID()
{
    FCT_IDENTIFICATION;

    CloudlogUploader *ptr = qobject_cast<CloudlogUploader*>(onlineServices.value(ServiceID::WAVELOGID).getUploader());

    if ( ptr )
    {
        connect(ptr, &CloudlogUploader::stationIDsUpdated, this, [ptr, this]()
        {
            availableWavelogStationIDs = ptr->getAvailableStationIDs();
            updateWavelogStationLabel();
        });

        ptr->sendStationInfoReq();
    }
}

void UploadQSODialog::executeQuery()
{
    FCT_IDENTIFICATION;

    if ( !executeQueryEnabled )
    {
        qCDebug(runtime) << "query disabled";
        return;
    }

    allSelectedQSOs.clear();
    detailQSOsModel->clear();
    detailQSOsModel->setHorizontalHeaderLabels({tr("Time"), tr("Callsign"), tr("Mode"), tr("Upload to")});

    UploadSelection::Options options;
    options.includeNo = ui->includeStatusNoCheckbox->isChecked();
    options.includeIgnored = ui->includeIgnoreCheckbox->isChecked();
    options.clearClublog = ui->clublogClearCheckbox->isChecked();
    options.reuploadWavelog = ui->wavelogReuploadCheckbox->isChecked();
    QSet<ServiceID> selectedServices;
    const QString statusColumnTemplate("CASE WHEN (%1) THEN 1 ELSE 0 END AS status_%2");
    QStringList serviceSelectConditions;
    QStringList serviceStatusColumns;

    // prepare all params for building WHERE Clause
    for ( auto it = onlineServices.begin(); it != onlineServices.end(); ++it )
    {
        UploadTask &task = it.value();
        task.clearEnqueuedQSOs();

        if ( !task.isChecked() ) continue;

        selectedServices.insert(it.key());
        const QString serviceSelectCondition = UploadSelection::ownCondition(it.key(), options);
        serviceSelectConditions << serviceSelectCondition;
        serviceStatusColumns << statusColumnTemplate.arg(serviceSelectCondition,
                                                         QString::number(task.getServiceID()));
    }

    const StationProfile &selectedStationProfile = StationProfilesManager::instance()->getProfile(ui->myStationProfileCombo->currentText());

    if ( ui->myStationProfileCheckbox->isChecked() )
    {
        QString toolTip = tr("The values below will be used when an input record does not contain the ADIF values") + "<br/>"
                             + selectedStationProfile.toHTMLString();
        ui->myStationProfileCombo->setToolTip(toolTip);
    }

    const bool dateRangeEnabled = ui->dateRangeCheckBox->isChecked();
    const QDate startDate = ui->startDateEdit->date();
    const QDate endDate = ui->endDateEdit->date();
    const bool dateRangeInvalid = dateRangeEnabled && startDate > endDate;

    ui->dateRangeError->setVisible(dateRangeInvalid);

    if ( serviceSelectConditions.isEmpty() || dateRangeInvalid )
    {
        updateQSONumbers();
        qCDebug(runtime) << "No service checked or invalid date range";
        ui->detailQSOView->setModel(nullptr);
        return;
    }

    QString selectStatement;
    QStringList whereParts;

    whereParts << "(" + serviceSelectConditions.join(" OR ") + ")";

    if ( dateRangeEnabled )
        whereParts << "(datetime(start_time) BETWEEN datetime(:start_date) AND datetime(:end_date))";

    // Prepare Upload QSO Query
    QSqlQuery uploadQSOQuery;

    if ( ui->myCallsignCheckbox->isChecked() )
    {
        whereParts << UploadSelection::callsignCondition();

        if ( !ui->myGridCombo->currentText().isEmpty() && ui->myGridCombo->currentIndex() > 0 )
            whereParts << QLatin1String("my_gridsquare = :my_gridsquare");

        selectStatement = QString("SELECT *, %1 FROM contacts INNER JOIN contacts_autovalue ON contacts.id = contacts_autovalue.contactid "
                                  "WHERE %2 ORDER BY start_time").arg(serviceStatusColumns.join(", "),
                                                                      whereParts.join(" AND "));
        if ( !uploadQSOQuery.prepare(selectStatement) )
        {
            qCDebug(runtime) << "Cannot prepare SQL 1" << selectStatement;
            return;
        }
        uploadQSOQuery.bindValue(":station_callsign", ui->myCallsignCombo->currentText().trimmed());
        uploadQSOQuery.bindValue(":my_gridsquare", ui->myGridCombo->currentText().trimmed());

    }
    else
    {
        whereParts << QLatin1String("station_profiles.profile_name = :profile_name");

        selectStatement = QString("SELECT contacts.*, contacts_autovalue.*, %1 "
                                  "FROM contacts inner join station_profiles on %2 INNER JOIN contacts_autovalue ON contacts.id = contacts_autovalue.contactid "
                                  "WHERE %3 ORDER BY start_time").arg(serviceStatusColumns.join(", "),
                                                                      selectedStationProfile.getContactInnerJoin(),
                                                                      whereParts.join(" AND ") );

        if ( !uploadQSOQuery.prepare(selectStatement) )
        {
            qCDebug(runtime) << "Cannot prepare SQL 2" << selectStatement;
            return;
        }
        uploadQSOQuery.bindValue(":profile_name", selectedStationProfile.profileName);
    }

    if ( dateRangeEnabled )
    {
        // start_time is stored in UTC - compare the boundaries in UTC as well.
        uploadQSOQuery.bindValue(":start_date", startDate.startOfDay(QTimeZone::utc()));
        uploadQSOQuery.bindValue(":end_date", endDate.endOfDay(QTimeZone::utc()));
    }

    qCDebug(runtime) << selectStatement << uploadQSOQuery.boundValues();

    if ( !uploadQSOQuery.exec() )
    {
        qCWarning(runtime) << "cannot execute statement" << uploadQSOQuery.lastError().text();
        return;
    }

    QList<QStandardItem*> rowItems;
    QStringList serviceNames;

    // update QSO Detail and QSO list
    while ( uploadQSOQuery.next() )
    {
        rowItems.clear();
        serviceNames.clear();

        auto rec = QSharedPointer<QSqlRecord>::create(uploadQSOQuery.record());
        allSelectedQSOs.insert(rec->value("id").toULongLong(), rec);

        QSet<ServiceID> ownEligible;
        QSet<ServiceID> blocked;
        for ( ServiceID service : selectedServices )
        {
            if ( rec->value("status_" + QString::number(service)).toBool() )
                ownEligible.insert(service);
            const QString field = UploadSelection::statusField(service).section('.', -1);
            if ( rec->value(field).toString().toUpper() == "N" && !options.includeNo )
                blocked.insert(service);
        }
        const QSet<ServiceID> selected = UploadSelection::selectedServices(selectedServices, ownEligible, blocked);
        for ( auto it = onlineServices.begin(); it != onlineServices.end(); ++it )
        {
            if ( selected.contains(it.key()) )
            {
                serviceNames << it->getServiceName();
                it->addQSO(rec);
            }
        }
        rowItems << new QStandardItem(rec->value("start_time").toDateTime()
                                                              .toTimeZone(QTimeZone::utc())
                                                              .toString(locale.formatDateTimeShortWithYYYY()));
        rowItems << new QStandardItem(rec->value("callsign").toString());
        rowItems << new QStandardItem(rec->value("mode").toString());
        rowItems << new QStandardItem(serviceNames.join(", "));
        detailQSOsModel->appendRow(rowItems);
    }
    ui->detailQSOView->setModel(detailQSOsModel);
    ui->detailQSOView->resizeColumnsToContents();
    updateQSONumbers();
    updateLotwLocationWarning();
    qCDebug(runtime) << "finiched";
}

void UploadQSODialog::handleCallsignChange(const QString &myCallsign)
{
    FCT_IDENTIFICATION;

    ui->myGridLabel->blockSignals(true);
    ui->myGridCombo->setModel(new SqlListModel("SELECT DISTINCT UPPER(my_gridsquare) "
                                               "FROM contacts "
                                               "WHERE COALESCE(NULLIF(TRIM(station_callsign), ''), TRIM(operator)) ='" + QString(myCallsign).replace("'", "''") + "' ORDER BY my_gridsquare", tr("Any"), ui->myGridCombo));
    ui->myGridCombo->setCurrentIndex(0);
    executeQuery();
    ui->myGridLabel->blockSignals(false);
    updateLotwLocationWarning();
}

void UploadQSODialog::updateLotwLocationWarning()
{
    FCT_IDENTIFICATION;

    // selected "Unspecified" – nothing to validate
    if ( ui->lotwLocationCombo->currentIndex() <= 0 )
    {
        ui->lotwLocationWarningLabel->setVisible(false);
        return;
    }

    QString filterCallsign;
    QString filterGrid;
    bool checkGrid = false;

    if ( ui->myCallsignCheckbox->isChecked() )
    {
        filterCallsign = ui->myCallsignCombo->currentText().toUpper().trimmed();
        // myGridCombo index 0 means "Any" – skip the grid check in that case
        checkGrid = ui->myGridCombo->currentIndex() > 0;
        if ( checkGrid )
            filterGrid = ui->myGridCombo->currentText().toUpper().trimmed();
    }
    else
    {
        // Station Profile mode
        const StationProfile &profile = StationProfilesManager::instance()->getProfile(ui->myStationProfileCombo->currentText());
        filterCallsign = profile.callsign.toUpper().trimmed();
        checkGrid = !profile.locator.trimmed().isEmpty();
        if ( checkGrid )
            filterGrid = profile.locator.toUpper().trimmed();
    }

    const QString selectedName = ui->lotwLocationCombo->currentData().toString();

    for ( const TQSLStationLocation &loc : static_cast<const QList<TQSLStationLocation>>(tqslLocations) )
    {
        if ( loc.name != selectedName )
            continue;

        const bool callsignMismatch = !loc.callsign.isEmpty()
                                      && !filterCallsign.isEmpty()
                                      && loc.callsign.toUpper() != filterCallsign;

        // Compare only the 4-character grid square prefix
        const bool gridMismatch = checkGrid
                                  && !loc.grid.isEmpty()
                                  && loc.grid.toUpper().left(4) != filterGrid.left(4);

        if ( callsignMismatch && gridMismatch )
        {
            ui->lotwLocationWarningLabel->setText(
                QString("⚠ ") + tr("Location callsign (%1) and grid (%2) do not match selected filters")
                                .arg(loc.callsign, loc.grid.toUpper()));
        }
        else if ( callsignMismatch )
        {
            ui->lotwLocationWarningLabel->setText(
                QString("⚠ ") + tr("Location callsign (%1) does not match selected callsign (%2)")
                                .arg(loc.callsign, filterCallsign));
        }
        else if ( gridMismatch )
        {
            ui->lotwLocationWarningLabel->setText(
                QString("⚠ ") + tr("Location grid (%1) does not match selected grid (%2)")
                                .arg(loc.grid.toUpper(), filterGrid));
        }

        ui->lotwLocationWarningLabel->setVisible(callsignMismatch || gridMismatch);
        return;
    }

    ui->lotwLocationWarningLabel->setVisible(false);
}

void UploadQSODialog::updateWavelogStationLabel()
{
    FCT_IDENTIFICATION;

    const CloudlogUploader::StationProfile &currProfile = availableWavelogStationIDs.value(ui->wavelogStationIDSpin->value());

    ui->wavelogStationIDProfileLabel->setText(( currProfile.station_id == ui->wavelogStationIDSpin->value()) ? currProfile.station_profile_name + " [" + currProfile.station_callsign + " / " + currProfile.station_gridsquare + "]"
                                                                                                             : tr("Unknown"));
}
