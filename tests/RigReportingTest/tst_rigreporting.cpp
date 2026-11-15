#include <QtTest>
#include <QtNetwork>
#include <QtWebSockets>
#include "rig/drivers/GenericRigDrv.h"

#include "rig/drivers/FlrigRigDrv.h"
#include "rig/drivers/TCIRigDrv.h"
#include "rig/drivers/HamlibRigDrv.h"

class RigReportingTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void flrigReportsInitialSplitOff();
    void tciReportsInitialSplitOff();
    void tciRequestsFreshTxReadingAfterSplitOff();
    void tciOffsetReports_data();
    void tciOffsetReports();
    void tciRejectsInvalidKeySpeed_data();
    void tciRejectsInvalidKeySpeed();
    void hamlibDoesNotReportFailedOffsetsAsZero();
    void hamlibReportsFirstZeroPower();
    void hamlibTunesFrequencyAndMode_data();
    void hamlibTunesFrequencyAndMode();
};

void RigReportingTest::initTestCase()
{
    QLoggingCategory::setFilterRules(QStringLiteral("*.debug=false"));
    rig_set_debug(RIG_DEBUG_NONE);
}

void RigReportingTest::flrigReportsInitialSplitOff()
{
    RigProfile profile;
    profile.getSplitInfo = true;
    profile.pollInterval = 60000;
    FlrigRigDrv driver(profile);
    driver.stopped = true; // Parse reports without starting network requests.
    QSignalSpy split(&driver, &GenericRigDrv::splitChanged);
    driver.rspGET_SPLIT(false);
    QCOMPARE(split.count(), 1);
    QCOMPARE(split.at(0).at(0).toBool(), false);
    driver.rspGET_SPLIT(false);
    QCOMPARE(split.count(), 1);
    driver.sendState();
    driver.rspGET_SPLIT(false);
    QCOMPARE(split.count(), 2);
}

void RigReportingTest::tciReportsInitialSplitOff()
{
    RigProfile profile;
    profile.getSplitInfo = true;
    TCIRigDrv driver(profile);
    QSignalSpy split(&driver, &GenericRigDrv::splitChanged);
    driver.onTextMessageReceived("split_enable:0,false;");
    QCOMPARE(split.count(), 1);
    QCOMPARE(split.at(0).at(0).toBool(), false);
    driver.onTextMessageReceived("split_enable:0,false;");
    QCOMPARE(split.count(), 1);
}

void RigReportingTest::tciRequestsFreshTxReadingAfterSplitOff()
{
    RigProfile profile;
    profile.getSplitInfo = true;
    profile.getFreqInfo = true;
    TCIRigDrv driver(profile);
    QSignalSpy tx(&driver, &GenericRigDrv::txFrequencyChanged);
    driver.onTextMessageReceived("split_enable:0,false;");
    driver.onTextMessageReceived("vfo:0,1,14076000;");
    QCOMPARE(tx.count(), 0);
    driver.onTextMessageReceived("split_enable:0,true;");
    driver.onTextMessageReceived("vfo:0,1,14076000;");
    QCOMPARE(tx.count(), 1);
    QCOMPARE(tx.at(0).at(0).toDouble(), 14.076);
    driver.onTextMessageReceived("split_enable:0,false;");
    driver.onTextMessageReceived("split_enable:0,true;");
    driver.onTextMessageReceived("vfo:0,1,14076000;");
    QCOMPARE(tx.count(), 2);
}

void RigReportingTest::tciOffsetReports_data()
{
    QTest::addColumn<QString>("axis");
    QTest::addColumn<bool>("enableFirst");
    QTest::addColumn<bool>("enabled");
    for ( const QString &axis : {QStringLiteral("rit"), QStringLiteral("xit")} )
        for ( bool enableFirst : {false, true} )
            for ( bool enabled : {false, true} )
                QTest::newRow(qPrintable(QString("%1-%2-%3").arg(axis).arg(enableFirst).arg(enabled)))
                    << axis << enableFirst << enabled;
}

void RigReportingTest::tciOffsetReports()
{
    QFETCH(QString, axis);
    QFETCH(bool, enableFirst);
    QFETCH(bool, enabled);
    RigProfile profile;
    profile.getRITInfo = true;
    profile.getXITInfo = true;
    TCIRigDrv driver(profile);
    QSignalSpy reports(&driver, axis == "rit" ? &GenericRigDrv::ritChanged : &GenericRigDrv::xitChanged);
    const QString enable = axis + "_enable:0," + (enabled ? "true;" : "false;");
    const QString offset = axis + "_offset:0,-1250;";
    driver.onTextMessageReceived(enableFirst ? enable : offset);
    QCOMPARE(reports.count(), enableFirst && !enabled ? 1 : 0);
    driver.onTextMessageReceived(enableFirst ? offset : enable);
    QVERIFY(!reports.isEmpty());
    QCOMPARE(reports.last().at(0).toDouble(), enabled ? -0.00125 : 0.0);
    driver.onTextMessageReceived(axis + "_offset:0,invalid;");
    driver.onTextMessageReceived(enable);
    QCOMPARE(reports.last().at(0).toDouble(), enabled ? -0.00125 : 0.0);
}

