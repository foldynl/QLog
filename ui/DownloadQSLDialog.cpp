#include <QMessageBox>
#include <QProgressDialog>
#include <QPointer>
#include <algorithm>
#include "DownloadQSLDialog.h"
#include "qpushbutton.h"
#include "ui_DownloadQSLDialog.h"
#include "models/SqlListModel.h"
#include "core/debug.h"
#include "data/StationProfile.h"
#include "service/lotw/Lotw.h"
#include "service/eqsl/Eqsl.h"
#include "ui/QSLImportStatDialog.h"
#include "core/LogParam.h"

MODULE_IDENTIFICATION("qlog.ui.downloadqsldialog");

DownloadQSLDialog::DownloadQSLDialog(QWidget *parent)
    : QDialog(parent),
      ui(new Ui::DownloadQSLDialog),
      lotwUsername(LotwBase::getUsername())
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    SqlListModel *callsignModel = new SqlListModel(
                                          "SELECT DISTINCT "
                                          "UPPER(COALESCE(NULLIF(TRIM(station_callsign), ''), TRIM(operator))) "
                                          "FROM contacts "
                                          "WHERE NULLIF(TRIM(station_callsign), '') IS NOT NULL "
                                          "OR NULLIF(TRIM(operator), '') IS NOT NULL "
                                          "ORDER BY 1",
                                          tr("All Log Callsigns"),
                                          ui->lotwMyCallsignCombo);
    while ( callsignModel->canFetchMore(QModelIndex()) )
        callsignModel->fetchMore(QModelIndex());
    ui->lotwMyCallsignCombo->setModel(callsignModel);
    ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("&Download"));

    const StationProfile &profile = StationProfilesManager::instance()->getCurProfile1();
    const int profileIndex = ui->lotwMyCallsignCombo->findText(profile.callsign);

    if ( LogParam::hasDownloadQSLLoTWLastCall() )
    {
        const QString lastCall = LogParam::getDownloadQSLLoTWLastCall();
        const int lastCallIndex = ui->lotwMyCallsignCombo->findText(lastCall);
        if ( lastCall.isEmpty() )
            ui->lotwMyCallsignCombo->setCurrentIndex(0);
        else
            ui->lotwMyCallsignCombo->setCurrentIndex(lastCallIndex >= 0 ? lastCallIndex
                                                                        : qMax(profileIndex, 0));
    }
    else
        ui->lotwMyCallsignCombo->setCurrentIndex(qMax(profileIndex, 0));

    loadDialogState();

    connect(ui->lotwMyCallsignCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this] { loadLotwDate(); });
    connect(ui->eqslQTHProfileEdit, &QLineEdit::textEdited,
            this, [this] { loadEqslDate(); });

    // Enable options based on the configuration
    if ( lotwUsername.isEmpty() )
    {
        ui->lotwGroupBox->setChecked(false);
        ui->lotwGroupBox->setEnabled(false);
        ui->lotwGroupBox->setToolTip(tr("LoTW is not configured properly.<p> Please, use <b>Settings</b> dialog to configure it.</p>"));
    }

    if ( EQSLBase::getUsername().isEmpty() )
    {
        ui->eqslGroupBox->setChecked(false);
        ui->eqslGroupBox->setEnabled(false);
        ui->eqslGroupBox->setToolTip(tr("eQSL is not configured properly.<p> Please, use <b>Settings</b> dialog to configure it.</p>"));
    }

    setupDateControls(ui->eqslGroupBox, ui->eqslDateRangeRadio, ui->eqslDateEdit, ui->eqslEndDateEdit,
                      ui->eqslDateToLabel, ui->eqslDateHint, ui->eqslDateError, [this] { loadEqslDate(); });
    setupDateControls(ui->lotwGroupBox, ui->lotwDateRangeRadio, ui->lotwDateEdit, ui->lotwEndDateEdit,
                      ui->lotwDateToLabel, ui->lotwDateHint, ui->lotwDateError, [this] { loadLotwDate(); });
}

DownloadQSLDialog::~DownloadQSLDialog()
{
    FCT_IDENTIFICATION;
    delete ui;
}

