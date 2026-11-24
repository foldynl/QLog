#ifndef QLOG_UI_MAINWINDOW_H
#define QLOG_UI_MAINWINDOW_H

#include <QMainWindow>
#include <QPushButton>
#include <QActionGroup>
#include <QSet>
#include "ui/StatisticsWidget.h"
#include "core/AlertEvaluator.h"
#include "notification/DesktopNotification.h"
#include "notification/NetworkNotification.h"
#include "notification/AlertNotification.h"
#include "core/PropConditions.h"
#include "service/clublog/ClubLog.h"

namespace Ui {
class MainWindow;
}

class QLabel;
class WsjtxUDPReceiver;
class AdifRecoveryManager;
class QSOValidationEngine;
class QSOValidationDialog;
class UploadStatusMonitor;
class RuntimeContext;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(RuntimeContext &runtimeContext, QWidget *parent = nullptr);
    ~MainWindow();

    void closeEvent(QCloseEvent* event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

    QList<QAction *> getUserDefinedShortcutActionList();
    QStringList getBuiltInStaticShortcutList() const;

signals:
    void settingsChanged();
    void themeChanged(int themeMode, bool isDark);
    void altBackslash(bool active);
    void manualMode(bool);
    void contestStopped();
    void dupeTypeChanged();
    void importedEntities(const QSet<uint> &entities);

public slots:
    void rigErrorHandler(const QString &error, const QString &errorDetail);
    void rotErrorHandler(const QString &error, const QString &errorDetail);
    void cwKeyerErrorHandler(const QString &error, const QString &errorDetail);
    void stationProfileChanged();
    void setLayoutGeometry();
    void setSimplyLayoutGeometry();
    void checkNewVersion();
    void updateBackupStatus();

private slots:
    void rigConnect();
    void updateCWKeyForRigProfile();
    void rotConnect();
    void selectEquipmentProfilesForBand(const QString &bandName);
    void selectEffectiveRotatorProfile(const QString &antennaProfileName);
    void cwKeyerConnect();
    void cwKeyerConnectProfile(QString, qint32, bool, qint32, qint32);
    void cwKeyerDisconnectProfile(QString);
    void showSettings();
    void showStatistics();
    void showQSOValidation();
    void updateQSOValidationStatus();
    void importLog();
    void exportLog();
    void showAwards();
    void showDXCCSubmission();
    void showAbout();
    void showWhatsNew();
    void showWikiHelp();
    void showDiscussion();
    void showReportBug();
    void showAlerts();
    void clearAlerts();
    void conditionsUpdated();
    void QSOFilterSetting();
    void alertRuleSetting();
    void processSpotAlert(SpotAlert alert);
    void clearAlertEvent();
    void notificationSettingAlerts();
    void showNotification(DesktopNotificationCategory category);
    void shortcutALTBackslash();
    void setManualContact(bool);
    void showEditLayout();
    void showServiceUpload();
    void showServiceDownloadQSL();
    void showServiceDownloadLotwDXCCCredits();
    void showDumpDB();
    void showLoadDB();
    void showQSLGallery();
    void showDevTools();
    void printQslLabels();

    void saveProfileLayoutGeometry();
    void setEquipmentKeepOptions(bool);

    void saveContestMenuSeqnoType(QAction *action);
    void saveContestMenuDupeType(QAction *action);
    void saveContestMenuLinkExchangeType(QAction *action);
    void startContest(const QString contestID, const QDateTime);
    void stopContest();
    void exportCabrillo();
    void setContestMode(const QString &contestID);

    void handleActivityChange(const QString name);

    void openNonVfoBandmap(const QString &widgetID, const QString& bandName);

    void showUpdateDialog(const QString &newVersion, const QString &repoName);

private:
    Ui::MainWindow* ui;
    QLabel* conditionsLabel;
    QLabel* profileLabel;
    QLabel* callsignLabel;
    QLabel* locatorLabel;
    QLabel* contestLabel;
    QPushButton* alertButton;
    QPushButton* alertTextButton;
    QPushButton *themeButton;
    StatisticsWidget* stats;
    NetworkNotification networknotification;
    AlertEvaluator alertEvaluator;
    AlertNotification alertNotification;
    PropConditions *conditions;
    bool isFusionStyle;
    ClubLogUploader* clublogRT;
    AdifRecoveryManager* adifRecoveryManager;
    QSOValidationEngine *validationEngine;
    QSOValidationDialog *validationDialog = nullptr;
    bool validationResultsPending = false;
    UploadStatusMonitor *uploadStatusMonitor;
    WsjtxUDPReceiver* wsjtx;
    QActionGroup *seqGroup;
    QActionGroup *dupeGroup;
    QActionGroup *linkExchangeGroup;
    QPushButton *activityButton;
    QMetaObject::Connection alertTextButtonConn;
    SpotAlert displayedAlert;
    bool hasDisplayedAlert = false;
    bool firstRun = false;
    bool equipmentProfileSelectionSuspended = false;
    bool rotatorConnectPending = false;
    QString pendingEquipmentBand;
    void setupActivitiesMenu();


    void restoreUserDefinedShortcuts();
    void saveUserDefinedShortcuts();

    void restoreContestMenuSeqnoType();
    void restoreContestMenuDupeType();
    void restoreContestMenuLinkExchange();

    QString stationCallsignStatus(const StationProfile &profile) const;
    void applyRotatorProfile(const QString &profileName, bool connectRotator);
    void openCurrentCWKeyer();

    void openNonVfoBandmaps(const QList<QPair<QString, QString>> &list);
    void clearNonVfoBandmaps();
    QList<QPair<QString, QString>> getNonVfoBandmapsParams() const;
    void themeInit(int mode);
    bool setNativeTheme();
    void setLightTheme();
    void setDarkTheme();

    void showEvent(QShowEvent *event) override;

    void restartApplication();
};

#endif // QLOG_UI_MAINWINDOW_H