void RigReportingTest::tciRejectsInvalidKeySpeed_data()
{
    QTest::addColumn<QString>("value");
    QTest::newRow("negative") << QString("-1");
    QTest::newRow("invalid") << QString("invalid");
}

void RigReportingTest::tciRejectsInvalidKeySpeed()
{
    QFETCH(QString, value);
    RigProfile profile;
    TCIRigDrv driver(profile);
    QSignalSpy speed(&driver, &GenericRigDrv::keySpeedChanged);
    driver.onTextMessageReceived("cw_macros_speed:" + value + ";");
    QCOMPARE(speed.count(), 0);
    driver.onTextMessageReceived("cw_macros_speed:25;");
    QCOMPARE(speed.count(), 1);
    QCOMPARE(speed.at(0).at(0).toUInt(), 25U);
}

void RigReportingTest::hamlibDoesNotReportFailedOffsetsAsZero()
{
    RigProfile profile;
    profile.model = RIG_MODEL_DUMMY;
    profile.getRITInfo = true;
    profile.getXITInfo = true;
    HamlibRigDrv driver(profile, profile.model);
    QVERIFY(driver.rig);
    QCOMPARE(rig_open(driver.rig), RIG_OK);
    auto originalCaps = driver.rig->caps;
    struct rig_caps caps = *originalCaps;
    caps.has_get_func |= RIG_FUNC_RIT | RIG_FUNC_XIT;
    caps.get_func = [](RIG *, vfo_t, setting_t, int *enabled) -> int { *enabled = 1; return RIG_OK; };
    caps.get_rit = [](RIG *, vfo_t, shortfreq_t *) { return -RIG_EIO; };
    caps.get_xit = [](RIG *, vfo_t, shortfreq_t *) { return -RIG_EIO; };
    driver.rig->caps = &caps;
    driver.forceSendState = true;
    QSignalSpy rit(&driver, &GenericRigDrv::ritChanged);
    QSignalSpy xit(&driver, &GenericRigDrv::xitChanged);
    driver.checkRITChange();
    driver.checkXITChange();
    const int failedRitReports = rit.count();
    const int failedXitReports = xit.count();
    // A valid first zero following a failed initial read must be emitted.
    caps.get_rit = [](RIG *, vfo_t, shortfreq_t *value) { *value = 0; return 0; };
    caps.get_xit = [](RIG *, vfo_t, shortfreq_t *value) { *value = 0; return 0; };
    driver.forceSendState = false;
    driver.checkRITChange();
    driver.checkXITChange();
    driver.rig->caps = originalCaps;
    QCOMPARE(failedRitReports, 0);
    QCOMPARE(failedXitReports, 0);
    QCOMPARE(rit.count(), 1);
    QCOMPARE(xit.count(), 1);
    QCOMPARE(rit.last().at(0).toDouble(), 0.0);
    QCOMPARE(xit.last().at(0).toDouble(), 0.0);
}

void RigReportingTest::hamlibReportsFirstZeroPower()
{
    RigProfile profile;
    profile.model = RIG_MODEL_DUMMY;
    profile.getPWRInfo = true;
    HamlibRigDrv driver(profile, profile.model);
    QVERIFY(driver.rig);
    QCOMPARE(rig_open(driver.rig), RIG_OK);
    auto originalCaps = driver.rig->caps;
    struct rig_caps caps = *originalCaps;
    caps.has_get_level |= RIG_LEVEL_RFPOWER;
    caps.get_level = [](RIG *, vfo_t, setting_t, value_t *value) { value->f = 0; return 0; };
    caps.power2mW = [](RIG *, unsigned int *value, float, freq_t, rmode_t) { *value = 0; return 0; };
    driver.rig->caps = &caps;
    QSignalSpy power(&driver, &GenericRigDrv::powerChanged);
    driver.checkPWRChange();
    driver.checkPWRChange();
    driver.rig->caps = originalCaps;
    QCOMPARE(power.count(), 1);
    QCOMPARE(power.at(0).at(0).toDouble(), 0.0);
}

