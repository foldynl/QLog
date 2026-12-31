#include <QMessageBox>
#include <algorithm>
#include <QLabel>
#include <QColor>
#include <QSpacerItem>
#include <QShortcut>
#include <QDesktopServices>
#include <QStyleHints>
#include <QTimer>
#include <QProgressDialog>
#include <QInputDialog>
#include <QSqlQuery>
#include <QSqlError>
#include <QSignalBlocker>
#include <QStyle>
#include <QFileInfo>

#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/ImportDialog.h"
#include "ui/ExportDialog.h"
#include "ui/DevToolsDialog.h"
#include "ui/CabrilloExportDialog.h"
#include "core/FldigiTCPServer.h"
#include "core/FldigiUDPReceiver.h"
#include "rig/Rig.h"
#include "rotator/Rotator.h"
#include "cwkey/CWKeyer.h"
#include "core/WsjtxUDPReceiver.h"
#include "core/debug.h"
#include "ui/NewContactWidget.h"
#include "ui/QSOFilterDialog.h"
#include "ui/AwardsDialog.h"
#include "ui/DXCCSubmissionDialog.h"
#include "core/PropConditions.h"
#include "data/MainLayoutProfile.h"
#include "ui/EditActivitiesDialog.h"
#include "ui/ProfileImageWidget.h"
#include "core/LogParam.h"
#include "core/QSOFilterManager.h"
#include "data/Data.h"
#include "data/ActivityProfile.h"
#include "data/AntProfile.h"
#include "data/StationProfile.h"
#include "data/RigProfile.h"
#include "data/RotProfile.h"
#include "data/BandPlan.h"
#include "ui/BandmapRuntimeProvider.h"
#include "ui/HeardMeRuntimeProvider.h"
#include "ui/DownloadQSLDialog.h"
#include "ui/UploadQSODialog.h"
#include "ui/component/UploadStatusWidget.h"
#include "service/UploadStatusMonitor.h"
#include "ui/QSLImportStatDialog.h"
#include "service/lotw/Lotw.h"
#include "service/pskreporter/PSKReporter.h"
#include "service/rbn/RBNNetwork.h"
#include "core/LogParam.h"
#include "core/PotaQE.h"
#include "data/WsjtxEntry.h"
#include "core/LogDatabase.h"
#include "core/CredentialStore.h"
#include "core/PlatformParameterManager.h"
#include "core/FileCompressor.h"
#include "ui/ExportPasswordDialog.h"
#include "ui/LoadDatabaseDialog.h"
#include "ui/PlatformSettingsDialog.h"
#include "ui/QSLGalleryDialog.h"
#include "ui/QSLPrintLabelDialog.h"
#include "ui/AdifRecoveryManager.h"
#include "ui/QSOValidationDialog.h"
#include "validationEngine/QSOValidationEngine.h"
#include <QFileDialog>
#include "ui/QLogFileDialog.h"
#include <QProcess>
#include <QThread>
#include <QTemporaryFile>
#include <QMouseEvent>
#include <QKeyEvent>

MODULE_IDENTIFICATION("qlog.ui.mainwindow");