void DownloadQSLDialog::setupDateControls(QGroupBox *service, QRadioButton *rangeMode,
                                         QDateEdit *startDate, QDateEdit *endDate,
                                         QLabel *toLabel, QLabel *hint, QLabel *error,
                                         const std::function<void()> &loadSinceDate)
{
    FCT_IDENTIFICATION;

    const QString dateFormat = locale.formatDateShortWithYYYY();
    startDate->setDisplayFormat(dateFormat);
    endDate->setDisplayFormat(dateFormat);

    const auto updateHint = [=]
    {
        const bool range = rangeMode->isChecked();
        const QDate from = startDate->date();
        const QDate to = range ? endDate->date() : QDateTime::currentDateTimeUtc().date();
        hint->setVisible(service->isChecked() && from < to.addMonths(-6));
        error->setVisible(service->isChecked() && range && from > to);
    };

    const auto updateMode = [=](QAbstractButton *mode, bool checked)
    {
        if ( !checked )
            return;

        const bool range = mode == rangeMode;
        toLabel->setVisible(range);
        endDate->setVisible(range);
        if ( range )
        {
            const QDate today = QDateTime::currentDateTimeUtc().date();
            startDate->setDate(today.addMonths(-6));
            endDate->setDate(today);
        }
        else
            loadSinceDate();
        updateHint();
    };

    QButtonGroup *modeGroup = rangeMode->group();
    connect(modeGroup, QOverload<QAbstractButton *, bool>::of(&QButtonGroup::buttonToggled), this, updateMode);
    connect(startDate, &QDateEdit::dateChanged, this, updateHint);
    connect(endDate, &QDateEdit::dateChanged, this, updateHint);
    connect(service, &QGroupBox::toggled, this, updateHint);
    updateMode(modeGroup->checkedButton(), true);
}

void DownloadQSLDialog::startNextDownload()
{
    FCT_IDENTIFICATION;

    if (!downloadQueue.isEmpty())
    {
        auto next = downloadQueue.dequeue();
        next(); // call Lambda for service;
    }
    else
    {
        ui->buttonBox->setEnabled(true);
        const bool range = (ui->eqslGroupBox->isChecked() && ui->eqslDateRangeRadio->isChecked())
                           || (ui->lotwGroupBox->isChecked() && ui->lotwDateRangeRadio->isChecked());
        const bool hasErrors = std::any_of(downloadStat.cbegin(), downloadStat.cend(), [](const QSLMergeStat &stats)
        {
            return !stats.errorQSLs.isEmpty();
        });
        QSLImportStatDialog statDialog(downloadStat);
        downloadStat.clear();
        if ( statDialog.exec() == QDialog::Rejected && !range && !hasErrors )
            done(QDialog::Accepted);
    }
}

void DownloadQSLDialog::loadDialogState()
{
    FCT_IDENTIFICATION;

    /********/
    /* LoTW */
    /********/
    ui->lotwGroupBox->setChecked(LogParam::getDownloadQSLServiceState("lotw"));
    (LogParam::getDownloadQSLServiceLastQSOQSL("lotw") ? ui->lotwQslsSinceRadio : ui->lotwQsosSinceRadio)->setChecked(true);

    /********/
    /* eQSL */
    /********/
    ui->eqslGroupBox->setChecked(LogParam::getDownloadQSLServiceState("eqsl"));
    (LogParam::getDownloadQSLServiceLastQSOQSL("eqsl") ? ui->eqslQslsSinceRadio
                                                       : ui->eqslQsosSinceRadio)->setChecked(true);
    ui->eqslQTHProfileEdit->setText(LogParam::getDownloadQSLeQSLLastProfile());
}

void DownloadQSLDialog::loadLotwDate()
{
    FCT_IDENTIFICATION;

    if ( ui->lotwDateRangeRadio->isChecked() )
        return;

    const bool qslSince = ui->lotwQslsSinceRadio->isChecked();
    const QStringList stationCallsigns = selectedLotwCallsigns();
    QDate lastDate(1900, 1, 1);

    if ( !stationCallsigns.isEmpty() )
    {
        lastDate = LogParam::getDownloadQSLLoTWLastDate(lotwUsername, stationCallsigns.first(), qslSince);

        for ( int i = 1; i < stationCallsigns.size(); i++ )
            lastDate = qMin(lastDate,
                            LogParam::getDownloadQSLLoTWLastDate(lotwUsername, stationCallsigns.at(i), qslSince));
    }

    ui->lotwDateEdit->setDate(lastDate);
}