void RigReportingTest::hamlibTunesFrequencyAndMode_data()
{
    QTest::addColumn<int>("model");
    QTest::addColumn<bool>("sameFrequency");
    QTest::addColumn<bool>("sameMode");
    QTest::addColumn<int>("failure");
    QTest::addColumn<QStringList>("expectedCommands");
    const QStringList normal = {"frequency", "mode"};
    const QStringList corrected = {"frequency", "mode", "frequency"};
    QTest::newRow("other-rig") << int(RIG_MODEL_DUMMY) << false << false << 0 << normal;
    QTest::newRow("other-rig-stale-mode") << int(RIG_MODEL_DUMMY) << false << true << 0 << normal;
    QTest::newRow("other-rig-same-frequency-mode") << int(RIG_MODEL_DUMMY) << true << true << 0 << QStringList();
    QTest::newRow("other-rig-same-frequency") << int(RIG_MODEL_DUMMY) << true << false << 0 << QStringList({"mode"});
    QTest::newRow("other-rig-frequency-error") << int(RIG_MODEL_DUMMY) << false << false << 1 << QStringList({"frequency"});
    QTest::newRow("unknown-rigctld") << int(RIG_MODEL_NETRIGCTL) << false << false << 0 << normal;
    QTest::newRow("unknown-rigctld-stale-mode") << int(RIG_MODEL_NETRIGCTL) << false << true << 0 << normal;
#ifdef RIG_MODEL_FTDX101MP
    QTest::newRow("untested-ftdx101mp") << int(RIG_MODEL_FTDX101MP) << false << false << 0 << normal;
#endif
#ifdef RIG_MODEL_FTDX101D
    QTest::newRow("ftdx101d") << int(RIG_MODEL_FTDX101D) << false << false << 0 << corrected;
    QTest::newRow("ftdx101d-same-frequency") << int(RIG_MODEL_FTDX101D) << true << false << 0 << corrected;
    QTest::newRow("ftdx101d-same-frequency-mode") << int(RIG_MODEL_FTDX101D) << true << true << 0 << QStringList();
    QTest::newRow("ftdx101d-stale-mode") << int(RIG_MODEL_FTDX101D) << false << true << 0 << corrected;
    QTest::newRow("frequency-error") << int(RIG_MODEL_FTDX101D) << false << false << 1 << QStringList({"frequency"});
    QTest::newRow("mode-error") << int(RIG_MODEL_FTDX101D) << false << false << 2 << normal;
    QTest::newRow("correction-error") << int(RIG_MODEL_FTDX101D) << false << false << 3 << corrected;
#endif
}

void RigReportingTest::hamlibTunesFrequencyAndMode()
{
    QFETCH(int, model);
    QFETCH(bool, sameFrequency);
    QFETCH(bool, sameMode);
    QFETCH(int, failure);
    QFETCH(QStringList, expectedCommands);
    RigProfile profile;
    profile.model = RIG_MODEL_DUMMY;
    profile.getFreqInfo = true;
    profile.getModeInfo = true;
    HamlibRigDrv driver(profile, model);
    QVERIFY(driver.rig);
    QCOMPARE(rig_open(driver.rig), RIG_OK);

    // Simulate the FTDX dial shift below the real Hamlib API, without hardware.
    static QStringList commands;
    static freq_t dialFrequency;
    static rmode_t dialMode;
    static int commandFailure;
    static bool shiftsFrequency;
    commands.clear();
    dialFrequency = sameFrequency ? 14025000 : 7100000;
    dialMode = sameMode ? RIG_MODE_CW : RIG_MODE_USB;
    commandFailure = failure;
    shiftsFrequency = false;
#ifdef RIG_MODEL_FTDX101D
    shiftsFrequency = model == RIG_MODEL_FTDX101D;
#endif
    const freq_t originalFrequency = dialFrequency;
    const auto originalCaps = driver.rig->caps;
    struct rig_caps caps = *originalCaps;
    caps.set_freq = [](RIG *, vfo_t, freq_t frequency) -> int
    {
        commands.append("frequency");
        if ( commandFailure == 1 || (commandFailure == 3 && commands.size() == 3) )
            return -RIG_EIO;
        // The first frequency command can recall USB from the destination band.
        if ( commands.size() == 1 && frequency != dialFrequency )
            dialMode = RIG_MODE_USB;
        dialFrequency = frequency;
        return RIG_OK;
    };
    caps.set_mode = [](RIG *, vfo_t, rmode_t mode, pbwidth_t) -> int
    {
        commands.append("mode");
        if ( commandFailure == 2 )
            return -RIG_EIO;
        dialMode = mode;
        if ( shiftsFrequency )
            dialFrequency += 600;
        return RIG_OK;
    };
    driver.rig->caps = &caps;
    driver.currFreq = originalFrequency;
    driver.currModeId = sameMode ? RIG_MODE_CW : RIG_MODE_USB;
    driver.setFrequencyAndMode(14025000, "CW", QString(), false);
    const QStringList tuneCommands = commands;
    const freq_t tunedFrequency = dialFrequency;
    const rmode_t tunedMode = dialMode;

    // A later mode-only request must never replay the spot frequency.
    commands.clear();
    driver.currModeId = RIG_MODE_CW;
    driver.setMode("CW", QString(), false);
    const QStringList unchangedModeCommands = commands;
    dialFrequency = 14100000;
    commandFailure = 0;
    driver.setMode("SSB", "USB", false);
    driver.rig->caps = originalCaps;
    QCOMPARE(tuneCommands, expectedCommands);
    QCOMPARE(tunedFrequency, failure == 1 ? originalFrequency :
                            failure == 3 ? freq_t(14025600) : freq_t(14025000));
    QCOMPARE(tunedMode, failure == 1 || failure == 2 ? RIG_MODE_USB : RIG_MODE_CW);
    QVERIFY(unchangedModeCommands.isEmpty());
    QCOMPARE(commands, QStringList({"mode"}));
    QCOMPARE(dialFrequency, shiftsFrequency ? freq_t(14100600) : freq_t(14100000));
}

QTEST_GUILESS_MAIN(RigReportingTest)
#include "tst_rigreporting.moc"