MainWindow::MainWindow(RuntimeContext &runtimeContext, QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow),
    stats(new StatisticsWidget),
    clublogRT(new ClubLogUploader(this)),
    adifRecoveryManager(new AdifRecoveryManager(this)),
    validationEngine(new QSOValidationEngine(QSqlDatabase::database().databaseName(), this))
{
    FCT_IDENTIFICATION;

    alertEvaluator.setDxccConfirmationResolver(
        [](int dxcc, const QString &band, const QString &mode, AlertDxccContext context)
        {
            return Data::instance()->dxccConfirmationStatus(dxcc, band, mode, context);
        });

    ui->setupUi(this);
    registerBandmapRuntimeProvider(runtimeContext, *ui->bandmapWidget);
    registerHeardMeRuntimeProvider(runtimeContext, *ui->onlineMapWidget);
    ui->rigWidget->setConnectAction(ui->actionConnectRig);
    ui->rotatorWidget->setConnectAction(ui->actionConnectRotator);
    ui->cwconsoleWidget->setConnectAction(ui->actionConnectCWKeyer);
    PSKReporter *pskReporter = new PSKReporter(this);
    RBNNetwork *rbnNetwork = new RBNNetwork(this);

    restoreContestMenuSeqnoType();
    restoreContestMenuDupeType();
    restoreContestMenuLinkExchange();

    PotaQE::instance();

    themeButton = new QPushButton(this);
    themeButton->setToolTip(tr("Color Theme"));
    themeButton->setObjectName("themeButton");
    themeButton->setFocusPolicy(Qt::ClickFocus);
    themeButton->setIcon(QIcon(QPixmap(":/icons/color-palette-dark.svg")));
    themeButton->setFlat(true);

    QMenu *themeMenu = new QMenu(this);
    themeMenu->addAction(ui->actionThemeNative);
    themeMenu->addAction(ui->actionThemeLight);
    themeMenu->addAction(ui->actionThemeDark);
    QActionGroup *themeGroup = new QActionGroup(this);
    themeGroup->addAction(ui->actionThemeNative);
    themeGroup->addAction(ui->actionThemeLight);
    themeGroup->addAction(ui->actionThemeDark);

    themeButton->setMenu(themeMenu);

    /* Dark Mode is supported only in case of Fusion Style */
    if ( QApplication::style()->objectName().compare("fusion",
                                                     Qt::CaseSensitivity::CaseInsensitive) != 0)
    {
        isFusionStyle = false;
        themeButton->setEnabled(false);
        themeButton->setToolTip(tr("Not enabled for non-Fusion style"));
    }
    else
    {
        isFusionStyle = true;
        themeButton->setCursor(Qt::PointingHandCursor);
    }

    /* the block below is present because the main window
     * becomes large after the instalation
     */
    ui->wsjtxDockWidget->hide();
    ui->rotatorDockWidget->hide();
    ui->bandmapDockWidget->hide();
    ui->mapDockWidget->hide();
    ui->dxDockWidget->hide();
    ui->rigDockWidget->hide();
    ui->cwConsoleDockWidget->hide();
    ui->chatDockWidget->hide();
    ui->profileImageDockWidget->hide();
    ui->alertDockWidget->hide();

    ui->cwconsoleWidget->registerContactWidget(ui->newContactWidget);
    ui->rotatorWidget->registerContactWidget(ui->newContactWidget);
    ui->chatWidget->registerContactWidget(ui->newContactWidget);

    const QList<QDockWidget *> dockWidgets = findChildren<QDockWidget *>();
    for (QDockWidget *dockWidget : dockWidgets) {
        if (!dockWidget)
            continue;

        if (dockWidget)
            dockWidget->setAttribute(Qt::WA_MacAlwaysShowToolWindow, true);

        if (auto tabs = dockWidget->findChild<QTabWidget*>()) {
            if (tabs->tabBar())
                tabs->tabBar()->show();
        }
    }

    const StationProfile &profile = StationProfilesManager::instance()->getCurProfile1();

    activityButton = new QPushButton("", ui->statusBar);
    activityButton->setFlat(true);
    activityButton->setCursor(Qt::PointingHandCursor);
    activityButton->setFocusPolicy(Qt::NoFocus);
    activityButton->setObjectName("activityButton");
    QMenu *activityMenu = new QMenu(activityButton);
    activityButton->setMenu(activityMenu);

    conditionsLabel = new QLabel("", ui->statusBar);
    conditionsLabel->setIndent(20);
    conditionsLabel->setToolTip(QString("<img src='%1'>").arg(PropConditions::solarSummaryFile()));
    profileLabel = new QLabel("<b>" + profile.profileName + ":</b>", ui->statusBar);
    profileLabel->setIndent(10);
    callsignLabel = new QLabel(stationCallsignStatus(profile), ui->statusBar);
    locatorLabel = new QLabel(profile.locator.toLower(), ui->statusBar);
    contestLabel = new QLabel(ui->statusBar);
    contestLabel->setIndent(20);
    alertButton = new QPushButton("0", ui->statusBar);
    alertButton->setIcon(QIcon(":/icons/alert.svg"));
    alertButton->setFlat(true);
    alertButton->setCursor(Qt::PointingHandCursor);
    alertButton->setFocusPolicy(Qt::NoFocus);
    QMenu *menuAlert = new QMenu(this);
    menuAlert->addAction(ui->actionShowAlerts);
    menuAlert->addAction(ui->actionClearAlerts);
    menuAlert->addSeparator();
    menuAlert->addAction(ui->actionEditAlertRules);
    menuAlert->addAction(ui->actionNotification);
    ui->actionNotification->setChecked(LogParam::getAlertNotificationEnabled());
    alertNotification.setEnabled(ui->actionNotification->isChecked());
    alertButton->setMenu(menuAlert);

    alertTextButton = new QPushButton(" ", ui->statusBar);
    alertTextButton->setObjectName("alertTextButton");
    alertTextButton->setFlat(true);
    alertTextButton->setFocusPolicy(Qt::NoFocus);
    alertTextButton->setToolTip(tr("Press to tune the alert"));

    ui->toolBar->hide();
    ui->statusBar->addWidget(activityButton);
    ui->statusBar->addWidget(profileLabel);
    ui->statusBar->addWidget(callsignLabel);
    ui->statusBar->addWidget(locatorLabel);
    ui->statusBar->addWidget(contestLabel);
    ui->statusBar->addWidget(conditionsLabel);
    ui->statusBar->addWidget(ui->uploadStatusArea);

    ui->backupWarningButton->setIcon(style()->standardIcon(QStyle::SP_MessageBoxWarning));
    ui->backupWarningButton->hide();
    ui->statusBar->addPermanentWidget(ui->validationProgressBar);
    ui->validationProgressBar->hide();
    // QProgressBar's size hint does not account for its formatted status text.
    const QFontMetrics progressMetrics = ui->validationProgressBar->fontMetrics();
    int progressWidth = 0;
    for ( const QString &text : {tr("Check: %p%").replace("%p", "100"), tr("Check finished"), tr("Check failed"), tr("Check stopped")} )
        progressWidth = qMax(progressWidth, progressMetrics.horizontalAdvance(text));
    ui->validationProgressBar->setFixedWidth(progressWidth + 2 * progressMetrics.height());
    ui->validationProgressBar->installEventFilter(this);
    connect(validationEngine, &QSOValidationEngine::stateChanged, this, &MainWindow::updateQSOValidationStatus);
    connect(validationEngine, &QSOValidationEngine::resultsChanged, this, [this]()
    {
        validationResultsPending = !validationDialog || !validationDialog->isVisible();
        updateQSOValidationStatus();
    });
    connect(validationEngine, &QSOValidationEngine::changesApplied, this, [this](const QVector<QSOValidationChange> &changes)
    {
        Data::instance()->clearDXCCStatusCache();
        QSet<uint> removedEntities;
        for ( const auto &change : changes )
            if ( change.duplicateOf )
                removedEntities.insert(change.before.value("dxcc").toUInt());
        if ( !removedEntities.isEmpty() )
            emit ui->logbookWidget->deletedEntities(removedEntities);
        QHash<qint64, QSet<QString>> notifiedLogs;
        for ( const auto &change : changes )
        {
            if ( !change.duplicateOf )
            {
                networknotification.QSOUpdated(change.after);
                // A manual status correction must not start an upload or replace its chosen status/date.
                if ( !change.fields.contains("clublog_qso_upload_status")
                     && (change.fields.contains("station_callsign")
                         || std::any_of(change.fields.cbegin(), change.fields.cend(), [](const QString &field)
                         {
                             return ClubLogUploader::uploadedFields.contains(field);
                         })) )
                    clublogRT->replaceQSOImmediately(change.before, change.after);
                continue;
            }
            emit ui->logbookWidget->contactDeleted(change.before);
            const QString removedStatus = change.before.value("clublog_qso_upload_status").toString();
            const QString removedCall = clublogRT->generateUploadCallsign(change.before).toUpper();
            if ( removedStatus.isEmpty() || removedStatus == "N" || notifiedLogs.value(change.duplicateOf).contains(removedCall) )
                continue;
            notifiedLogs[change.duplicateOf].insert(removedCall);
            const QString keptStatus = change.after.value("clublog_qso_upload_status").toString();
            // Restore a retained uploaded QSO only when both records belong
            // to the same remote log. Other station logs need a plain deletion.
            if ( !keptStatus.isEmpty() && keptStatus != "N"
                 && removedCall == clublogRT->generateUploadCallsign(change.after).toUpper() )
                clublogRT->replaceQSOImmediately(change.before, change.after);
            else
                clublogRT->deleteQSOImmediately(change.before);
        }
        ui->logbookWidget->updateTable();
    });
    ui->statusBar->addPermanentWidget(ui->backupWarningButton);
    ui->statusBar->addPermanentWidget(alertTextButton);
    ui->statusBar->addPermanentWidget(alertButton);
    ui->statusBar->addPermanentWidget(themeButton);

    uploadStatusMonitor = new UploadStatusMonitor(this);
    uploadStatusMonitor->reloadConfiguration();
    ui->uploadStatusWidget->setSnapshot(uploadStatusMonitor->snapshot());
    connect(uploadStatusMonitor, &UploadStatusMonitor::snapshotChanged,
            ui->uploadStatusWidget, &UploadStatusWidget::setSnapshot);
    connect(ui->logbookWidget, &LogbookWidget::logbookUpdated,
            uploadStatusMonitor, &UploadStatusMonitor::requestRefresh);
    connect(ui->logbookWidget, &LogbookWidget::logbookUpdated,
            ui->onlineMapWidget, &OnlineMapWidget::refreshGridStatus);
    connect(this, &MainWindow::importedEntities, uploadStatusMonitor, &UploadStatusMonitor::requestRefresh);
    connect(this, &MainWindow::settingsChanged, uploadStatusMonitor, &UploadStatusMonitor::reloadConfiguration);

    setContestMode(LogParam::getContestID());

    connect(seqGroup, &QActionGroup::triggered, this, &MainWindow::saveContestMenuSeqnoType);
    connect(dupeGroup, &QActionGroup::triggered, this, &MainWindow::saveContestMenuDupeType);
    connect(linkExchangeGroup, &QActionGroup::triggered, this, &MainWindow::saveContestMenuLinkExchangeType);
    
    connect(ActivityProfilesManager::instance(), &ActivityProfilesManager::changeFinished,
            this, &MainWindow::handleActivityChange);
    connect(ActivityProfilesManager::instance(), &ActivityProfilesManager::changeFinished,
            ui->newContactWidget, &NewContactWidget::setValuesFromActivity);
    connect(ui->newContactWidget, &NewContactWidget::txBandChanged,
            this, &MainWindow::selectEquipmentProfilesForBand);
    connect(ui->newContactWidget, &NewContactWidget::rxBandChanged,
            ui->onlineMapWidget, &OnlineMapWidget::setCurrentBand);
    connect(ui->newContactWidget, &NewContactWidget::rxBandChanged,
            ui->bandmapWidget, &BandmapWidget::setCurrentBand);

    connect(AntProfilesManager::instance(), &AntProfilesManager::profileChanged,
            ui->newContactWidget, &NewContactWidget::refreshAntProfileCombo);
    connect(AntProfilesManager::instance(), &AntProfilesManager::profileChanged,
            ui->onlineMapWidget, &OnlineMapWidget::flyToMyQTH);
    connect(AntProfilesManager::instance(), &AntProfilesManager::profileChanged,
            this, &MainWindow::selectEffectiveRotatorProfile);

    connect(RotProfilesManager::instance(), &RotProfilesManager::profileChanged,
            ui->rotatorWidget, &RotatorWidget::refreshRotProfileCombo);

    connect(RigProfilesManager::instance(), &RigProfilesManager::profileChanged,
            ui->newContactWidget, &NewContactWidget::refreshRigProfileCombo);
    connect(RigProfilesManager::instance(), &RigProfilesManager::profileChanged,
            ui->rigWidget, &RigWidget::refreshRigProfileCombo);
    connect(RigProfilesManager::instance(), &RigProfilesManager::profileChanged,
            this, &MainWindow::updateCWKeyForRigProfile);

    ui->newContactWidget->reportTXBand();
    ui->newContactWidget->reportRXBand();

    connect(MainLayoutProfilesManager::instance(), &MainLayoutProfilesManager::profileChanged,
            ui->newContactWidget, &NewContactWidget::setupCustomUi);

    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            this, &MainWindow::stationProfileChanged);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->newContactWidget, &NewContactWidget::refreshStationProfileCombo);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->rotatorWidget, &RotatorWidget::stationProfileChanged);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->mapWidget, &MapWidget::stationProfileChanged);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->onlineMapWidget, &OnlineMapWidget::flyToMyQTH);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->onlineMapWidget, &OnlineMapWidget::refreshGridStatus);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->chatWidget, &ChatWidget::reloadStationProfile);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->clockWidget, &ClockWidget::updateSun);
    connect(StationProfilesManager::instance(), &StationProfilesManager::profileChanged,
            ui->dxWidget, &DxWidget::recalculateTrend);

    connect(this, &MainWindow::themeChanged, ui->bandmapWidget, &BandmapWidget::update);
    connect(this, &MainWindow::themeChanged, ui->clockWidget, &ClockWidget::updateClock);
    connect(this, &MainWindow::themeChanged, ui->onlineMapWidget, &OnlineMapWidget::changeTheme);
    connect(this, &MainWindow::themeChanged, ui->rotatorWidget, &RotatorWidget::updateMapViewport);
    connect(this, &MainWindow::themeChanged, stats, &StatisticsWidget::changeTheme);

    connect(ui->actionThemeNative, &QAction::triggered, this, [this]() {
        this->themeInit(0);
    });
    connect(ui->actionThemeDark, &QAction::triggered, this, [this]() {
        this->themeInit(1);
    });
    connect(ui->actionThemeLight, &QAction::triggered, this, [this]() {
        this->themeInit(2);
    });

    connect(Rig::instance(), &Rig::rigErrorPresent, this, &MainWindow::rigErrorHandler);
    connect(Rig::instance(), &Rig::rigCWKeyOpenRequest, this, &MainWindow::cwKeyerConnectProfile);
    connect(Rig::instance(), &Rig::rigCWKeyCloseRequest, this, &MainWindow::cwKeyerDisconnectProfile);
    connect(Rig::instance(), &Rig::frequencyChanged, ui->onlineMapWidget, &OnlineMapWidget::setIBPBand);
    connect(Rig::instance(), &Rig::frequencyChanged, ui->bandmapWidget, &BandmapWidget::updateRigFrequency);
    connect(Rig::instance(), &Rig::frequencyChanged, ui->newContactWidget, &NewContactWidget::changeFrequency);
    connect(Rig::instance(), &Rig::frequencyChanged, ui->rigWidget, &RigWidget::updateFrequency);
    connect(Rig::instance(), &Rig::frequencyChanged, ui->dxWidget , &DxWidget::setTunedFrequency);
    connect(Rig::instance(), &Rig::modeChanged, ui->bandmapWidget, &BandmapWidget::updateMode);
    connect(Rig::instance(), &Rig::modeChanged, ui->newContactWidget, &NewContactWidget::changeModefromRig);
    connect(Rig::instance(), &Rig::modeChanged, ui->rigWidget, &RigWidget::updateMode);
    connect(Rig::instance(), &Rig::powerChanged, ui->newContactWidget, &NewContactWidget::changePower);
    connect(Rig::instance(), &Rig::powerChanged, ui->rigWidget, &RigWidget::updatePWR);
    connect(Rig::instance(), &Rig::rigConnected, ui->newContactWidget, &NewContactWidget::rigConnected);
    connect(Rig::instance(), &Rig::rigConnected, ui->rigWidget, &RigWidget::rigConnected);
    connect(Rig::instance(), &Rig::rigConnected, ui->cwconsoleWidget, &CWConsoleWidget::rigConnectHandler);
    connect(Rig::instance(), &Rig::rigDisconnected, ui->cwconsoleWidget, &CWConsoleWidget::rigDisconnectHandler);
    connect(Rig::instance(), &Rig::rigDisconnected, ui->newContactWidget, &NewContactWidget::rigDisconnected);
    connect(Rig::instance(), &Rig::rigDisconnected, ui->rigWidget, &RigWidget::rigDisconnected);
    connect(Rig::instance(), &Rig::vfoChanged, ui->rigWidget, &RigWidget::updateVFO);
    connect(Rig::instance(), &Rig::xitChanged, ui->rigWidget, &RigWidget::updateXIT);
    connect(Rig::instance(), &Rig::ritChanged, ui->rigWidget, &RigWidget::updateRIT);
    connect(Rig::instance(), &Rig::pttChanged, ui->rigWidget, &RigWidget::updatePTT);
    connect(Rig::instance(), &Rig::splitChanged, ui->rigWidget, &RigWidget::updateSplit);
    connect(Rig::instance(), &Rig::splitChanged, ui->newContactWidget, &NewContactWidget::changeSplit);
    connect(Rig::instance(), &Rig::rigStatusChanged, &networknotification, &NetworkNotification::rigStatus);
    connect(Rig::instance(), &Rig::rigStatusHeartBeat, &networknotification, &NetworkNotification::rigStatus);

    connect(Rotator::instance(), &Rotator::rotErrorPresent, this, &MainWindow::rotErrorHandler);
    connect(Rotator::instance(), &Rotator::positionChanged, ui->onlineMapWidget, &OnlineMapWidget::antPositionChanged);
    connect(Rotator::instance(), &Rotator::rotConnected, ui->onlineMapWidget, &OnlineMapWidget::rotConnected);
    connect(Rotator::instance(), &Rotator::rotDisconnected, ui->onlineMapWidget, &OnlineMapWidget::rotDisconnected);
    connect(Rotator::instance(), &Rotator::positionChanged, ui->rotatorWidget, &RotatorWidget::positionChanged);
    connect(Rotator::instance(), &Rotator::rotConnected, ui->rotatorWidget, &RotatorWidget::rotConnected);
    connect(Rotator::instance(), &Rotator::rotDisconnected, ui->rotatorWidget, &RotatorWidget::rotDisconnected);
    connect(ui->rotatorWidget, &RotatorWidget::bearingRequested, ui->onlineMapWidget, &OnlineMapWidget::setAntennaTarget);

    connect(CWKeyer::instance(), &CWKeyer::cwKeyerError, this, &MainWindow::cwKeyerErrorHandler);
    connect(CWKeyer::instance(), &CWKeyer::cwKeyWPMChanged, ui->cwconsoleWidget, &CWConsoleWidget::setWPM);
    connect(CWKeyer::instance(), &CWKeyer::cwKeyEchoText, ui->cwconsoleWidget, &CWConsoleWidget::appendCWEchoText);
    connect(CWKeyer::instance(), &CWKeyer::cwKeyConnected, ui->cwconsoleWidget, &CWConsoleWidget::cwKeyConnected);
    connect(CWKeyer::instance(), &CWKeyer::cwKeyDisconnected, ui->cwconsoleWidget, &CWConsoleWidget::cwKeyDisconnected);
    connect(CWKeyer::instance(), &CWKeyer::cwKeyPaddleBreakIn, ui->cwconsoleWidget, &CWConsoleWidget::stopRepeateButtons);
    connect(CWKeyer::instance(), &CWKeyer::cwKeyHWButton, ui->cwconsoleWidget, &CWConsoleWidget::pressMacroButton);
    connect(CWKeyer::instance(), &CWKeyer::cwKeyHWHaltPressed, ui->cwconsoleWidget, &CWConsoleWidget::haltButtonPressed);

    FldigiTCPServer* fldigi = new FldigiTCPServer(this);
    connect(fldigi, &FldigiTCPServer::addContact, ui->newContactWidget, &NewContactWidget::saveExternalContact);

    FldigiUDPReceiver *fldigiUDP = new FldigiUDPReceiver(this);
    connect(fldigiUDP, &FldigiUDPReceiver::addContact, ui->newContactWidget, &NewContactWidget::saveExternalContact);
    connect(fldigiUDP, &FldigiUDPReceiver::testMessageReceived, this, [this]()
    {
        QMessageBox::information(this,
                                 tr("FLDigi"),
                                 tr("FLDigi test message received."));
    });

    connect(adifRecoveryManager, &AdifRecoveryManager::contactsRecovered, ui->logbookWidget, &LogbookWidget::updateTable);
    connect(adifRecoveryManager, &AdifRecoveryManager::importedEntities, this, &MainWindow::importedEntities);
    connect(adifRecoveryManager, &AdifRecoveryManager::problem, this, [this](const QString &message)
    {
        if ( !message.isEmpty() )
            QMessageBox::warning(this, tr("Startup ADI"), message);
    }, Qt::QueuedConnection);

    wsjtx = new WsjtxUDPReceiver(this);
    connect(wsjtx, &WsjtxUDPReceiver::statusReceived, ui->wsjtxWidget, &WsjtxWidget::statusReceived);
    connect(wsjtx, &WsjtxUDPReceiver::decodeReceived, ui->wsjtxWidget, &WsjtxWidget::decodeReceived);
    connect(wsjtx, &WsjtxUDPReceiver::decodesCleared, ui->wsjtxWidget, &WsjtxWidget::clearSpots);
    connect(wsjtx, &WsjtxUDPReceiver::clientClosed, ui->wsjtxWidget, &WsjtxWidget::clientClosed);
    connect(wsjtx, &WsjtxUDPReceiver::addContact, ui->newContactWidget, &NewContactWidget::saveExternalContact);
    connect(ui->wsjtxWidget, &WsjtxWidget::CQSpot, &networknotification, &NetworkNotification::WSJTXCQSpot);
    connect(ui->wsjtxWidget, &WsjtxWidget::CQSpot, &alertEvaluator, &AlertEvaluator::WSJTXCQSpot);
    connect(ui->wsjtxWidget, &WsjtxWidget::filteredCQSpot, wsjtx, &WsjtxUDPReceiver::sendHighlightCallsign);
    connect(ui->wsjtxWidget, &WsjtxWidget::filteredCQSpot, ui->onlineMapWidget, &OnlineMapWidget::drawWSJTXSpot);
    connect(ui->wsjtxWidget, &WsjtxWidget::updatedCQSpot, wsjtx, &WsjtxUDPReceiver::sendClearHighlightCallsign);
    connect(ui->wsjtxWidget, &WsjtxWidget::spotsCleared, wsjtx, &WsjtxUDPReceiver::sendClearAllHighlightCallsign);
    connect(ui->wsjtxWidget, &WsjtxWidget::spotsCleared, ui->onlineMapWidget, &OnlineMapWidget::clearWSJTXSpots);
    connect(ui->wsjtxWidget, &WsjtxWidget::reply, wsjtx, &WsjtxUDPReceiver::sendReply);
    connect(ui->wsjtxWidget, &WsjtxWidget::frequencyChanged, ui->newContactWidget, &NewContactWidget::changeFrequency);
    connect(ui->wsjtxWidget, &WsjtxWidget::frequencyChanged, ui->onlineMapWidget, &OnlineMapWidget::setIBPBand);
    connect(ui->wsjtxWidget, &WsjtxWidget::frequencyChanged, ui->bandmapWidget , &BandmapWidget::updateTunedFrequency);
    connect(ui->wsjtxWidget, &WsjtxWidget::frequencyChanged, ui->dxWidget , &DxWidget::setTunedFrequency);
    connect(ui->wsjtxWidget, &WsjtxWidget::modeChanged, ui->newContactWidget, &NewContactWidget::changeModefromRig);

    connect(this, &MainWindow::settingsChanged, wsjtx, &WsjtxUDPReceiver::reloadSetting);
    connect(this, &MainWindow::settingsChanged, fldigiUDP, &FldigiUDPReceiver::reloadSetting);
    connect(this, &MainWindow::settingsChanged, adifRecoveryManager, &AdifRecoveryManager::reloadSettings);
    connect(this, &MainWindow::settingsChanged, ui->rotatorWidget, &RotatorWidget::reloadSettings);
    connect(this, &MainWindow::settingsChanged, ui->rigWidget, &RigWidget::reloadSettings);
    connect(this, &MainWindow::settingsChanged, ui->cwconsoleWidget, &CWConsoleWidget::reloadSettings);
    connect(this, &MainWindow::settingsChanged, ui->rotatorWidget, &RotatorWidget::redrawMap);
    connect(this, &MainWindow::settingsChanged, ui->onlineMapWidget, &OnlineMapWidget::flyToMyQTH);
    connect(this, &MainWindow::settingsChanged, ui->logbookWidget, &LogbookWidget::reloadSetting);
    connect(this, &MainWindow::settingsChanged, ui->dxWidget, &DxWidget::reloadSetting);
    connect(this, &MainWindow::settingsChanged, ui->dxWidget, &DxWidget::refreshStatusColors);
    connect(this, &MainWindow::settingsChanged, ui->wsjtxWidget, &WsjtxWidget::refreshStatusColors);
    connect(this, &MainWindow::settingsChanged, ui->bandmapWidget, &BandmapWidget::recalculateDxccStatus);
    connect(this, &MainWindow::settingsChanged, ui->alertsWidget, &AlertWidget::recalculateDxccStatus);
    connect(this, &MainWindow::settingsChanged, ui->chatWidget, &ChatWidget::recalculateDxccStatus);
    connect(this, &MainWindow::settingsChanged, ui->newContactWidget, &NewContactWidget::readGlobalSettings);
    connect(Data::instance(), &Data::satelliteDxccContextChanged, ui->dxWidget, &DxWidget::recalculateDxccStatus);
    connect(Data::instance(), &Data::satelliteDxccContextChanged, ui->wsjtxWidget, &WsjtxWidget::recalculateDxccStatus);
    connect(Data::instance(), &Data::satelliteDxccContextChanged, ui->bandmapWidget, &BandmapWidget::recalculateDxccStatus);
    connect(Data::instance(), &Data::satelliteDxccContextChanged, ui->alertsWidget, &AlertWidget::recalculateDxccStatus);
    connect(Data::instance(), &Data::satelliteDxccContextChanged, ui->chatWidget, &ChatWidget::recalculateDxccStatus);
    connect(Data::instance(), &Data::satelliteDxccContextChanged, ui->onlineMapWidget, &OnlineMapWidget::clearHeardMeSpots);
    connect(Data::instance(), &Data::satelliteDxccContextChanged, ui->onlineMapWidget, &OnlineMapWidget::refreshGridStatus);
    connect(this, &MainWindow::altBackslash, Rig::instance(), &Rig::setPTT);
    connect(this, &MainWindow::manualMode, ui->newContactWidget, &NewContactWidget::setManualMode);
    connect(this, &MainWindow::contestStopped, ui->newContactWidget, &NewContactWidget::stopContest);
    connect(this, &MainWindow::contestStopped, ui->bandmapWidget, &BandmapWidget::resetDupe);
    connect(this, &MainWindow::contestStopped, ui->alertsWidget, &AlertWidget::resetDupe);
    connect(this, &MainWindow::contestStopped, ui->chatWidget, &ChatWidget::resetDupe);

    connect(this, &MainWindow::dupeTypeChanged, ui->bandmapWidget, &BandmapWidget::recalculateDupe);
    connect(this, &MainWindow::dupeTypeChanged, ui->alertsWidget, &AlertWidget::recalculateDupe);
    connect(this, &MainWindow::dupeTypeChanged, ui->chatWidget, &ChatWidget::recalculateDupe);
    connect(this, &MainWindow::dupeTypeChanged, ui->newContactWidget, &NewContactWidget::refreshCallsignsColors);

    connect(this, &MainWindow::importedEntities, Data::instance(), &Data::invalidateSetOfDXCCStatusCache); // must be the first import signal
    connect(this, &MainWindow::importedEntities, ui->dxWidget, &DxWidget::updateSpotsDxccStatus);
    connect(this, &MainWindow::importedEntities, ui->wsjtxWidget, &WsjtxWidget::updateSpotsDxccStatus);
    connect(this, &MainWindow::importedEntities, ui->bandmapWidget, &BandmapWidget::updateSpotsDxccStatus);
    connect(this, &MainWindow::importedEntities, ui->alertsWidget, &AlertWidget::updateSpotsDxccStatus);
    connect(this, &MainWindow::importedEntities, ui->chatWidget, &ChatWidget::updateSpotsDxccStatus);
    connect(this, &MainWindow::importedEntities, ui->newContactWidget, &NewContactWidget::refreshCallsignsColors);

    connect(ui->rigWidget, &RigWidget::rigProfileChanged, this, &MainWindow::rigConnect);

    connect(ui->rotatorWidget, &RotatorWidget::rotProfileChanged, this, &MainWindow::rotConnect);

    connect(ui->logbookWidget, &LogbookWidget::deletedEntities, Data::instance(), &Data::invalidateSetOfDXCCStatusCache); // must be the first delete signal
    connect(ui->logbookWidget, &LogbookWidget::logbookUpdated, stats, &StatisticsWidget::refreshWidget);
    connect(ui->logbookWidget, &LogbookWidget::contactUpdated, Data::instance(), &Data::clearDXCCStatusCache);
    connect(ui->logbookWidget, &LogbookWidget::contactUpdated, &networknotification, &NetworkNotification::QSOUpdated);
    connect(ui->logbookWidget, &LogbookWidget::clublogContactUpdated, clublogRT, &ClubLogUploader::updateQSOImmediately);
    connect(ui->logbookWidget, &LogbookWidget::contactDeleted, &networknotification, &NetworkNotification::QSODeleted);
    connect(ui->logbookWidget, &LogbookWidget::deletedEntities, ui->dxWidget, &DxWidget::updateSpotsDxccStatus);
    connect(ui->logbookWidget, &LogbookWidget::contactDeleted, ui->bandmapWidget, &BandmapWidget::updateSpotsDupeWhenQSODeleted);
    connect(ui->logbookWidget, &LogbookWidget::deletedEntities, ui->bandmapWidget, &BandmapWidget::updateSpotsDxccStatus);
    connect(ui->logbookWidget, &LogbookWidget::contactDeleted, ui->alertsWidget, &AlertWidget::updateSpotsDupeWhenQSODeleted);
    connect(ui->logbookWidget, &LogbookWidget::deletedEntities, ui->alertsWidget, &AlertWidget::updateSpotsDxccStatus);
    connect(ui->logbookWidget, &LogbookWidget::contactDeleted, ui->chatWidget, &ChatWidget::updateSpotsDupeWhenQSODeleted);
    connect(ui->logbookWidget, &LogbookWidget::deletedEntities, ui->chatWidget, &ChatWidget::updateSpotsDxccStatus);
    connect(ui->logbookWidget, &LogbookWidget::deletedEntities, ui->newContactWidget, &NewContactWidget::refreshCallsignsColors);
    connect(ui->logbookWidget, &LogbookWidget::clublogContactDeleted, clublogRT, &ClubLogUploader::deleteQSOImmediately);
    connect(ui->logbookWidget, &LogbookWidget::sendDXSpotContactReq, ui->dxWidget, &DxWidget::prepareQSOSpot);

    connect(ui->newContactWidget, &NewContactWidget::contactAdded, Data::instance(), &Data::invalidateDXCCStatusCache); // must be the first delete signal
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->logbookWidget, &LogbookWidget::updateTable);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->logbookWidget, &LogbookWidget::setDefaultSort);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, &networknotification, &NetworkNotification::QSOInserted);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->bandmapWidget, &BandmapWidget::updateSpotsStatusWhenQSOAdded);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->alertsWidget, &AlertWidget::updateSpotsStatusWhenQSOAdded);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->chatWidget, &ChatWidget::updateSpotsStatusWhenQSOAdded);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->wsjtxWidget, &WsjtxWidget::updateSpotsStatusWhenQSOAdded);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->dxWidget, &DxWidget::updateSpotsStatusWhenQSOAdded);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, ui->dxWidget, &DxWidget::setLastQSO);
    connect(ui->newContactWidget, &NewContactWidget::contactAdded, clublogRT, &ClubLogUploader::insertQSOImmediately);
    connect(ui->newContactWidget, &NewContactWidget::contestStarted, this, &MainWindow::startContest);
    connect(ui->newContactWidget, &NewContactWidget::newTarget, ui->mapWidget, &MapWidget::setTarget);
    connect(ui->newContactWidget, &NewContactWidget::newTarget, ui->onlineMapWidget, &OnlineMapWidget::setTarget);
    connect(ui->newContactWidget, &NewContactWidget::newTarget, ui->rotatorWidget, &RotatorWidget::setQSOBearing);
    connect(ui->newContactWidget, &NewContactWidget::filterCallsign, ui->logbookWidget, &LogbookWidget::filterCallsign);
    connect(ui->newContactWidget, &NewContactWidget::userFrequencyChanged, ui->bandmapWidget, &BandmapWidget::updateTunedFrequency);
    connect(ui->newContactWidget, &NewContactWidget::userFrequencyChanged, ui->dxWidget , &DxWidget::setTunedFrequency);
    connect(ui->newContactWidget, &NewContactWidget::userModeChanged, ui->bandmapWidget, &BandmapWidget::updateMode);
    connect(ui->newContactWidget, &NewContactWidget::markQSO, ui->bandmapWidget, &BandmapWidget::addSpot);
    connect(ui->newContactWidget, &NewContactWidget::callboolImageUrl, ui->profileImageWidget, &ProfileImageWidget::loadImageFromUrl);
    connect(ui->newContactWidget, &NewContactWidget::rigProfileChanged, this, &MainWindow::rigConnect);
    connect(ui->newContactWidget, &NewContactWidget::callsignChanged, ui->cwconsoleWidget, &CWConsoleWidget::stopRepeateButtons);
    connect(ui->newContactWidget, &NewContactWidget::contactReset, ui->cwconsoleWidget, &CWConsoleWidget::stopRepeateButtons);
    const auto setHeardMeCallsign = [this, pskReporter, rbnNetwork](const QString &callsign)
    {
        ui->onlineMapWidget->setHeardMeCallsign(callsign);
        pskReporter->setSubscription(callsign);
        rbnNetwork->setCallsign(callsign);
    };
    connect(ui->newContactWidget, &NewContactWidget::stationCallsignChanged,
            this, [this, setHeardMeCallsign](const QString &callsign)
    {
        setHeardMeCallsign(ui->onlineMapWidget->isHeardMeLayerVisible()
                           ? callsign : QString());
    });
    connect(ui->newContactWidget, &NewContactWidget::currentModeChanged, rbnNetwork, &RBNNetwork::setCurrentMode);
    connect(ui->newContactWidget, &NewContactWidget::currentModeChanged, ui->onlineMapWidget, &OnlineMapWidget::setHeardMeMode);

    connect(ui->dxWidget, &DxWidget::newFilteredSpot, ui->bandmapWidget, &BandmapWidget::addSpot);
    connect(ui->dxWidget, &DxWidget::newFilteredSpot, Rig::instance(), &Rig::sendDXSpot);
    connect(ui->dxWidget, &DxWidget::newSpot, &networknotification, &NetworkNotification::dxSpot);
    connect(ui->dxWidget, &DxWidget::newSpot, &alertEvaluator, &AlertEvaluator::dxSpot);
    connect(ui->dxWidget, &DxWidget::newWCYSpot, &networknotification, &NetworkNotification::wcySpot);
    connect(ui->dxWidget, &DxWidget::newWWVSpot, &networknotification, &NetworkNotification::wwvSpot);
    connect(ui->dxWidget, &DxWidget::newToAllSpot, &networknotification, &NetworkNotification::toAllSpot);
    connect(ui->dxWidget, &DxWidget::tuneDx, ui->newContactWidget, &NewContactWidget::tuneDx);
    connect(ui->dxWidget, &DxWidget::tuneBand, ui->rigWidget, &RigWidget::setBand);
    ui->dxWidget->registerContactWidget(ui->newContactWidget);

    connect(&alertEvaluator, &AlertEvaluator::spotAlert, this, &MainWindow::processSpotAlert);
    connect(&alertEvaluator, &AlertEvaluator::spotAlert, &networknotification, &NetworkNotification::spotAlert);
    connect(&alertEvaluator, &AlertEvaluator::spotAlert, &alertNotification, &AlertNotification::processSpotAlert);
    DesktopNotification *const desktopNotification = DesktopNotification::instance();
    connect(&alertNotification, &AlertNotification::notificationRequested, desktopNotification, &DesktopNotification::show);
    connect(desktopNotification, &DesktopNotification::activated, this, &MainWindow::showNotification);

    connect(ui->bandmapWidget, &BandmapWidget::tuneDx, ui->newContactWidget, &NewContactWidget::tuneDx);
    connect(ui->bandmapWidget, &BandmapWidget::nearestSpotFound, ui->newContactWidget, &NewContactWidget::setNearestSpot);
    connect(ui->bandmapWidget, &BandmapWidget::requestNewNonVfoBandmapWindow, this, &MainWindow::openNonVfoBandmap);

    connect(ui->wsjtxWidget, &WsjtxWidget::callsignSelected, ui->newContactWidget, &NewContactWidget::prepareWSJTXQSO);

    connect(ui->chatWidget, &ChatWidget::prepareQSOInfo, ui->newContactWidget, &NewContactWidget::fillCallsignGrid);
    connect(ui->chatWidget, &ChatWidget::userListUpdated, ui->onlineMapWidget, &OnlineMapWidget::drawChatUsers);
    connect(ui->chatWidget, &ChatWidget::beamingRequested, ui->rotatorWidget, &RotatorWidget::setBearing);

    connect(ui->onlineMapWidget, &OnlineMapWidget::chatCallsignPressed, ui->chatWidget, &ChatWidget::setChatCallsign);
    connect(ui->onlineMapWidget, &OnlineMapWidget::wsjtxCallsignPressed, ui->wsjtxWidget, &WsjtxWidget::callsignClicked);
    connect(ui->onlineMapWidget, &OnlineMapWidget::antennaAzimuthRequested, ui->rotatorWidget, &RotatorWidget::setBearing);
    connect(ui->onlineMapWidget, &OnlineMapWidget::heardMeLayerVisibilityChanged,
            this, [this, setHeardMeCallsign](bool visible)
    {
        setHeardMeCallsign(visible ? ui->newContactWidget->getMyCallsign()
                                   : QString());
    });
    connect(pskReporter, &PSKReporter::heardMePointRequested, ui->onlineMapWidget, &OnlineMapWidget::addHeardMePoint);
    connect(rbnNetwork, &RBNNetwork::heardMeSpotReceived, ui->onlineMapWidget, &OnlineMapWidget::addHeardMeSpot);

    const bool heardMeVisible = ui->onlineMapWidget->isHeardMeLayerVisible();
    setHeardMeCallsign(heardMeVisible ? ui->newContactWidget->getMyCallsign()
                                      : QString());
    rbnNetwork->setCurrentMode(ui->newContactWidget->getMode());
    ui->onlineMapWidget->setHeardMeMode(ui->newContactWidget->getMode());

    connect(ui->alertsWidget, &AlertWidget::rulesChanged, &alertEvaluator, &AlertEvaluator::loadRules);
    connect(ui->alertsWidget, &AlertWidget::rulesChanged, &alertNotification, &AlertNotification::loadAlertRules);
    connect(ui->alertsWidget, &AlertWidget::alertsManuallyCleared, &alertNotification, &AlertNotification::clearAlertHistory);
    connect(ui->alertsWidget, &AlertWidget::alertsCleared, this, &MainWindow::clearAlertEvent);
    connect(ui->alertsWidget, &AlertWidget::tuneDx, ui->newContactWidget, &NewContactWidget::tuneDx);
    connect(ui->alertsWidget, &AlertWidget::tuneWsjtx, wsjtx, &WsjtxUDPReceiver::sendReply);

    conditions = new PropConditions(this);

    connect(conditions, &PropConditions::conditionsUpdated, this, &MainWindow::conditionsUpdated);
    connect(conditions, &PropConditions::auroraMapUpdated, ui->onlineMapWidget, &OnlineMapWidget::auroraDataUpdate);
    connect(conditions, &PropConditions::mufMapUpdated, ui->onlineMapWidget, &OnlineMapWidget::mufDataUpdate);
    connect(conditions, &PropConditions::dxTrendFinalized, ui->dxWidget, &DxWidget::setDxTrend);

    ui->onlineMapWidget->assignPropConditions(conditions);
    ui->newContactWidget->assignPropConditions(conditions);

    connect(clublogRT, &ClubLogUploader::uploadError, this, [this](const QString &msg)
    {
        qCInfo(runtime) << "Clublog RT Upload Error: " << msg;
        QMessageBox::warning(this, tr("Clublog Immediately Upload Error"), msg);
    });

    connect(clublogRT, &ClubLogUploader::uploadedQSO, ui->logbookWidget, &LogbookWidget::updateTable);

    if ( StationProfilesManager::instance()->profileNameList().isEmpty() )
        firstRun = true;
    else
        MembershipQE::instance()->updateLists();

    /********************/
    /* GLOBAL SHORTCUTs */
    /********************/
    // Menu actions are defined in the MainWindow.ui file
    // The rest of global shortcuts are defined below
    connect(ui->actionWipeContact, &QAction::triggered, ui->newContactWidget, &NewContactWidget::resetContact);
    connect(ui->actionSearchCallsign, &QAction::triggered, ui->logbookWidget, &LogbookWidget::focusSearchCallsign);
    connect(ui->actionAddBandmapMark, &QAction::triggered, ui->newContactWidget, &NewContactWidget::markContact);
    connect(ui->actionEditBandmapSpotNote, &QAction::triggered, ui->bandmapWidget, &BandmapWidget::editNearestSpotNote);
    connect(ui->actionUseNearestCallsign, &QAction::triggered, ui->newContactWidget, &NewContactWidget::useNearestCallsign);
    connect(ui->actionBandSwitchUp, &QAction::triggered, ui->rigWidget, &RigWidget::bandUp);
    connect(ui->actionBandSwitchDown, &QAction::triggered, ui->rigWidget, &RigWidget::bandDown);
    connect(ui->actionCWSpeedUp, &QAction::triggered, ui->cwconsoleWidget, &CWConsoleWidget::cwKeySpeedIncrease);
    connect(ui->actionCWSpeedDown, &QAction::triggered, ui->cwconsoleWidget, &CWConsoleWidget::cwKeySpeedDecrease);
    connect(ui->actionCWProfileUp, &QAction::triggered, ui->cwconsoleWidget, &CWConsoleWidget::cwShortcutProfileIncrease);
    connect(ui->actionCWProfileDown, &QAction::triggered, ui->cwconsoleWidget, &CWConsoleWidget::cwShortcutProfileDecrease);

    // PTT Off is solved in the Event Handler because it is not possible to handle the Push/Release event for the shortcut.
    connect(ui->actionPTTOn, &QAction::triggered, this, &MainWindow::shortcutALTBackslash);

    // Register aditional action (global shortcuts)
    addAction(ui->actionSearchCallsign);
    addAction(ui->actionAddBandmapMark);
    addAction(ui->actionEditBandmapSpotNote);
    addAction(ui->actionBandSwitchUp);
    addAction(ui->actionBandSwitchDown);
    addAction(ui->actionUseNearestCallsign);
    addAction(ui->actionCWSpeedUp);
    addAction(ui->actionCWSpeedDown);
    addAction(ui->actionCWProfileUp);
    addAction(ui->actionCWProfileDown);
    addAction(ui->actionPTTOn);
    addAction(ui->actionNewContact);
    addAction(ui->actionWipeContact);
    addAction(ui->actionSaveContact);

    restoreUserDefinedShortcuts();

    //restoreEquipmentConnOptions();
    //restoreConnectionStates();

    setupActivitiesMenu();

    QTimer::singleShot(10000, adifRecoveryManager, &AdifRecoveryManager::startStartupRecovery);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    FCT_IDENTIFICATION;

    const QString &currActivityProfile = ActivityProfilesManager::instance()->getCurProfile1().profileName;

    if ( currActivityProfile == QString() )
    {
        // save dynamic Bandmap Widgets
        const QList<QPair<QString, QString>> &bandmapList = getNonVfoBandmapsParams();

        if ( bandmapList.isEmpty() )
            LogParam::removeMainWindowBandmapWidgets();
        else
            LogParam::setMainWindowBandmapWidgets(MainLayoutProfilesManager::toDBStringList(bandmapList));
    }
    else
        LogParam::removeMainWindowBandmapWidgets();

    // cleanup Bandmap config
    const QStringList configBandmapList = LogParam::bandmapsWidgets();

    QSet<QString> configBandmapSet;
