#include "ui/ExportDialog.h"
#include <QDebug>
#include <QFileDialog>
#include "ui/QLogFileDialog.h"
#include <QMessageBox>
#include <QProgressDialog>
#include <QSaveFile>
#include <QSqlError>
#include "ui_ExportDialog.h"
#include <logformat/PotaAdiFormat.h>

#include "core/debug.h"
#include "models/SqlListModel.h"
#include "data/StationProfile.h"
#include "ui/ColumnSettingDialog.h"
#include "data/Data.h"
#include "data/QSOFieldEnums.h"
#include "core/LogParam.h"
#include "core/QSOFilterManager.h"

MODULE_IDENTIFICATION("qlog.ui.exportdialog");

ExportDialog::ExportDialog(QWidget *parent) :
   ExportDialog(QList<QSqlRecord>(), parent)
{
    FCT_IDENTIFICATION;

    this->setWindowTitle(tr("Export QSOs"));

    ui->myCallsignComboBox->setModel(new SqlListModel("SELECT DISTINCT UPPER(station_callsign) FROM contacts ORDER BY station_callsign", "", ui->myCallsignComboBox));
    ui->myCallsignComboBox->setCurrentText(StationProfilesManager::instance()->getCurProfile1().callsign.toUpper());
    ui->myGridComboBox->setModel(new SqlListModel("SELECT DISTINCT UPPER(my_gridsquare) FROM contacts WHERE station_callsign ='"
                                                + QString(ui->myCallsignComboBox->currentText()).replace("'", "''")
                                                + "' ORDER BY my_gridsquare", "", ui->myGridComboBox));
    ui->startDateEdit->setDisplayFormat(locale.formatDateShortWithYYYY());
    ui->startDateEdit->setDate(QDate::currentDate());
    ui->endDateEdit->setDisplayFormat(locale.formatDateShortWithYYYY());
    ui->endDateEdit->setDate(QDate::currentDate().addDays(1));

    ui->userFilterComboBox->setModel(QSOFilterManager::QSOFilterModel("", ui->userFilterComboBox));
    ui->userFilterCheckBox->setEnabled(ui->userFilterComboBox->count() > 0);

    const StationProfile &profile = StationProfilesManager::instance()->getCurProfile1();
    ui->myStationProfileComboBox->setModel(new SqlListModel("SELECT DISTINCT profile_name FROM station_profiles ORDER BY profile_name", "", ui->myStationProfileComboBox));
    int index = ui->myStationProfileComboBox->findText(profile.profileName);
    ui->myStationProfileComboBox->setCurrentIndex( ( index >= 0 ) ? index : -1);
}

ExportDialog::ExportDialog(const QList<QSqlRecord>& qsos, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::ExportDialog),
    qsos4export(qsos)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("&Export"));

    if ( qsos4export.size() > 0 )
    {
        ui->filterGroup->setVisible(false);
        ui->addlSentStatusCheckbox->setVisible(false);
        ui->addlSentStatusICheckBox->setVisible(false);
        ui->addlSentStatusNCheckBox->setVisible(false);
        ui->addlSentStatusAlreadySentCheckBox->setVisible(false);
        adjustSize();
    }

    fillQSLSendViaCombo();
    fillExportTypeCombo();
    fillExportedColumnsCombo();
    // not posibility to define Exported Columns here
}

void ExportDialog::browse()
{
    FCT_IDENTIFICATION;

    QSettings settings; //platform-dependent, must be present
    const QString lastPath = ( ui->fileEdit->text().isEmpty() ) ? settings.value("export/last_path", QDir::homePath()).toString()
                                                                : ui->fileEdit->text();
    const QString format = ui->typeSelect->currentText();

#ifdef QLOG_FLATPAK
    QString filename;
    if ( format == "POTA" )
    {
        const QString directory = QFileDialog::getExistingDirectory(this, tr("Export POTA Files"),
                                                                     ui->fileEdit->text().isEmpty() ? lastPath : QFileInfo(lastPath).absolutePath());
        if ( directory.isEmpty() )
            return;

        const QString basename = QFileInfo(ui->fileEdit->text()).fileName();
        filename = QDir(directory).filePath(basename.isEmpty() ? QStringLiteral("pota.adi") : basename);
    }
    else
        filename = QLogFileDialog::getSaveFileName(this, windowTitle(), lastPath,
                                                   exportFileFilter(format), exportFileSuffix(format));
    if ( filename.isEmpty() )
        return;
    confirmedExportPath = filename;
#else
    QFileDialog dialog(this, windowTitle(), lastPath, exportFileFilter(format));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setDefaultSuffix(exportFileSuffix(format));
    // The final target can also change when the export format is changed.
    // Confirm overwrites centrally in runExport() for the actual target path.
    dialog.setOption(QFileDialog::DontConfirmOverwrite);

    if ( dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty() )
        return;

    const QString filename = dialog.selectedFiles().constFirst();
#endif
    settings.setValue("export/last_path", QFileInfo(filename).path());
    ui->fileEdit->setText(filename);
}