void DownloadQSLDialog::loadEqslDate()
{
    FCT_IDENTIFICATION;

    if ( ui->eqslDateRangeRadio->isChecked() )
        return;

    ui->eqslDateEdit->setDate(
                LogParam::getDownloadQSLeQSLStartDate(
                    EQSLBase::getUsername(),
                    ui->eqslQTHProfileEdit->text(),
                    ui->eqslQslsSinceRadio->isChecked()));
}

void DownloadQSLDialog::saveDialogState()
{
    FCT_IDENTIFICATION;

    /********/
    /* LoTW */
    /********/
    LogParam::setDownloadQSLServiceState("lotw", ui->lotwGroupBox->isChecked());
    if ( !ui->lotwDateRangeRadio->isChecked() )
        LogParam::setDownloadQSLServiceLastQSOQSL("lotw", ui->lotwQslsSinceRadio->isChecked());
    LogParam::setDownloadQSLLoTWLastCall(
                ui->lotwMyCallsignCombo->currentIndex() == 0
                ? QString()
                : ui->lotwMyCallsignCombo->currentText());

    /********/
    /* eQSL */
    /********/
    LogParam::setDownloadQSLServiceState("eqsl", ui->eqslGroupBox->isChecked());
    if ( !ui->eqslDateRangeRadio->isChecked() )
        LogParam::setDownloadQSLServiceLastQSOQSL("eqsl", ui->eqslQslsSinceRadio->isChecked());
    LogParam::setDownloadQSLeQSLLastProfile(ui->eqslQTHProfileEdit->text());
}

QStringList DownloadQSLDialog::selectedLotwCallsigns() const
{
    FCT_IDENTIFICATION;

    if ( ui->lotwMyCallsignCombo->currentIndex() > 0 )
        return {ui->lotwMyCallsignCombo->currentText()};

    QStringList stationCallsigns;

    for ( int i = 1; i < ui->lotwMyCallsignCombo->count(); i++ )
        stationCallsigns.append(ui->lotwMyCallsignCombo->itemText(i));

    return stationCallsigns;
}

QProgressDialog *DownloadQSLDialog::prepareDownload(GenericQSLDownloader *service,
                                                    const QString &serviceName,
                                                    const std::function<void()> &downloadSucceeded)
{
    FCT_IDENTIFICATION;

    QPointer<QProgressDialog> progressDialog = new QProgressDialog("", tr("Cancel"), 0, 0, this);
    progressDialog->setWindowTitle(tr("QSL Download Progress"));
    progressDialog->setWindowModality(Qt::WindowModal);
    progressDialog->setRange(0, 0);
    // Each LoTW callsign can reach 100% before the download is finished.
    progressDialog->setAutoReset(false);
    progressDialog->setAttribute(Qt::WA_DeleteOnClose, true);
    progressDialog->show();
    progressDialog->setLabelText(tr("Downloading from %1").arg(serviceName));

    connect(service, &GenericQSLDownloader::receiveQSLProgress, progressDialog.data(), &QProgressDialog::setValue);

    connect(service, &GenericQSLDownloader::receiveQSLStarted, this, [progressDialog, serviceName]
    {
        if ( !progressDialog )
            return;
        progressDialog->setLabelText(tr("Processing %1 QSLs").arg(serviceName));
        progressDialog->setRange(0, 100);
    });

    connect(service, &GenericQSLDownloader::receiveQSLComplete, this,
            [service, progressDialog, serviceName, downloadSucceeded, this](QSLMergeStat stats)
    {
        qCDebug(runtime) << "Service:" << serviceName;
        qCDebug(runtime) << "New QSLs: " << stats.newQSLs;
        qCDebug(runtime) << "Unmatched QSLs: " << stats.unmatchedQSLs;

        downloadSucceeded();

        if ( progressDialog )
            progressDialog->done(QDialog::Accepted);
        downloadStat[serviceName] = stats;

        service->deleteLater();
        startNextDownload();
    });

    connect(service, &GenericQSLDownloader::receiveQSLFailed, this, [this, service, progressDialog, serviceName](const QString &error, QSLMergeStat stats)
    {
        const bool canceled = !progressDialog || progressDialog->wasCanceled();
        if ( progressDialog )
            progressDialog->done(QDialog::Accepted);
        if ( !canceled )
        {
            stats.errorQSLs.append(error);
            QMessageBox::critical(this, tr("QLog Error"), tr("%1 update failed: ").arg(serviceName) + error);
        }
        downloadStat[serviceName] = stats;
        service->deleteLater();
        startNextDownload();
    });

    connect(progressDialog.data(), &QProgressDialog::canceled, this, [this, service]()
    {
        qCDebug(runtime)<< "Operation canceled";

        downloadQueue.clear();
        service->abortDownload();
    });

    return progressDialog.data();
}