#if (QT_VERSION >= QT_VERSION_CHECK(5, 14, 0))
    configBandmapSet = QSet<QString>(configBandmapList.begin(), configBandmapList.end());
#else
    configBandmapSet = QSet<QString>::fromList(configBandmapList);
#endif

    MainLayoutProfilesManager *layoutManager = MainLayoutProfilesManager::instance();
    QSet<QString> layoutBandmapSet;
    const QStringList &profiles = layoutManager->profileNameList();

    for (const auto &addBandmapClassic : MainLayoutProfilesManager::toPairStringList(LogParam::getMainWindowBandmapWidgets()))
        layoutBandmapSet.insert(addBandmapClassic.first);

    for ( const QString &profile: profiles )
        for ( const auto &addlProfileBandmap : layoutManager->getProfile(profile).addlBandmaps )
            layoutBandmapSet.insert(addlProfileBandmap.first);

    QSet<QString> orphanConfigurations = configBandmapSet.subtract(layoutBandmapSet);
    orphanConfigurations.remove(ui->bandmapWidget->objectName()); // removed the main window name

    for ( const QString &orphanConfig : static_cast<const QSet<QString>&>(orphanConfigurations) )
    {
        qCDebug(runtime) << "Removing orphan configuration" << orphanConfig;
        LogParam::removeBandmapWidgetGroup(orphanConfig);
    }

    // Save unsaved widget states
    const auto allWidgets = findChildren<QWidget *>();
    for ( QWidget *w : allWidgets )
    {
        ShutdownAwareWidget *widget = dynamic_cast<ShutdownAwareWidget *>(w);
        if ( widget ) widget->finalizeBeforeAppExit();
    }

    // save the window geometry
    LogParam::setMainWindowGeometry(saveGeometry());
    LogParam::setMainWindowState(saveState());

    if ( stats )
        stats->close();

     const QList<QDockWidget*> docks = findChildren<QDockWidget*>();
     for (QDockWidget* dock : docks)
         dock->close();  // Ensure they are closed

    QMainWindow::closeEvent(event);
}