void ExportDialog::toggleDateRange()
{
    FCT_IDENTIFICATION;

    ui->startDateEdit->setEnabled(ui->dateRangeCheckBox->isChecked());
    ui->endDateEdit->setEnabled(ui->dateRangeCheckBox->isChecked());
}

void ExportDialog::toggleMyCallsign()
{
    FCT_IDENTIFICATION;
    ui->myCallsignComboBox->setEnabled(ui->myCallsignCheckBox->isChecked());
    if ( ui->myCallsignCheckBox->isChecked() )
        ui->myStationProfileCheckbox->setChecked(false);
}

void ExportDialog::toggleMyGridsquare()
{
    FCT_IDENTIFICATION;
    ui->myGridComboBox->setEnabled(ui->myGridCheckBox->isChecked());
    if ( ui->myGridCheckBox->isChecked() )
        ui->myStationProfileCheckbox->setChecked(false);
}

void ExportDialog::toggleQslSendVia()
{
    FCT_IDENTIFICATION;
    ui->qslSendViaComboBox->setEnabled(ui->qslSendViaCheckbox->isChecked());
}

void ExportDialog::toggleSentStatus()
{
    FCT_IDENTIFICATION;
    ui->addlSentStatusICheckBox->setEnabled(ui->addlSentStatusCheckbox->isChecked());
    ui->addlSentStatusNCheckBox->setEnabled(ui->addlSentStatusCheckbox->isChecked());
    ui->addlSentStatusAlreadySentCheckBox->setEnabled(ui->addlSentStatusCheckbox->isChecked());
}

void ExportDialog::toggleUserFilter()
{
    FCT_IDENTIFICATION;

    ui->userFilterComboBox->setEnabled(ui->userFilterCheckBox->isChecked());
}

void ExportDialog::toggleStationProfile()
{
    FCT_IDENTIFICATION;

    bool isStationProfileActive = ui->myStationProfileCheckbox->isChecked();
    ui->myStationProfileComboBox->setEnabled(isStationProfileActive);
    if ( isStationProfileActive )
    {
        ui->myCallsignCheckBox->setChecked(false);
        ui->myGridCheckBox->setChecked(false);
    }

    onStationProfileChange();
}

void ExportDialog::onStationProfileChange()
{
    FCT_IDENTIFICATION;

    const StationProfile &selectedStationProfile = StationProfilesManager::instance()->getProfile(ui->myStationProfileComboBox->currentText());

    if ( ui->myStationProfileCheckbox->isChecked() )
    {
        QString toolTip = tr("Export only QSOs matching this station profile") + "<br/>"
                             + selectedStationProfile.toHTMLString();
        ui->myStationProfileComboBox->setToolTip(toolTip);
    }
    else
        ui->myStationProfileComboBox->setToolTip({});
}