void DownloadQSLDialog::downloadQSLs()
{
    FCT_IDENTIFICATION;

    const QDate eqslEndDate = ui->eqslDateRangeRadio->isChecked() ? ui->eqslEndDateEdit->date() : QDate();
    const QDate lotwEndDate = ui->lotwDateRangeRadio->isChecked() ? ui->lotwEndDateEdit->date() : QDate();
    if ( ui->eqslGroupBox->isChecked() && eqslEndDate.isValid() && ui->eqslDateEdit->date() > eqslEndDate )
    {
        ui->eqslEndDateEdit->setFocus();
        return;
    }
    if ( ui->lotwGroupBox->isChecked() && lotwEndDate.isValid() && ui->lotwDateEdit->date() > lotwEndDate )
    {
        ui->lotwEndDateEdit->setFocus();
        return;
    }

    saveDialogState();

    downloadQueue.clear();

    if ( ui->eqslGroupBox->isChecked() )
        downloadQueue.enqueue([this, eqslEndDate]()
        {
            EQSLQSLDownloader* eqsl = new EQSLQSLDownloader(this);
            const bool qslSinceActive = ui->eqslQslsSinceRadio->isChecked();
            const QString username = EQSLBase::getUsername();
            const QString qthProfile = ui->eqslQTHProfileEdit->text();
            const QDate startDate = ui->eqslDateEdit->date();
            const QDate nextStartDate = qslSinceActive ? QDateTime::currentDateTimeUtc().date() : startDate;
            prepareDownload(eqsl, "eQSL",
                            [username, qthProfile, qslSinceActive, nextStartDate, eqslEndDate]
            {
                if ( !eqslEndDate.isValid() )
                    LogParam::setDownloadQSLeQSLStartDate(username, qthProfile, qslSinceActive, nextStartDate);
            });
            if ( eqslEndDate.isValid() )
                eqsl->receiveQSL(startDate, eqslEndDate, qthProfile);
            else
                eqsl->receiveQSL(startDate, !qslSinceActive, qthProfile);
        });

    if ( ui->lotwGroupBox->isChecked() )
        downloadQueue.enqueue([this, lotwEndDate]()
        {
            LotwQSLDownloader *lotw = new LotwQSLDownloader(lotwUsername, this);
            const bool qslSinceActive = ui->lotwQslsSinceRadio->isChecked();
            const QStringList stationCallsigns = selectedLotwCallsigns();
            const QDate downloadStartedDate = QDateTime::currentDateTimeUtc().date();
            const QString serviceName = QStringLiteral("LoTW");
            const QPointer<QProgressDialog> progressDialog = prepareDownload(lotw, serviceName, [] {});
            connect(lotw, &LotwQSLDownloader::stationCallsignComplete, this,
                    [this, qslSinceActive, downloadStartedDate, progressDialog, serviceName, lotwEndDate](const QString &stationCallsign)
            {
                if ( !lotwEndDate.isValid() )
                    LogParam::setDownloadQSLLoTWLastDate(lotwUsername, stationCallsign, qslSinceActive, downloadStartedDate);

                if ( !progressDialog )
                    return;
                progressDialog->setRange(0, 0);
                progressDialog->setLabelText(tr("Downloading from %1").arg(serviceName));
            });
            lotw->receiveQSLs(ui->lotwDateEdit->date(),
                             !qslSinceActive,
                             stationCallsigns,
                             lotwEndDate);
        });

    if ( downloadQueue.isEmpty() )
    {
        QMessageBox::information(this, tr("QLog Information"), tr("No service selected"));
        return;
    }

    // Download Execution
    ui->buttonBox->setEnabled(false);
    startNextDownload();
}

void DownloadQSLDialog::reject()
{
    FCT_IDENTIFICATION;

    if ( ui->buttonBox->isEnabled() )
        QDialog::reject();
}