/* It has to be controlled via global scope because keyReleaseEvent handles
 * only events from focused widget */
void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    FCT_IDENTIFICATION;

    // shortcut has no Release signal therefore, it is necessary to handle it here.
    const QKeySequence &pttShortcut = ui->actionPTTOn->shortcut();

    // QKeySequence can contain many combinations. check them
    for ( int pttShortcutIndex = 0; pttShortcutIndex < pttShortcut.count(); pttShortcutIndex++ )
    {
        int key = pttShortcut[pttShortcutIndex] & ~Qt::KeyboardModifierMask;
        Qt::KeyboardModifiers modifiers = Qt::KeyboardModifiers(pttShortcut[pttShortcutIndex] & Qt::KeyboardModifierMask);

        if ( event->key() == key
             && event->modifiers() == modifiers
             && !event->isAutoRepeat() )
        {
            emit altBackslash(false);
        }
    }

    QMainWindow::keyReleaseEvent(event);
}

QList<QAction *> MainWindow::getUserDefinedShortcutActionList()
{
    QList<QAction *> ret;
    const QList<QAction*> &actions = findChildren<QAction*>();

    for ( QAction* action : actions)
    {
        if ( !action->shortcut().toString(QKeySequence::NativeText).isEmpty() )
            qCDebug(runtime) << action->text() << action->shortcut().toString(QKeySequence::NativeText);

        if ( action->property("changeableshortcut").toBool() )
        {
            qCDebug(runtime) << "User-Defined shortcut" << action->shortcut().toString(QKeySequence::NativeText);
            ret << action;
        }
    }
    return ret;
}

QStringList MainWindow::getBuiltInStaticShortcutList() const
{
    FCT_IDENTIFICATION;

    QStringList ret;

    const QList<QShortcut*> allShortcuts = findChildren<QShortcut*>();
    for ( QShortcut* shortcut : allShortcuts)
    {
        if (!shortcut->key().toString().isEmpty())

        {
            qCDebug(runtime) << "Built-In nonchangeble shortcut"
                             << shortcut->key().toString(QKeySequence::NativeText);
            ret << shortcut->key().toString(QKeySequence::NativeText);
        }
    }

    const QList<QPushButton*> allButtons = findChildren<QPushButton*>();
    for ( QPushButton* button : allButtons)
    {
        if ( !button->shortcut().toString().isEmpty())
        {
            qCDebug(runtime) << "Built-In nonchangable shortcut - buttons"
                    << button->shortcut().toString(QKeySequence::NativeText);
            ret << button->shortcut().toString(QKeySequence::NativeText);
        }
    }

    return ret;
}

void MainWindow::rigConnect()
{
    FCT_IDENTIFICATION;

    //saveEquipmentConnOptions();

    if ( ui->actionConnectRig->isChecked() )
        Rig::instance()->open();
    else
    {
        if ( rotatorConnectPending )
            ui->newContactWidget->reportTXBand();
        Rig::instance()->close();
    }
}

void MainWindow::updateCWKeyForRigProfile()
{
    FCT_IDENTIFICATION;

    if ( ui->actionConnectRig->isChecked()
         || !ui->actionConnectCWKeyer->isChecked() )
    {
        qCDebug(runtime) << "Skipping CW keyer update; rig connected"
                         << ui->actionConnectRig->isChecked()
                         << "keyer connected" << ui->actionConnectCWKeyer->isChecked();
        return;
    }

    openCurrentCWKeyer();
}

void MainWindow::rigErrorHandler(const QString &error, const QString &errorDetail)
{
    FCT_IDENTIFICATION;

    QMessageBox::warning(this, QMessageBox::tr("QLog Warning"),
                         QMessageBox::tr("<b>Rig Error:</b> ") + error
                                         + "<p>" + tr("<b>Error Detail:</b> ") + errorDetail + "</p>");
    if ( ui->actionConnectRig->isChecked() )
        ui->actionConnectRig->setChecked(false);
    else
        rigConnect();
}

void MainWindow::rotErrorHandler(const QString &error, const QString &errorDetail)
{
    FCT_IDENTIFICATION;

    QMessageBox::warning(this, QMessageBox::tr("QLog Warning"),
                         QMessageBox::tr("<b>Rotator Error:</b> ") + error
                                         + "<p>" + tr("<b>Error Detail:</b> ") + errorDetail + "</p>");
    ui->actionConnectRotator->setChecked(false);
}

void MainWindow::cwKeyerErrorHandler(const QString &error, const QString &errorDetail)
{
    FCT_IDENTIFICATION;

    QMessageBox::warning(this, QMessageBox::tr("QLog Warning"),
                         QMessageBox::tr("<b>CW Keyer Error:</b> ") + error
                                         + "<p>" + tr("<b>Error Detail:</b> ") + errorDetail + "</p>");
    ui->actionConnectCWKeyer->setChecked(false);
}

void MainWindow::stationProfileChanged()
{
    FCT_IDENTIFICATION;

    const StationProfile &profile = StationProfilesManager::instance()->getCurProfile1();

    qCDebug(runtime) << profile.callsign << " " << profile.locator << " " << profile.operatorName;

    profileLabel->setText("<b>" + profile.profileName + ":</b>");
    callsignLabel->setText(stationCallsignStatus(profile));
    locatorLabel->setText(profile.locator.toLower());
}

QString MainWindow::stationCallsignStatus(const StationProfile &profile) const
{
    FCT_IDENTIFICATION;

    if ( profile.operatorCallsign.isEmpty() || profile.callsign == profile.operatorCallsign )
        return profile.callsign.toLower();

    return profile.callsign.toLower() + " [" + tr("op: ") + profile.operatorCallsign.toLower() + "]";
}

void MainWindow::openNonVfoBandmap(const QString &widgetID, const QString &bandName)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << widgetID << bandName;

    const Band &band = BandPlan::bandName2Band(bandName);
    QDockWidget *dock = nullptr;

    // bandmap docks stay open. Therefore it is necessary to decide whether
    // to reuse the dock or create a new one.
    dock = findChild<QDockWidget*>(widgetID + "-dock");

    if ( dock == nullptr )
    {
        qCDebug(runtime) << "Creating a new Bandmap dock";
        dock = new QDockWidget(this);
        dock->setAttribute(Qt::WA_MacAlwaysShowToolWindow, true);
        dock->setObjectName(widgetID + "-dock");
        addDockWidget(Qt::RightDockWidgetArea, dock);
        dock->setFloating(true);
        const QRect &mainGeometry = geometry();
        const QSize &dockSize = dock->sizeHint();

        // middle
        int x = mainGeometry.x() + (mainGeometry.width() - dockSize.width()) / 2;
        int y = mainGeometry.y() + (mainGeometry.height() - dockSize.height()) / 2;
        dock->move(x, y);
        dock->resize(ui->bandmapDockWidget->size());
    }

    BandmapWidget *bandmap = new BandmapWidget(widgetID, band, dock);
    dock->setWidget(bandmap);

    if ( !dock->isVisible() ) // show reused docks
        dock->show();

    // the vfo bandmap takes care of managing the spot map, which is shared with the non vfo bandmaps. spotsUpdated
    // is triggered when spot map is dirty and the bandmaps should re-render.
    connect(ui->bandmapWidget, &BandmapWidget::spotsUpdated, bandmap, &BandmapWidget::updateStations);

    // connect selected signals as a common Bandmap widget
    connect(this, &MainWindow::themeChanged, bandmap, &BandmapWidget::update);
    connect(Rig::instance(), &Rig::frequencyChanged, bandmap, &BandmapWidget::updateRigFrequency);
    connect(Rig::instance(), &Rig::modeChanged, bandmap, &BandmapWidget::updateMode);
    connect(ui->wsjtxWidget, &WsjtxWidget::frequencyChanged, bandmap, &BandmapWidget::updateTunedFrequency);
    connect(ui->newContactWidget, &NewContactWidget::userFrequencyChanged, bandmap, &BandmapWidget::updateTunedFrequency);
    connect(ui->newContactWidget, &NewContactWidget::userModeChanged, bandmap, &BandmapWidget::updateMode);
    connect(bandmap, &BandmapWidget::tuneDx, ui->newContactWidget, &NewContactWidget::tuneDx);
}

void MainWindow::openNonVfoBandmaps(const QList<QPair<QString, QString> > &list)
{
    FCT_IDENTIFICATION;

    // create additional bandmap widgets
    for ( const QPair<QString, QString> &widget : list )
        openNonVfoBandmap(widget.first, widget.second);
}

void MainWindow::clearNonVfoBandmaps()
{
    FCT_IDENTIFICATION;

    const QList<BandmapWidget *> bandmapWidgets = ui->bandmapWidget->getNonVfoWidgetList();
    BandmapWidget *widget = nullptr;
    QDockWidget *widgetDock = nullptr;
    for (auto it = bandmapWidgets.begin(); it != bandmapWidgets.end(); ++it)
    {
        widget = *it;
        if ( widget )
        {
            widgetDock = findChild<QDockWidget*>(widget->objectName() + "-dock");
            widget->finalizeBeforeAppExit();
            widget->setParent(nullptr);
            widget->close();
            widget->deleteLater();

            if ( widgetDock )
            {
                widgetDock->close();
                addDockWidget(Qt::RightDockWidgetArea, widgetDock); // without this, sometime is does not close the dock if it is floating
                //widgetDock->deleteLater(); // Do not delete the dock – Qlog will reuse it. This is a more reliable method when switching layouts.
            }
        }
    }
}