void ExportDialog::runExport()
{
    FCT_IDENTIFICATION;

#ifdef QLOG_FLATPAK
    if ( !ui->fileEdit->text().isEmpty() && ui->fileEdit->text() != confirmedExportPath )
    {
        browse();
        if ( ui->fileEdit->text() != confirmedExportPath )
            return;
    }
#endif

    const QString filename = ui->fileEdit->text();

    if ( filename.isEmpty() )
    {
        QMessageBox::warning(this, QMessageBox::tr("QLog Warning"),
                             tr("Choose a logbook export file before exporting."));
        return;
    }

    if ( QFileInfo::exists(filename)
#ifdef QLOG_FLATPAK
         && ui->typeSelect->currentText() == "POTA"
#endif
         )
    {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this,
            windowTitle(),
            tr("The logbook export file %1 already exists. Overwrite it?").arg(filename),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);

        if ( answer != QMessageBox::Yes )
            return;
    }

    const bool isPota = ui->typeSelect->currentText() == "POTA";
    QFile ordinaryFile(filename);
    QSaveFile potaFile(filename);
    QFileDevice *file = &ordinaryFile;
    if ( isPota )
        file = &potaFile;

    if ( !file->open(QFile::WriteOnly | QFile::Text) )
    {
        QLogFileDialog::showError(this, tr("Export Logbook"),
                             tr("Cannot create the %1 logbook export file %2:\n%3")
                                 .arg(ui->typeSelect->currentText(), filename, file->errorString()));
        return;
    }

    QTextStream out(file);

    LogFormat *format = LogFormat::open(ui->typeSelect->currentText(), out);

    if ( !format )
    {
        qCritical() << "unknown log format";
        QLogFileDialog::showError(this, tr("Export Logbook"),
                               tr("Cannot save the logbook export %1. The selected format %2 is unavailable.")
                                   .arg(filename, ui->typeSelect->currentText()));
        return;
    }

    PotaAdiFormat *potaFormat = dynamic_cast<PotaAdiFormat *>(format);

    if ( potaFormat )
    {
        potaFormat->setPotaOnly(true);
        potaFormat->setExportDirectory(QFileInfo(filename).absolutePath());
        potaFormat->setOverwriteConfirmation([this](const QString &path)
        {
            return QMessageBox::question(this, windowTitle(),
                                          tr("The file %1 already exists. Replace it?").arg(path),
                                          QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        });
    }

    if ( ui->dateRangeCheckBox->isChecked() )
        format->setFilterDateRange(ui->startDateEdit->date(), ui->endDateEdit->date());

    if ( ui->myStationProfileCheckbox->isChecked() )
    {
        const StationProfile &profile = StationProfilesManager::instance()->getProfile(
            ui->myStationProfileComboBox->currentText());
        format->setFilterStationProfile(profile);
    }

    if ( ui->myCallsignCheckBox->isChecked() )
        format->setFilterMyCallsign(ui->myCallsignComboBox->currentText());

    if ( ui->myGridCheckBox->isChecked() )
        format->setFilterMyGridsquare(ui->myGridComboBox->currentText());

    if ( ui->userFilterCheckBox->isChecked() )
        format->setUserFilter(ui->userFilterComboBox->currentText());

    if ( ui->exportTypeCombo->currentData() == "qsl"
         && ui->qslSendViaCheckbox->isChecked() )
        format->setFilterSendVia(ui->qslSendViaComboBox->currentData().toString());

    if ( ui->exportTypeCombo->currentData() == "qsl" )
    {
        format->setFilterSentPaperQSL((ui->addlSentStatusCheckbox->isChecked()) ? ui->addlSentStatusNCheckBox->isChecked() : false,
                                      (ui->addlSentStatusCheckbox->isChecked()) ? ui->addlSentStatusICheckBox->isChecked() : false,
                                      (ui->addlSentStatusCheckbox->isChecked()) ? ui->addlSentStatusAlreadySentCheckBox->isChecked() : false);
    }

    if ( exportedColumns.count() > 0 )
    {
        //translate column indexes to SQL column names
        QSetIterator<int> i(exportedColumns);
        QSqlRecord record = logbookmodel.record();
        QStringList fields;
        while ( i.hasNext() )
        {
            fields << record.fieldName(i.next());
        }
        format->setExportedFields(fields);
    }

    // Modal progress dialog
    QProgressDialog progressDialog(tr("Exporting..."), tr("Cancel"), 0, 100, this);
    progressDialog.setWindowTitle(tr("Export Progress"));
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setMinimumDuration(0);

    connect(format, &LogFormat::exportProgress, &progressDialog, &QProgressDialog::setValue);

    long count = 0L;

    if ( qsos4export.size() > 0 )
    {
        count = format->runExport(qsos4export);
    }
    else
    {
        count = format->runExport();
    }

    progressDialog.close();

    out.flush();
    QString error = potaFormat ? potaFormat->exportErrorString() : QString();
    if ( error.isEmpty() && (out.status() != QTextStream::Ok || !file->flush()) )
        error = tr("Cannot finish writing the %1 logbook export %2:\n%3")
                    .arg(ui->typeSelect->currentText(), filename, file->errorString());
    if ( error.isEmpty() && isPota && !potaFile.commit() )
        error = tr("Cannot save the completed main POTA export as %1:\n%2").arg(filename, potaFile.errorString());

    if ( !error.isEmpty() )
    {
        delete format;
        QLogFileDialog::showError(this, tr("Export Logbook"),
                               isPota ? tr("%1\n\nSome files may already have been saved.").arg(error) : error);
        return;
    }

    if ( count > 0 && qsos4export.isEmpty()
         && ui->exportTypeCombo->currentData() == "qsl" && ui->markAsSentCheckbox->isChecked()
         && !markQSOAsSent(format) )
        QMessageBox::warning(this, tr("QLog Error"), tr("Cannot mark exported QSOs as Sent"));

    delete format;

    if ( isPota && qsos4export.size() > 0 ) // TODO: correctly calculate
                                                // the exported QSOs in case of POTA formatter and direct export dialog
        QMessageBox::information(this, QMessageBox::tr("QLog Information"),
                                 QMessageBox::tr("Exported."));
    else
        QMessageBox::information(this, QMessageBox::tr("QLog Information"),
                                 QMessageBox::tr("Exported %n contact(s).", "", count));

    accept();
}