QList<QPair<QString, QString>> MainWindow::getNonVfoBandmapsParams() const
{
    FCT_IDENTIFICATION;

    QList<QPair<QString, QString>> bandmapList;
    const QList<BandmapWidget *> bandmapWidgets = ui->bandmapWidget->getNonVfoWidgetList();

    for ( BandmapWidget *widget : bandmapWidgets )
        if ( widget && widget->isVisible() )
            bandmapList << QPair<QString, QString>(widget->objectName(), widget->getBand().name);

    qCDebug(runtime) << bandmapList;
    return  bandmapList;
}

/*
 * This method is called only at startup and only on macOS and Windows.
 * For Linux, it makes no sense to call this, as the platform has its own update mechanisms.
 * And if it doesn’t, we still shouldn’t bother Linux users because
 * we are unable to distinguish whether the DEB/RPM package was installed directly from GitHub or through a distribution.
 * And if it’s from a distribution, the update dialog is unwanted.
*/
void MainWindow::checkNewVersion()
{
    FCT_IDENTIFICATION;

    QNetworkAccessManager *manager = new QNetworkAccessManager(this);

    const QString repoName =
#ifdef Q_OS_MAC
                "aa5sh/QLog";
#else
                "foldynl/QLog";
#endif

    const QUrl url("https://api.github.com/repos/" + repoName + "/releases/latest");

    QNetworkRequest request(url);
    QNetworkReply *reply = manager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, manager, repoName]()
    {
        if (reply->error())
        {
            // do not show an error to user - It's not something the user should see.
            qWarning() << "Checking Version Error:" << reply->errorString();
        }
        else
        {
            const QByteArray &response = reply->readAll();
            const QJsonDocument &jsonDoc = QJsonDocument::fromJson(response);

            if ( jsonDoc.isObject() )
            {
                QSettings settings;
                const QString &curVersion = QString("v%1").arg(VERSION);
                const QJsonObject &obj = jsonDoc.object();
                const QString &newVersion = obj["tag_name"].toString();
                const QString &seenVersion = settings.value("seenversion").toString();

                qCDebug(runtime) << "Repo version" << newVersion
                                 << "currVersion" << curVersion
                                 << "setting string" << seenVersion;

                if( !newVersion.isEmpty() && curVersion != newVersion && seenVersion != newVersion)
                    showUpdateDialog(newVersion, repoName);
            }
            else
            {
                // do not show an error to user - It's not something the user should see.
                qWarning() << "Checking Version Error: Invalid JSON: " << response;
            }
        }

        reply->deleteLater();
        manager->deleteLater();
    });
}

void MainWindow::showUpdateDialog(const QString &newVersion, const QString &repoName)
{
    FCT_IDENTIFICATION;

    QMessageBox msgBox(this);
    QSettings settings;

#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    // Native NSAlert can terminate QLog with NSInternalInconsistencyException
    // while rasterizing a symbol with an invalid size when this startup dialog opens.
    msgBox.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif

    msgBox.setWindowTitle(tr("A New Version"));
    msgBox.setText(tr("A new version %1 is available.").arg(newVersion));
    msgBox.setIcon(QMessageBox::Information);
    msgBox.setStandardButtons(QMessageBox::Ok);
    msgBox.setDefaultButton(QMessageBox::Ok);
    msgBox.addButton(tr("Remind Me Later"), QMessageBox::ActionRole);
    QAbstractButton* pButtonDwn = msgBox.addButton(tr("Download"), QMessageBox::ActionRole);

    msgBox.exec();

    QAbstractButton *clicked = msgBox.clickedButton();

    if ( clicked == pButtonDwn )
        QDesktopServices::openUrl(QUrl("https://www.github.com/" + repoName + "/releases/latest"));
    else if ( msgBox.standardButton(clicked) == QMessageBox::Ok)
        settings.setValue("seenversion", newVersion); // platform-depend parameter
}

void MainWindow::setDarkTheme()
{
    FCT_IDENTIFICATION;

    QPalette darkPalette;
    QColor darkColor = QColor(45, 45, 45);
    QColor disabledColor = QColor(127, 127, 127);
    darkPalette.setColor(QPalette::Window, darkColor);
    darkPalette.setColor(QPalette::WindowText, Qt::white);
    darkPalette.setColor(QPalette::Base, QColor(18, 18, 18));
    darkPalette.setColor(QPalette::Disabled, QPalette::Base, darkColor);
    darkPalette.setColor(QPalette::AlternateBase, darkColor);
    darkPalette.setColor(QPalette::Text, Qt::white);
    darkPalette.setColor(QPalette::Disabled, QPalette::Text, disabledColor);
    darkPalette.setColor(QPalette::Button, darkColor);
    darkPalette.setColor(QPalette::ButtonText, Qt::white);
    darkPalette.setColor(QPalette::Disabled, QPalette::ButtonText, disabledColor);
    darkPalette.setColor(QPalette::BrightText, Qt::red);
    darkPalette.setColor(QPalette::Link, QColor(42, 130, 218));
    darkPalette.setColor(QPalette::Highlight, QColor(42, 130, 218));
    darkPalette.setColor(QPalette::HighlightedText, Qt::black);
    darkPalette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabledColor);

    qApp->setPalette(darkPalette);
}

void MainWindow::showEvent(QShowEvent *event)
{
    FCT_IDENTIFICATION;

    QMainWindow::showEvent(event);

    if ( firstRun )
    {
        firstRun = false;
        showSettings();
    }
}

void MainWindow::setLightTheme()
{
    FCT_IDENTIFICATION;

    QPalette lightPalette;
    QColor lightColor = QColor(239, 239, 239);
    QColor disabledColor = QColor(190, 190, 190);
    lightPalette.setColor(QPalette::Window, lightColor);
    lightPalette.setColor(QPalette::WindowText, Qt::black);
    lightPalette.setColor(QPalette::Base, Qt::white);
    lightPalette.setColor(QPalette::Disabled, QPalette::Base, lightColor);
    lightPalette.setColor(QPalette::AlternateBase, lightColor);
    lightPalette.setColor(QPalette::Text, Qt::black);
    lightPalette.setColor(QPalette::Disabled, QPalette::Text, disabledColor);
    lightPalette.setColor(QPalette::Button, lightColor);
    lightPalette.setColor(QPalette::ButtonText, Qt::black);
    lightPalette.setColor(QPalette::Disabled, QPalette::ButtonText, disabledColor);
    lightPalette.setColor(QPalette::BrightText, Qt::white);
    lightPalette.setColor(QPalette::Link, QColor(0, 0, 255));
    lightPalette.setColor(QPalette::Highlight, QColor(48, 140, 198));
    lightPalette.setColor(QPalette::HighlightedText, Qt::white);
    lightPalette.setColor(QPalette::Disabled, QPalette::HighlightedText, Qt::white);

    qApp->setPalette(lightPalette);

}

bool MainWindow::setNativeTheme()
{
    FCT_IDENTIFICATION;

    qApp->setPalette(this->style()->standardPalette());
    bool isDark = false;

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    isDark = scheme == Qt::ColorScheme::Dark;
#else
    const QPalette defaultPalette = this->style()->standardPalette();
    const auto text = defaultPalette.color(QPalette::WindowText);
    const auto window = defaultPalette.color(QPalette::Window);
    isDark = text.lightness() > window.lightness();
#endif // QT_VERSION

    return isDark;
}