void ExportDialog::myCallsignChanged(const QString &myCallsign)
{
    FCT_IDENTIFICATION;

    ui->myGridComboBox->setModel(new SqlListModel("SELECT DISTINCT UPPER(my_gridsquare) FROM contacts WHERE station_callsign ='"
                                                  + QString(myCallsign).replace("'", "''") + "' ORDER BY my_gridsquare", "", ui->myGridComboBox));
}

void ExportDialog::showColumnsSetting()
{
    FCT_IDENTIFICATION;

    // don't want to export QSO ID because it is not a ADIF field
    QList<LogbookModel::ColumnID> excludeFilter({LogbookModel::COLUMN_ID,
                                                 LogbookModel::COLUMN_MODE_SUBMODE});

    ColumnSettingDialog dialog(&logbookmodel,
                               exportedColumns,
                               this,
                               excludeFilter);
    connect(&dialog, &ColumnSettingDialog::columnChanged,
            this, &ExportDialog::exportedColumnStateChanged);
    dialog.exec();
}

void ExportDialog::exportedColumnStateChanged(int index, bool state)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << index << state;

    if ( state )
        exportedColumns.insert(index);
    else
        exportedColumns.remove(index);

    const QString &comboValue = ui->exportedColumnsCombo->itemData(ui->exportedColumnsCombo->currentIndex()).toString();
    LogParam::setExportColumnSet(comboValue, exportedColumns);
}
void ExportDialog::fillExportTypeCombo()
{
    FCT_IDENTIFICATION;

    ui->exportTypeCombo->addItem(tr("Generic"), "generic");

    if ( qsos4export.size() == 0 )
    {
        ui->exportTypeCombo->addItem(tr("QSLs"), "qsl");
    }
}

void ExportDialog::exportTypeChanged(int index)
{
    FCT_IDENTIFICATION;

    QString comboValue = ui->exportTypeCombo->itemData(index).toString();

    if ( comboValue != "qsl" )
    {
        ui->addlSentStatusCheckbox->setVisible(false);
        ui->addlSentStatusICheckBox->setVisible(false);
        ui->addlSentStatusNCheckBox->setVisible(false);
        ui->addlSentStatusAlreadySentCheckBox->setVisible(false);
        ui->qslSendViaCheckbox->setVisible(false);
        ui->qslSendViaComboBox->setVisible(false);
        ui->markAsSentCheckbox->setVisible(false);
        ui->exportedColumnsCombo->setCurrentIndex(ui->exportedColumnsCombo->findData("all"));

    }
    else
    {
        ui->addlSentStatusCheckbox->setVisible(true);
        ui->addlSentStatusICheckBox->setVisible(true);
        ui->addlSentStatusNCheckBox->setVisible(true);
        ui->addlSentStatusAlreadySentCheckBox->setVisible(true);
        ui->qslSendViaCheckbox->setVisible(true);
        ui->qslSendViaComboBox->setVisible(true);
        ui->markAsSentCheckbox->setVisible(true);
        ui->exportedColumnsCombo->setCurrentIndex(ui->exportedColumnsCombo->findData("qsl"));
    }

    adjustSize();
}