void MainWindow::themeInit(int mode)
{
    FCT_IDENTIFICATION;

    LogParam::setMainWindowDarkMode(mode);

    bool isDark = false;
    switch (mode) {
    case 0:
        ui->actionThemeNative->setChecked(true);
        isDark = this->setNativeTheme();
        break;
    case 1:
        ui->actionThemeDark->setChecked(true);
        this->setDarkTheme();
        isDark = true;
        break;
    case 2:
        ui->actionThemeLight->setChecked(true);
        this->setLightTheme();
        break;
    default:
        qWarning() << "Unsupported theme ID" << mode;
    }

    QFile style(":/res/stylesheet.css");
    style.open(QFile::ReadOnly | QIODevice::Text);
    qApp->setStyleSheet(style.readAll());
    style.close();

    if (isDark) {
        themeButton->setIcon(QIcon(QPixmap(":/icons/color-palette-dark.svg")));
    } else {
        themeButton->setIcon(QIcon(QPixmap(":/icons/color-palette-light.svg")));
    }

    emit themeChanged(mode, isDark);
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::ThemeChange) {
        if (ui->actionThemeNative->isChecked()) {
            this->themeInit(0);
        }
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::processSpotAlert(SpotAlert alert)
{
    FCT_IDENTIFICATION;

    ui->alertsWidget->addAlert(alert);
    alertButton->setText(QString::number(ui->alertsWidget->alertCount()));
    alertTextButton->setText(alert.ruleNameList.join(", ") + ": " + alert.spot.callsign + ", " + alert.spot.band + ", " + alert.spot.modeGroupString);
    alertTextButton->setCursor(Qt::PointingHandCursor);
    displayedAlert = alert;
    hasDisplayedAlert = true;
    if (alertTextButtonConn) QObject::disconnect(alertTextButtonConn);

    alertTextButtonConn = connect(alertTextButton, &QPushButton::clicked, this, [this, alert]()
    {
        if ( alert.source == SpotAlert::WSJTXCQSPOT )
            wsjtx->sendReply(alert.spot);
        else
            ui->newContactWidget->tuneDx(alert.getDxSpot());
    });
}

void MainWindow::clearAlertEvent()
{
    FCT_IDENTIFICATION;

    int newCount = ui->alertsWidget->alertCount();

    alertButton->setText(QString::number(newCount));

    if ( newCount == 0
         || ( hasDisplayedAlert && !ui->alertsWidget->containsAlert(displayedAlert) ) )
    {
        alertTextButton->setText(" ");
        alertTextButton->unsetCursor();
        if (alertTextButtonConn) QObject::disconnect(alertTextButtonConn);
        hasDisplayedAlert = false;
    }
}

void MainWindow::notificationSettingAlerts()
{
    FCT_IDENTIFICATION;

    const bool enabled = ui->actionNotification->isChecked();
    LogParam::setAlertNotificationEnabled(enabled);
    alertNotification.setEnabled(enabled);
}

void MainWindow::showNotification(DesktopNotificationCategory category)
{
    FCT_IDENTIFICATION;

    switch ( category )
    {
        case DesktopNotificationCategory::ALERT:
            if ( isMinimized() )
                setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
            show();
            raise();
            activateWindow();
            showAlerts();
            break;
    }
}

void MainWindow::shortcutALTBackslash()
{
    FCT_IDENTIFICATION;

    emit altBackslash(true);
}

void MainWindow::setManualContact(bool isChecked)
{
    FCT_IDENTIFICATION;

    emit manualMode(isChecked);
}

void MainWindow::showEditLayout()
{
    FCT_IDENTIFICATION;

    EditActivitiesDialog dialog(this);
    dialog.exec();
    setupActivitiesMenu();
}

void MainWindow::showServiceUpload()
{
    FCT_IDENTIFICATION;

    UploadQSODialog dialog(this);
    connect(&dialog, &UploadQSODialog::monitoringConfigurationChanged,
            uploadStatusMonitor, &UploadStatusMonitor::reloadConfiguration);
    dialog.exec();
    ui->logbookWidget->updateTable();
}

void MainWindow::showServiceDownloadQSL()
{
    FCT_IDENTIFICATION;

    DownloadQSLDialog dialog(this);
    dialog.exec();
    ui->logbookWidget->updateTable();
}

void MainWindow::showServiceDownloadLotwDXCCCredits()
{
    FCT_IDENTIFICATION;

    if ( LotwBase::getUsername().isEmpty() )
    {
        QMessageBox::warning(this,
                             tr("QLog Warning"),
                             tr("LoTW is not configured properly.<p>Please, use <b>Settings</b> dialog to configure it.</p>"));
        return;
    }

    QSqlQuery entityQuery;
    if ( !entityQuery.exec("SELECT my_dxcc, "
                           "       MAX(NULLIF(TRIM(my_country_intl), '')) AS my_country, "
                           "       CASE WHEN LENGTH(GROUP_CONCAT(station_callsign, ', ')) > 50 "
                           "            THEN SUBSTR(GROUP_CONCAT(station_callsign, ', '), 1, 50) || '...' "
                           "            ELSE GROUP_CONCAT(station_callsign, ', ') END AS station_callsigns "
                           "FROM ("
                           "    SELECT DISTINCT my_dxcc, "
                           "           my_country_intl, "
                           "           UPPER(NULLIF(TRIM(station_callsign), '')) AS station_callsign "
                           "    FROM contacts "
                           "    WHERE my_dxcc IS NOT NULL AND my_dxcc > 0"
                           ") "
                           "GROUP BY my_dxcc "
                           "ORDER BY my_dxcc") )
    {
        QMessageBox::critical(this,
                              tr("QLog Error"),
                              tr("Cannot load local DXCC entities from the logbook: ") + entityQuery.lastError().text());
        return;
    }

    QStringList items;
    QMap<QString, QString> itemToEntity;

    while ( entityQuery.next() )
    {
        const QString entity = entityQuery.value(0).toString();
        const QString country = entityQuery.value(1).toString();
        const QString callsigns = entityQuery.value(2).toString();

        QString item = QString("%1 - %2").arg(entity,
                                              country.isEmpty() ? tr("Unknown DXCC Entity") : country);
        if ( !callsigns.isEmpty() )
            item += QString(" (%1)").arg(callsigns);

        items << item;
        itemToEntity.insert(item, entity);
    }

    if ( items.isEmpty() )
    {
        QMessageBox::warning(this,
                             tr("QLog Warning"),
                             tr("Cannot determine a local DXCC entity from logbook contacts."));
        return;
    }

    bool ok = false;
    const QString selectedItem = QInputDialog::getItem(this,
                                                       tr("LoTW DXCC Credits"),
                                                       tr("Select the local DXCC entity for which LoTW DXCC credits will be downloaded:"),
                                                       items,
                                                       0,
                                                       false,
                                                       &ok);
    if ( !ok )
        return;

    const QString selectedEntity = itemToEntity.value(selectedItem);

    LotwDXCCCreditDownloader *downloader = new LotwDXCCCreditDownloader(this);
    QProgressDialog *progressDialog = new QProgressDialog("", tr("Cancel"), 0, 0, this);
    progressDialog->setWindowTitle(tr("LoTW DXCC Credit Download"));
    progressDialog->setWindowModality(Qt::WindowModal);
    progressDialog->setRange(0, 0);
    progressDialog->setAttribute(Qt::WA_DeleteOnClose, true);
    progressDialog->setLabelText(tr("Downloading LoTW DXCC credits"));
    progressDialog->show();

    connect(downloader, &LotwDXCCCreditDownloader::downloadProgress,
            progressDialog, &QProgressDialog::setValue);

    connect(downloader, &LotwDXCCCreditDownloader::downloadStarted, this, [progressDialog]
    {
        progressDialog->setLabelText(tr("Processing LoTW DXCC credits"));
        progressDialog->setRange(0, 100);
    });

    connect(downloader, &LotwDXCCCreditDownloader::downloadComplete, this,
            [this, downloader, progressDialog](const QSLMergeStat &stats)
    {
        progressDialog->done(QDialog::Accepted);
        downloader->deleteLater();
        ui->logbookWidget->updateTable();

        QSLImportStatDialog statDialog(stats, this);
        statDialog.setWindowTitle(tr("LoTW DXCC Credit Import Summary"));
        statDialog.exec();
    });

    connect(downloader, &LotwDXCCCreditDownloader::downloadFailed, this,
            [this, downloader, progressDialog](const QString &error)
    {
        progressDialog->done(QDialog::Accepted);
        QMessageBox::critical(this, tr("QLog Error"), tr("LoTW DXCC credit import failed: ") + error);
        downloader->deleteLater();
    });

    connect(progressDialog, &QProgressDialog::canceled, this, [downloader]()
    {
        qCDebug(runtime) << "Operation canceled";
        downloader->abortDownload();
        downloader->deleteLater();
    });

    downloader->downloadCredits(selectedEntity);
}

void MainWindow::showQSLGallery()
{
    FCT_IDENTIFICATION;

    QSLGalleryDialog dialog(this);
    dialog.exec();
}

void MainWindow::showDevTools()
{
    FCT_IDENTIFICATION;

    DevToolsDialog dialog(this);
    dialog.exec();
}

void MainWindow::printQslLabels()
{
    FCT_IDENTIFICATION;

    QSLPrintLabelDialog dialog(this);
    dialog.exec();
}

void MainWindow::showDumpDB()
{
    FCT_IDENTIFICATION;

    if ( LogDatabase::hasPendingImport() )
    {
        QMessageBox::warning(this, tr("Pack Data & Settings"),
                             tr("Data and settings cannot be packed because an import is unfinished.\n\n"
                                "Restart QLog and complete password recovery or choose \"Stop Password Recovery\"."));
        return;
    }

    ExportPasswordDialog passDialog(this);
    if ( passDialog.exec() != QDialog::Accepted )
        return;

    const QString password = passDialog.getPassword();
    const bool deletePasswords = passDialog.getDeletePasswords();

    if ( !CredentialStore::instance()->exportPasswords(password) )
    {
        QMessageBox::warning(this, tr("Pack Data & Settings"),
                             tr("Failed to encrypt credentials."));
        return;
    }

    const QString documentsPath = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);

#ifdef QLOG_FLATPAK
    QString filename = QLogFileDialog::getSaveFileName(this, tr("Pack Data & Settings"),
                                                       QDir(documentsPath).filePath("qlog.dbe"),
                                                       tr("Database files (*.dbe);;All files (*)"), "dbe", true);
#else
    QString filename = QFileDialog::getSaveFileName(this,
                                                    tr("Pack Data & Settings"),
                                                    documentsPath,
                                                    tr("Database files (*.dbe);;All files (*)"));
#endif

    if ( filename.isEmpty() )
    {
        LogParam::removeEncryptedPasswords();
        LogParam::removeSourcePlatform();
        return;
    }

    // Add .dbe suffix if not present
    if ( !filename.endsWith(".dbe", Qt::CaseInsensitive) )
    {
        filename.append(".dbe");
        if ( QFile::exists(filename)
             && QMessageBox::question(this, tr("Pack Data & Settings"),
                                      tr("The file %1 already exists. Replace it?").arg(filename),
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes )
        {
            LogParam::removeEncryptedPasswords();
            LogParam::removeSourcePlatform();
            return;
        }
    }

    const QString destinationPath = QFileInfo(filename).canonicalFilePath();
    if ( !destinationPath.isEmpty() && destinationPath == QFileInfo(LogDatabase::dbFilename()).canonicalFilePath() )
    {
        LogParam::removeEncryptedPasswords();
        LogParam::removeSourcePlatform();
        QLogFileDialog::showError(this, tr("Pack Data & Settings"),
                                   tr("Cannot pack into %1 because it is the open logbook database. Choose another file.").arg(filename));
        return;
    }

    // Create temporary file for uncompressed database
    QTemporaryFile tempFile;
    if ( !tempFile.open() )
    {
        LogParam::removeEncryptedPasswords();
        LogParam::removeSourcePlatform();
        QLogFileDialog::showError(this, tr("Pack Data & Settings"),
                                   tr("Cannot create a temporary database file for packing in %1:\n%2")
                                 .arg(QDir::tempPath(), tempFile.errorString()));
        return;
    }
    QString tempPath = tempFile.fileName();
    tempFile.close();

    // Copy database to temporary file
    QString error;
    bool ok = LogDatabase::instance()->atomicCopy(tempPath, &error);

    LogParam::removeEncryptedPasswords();
    LogParam::removeSourcePlatform();

    if ( !ok )
    {
        tempFile.remove();
        QLogFileDialog::showError(this, tr("Pack Data & Settings"), error);
        return;
    }

    // Compress temporary file to destination (with progress dialog)
    ok = FileCompressor::gzipFileWithProgress(tempPath, filename, this, tr("Compressing database..."), &error);
    tempFile.remove();

    if ( ok )
    {
        if ( deletePasswords && !CredentialStore::instance()->deleteAllPasswords() )
        {
            QMessageBox::warning(this, tr("Pack Data & Settings"),
                                 tr("Database successfully dumped to\n%1\n"
                                    "Some credentials could not be removed.").arg(filename));
            return;
        }

        QMessageBox::information(this, tr("Pack Data & Settings"),
                                 tr("Database successfully dumped to\n%1").arg(filename));
    }
    else
    {
        QLogFileDialog::showError(this, tr("Pack Data & Settings"), error);
    }
}

void MainWindow::showLoadDB()
{
    FCT_IDENTIFICATION;

    if ( LogDatabase::hasPendingImport() )
    {
        QMessageBox::warning(this, tr("Unpack Data & Settings"),
                             tr("Data and settings cannot be unpacked because an import is unfinished.\n\n"
                                "Restart QLog and complete password recovery or choose \"Stop Password Recovery\"."));
        return;
    }

    LoadDatabaseDialog loadDialog(this);
    if ( loadDialog.exec() != QDialog::Accepted )
        return;

    const QString password = loadDialog.getPassword();
    const bool crossPlatform = loadDialog.isCrossPlatform();

    // Take ownership of decompressed file (we must delete it)
    const QString decompressedFile = loadDialog.takeDecompressedFile();

    QList<PlatformParameter> modifiedParams;
    QList<ProfileParameter> modifiedProfileParams;

    // Handle cross-platform settings if needed
    if ( crossPlatform )
    {
        DatabaseInfo dbInfo = LogDatabase::inspectDatabase(decompressedFile);
        QList<PlatformParameter> params = PlatformParameterManager::getParameters(decompressedFile, dbInfo.sourcePlatform);
        QList<ProfileParameter> profileParams = PlatformParameterManager::getProfileParameters(decompressedFile, dbInfo.sourcePlatform);

        if ( !params.isEmpty() || !profileParams.isEmpty() )
        {
            PlatformSettingsDialog settingsDialog(this);
            settingsDialog.setParameters(params, profileParams);

            if ( settingsDialog.exec() != QDialog::Accepted )
            {
                QFile::remove(decompressedFile);
                return;
            }

            modifiedParams = settingsDialog.getParameters();
            modifiedProfileParams = settingsDialog.getProfilePortParameters();
        }
    }

    // Keychain jobs run a nested event loop; prevent another import/settings action during preparation.
    setEnabled(false);
    const bool prepared = LogDatabase::instance()->preparePendingImport(decompressedFile, modifiedParams,
                                                                       modifiedProfileParams, password);
    setEnabled(true);
    if ( !prepared )
    {
        QFile::remove(decompressedFile);
        QLogFileDialog::showError(this, tr("Unpack Data & Settings"), LogDatabase::instance()->pendingImportError());
        return;
    }
    QFile::remove(decompressedFile);

    // Restart the application
    restartApplication();
}

void MainWindow::restartApplication()
{
    FCT_IDENTIFICATION;

    qCDebug(runtime) << "Restarting application for database import";

    // Get original arguments (first one is app path)
    QStringList args = QCoreApplication::arguments();
    args.removeFirst();  // Remove app path

    // Remove --import-pending if already present (avoid duplicates)
    args.removeAll("--import-pending");

    // Add import-pending argument
    args << "--import-pending";

    if ( !QProcess::startDetached(QCoreApplication::applicationFilePath(), args) )
    {
        const bool cancelled = LogDatabase::instance()->cancelPendingImport();
        QMessageBox::warning(this, tr("Unpack Data & Settings"),
                             cancelled ? tr("QLog could not be restarted. The prepared import was cancelled.")
                                       : tr("QLog could not be restarted.\n%1").arg(LogDatabase::instance()->pendingImportError()));
        return;
    }

    // Quit current instance
    qApp->quit();
}

void MainWindow::setLayoutGeometry()
{
    FCT_IDENTIFICATION;

    // restore the window geometry and state
    const MainLayoutProfile &layoutProfile = MainLayoutProfilesManager::instance()->getCurProfile1();

    QByteArray newGeometry;
    QByteArray newState;
    int darkMode = 0;
    const QList<QPair<QString, QString>> bandmapWidgets
        = (layoutProfile.profileName.isEmpty())
              ? MainLayoutProfilesManager::toPairStringList(LogParam::getMainWindowBandmapWidgets())
              : layoutProfile.addlBandmaps;

    if ( layoutProfile.mainGeometry != QByteArray()
        || layoutProfile.mainState != QByteArray() )
    {
        // layout from config
        newGeometry = layoutProfile.mainGeometry;
        newState = layoutProfile.mainState;
        darkMode = layoutProfile.darkMode;
    }
    else
    {
        // Classic Layout
        newGeometry = LogParam::getMainWindowGeometry();
        newState = LogParam::getMainWindowState();
        darkMode = LogParam::getMainWindowDarkMode();
    }

    openNonVfoBandmaps(bandmapWidgets);

#ifdef Q_OS_LINUX
    // workaround for QTBUG-46620
    showNormal();
    QApplication::processEvents();
#endif
    restoreGeometry(newGeometry);

    // workaround for QTBUG-46620
    QTimer* nt = new QTimer(this);
    nt->setSingleShot(true);
    nt->setInterval(500);
    connect(nt, &QTimer::timeout, this, [this, darkMode, newState]()
    {
        restoreState(newState);
        this->themeInit(isFusionStyle ? darkMode : 0);
        connect(MainLayoutProfilesManager::instance(), &MainLayoutProfilesManager::profileChanged,
                this, &MainWindow::setSimplyLayoutGeometry);
    });
    nt->connect(nt, &QTimer::timeout, nt, &QTimer::deleteLater);
    nt->start();
}

void MainWindow::setSimplyLayoutGeometry()
{
    //this method is a nextstep of the workaround for QTBUG-46620.
    // In the repeated setLayout, it is necessary to call only this.

    FCT_IDENTIFICATION;

    const MainLayoutProfile &layoutProfile = MainLayoutProfilesManager::instance()->getCurProfile1();

    if ( !layoutProfile.profileName.isEmpty() )
        clearNonVfoBandmaps();

    openNonVfoBandmaps(layoutProfile.addlBandmaps);

    if ( layoutProfile.mainGeometry != QByteArray()
        || layoutProfile.mainState != QByteArray() )
    {

#ifdef Q_OS_LINUX
        // workaround for QTBUG-46620
        showNormal();
        QApplication::processEvents();
#endif
        restoreGeometry(layoutProfile.mainGeometry);
        QApplication::processEvents();

        // workaround for QTBUG-46620
        QTimer* nt = new QTimer(this);
        nt->setSingleShot(true);
        nt->setInterval(500);
        connect(nt, &QTimer::timeout, this, [this, layoutProfile]()
        {
            restoreState(layoutProfile.mainState);
            this->themeInit(isFusionStyle ? layoutProfile.darkMode : 0);            
        });
        nt->connect(nt, &QTimer::timeout, nt, &QTimer::deleteLater);
        nt->start();
    }
}

void MainWindow::saveProfileLayoutGeometry()
{
    FCT_IDENTIFICATION;

    MainLayoutProfile layoutProfile = MainLayoutProfilesManager::instance()->getCurProfile1();

    if ( layoutProfile != MainLayoutProfile() )
    {
        layoutProfile.addlBandmaps = getNonVfoBandmapsParams();
        layoutProfile.mainGeometry = saveGeometry();
        layoutProfile.mainState = saveState();
        layoutProfile.darkMode = 0;
        if (ui->actionThemeDark->isChecked()) {
            layoutProfile.darkMode = 1;
        } else if (ui->actionThemeLight->isChecked()) {
            layoutProfile.darkMode = 2;
        }
        layoutProfile.tabsexpanded = ui->newContactWidget->getTabCollapseState();
        MainLayoutProfilesManager::instance()->addProfile(layoutProfile.profileName, layoutProfile);
        MainLayoutProfilesManager::instance()->blockSignals(true); // prevent screen flashing
        MainLayoutProfilesManager::instance()->save();
        MainLayoutProfilesManager::instance()->blockSignals(false);
    }
}

void MainWindow::setEquipmentKeepOptions(bool)
{
    FCT_IDENTIFICATION;

    // this is obsolete, use activities instead.
    // Left only because of possible problems and for quick activation of the function.
    //saveEquipmentConnOptions();
}

void MainWindow::setupActivitiesMenu()
{
    FCT_IDENTIFICATION;

    QMenu *actionMenu = activityButton->menu();

    actionMenu->clear();

    const QString &currActivityProfile = ActivityProfilesManager::instance()->getCurProfile1().profileName;

    // The first position will be always the Classic Profile
    QAction *classicLayoutAction = new QAction(tr("Classic"), actionMenu);
    classicLayoutAction->setCheckable(true);
    if ( currActivityProfile == QString() )
    {
        classicLayoutAction->setChecked(true);
        ui->actionSaveGeometry->setEnabled(false);
        setSimplyLayoutGeometry();
        activityButton->setText(classicLayoutAction->text());
    }
    connect(classicLayoutAction, &QAction::triggered, this, [this, classicLayoutAction]()
    {
        // Classic has no explicit Activity equipment overrides.
        MainLayoutProfilesManager::instance()->setCurProfile1("");
        ActivityProfilesManager::instance()->setCurProfile1("");
        ui->actionSaveGeometry->setEnabled(false);
        activityButton->setText(classicLayoutAction->text());
    } );

    actionMenu->addAction(classicLayoutAction);

    QActionGroup *activitiMenuGroup = new QActionGroup(classicLayoutAction);
    activitiMenuGroup->addAction(classicLayoutAction);

    actionMenu->addSeparator();

    // The rest of positions will be the Custom Activity Profiles
    const QStringList &activityProfileNames = ActivityProfilesManager::instance()->profileNameList();

    for ( const QString &profileName : activityProfileNames )
    {
        QAction *activityAction = new QAction(profileName, actionMenu);
        activityAction->setCheckable(true);

        if ( currActivityProfile == profileName )
        {
            activityAction->setChecked(true);
            ui->actionSaveGeometry->setEnabled(true);
            ActivityProfilesManager::instance()->setAllProfiles();
            activityButton->setText(activityAction->text());
        }

        connect(activityAction, &QAction::triggered, this, [this, profileName, activityAction]()
        {
            ActivityProfilesManager::instance()->setCurProfile1(profileName);
            ui->actionSaveGeometry->setEnabled(true);
            activityButton->setText(activityAction->text());
        } );
        actionMenu->addAction(activityAction);
        activitiMenuGroup->addAction(activityAction);
    }

    actionMenu->addSeparator();
    actionMenu->addAction(ui->actionSaveGeometry);
    actionMenu->addSeparator();
    actionMenu->addAction(ui->actionActivitiesEdit);
}

void MainWindow::restoreUserDefinedShortcuts()
{
    FCT_IDENTIFICATION;

    QSettings settings; //platform-dependent, must be present
    const QHash<QString, QVariant> &state = settings.value("shortcuts").toHash();

    if ( state.count() > 0)
    {
        const QList<QAction*> actions = getUserDefinedShortcutActionList();
        for ( QAction *action : actions )
        {
            const QVariant &value = state.value(action->objectName());
            const QString &current = action->shortcut().toString(QKeySequence::NativeText);
            qCDebug(runtime) << "Object "<< action->objectName()
                             << "current shortcut" << current
                             << "requested" << value.toString();

            if ( value != QVariant() &&  current != value.toString())
            {
                action->setShortcut(value.toString());
                qCDebug(runtime) << "Changed";
            }
        }
    }
}

void MainWindow::saveUserDefinedShortcuts()
{
    FCT_IDENTIFICATION;

    QSettings settings; //platform-dependent, must be present

    QHash<QString, QVariant> state;
    const QList<QAction*> actions = getUserDefinedShortcutActionList();
    for ( const QAction *action : actions )
    {
        const QString & newShortcut = action->shortcut().toString(QKeySequence::NativeText);

        qCDebug(runtime) << "Object" << action->objectName()
                         << "has a shortcut" << newShortcut;
        state[action->objectName()] = newShortcut;
    }
    settings.setValue("shortcuts", state);
}

void MainWindow::saveContestMenuSeqnoType(QAction *action)
{
    FCT_IDENTIFICATION;

    LogParam::setContestSeqnoType(action->data());
    // this function is called only if contest is not active
    // therefore it is not needed to somehow recalculate seq
}

void MainWindow::restoreContestMenuSeqnoType()
{
    FCT_IDENTIFICATION;

    ui->actionSeqSingle->setData(Data::SeqType::SINGLE);
    ui->actionSeqPerBand->setData(Data::SeqType::PER_BAND);
    seqGroup = new QActionGroup(ui->menuSequence);
    seqGroup->addAction(ui->actionSeqSingle);
    seqGroup->addAction(ui->actionSeqPerBand);

    int seqnoType = LogParam::getContestSeqnoType();

    const QList<QAction *> seqActions = seqGroup->actions();
    for ( QAction *action : seqActions)
    {
        if ( action->data().toInt() == seqnoType )
        {
            action->setChecked(true);
            break;
        }
    }
}

void MainWindow::saveContestMenuDupeType(QAction *action)
{
    FCT_IDENTIFICATION;

    LogParam::setContestManuDupeType(action->data());
    emit dupeTypeChanged();
}

void MainWindow::saveContestMenuLinkExchangeType(QAction *action)
{
    FCT_IDENTIFICATION;

    const int linkType = action->data().toInt();
    const bool flexible = action->property("flexibleExchange").toBool();

    LogParam::setContestLinkExchange(action->data());
    LogParam::setContestLinkExchangeFlexibleType(( flexible ) ? linkType
                                                              : LogbookModel::COLUMN_INVALID);
    ui->newContactWidget->changeSRXStringLink(linkType, flexible);
}

void MainWindow::restoreContestMenuDupeType()
{
    FCT_IDENTIFICATION;

    dupeGroup = new QActionGroup(ui->menuDupeCheck);
    ui->actionDupeAllBands->setData(Data::DupeType::ALL_BANDS);
    ui->actionDupeEachBand->setData(Data::DupeType::EACH_BAND);
    ui->actionDupeEachBandMode->setData(Data::DupeType::EACH_BAND_MODE);
    ui->actionDupeNoCheck->setData(Data::DupeType::NO_CHECK);
    dupeGroup->addAction(ui->actionDupeAllBands);
    dupeGroup->addAction(ui->actionDupeEachBand);
    dupeGroup->addAction(ui->actionDupeEachBandMode);
    dupeGroup->addAction(ui->actionDupeNoCheck);

    int dupeType = LogParam::getContestDupeType();

    const QList<QAction *> seqActions = dupeGroup->actions();
    for ( QAction *action : seqActions)
    {
        if ( action->data().toInt() == dupeType )
        {
            action->setChecked(true);
            break;
        }
    }
}

void MainWindow::restoreContestMenuLinkExchange()
{
    FCT_IDENTIFICATION;

    const QList<LogbookModel::ColumnID> linkColumns =
    {
        LogbookModel::COLUMN_AGE,
        LogbookModel::COLUMN_CQZ,
        LogbookModel::COLUMN_ITUZ,
        LogbookModel::COLUMN_GRID,
        LogbookModel::COLUMN_NAME_INTL,
        LogbookModel::COLUMN_QTH_INTL,
        LogbookModel::COLUMN_RX_PWR,
        LogbookModel::COLUMN_STATE
    };

    const QList<LogbookModel::ColumnID> flexibleColumns =
    {
        LogbookModel::COLUMN_CQZ,
        LogbookModel::COLUMN_ITUZ
    };


    linkExchangeGroup = new QActionGroup(ui->menuLinkExchange);

    int linkExchangeType = LogParam::getContestLinkExchange();
    const int flexibleExchangeType = LogParam::getContestLinkExchangeFlexibleType();

    if ( linkExchangeType != LogbookModel::COLUMN_INVALID
         && !linkColumns.contains(static_cast<LogbookModel::ColumnID>(linkExchangeType)) )
        linkExchangeType = LogbookModel::COLUMN_INVALID;

    const bool linkExchangeFlexible =
            linkExchangeType == flexibleExchangeType
            && flexibleColumns.contains(static_cast<LogbookModel::ColumnID>(linkExchangeType));

    ui->menuLinkExchange->setToolTipsVisible(true);

    ui->actionLinkExchangeNone->setData(LogbookModel::COLUMN_INVALID);
    ui->actionLinkExchangeNone->setProperty("flexibleExchange", false);

    linkExchangeGroup->addAction(ui->actionLinkExchangeNone);
    ui->actionLinkExchangeNone->setChecked(linkExchangeType == LogbookModel::COLUMN_INVALID);

    auto createLinkAction = [&] (LogbookModel::ColumnID columnID, bool flexible)
    {
        const QString fieldName = LogbookModel::getFieldNameTranslation(columnID);
        QAction *newAction = new QAction(fieldName, ui->menuLinkExchange);
        newAction->setCheckable(true);
        newAction->setData(columnID);
        newAction->setProperty("flexibleExchange", flexible);

        if ( flexible )
        {
            const QString help = tr("Accept any received exchange. %1 is updated only when the received exchange is valid for this field.").arg(fieldName);
            newAction->setToolTip(help);
        }

        linkExchangeGroup->addAction(newAction);
        return newAction;
    };

    auto sortActions = [] (QList<QAction*> &actions)
    {
        std::sort(actions.begin(), actions.end(), [](const QAction *a, const QAction *b)
        {
            return a->text().localeAwareCompare(b->text()) < 0;
        });
    };

    QList<QAction*> standardActions;
    for ( LogbookModel::ColumnID columnID : linkColumns )
          standardActions.append(createLinkAction(columnID, false));

    sortActions(standardActions);

    ui->menuLinkExchange->addSection(tr("Standard Linking"));

    for ( QAction *action : static_cast<const QList<QAction *>>(standardActions) )
    {
        ui->menuLinkExchange->addAction(action);

        if ( !linkExchangeFlexible && action->data().toInt() == linkExchangeType )
            action->setChecked(true);
    }

    QList<QAction*> flexibleActions;
    for ( LogbookModel::ColumnID columnID : flexibleColumns )
        flexibleActions.append(createLinkAction(columnID, true));

    sortActions(flexibleActions);

    ui->menuLinkExchange->addSection(tr("Flexible Linking"));

    for ( QAction *action : static_cast<const QList<QAction *>>(flexibleActions) )
    {
        ui->menuLinkExchange->addAction(action);

        if ( linkExchangeFlexible && action->data().toInt() == linkExchangeType )
            action->setChecked(true);
    }

    ui->newContactWidget->changeSRXStringLink(linkExchangeType, linkExchangeFlexible);

}

void MainWindow::startContest(const QString contestID, const QDateTime dateTime)
{
    FCT_IDENTIFICATION;

    // Contest's start signal is sent from NewContact
    const QSOFilter &contestFilter = QSOFilter::createFromDateContestFilter(contestID, dateTime);
    QSOFilterManager::instance()->save(contestFilter);
    ui->logbookWidget->refreshUserFilter();
    ui->logbookWidget->setUserFilter(contestFilter.filterName);
    LogParam::setContestFilter(contestFilter.filterName);
    setContestMode(contestID);
}

void MainWindow::stopContest()
{
    FCT_IDENTIFICATION;

    const QString &contestFilterName = LogParam::getContestFilter();

    if ( !contestFilterName.isEmpty() )
    {
        QMessageBox::StandardButton reply;

        reply = QMessageBox::question(this, tr("Contest"),
                                      tr("Do you want to remove the Contest filter %1?").arg(contestFilterName),
                                      QMessageBox::Yes|QMessageBox::No);

        if ( reply == QMessageBox::Yes )
        {
            QSOFilterManager::instance()->remove(contestFilterName);
            ui->logbookWidget->refreshUserFilter();
        }
        else
        {
            QSOFilter contestFilter = QSOFilterManager::instance()->getFilter(contestFilterName);
            contestFilter.addRule(QSOFilter::createToDateRule(QDateTime::currentDateTimeUtc()));
            QSOFilterManager::instance()->save(contestFilter);
        }
    }
    LogParam::setContestFilter(QString());
    setContestMode(QString());

    emit contestStopped();
}

void MainWindow::setContestMode(const QString &contestID)
{
    FCT_IDENTIFICATION;

    bool isActive = !contestID.isEmpty();
    ui->actionContestStop->setEnabled(isActive);
    if ( seqGroup )
        seqGroup->setEnabled(!isActive);

    contestLabel->setVisible(isActive);
    contestLabel->setText((isActive) ? "<b>" + tr("Contest: ") + "</b>" + contestID : QString());
}

void MainWindow::handleActivityChange(const QString name)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << name;

    const ActivityProfile &profile = ActivityProfilesManager::instance()->getProfile(name);

    const QVariant &valueRig = profile.getProfileParam(ActivityProfile::ProfileType::RIG_PROFILE,
                                                       ActivityProfile::ProfileParamType::CONNECT);
    const RigProfile &rigProfile = RigProfilesManager::instance()->getCurProfile1();
    const bool activityRigIsCurrent = !valueRig.isNull()
                                      && rigProfile.profileName == profile.profiles.value(ActivityProfile::RIG_PROFILE).name;
    const bool waitForRigBand = activityRigIsCurrent
                                && valueRig.toBool()
                                && !ui->actionManualContact->isChecked()
                                && rigProfile.getFreqInfo;

    if ( waitForRigBand )
        ui->newContactWidget->requestTXBandReport();

    if ( activityRigIsCurrent )
    {
        if ( ui->actionConnectRig->isChecked() && valueRig.toBool() )
            rigConnect();
        else
            ui->actionConnectRig->setChecked(valueRig.toBool()); // rigConnect is called when the signal is processed
    }

    if ( profile.profiles.contains(ActivityProfile::ProfileType::ROT_PROFILE) )
        selectEffectiveRotatorProfile(AntProfilesManager::instance()->getCurProfile1().profileName);

    if ( !waitForRigBand )
        ui->newContactWidget->reportTXBand();
}

void MainWindow::rotConnect()
{
    FCT_IDENTIFICATION;

    //saveEquipmentConnOptions();

    if ( ui->actionConnectRotator->isChecked() )
        Rotator::instance()->open();
    else
        Rotator::instance()->close();
}

void MainWindow::selectEquipmentProfilesForBand(const QString &bandName)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << bandName;

    if ( equipmentProfileSelectionSuspended )
    {
        pendingEquipmentBand = bandName;
        return;
    }

    bool isEnabledBand = false;
    for ( const Band &band : BandPlan::bandsList(false, true) )
    {
        if ( band.name == bandName )
        {
            isEnabledBand = true;
            break;
        }
    }

    if ( !isEnabledBand )
    {
        if ( rotatorConnectPending )
        {
            rotatorConnectPending = false;
            rotConnect();
        }
        return;
    }

    AntProfilesManager *antManager = AntProfilesManager::instance();
    const ActivityProfile &activity = ActivityProfilesManager::instance()->getCurProfile1();
    const QString preferredAntenna = activity.profiles.value(ActivityProfile::ANTENNA_PROFILE).name;
    const QString antProfileName = antManager->profileNameForBand(bandName, preferredAntenna);

    if ( !antProfileName.isEmpty() )
    {
        if ( antProfileName != antManager->getCurProfile1().profileName )
            antManager->setCurProfile1(antProfileName);
        else
            selectEffectiveRotatorProfile(antProfileName);
    }

    if ( rotatorConnectPending )
    {
        rotatorConnectPending = false;
        rotConnect();
    }
}

void MainWindow::selectEffectiveRotatorProfile(const QString &antennaProfileName)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << antennaProfileName;

    if ( equipmentProfileSelectionSuspended )
        return;

    const ActivityProfile &activity = ActivityProfilesManager::instance()->getCurProfile1();
    const auto rotatorOverride = activity.profiles.constFind(ActivityProfile::ProfileType::ROT_PROFILE);

    if ( rotatorOverride != activity.profiles.constEnd() )
    {
        applyRotatorProfile(rotatorOverride.value().name,
                            activity.getProfileParam(ActivityProfile::ProfileType::ROT_PROFILE,
                                                     ActivityProfile::ProfileParamType::CONNECT).toBool());
        return;
    }

    if ( antennaProfileName.isEmpty() )
        return;

    const AntProfile &antennaProfile = AntProfilesManager::instance()->getProfile(antennaProfileName);
    if ( antennaProfile.rotProfileName.isEmpty() )
        return;

    applyRotatorProfile(antennaProfile.rotProfileName, true);
}

void MainWindow::applyRotatorProfile(const QString &profileName, bool connectRotator)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << profileName << connectRotator;

    RotProfilesManager *rotManager = RotProfilesManager::instance();

    if ( profileName.isEmpty()
         || !rotManager->profileNameList().contains(profileName) )
    {
        rotatorConnectPending = false;
        if ( ui->actionConnectRotator->isChecked() )
            ui->actionConnectRotator->setChecked(false);
        return;
    }

    bool profileChanged = false;
    if ( profileName != rotManager->getCurProfile1().profileName )
    {
        rotManager->setCurProfile1(profileName);
        profileChanged = rotManager->getCurProfile1().profileName == profileName;
        if ( !profileChanged )
            return;
    }

    if ( !connectRotator )
    {
        rotatorConnectPending = false;
        if ( ui->actionConnectRotator->isChecked() )
            ui->actionConnectRotator->setChecked(false);
        return;
    }

    const bool reconnectPending = rotatorConnectPending;
    rotatorConnectPending = false;
    if ( !ui->actionConnectRotator->isChecked() )
        ui->actionConnectRotator->setChecked(true);
    else if ( profileChanged || reconnectPending )
        Rotator::instance()->open();
}