void ExportDialog::fillExportedColumnsCombo()
{
    FCT_IDENTIFICATION;

    ui->exportedColumnsCombo->addItem(tr("All"), "all");
    ui->exportedColumnsCombo->addItem(tr("Minimal"), "min");
    ui->exportedColumnsCombo->addItem(tr("POTA"), "pota");
    ui->exportedColumnsCombo->addItem(tr("QSL-specific"), "qsl");
    ui->exportedColumnsCombo->addItem(tr("Custom 1"), "c1");
    ui->exportedColumnsCombo->addItem(tr("Custom 2"), "c2");
    ui->exportedColumnsCombo->addItem(tr("Custom 3"), "c3");
}

bool ExportDialog::markQSOAsSent(LogFormat *format)
{
    FCT_IDENTIFICATION;

    if ( !format )
    {
        return false;
    }

    QString updateQuery = "UPDATE contacts "
                          "SET qsl_sent='Y', qsl_sdate = strftime('%Y-%m-%d',DATETIME('now', 'utc')) WHERE "
                          + format->getWhereClause();

    qCDebug(runtime) << updateQuery ;

    QSqlQuery query_update;

    if ( ! query_update.prepare(updateQuery) )
    {
        qWarning() << "Cannot mark exported QSO as Sent - prepare error " << query_update.lastError().text();
        return false;
    }

    format->bindWhereClause(query_update);

    if ( ! query_update.exec() )
    {
        qWarning() << "Cannot mark exported QSO as Sent - execute error " << query_update.lastError().text();
        return false;
    }

    return true;
}

void ExportDialog::exportedColumnsComboChanged(int index)
{
    FCT_IDENTIFICATION;

    const QString &comboValue = ui->exportedColumnsCombo->itemData(index).toString();

    //empty set means all values exported
    exportedColumns = QSet<int>();

    if ( comboValue == "all" )
    {
        ui->exportedColumnsButton->setEnabled(false);
    }
    else
    {
        ui->exportedColumnsButton->setEnabled(true);

        if ( comboValue == "min"
             || comboValue == "c1"
             || comboValue == "c2"
             || comboValue == "c3" )
        {
            exportedColumns = LogParam::getExportColumnSet(comboValue, minColumns);
        }
        else if ( comboValue == "qsl" )
        {
            exportedColumns = LogParam::getExportColumnSet(comboValue, qslColumns);
        }
        else if ( comboValue == "pota" )
        {
            exportedColumns = potaColumns;
        }
    }
}

void ExportDialog::fillQSLSendViaCombo()
{
    FCT_IDENTIFICATION;

    QMapIterator<QString, QString> iter(QSOFieldEnums::choices(QSOFieldEnums::QSL_VIA, true));
    while (iter.hasNext()) {
        iter.next();
        ui->qslSendViaComboBox->addItem(iter.value(), iter.key());
    }
}

void ExportDialog::exportFormatChanged(const QString &format)
{
    FCT_IDENTIFICATION;

#ifdef QLOG_FLATPAK
    confirmedExportPath.clear();
#endif

    if ( format == "POTA" )
    {
        ui->exportedColumnsCombo->setCurrentIndex(ui->exportedColumnsCombo->findData("pota"));
        ui->exportTypeCombo->setEnabled(false);
    }
    else
    {
        ui->exportedColumnsCombo->setCurrentIndex(ui->exportedColumnsCombo->findData("all"));
        ui->exportTypeCombo->setEnabled(true);
    }

    if ( ui->fileEdit->text().isEmpty() )
        return;

    const QFileInfo fileInfo(ui->fileEdit->text());
    ui->fileEdit->setText(fileInfo.dir().filePath(fileInfo.completeBaseName()
                                                  + "." + exportFileSuffix(format)));
}

QString ExportDialog::exportFileSuffix(const QString &format) const
{
    return ( format.compare(QLatin1String("POTA"), Qt::CaseInsensitive) == 0 )
               ? QStringLiteral("adi")
               : format.toLower();
}

QString ExportDialog::exportFileFilter(const QString &format) const
{
    const QString suffix = exportFileSuffix(format);
    const QString patterns = ( suffix == QLatin1String("adi") )
                                 ? QStringLiteral("*.adi *.adif")
                                 : QString("*.%1").arg(suffix);

    return tr("%1 Files (%2);;All Files (*)").arg(format, patterns);
}

ExportDialog::~ExportDialog()
{
    FCT_IDENTIFICATION;

    delete ui;
}