void MainWindow::cwKeyerConnect()
{
    FCT_IDENTIFICATION;

    //saveEquipmentConnOptions();;

    if ( ui->actionConnectCWKeyer->isChecked() )
    {
        openCurrentCWKeyer();
    }
    else
    {
        qCDebug(runtime) << "Manually closing CW keyer profile"
                         << CWKeyProfilesManager::instance()->getCurProfile1().profileName;
        CWKeyer::instance()->close();
    }
}

void MainWindow::cwKeyerConnectProfile(QString requestedProfile,
                                       qint32 cwKeyOutput, bool timingEnabled,
                                       qint32 leadInMs, qint32 tailMs)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << requestedProfile << cwKeyOutput;

    // it is a hack, maybe it will be improved in the future
    if ( requestedProfile == EMPTY_PROFILE_NAME || requestedProfile.isEmpty() )
    {
        return;
    }

    CWKeyProfile testingProfile = CWKeyProfilesManager::instance()->getProfile(requestedProfile);

    if ( testingProfile == CWKeyProfile() ) //if requested profile does not exists then no change
    {
        qWarning() << "Rig request unknown CW Key Profile";
        return;
    }
    CWKeyProfilesManager::instance()->setCurProfile1(requestedProfile);

    const QSignalBlocker blocker(ui->actionConnectCWKeyer);
    ui->actionConnectCWKeyer->setChecked(true);

    qCDebug(runtime) << "Rig requests opening CW keyer profile" << requestedProfile
                     << "with output"
                     << CWKey::outputName(CWKey::intToOutputID(cwKeyOutput));
    CWKeyer::instance()->open(testingProfile, cwKeyOutput, timingEnabled, leadInMs, tailMs);
}

void MainWindow::cwKeyerDisconnectProfile(QString requestedProfile)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << requestedProfile;

    // it is a hack, maybe it will be improved in the future
    if ( requestedProfile == EMPTY_PROFILE_NAME || requestedProfile.isEmpty() )
    {
        return;
    }

    CWKeyProfile testingProfile = CWKeyProfilesManager::instance()->getProfile(requestedProfile);

    if ( testingProfile == CWKeyProfile() ) //if requested profile does not exists then no change
    {
        qWarning() << "Rig requests an unknown CW Key Profile";
        return;
    }

    /* checking whether the user has changed the assigned key during the work. If so, leave it connected. */
    if ( testingProfile !=  CWKeyProfilesManager::instance()->getCurProfile1() )
    {
        return;
    }
    const QSignalBlocker blocker(ui->actionConnectCWKeyer);
    ui->actionConnectCWKeyer->setChecked(false);

    qCDebug(runtime) << "Rig requests closing CW keyer profile" << requestedProfile;
    CWKeyer::instance()->close();
}

void MainWindow::openCurrentCWKeyer()
{
    FCT_IDENTIFICATION;

    const RigProfile &rigProfile = RigProfilesManager::instance()->getCurProfile1();
    const CWKeyProfile &keyProfile = CWKeyProfilesManager::instance()->getCurProfile1();
    const qint32 output = rigProfile.profileName.isEmpty() ? CWKey::CWKEY_OUTPUT_DEFAULT
                                                         : rigProfile.cwKeyOutput;
    const bool useRigTiming = !rigProfile.profileName.isEmpty()
                             && !keyProfile.profileName.isEmpty()
                             && rigProfile.assignedCWKey == keyProfile.profileName;
    qCDebug(runtime) << "Opening CW keyer profile" << keyProfile.profileName
                     << "with output" << CWKey::outputName(CWKey::intToOutputID(output))
                     << "using timing from rig profile" << useRigTiming;
    CWKeyer::instance()->open(keyProfile, output, useRigTiming && rigProfile.cwPTTTimingEnabled,
                             rigProfile.cwPTTLeadInMs.isNull() ? -1 : rigProfile.cwPTTLeadInMs.toInt(),
                             rigProfile.cwPTTTailMs.isNull() ? -1 : rigProfile.cwPTTTailMs.toInt());
}

void MainWindow::updateBackupStatus()
{
    FCT_IDENTIFICATION;

    const QString error = LogParam::getBackupError();
    ui->backupWarningButton->setToolTip(tr("Backup could not be completed. Check Settings → Backup.\n\n%1").arg(error));
    ui->backupWarningButton->setVisible(!error.isEmpty());
}

void MainWindow::showSettings()
{
    FCT_IDENTIFICATION;

    equipmentProfileSelectionSuspended = true;
    pendingEquipmentBand.clear();
    SettingsDialog sw(this);
    const int result = sw.exec();
    equipmentProfileSelectionSuspended = false;

    const RigProfile &rigProfile = RigProfilesManager::instance()->getCurProfile1();
    const bool waitForRigBand = result == QDialog::Accepted
                                && ui->actionConnectRig->isChecked()
                                && !ui->actionManualContact->isChecked()
                                && rigProfile.getFreqInfo;
    rotatorConnectPending = result == QDialog::Accepted;
    bool equipmentBandSelectionUpdated = false;

    if ( !pendingEquipmentBand.isEmpty() )
    {
        const QString bandName = pendingEquipmentBand;
        pendingEquipmentBand.clear();
        if ( !waitForRigBand )
        {
            selectEquipmentProfilesForBand(bandName);
            equipmentBandSelectionUpdated = true;
        }
    }

    if ( result == QDialog::Accepted )
    {
        if ( waitForRigBand )
            ui->newContactWidget->requestTXBandReport();
        else if ( !equipmentBandSelectionUpdated )
            ui->newContactWidget->reportTXBand();

        Data::instance()->clearDXCCStatusCache();
        rigConnect();
        if ( !waitForRigBand && rotatorConnectPending )
        {
            rotatorConnectPending = false;
            rotConnect();
        }
        stationProfileChanged();

        MembershipQE::instance()->updateLists();
        saveUserDefinedShortcuts();
        emit settingsChanged();
    }
    else
    {
        rotatorConnectPending = false;
        restoreUserDefinedShortcuts();
    }
}

void MainWindow::showStatistics()
{
    FCT_IDENTIFICATION;

    if ( stats )
    {
       stats->show();
    }
}

void MainWindow::importLog() {
    FCT_IDENTIFICATION;

    ImportDialog dialog(this);
    dialog.exec();
    ui->logbookWidget->updateTable();

    if ( !dialog.getImportedEntities().isEmpty() )
        emit importedEntities(dialog.getImportedEntities());
}

void MainWindow::exportLog() {
    FCT_IDENTIFICATION;

    ExportDialog dialog(this);
    dialog.exec();
    ui->logbookWidget->updateTable();
}

void MainWindow::exportCabrillo()
{
    FCT_IDENTIFICATION;

    CabrilloExportDialog dialog(this);
    dialog.exec();
}

void MainWindow::showAwards()
{
    FCT_IDENTIFICATION;

    AwardsDialog* dialog = new AwardsDialog (this);
    connect(dialog, &AwardsDialog::awardConditionSelected,
            ui->logbookWidget, &LogbookWidget::filterCountryBand);
    connect(dialog, &AwardsDialog::finished,
            ui->logbookWidget, &LogbookWidget::restoreFilters);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}

void MainWindow::showDXCCSubmission()
{
    FCT_IDENTIFICATION;

    DXCCSubmissionDialog dialog(this);
    dialog.exec();
}

void MainWindow::showAbout()
{
    FCT_IDENTIFICATION;

    QString aboutText = tr("<h1>QLog %1</h1>"
                           "<p>&copy; 2019 Thomas Gatzweiler DL2IC<br/>"
                           "&copy; 2021-2026 Ladislav Foldyna OK1MLG<br/>"
                           "&copy; 2025-2026 Michael Morgan AA5SH<br/>"
                           "&copy; 2025-2026 Kyle Boyle VE9KZ</p>"
                           "<p>Based on Qt %2<br/>"
                           "%3<br/>"
                           "%4<br/>"
                           "%5</p>"
                           "<p>Icon by <a href='http://www.iconshock.com'>Icon Shock</a><br />"
                           "Satellite images by <a href='http://www.nasa.gov'>NASA</a><br />"
                           "ZoneDetect by <a href='https://github.com/BertoldVdb/ZoneDetect'>Bertold Van den Bergh</a><br />"
                           "TimeZone Database by <a href='https://github.com/evansiroky/timezone-boundary-builder'>Evan Siroky</a>");


    QString version = QCoreApplication::applicationVersion();
    QString hamlibVersion =
#if defined(Q_OS_WIN)
            QString(rig_version());
#else
            QString(hamlib_version);
#endif

    QString OSName = QString("%1 %2 (%3)").arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(), QGuiApplication::platformName() );

#ifdef QLOG_FLATPAK
    OSName.append(" Flatpak");
#endif

    aboutText = aboutText.arg(version, qVersion(), hamlibVersion, QSslSocket::sslLibraryVersionString(), OSName);

    QMessageBox::about(this, tr("About"), aboutText);
}

void MainWindow::showWhatsNew()
{
    FCT_IDENTIFICATION;

    QDesktopServices::openUrl(QString("https://github.com/foldynl/QLog/releases/tag/v%0").arg(VERSION));
}

void MainWindow::showWikiHelp()
{
    FCT_IDENTIFICATION;

    QDesktopServices::openUrl(QString("https://github.com/foldynl/QLog/wiki"));
}

void MainWindow::showDiscussion()
{
    FCT_IDENTIFICATION;

    QDesktopServices::openUrl(QString("https://github.com/foldynl/QLog/discussions"));
}

void MainWindow::showReportBug()
{
    FCT_IDENTIFICATION;
    QDesktopServices::openUrl(QString("https://github.com/foldynl/QLog/blob/master/CONTRIBUTING.md#reporting-bugs"));
}

void MainWindow::showAlerts()
{
    FCT_IDENTIFICATION;

    ui->alertDockWidget->show();
}

void MainWindow::clearAlerts()
{
    FCT_IDENTIFICATION;

    ui->alertsWidget->clearAllAlerts();
}

void MainWindow::conditionsUpdated() {
    FCT_IDENTIFICATION;

    QString kcolor, fluxcolor, acolor;

    QString k_index_string, flux_string, a_index_string;

    k_index_string = flux_string = a_index_string = tr("N/A");

    /* https://3fs.net.au/making-sense-of-solar-indices/ */
    if ( conditions->isKIndexValid() )
    {
        double k_index = conditions->getKIndex();

        if (k_index < 3.5) {
            kcolor = "green";
        }
        else if (k_index < 4.5) {
            kcolor = "orange";
        }
        else {
            kcolor = "red";
        }

        k_index_string = QString::number(k_index, 'g', 2);
    }

    if ( conditions->isFluxValid() )
    {
        if ( conditions->getFlux() < 100 )
        {
            fluxcolor = "red";
        }
        else if ( conditions->getFlux() < 200 )
        {
            fluxcolor = "orange";
        }
        else
        {
            fluxcolor = "green";
        }

        flux_string = QString::number(conditions->getFlux());

    }

    if ( conditions->isAIndexValid() )
    {
        if ( conditions->getAIndex() < 27 )
        {
            acolor = "green";
        }
        else if ( conditions->getAIndex() < 48 )
        {
            acolor = "orange";
        }
        else
        {
            acolor = "red";
        }

        a_index_string = QString::number(conditions->getAIndex());
    }

    conditionsLabel->setTextFormat(Qt::RichText);
    conditionsLabel->setText(QString("SFI <b style='color: %1'>%2</b> A <b style='color: %3'>%4</b> K <b style='color: %5'>%6</b>").arg(
                                 fluxcolor, flux_string, acolor, a_index_string, kcolor, k_index_string ));
}

void MainWindow::QSOFilterSetting()
{
    FCT_IDENTIFICATION;

    QSOFilterDialog dialog(this);
    dialog.exec();
    ui->logbookWidget->refreshUserFilter();
    stats->refreshWidget();
}

void MainWindow::alertRuleSetting()
{
    FCT_IDENTIFICATION;
    ui->alertsWidget->showEditRules();
}

MainWindow::~MainWindow()
{
    FCT_IDENTIFICATION;

    ui->validationProgressBar->removeEventFilter(this);
    validationEngine->shutdown();

    //saveEquipmentConnOptions();

    // These singletons live on worker threads. Disconnect them before shutdown
    // so queued signals cannot land on widgets that are about to be deleted.
    QObject::disconnect(CWKeyer::instance(), nullptr, nullptr, nullptr);
    QObject::disconnect(Rotator::instance(), nullptr, nullptr, nullptr);
    QObject::disconnect(Rig::instance(), nullptr, nullptr, nullptr);

    CWKeyer::instance()->shutdown();
    Rotator::instance()->shutdown();
    Rig::instance()->shutdown();

    delete stats;

    QSqlDatabase::database().close();

    delete ui;
}


void MainWindow::showQSOValidation()
{
    FCT_IDENTIFICATION;
    if ( !validationDialog )
    {
        validationDialog = new QSOValidationDialog(validationEngine, this);
        connect(validationDialog, &QDialog::finished, this, &MainWindow::updateQSOValidationStatus);
    }
    validationResultsPending = false;
    validationDialog->show();
    validationDialog->raise();
    validationDialog->activateWindow();
    updateQSOValidationStatus();
}

void MainWindow::updateQSOValidationStatus()
{
    FCT_IDENTIFICATION;
    const bool background = !validationDialog || !validationDialog->isVisible();
    ui->validationProgressBar->setVisible(background && (validationEngine->isChecking() || validationResultsPending));
    if ( validationEngine->isChecking() )
    {
        const qint64 total = validationEngine->totalCount();
        ui->validationProgressBar->setRange(0, total > 0 ? 1000 : 0);
        if ( total > 0 )
            ui->validationProgressBar->setValue(static_cast<int>(validationEngine->checkedCount() * 1000 / total));
        ui->validationProgressBar->setFormat(tr("Check: %p%"));
    }
    else
    {
        ui->validationProgressBar->setRange(0, 1000);
        ui->validationProgressBar->setValue(1000);
        ui->validationProgressBar->setFormat(!validationEngine->results().error.isEmpty() ? tr("Check failed")
            : validationEngine->results().cancelled ? tr("Check stopped") : tr("Check finished"));
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    FCT_IDENTIFICATION;
    if ( watched == ui->validationProgressBar )
    {
        const bool clicked = event->type() == QEvent::MouseButtonRelease
            && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton;
        const bool activated = event->type() == QEvent::KeyPress
            && (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Return
                || static_cast<QKeyEvent *>(event)->key() == Qt::Key_Enter
                || static_cast<QKeyEvent *>(event)->key() == Qt::Key_Space);
        if ( clicked || activated )
        {
            showQSOValidation();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}
