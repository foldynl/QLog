#include <QtGlobal>

#include <QRegularExpression>
#include "HamlibRigDrv.h"
#include "core/debug.h"
#include "rig/macros.h"
#include "data/SerialPort.h"
#include "data/Data.h"
#include "rig/drivers/HamlibCompat.h"

// Hamlib 4.7 moved these public accessors out of rig.h.
#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4, 7, 0)
#include <hamlib/rig_state.h>
#include <hamlib/port.h>
#endif

#ifndef HAMLIB_FILPATHLEN
#define HAMLIB_FILPATHLEN FILPATHLEN
#endif

#ifndef RIG_IS_SOFT_ERRCODE
#define RIG_IS_SOFT_ERRCODE(errcode) (errcode == RIG_EINVAL || errcode == RIG_ENIMPL || errcode == RIG_ERJCTED \
    || errcode == RIG_ETRUNC || errcode == RIG_ENAVAIL || errcode == RIG_ENTARGET \
    || errcode == RIG_EVFO || errcode == RIG_EDOM)

#endif

int HamlibRigDrv::RIGCTLD_MODEL = RIG_MODEL_NETRIGCTL;
int HamlibRigDrv::DUMMY_MODEL = RIG_MODEL_DUMMY;

#define MUTEXLOCKER     qCDebug(runtime) << "Waiting for Drv mutex"; \
                        QMutexLocker locker(&drvLock); \
                        qCDebug(runtime) << "Using Drv"

MODULE_IDENTIFICATION("qlog.rig.driver.hamlibdrv");
QList<QPair<int, QString>> HamlibRigDrv::getModelList()
{
    FCT_IDENTIFICATION;

    QList<QPair<int, QString>> ret;

    rig_load_all_backends();

#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,2,0)
    rig_list_foreach_model(addRig, &ret);
#else
    rig_list_foreach(addRig, &ret);
#endif

    return ret;
}

QList<QPair<QString, QString> > HamlibRigDrv::getPTTTypeList()
{
    FCT_IDENTIFICATION;

    QList<QPair<QString, QString>> ret;

    ret << QPair<QString, QString>(hamlibPTTType2String(RIG_PTT_NONE), tr("None"))
        << QPair<QString, QString>(hamlibPTTType2String(RIG_PTT_RIG), tr("CAT"))
        << QPair<QString, QString>(hamlibPTTType2String(RIG_PTT_SERIAL_DTR), tr("DTR"))
        << QPair<QString, QString>(hamlibPTTType2String(RIG_PTT_SERIAL_RTS), tr("RTS"));

    return ret;
}

#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,2,0)
int HamlibRigDrv::addRig (const rig_model_t rigModel, void *data)
{
    QList<QPair<int, QString>> *list = static_cast<QList<QPair<int, QString>>*>(data);

    QString name = QString("%1 %2 (%3)").arg(QString::fromLatin1(rig_get_caps_cptr(rigModel, RIG_CAPS_MFG_NAME_CPTR)).trimmed(),
                                             QString::fromLatin1(rig_get_caps_cptr(rigModel, RIG_CAPS_MODEL_NAME_CPTR)).trimmed(),
                                             QString::fromLatin1(rig_get_caps_cptr(rigModel, RIG_CAPS_VERSION_CPTR)).trimmed());

    list->append(QPair<int, QString>(rigModel, name));
    return -1;
}
#else
int HamlibRigDrv::addRig(const rig_caps *caps, void* data)
{
    QList<QPair<int, QString>> *list = static_cast<QList<QPair<int, QString>>*>(data);

    QString name = QString("%1 %2 (%3)").arg(caps->mfg_name,
                                             caps->model_name,
                                             caps->version);

    list->append(QPair<int, QString>(caps->rig_model, name));
    return -1;
}
#endif

RigCaps HamlibRigDrv::getCaps(int model)
{
    FCT_IDENTIFICATION;

    const struct rig_caps *caps = rig_get_caps(model);
    RigCaps ret;

    ret.isNetworkOnly = (model == RIG_MODEL_NETRIGCTL);
    ret.needPolling = true;

    if ( caps )
    {
        ret.isNetworkOnly = ( caps->port_type == RIG_PORT_NETWORK
                              || caps->port_type == RIG_PORT_UDP_NETWORK );
        ret.canGetFreq = ( caps->get_freq );
        ret.canGetMode = ( caps->get_mode );
        ret.canGetVFO =  ( caps->get_vfo );
        ret.canGetPWR = (((caps->has_get_level) & (RIG_LEVEL_RFPOWER)) && caps->power2mW );
        ret.canGetRIT = ( caps->get_rit && ((caps->has_get_func) & (RIG_FUNC_RIT)) );
        ret.canGetXIT = ( caps->get_xit && ((caps->has_get_func) & (RIG_FUNC_XIT)) );
        ret.canGetKeySpeed = ( ((caps->has_get_level) & (RIG_LEVEL_KEYSPD)) );

        ret.canGetPTT = ( caps->get_ptt );
        ret.canSendMorse = ( caps->send_morse != nullptr );
        ret.canProcessDXSpot = isSmartSDRSlice(caps);
        ret.isCIVAddrSupported = isCIVAddrRig(caps);
        ret.canGetSplit = ( caps->get_split_vfo && caps->get_split_freq );

        if ( model == RIG_MODEL_NETRIGCTL )
        {
#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,2,0) \
    && HAMLIB_VERSION < HAMLIB_VERSION_CHECK(4,4,0)
            // Hamlib issue #855 can overflow NETRIGCTL's power2mW command
            // buffer in 4.2.x and 4.3.x; the fix was first released in 4.4.
            ret.canGetPWR = false;
#else
            // this feature is known after connection to RIG what is too late for QLog, Let's try to enable it.
            ret.canGetPWR = true;
            ret.canGetRIT = true;
            ret.canGetXIT = true;
            ret.canGetKeySpeed = true;
#endif
        }

        // Hamlib uses the backend's maximum supported rate as its default.
        ret.serialBaudRate = caps->serial_rate_max;
        ret.serialDataBits = caps->serial_data_bits;
        ret.serialStopBits = caps->serial_stop_bits;

        ret.serialFlowControl = hamlibFlowControl2String(caps->serial_handshake);
        ret.serialParity = hamlibParity2String(caps->serial_parity);

        ret.defaultPTTType = hamlibPTTType2String(caps->ptt_type);
    }
    return ret;
}

HamlibRigDrv::HamlibRigDrv(const RigProfile &profile,
                           qint32 controlledRigModel,
                           QObject *parent)
    : GenericRigDrv(profile, parent),
      controlledRigModel(controlledRigModel),
      rig(nullptr),
      SmartSDRSpotCounter(0),
      forceSendState(false),
      currPTT(false),
      currFreq(Hz(0)),
      freqRequested(Hz(0)),
      currPBWidth(Hz(0)),
      currModeId(RIG_MODE_NONE),
      currVFO(RIG_VFO_NONE),
      currPWR(0),
      currRIT(0.0),
      currXIT(0.0),
      powerKnown(false),
      ritKnown(false),
      xitKnown(false),
      keySpeed(0),
      morseOverCatSupported(false),
      currSplitEnabled(false),
      futureSplit(false),
      currTxFreq(Hz(0))
{
    FCT_IDENTIFICATION;

    rig_load_all_backends();
    rig = rig_init(rigProfile.model);

    if ( !rig )
    {
        // initialization failed
        qCDebug(runtime) << "Cannot allocate Rig structure";
        lastErrorText = tr("Initialization Error");
    }

    rig_set_debug(RIG_DEBUG_BUG);

    errorTimer.setSingleShot(true);
    connect(&errorTimer, &QTimer::timeout,
            this, &HamlibRigDrv::checkErrorCounter);
}

HamlibRigDrv::~HamlibRigDrv()
{
    FCT_IDENTIFICATION;

    if ( !drvLock.tryLock(200) )
    {
        qCDebug(runtime) << "Waited too long";
        // better to make a memory leak
        return;
    }

    if ( rig )
    {
        rig_close(rig);
        rig_cleanup(rig);
        rig = nullptr;
    }
    drvLock.unlock();
}

bool HamlibRigDrv::open()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( !rig )
    {
        // initialization failed
        lastErrorText = tr("Initialization Error");
        qCDebug(runtime) << "Rig is not initialized";
        return false;
    }

    RigProfile::rigPortType portType = rigProfile.getPortType();

    if ( portType == RigProfile::NETWORK_ATTACHED )
    {
        //handling Network Radio
        const QString portString = rigProfile.hostname + ":" + QString::number(rigProfile.netport);
        strncpy(QLOG_HAMLIB_RIGPORT(rig)->pathname, portString.toLocal8Bit().constData(), HAMLIB_FILPATHLEN - 1);
    }
    else if ( portType == RigProfile::SERIAL_ATTACHED )
    {
        //handling Serial Port Radio
        strncpy(QLOG_HAMLIB_RIGPORT(rig)->pathname, rigProfile.portPath.toLocal8Bit().constData(), HAMLIB_FILPATHLEN - 1);
        QLOG_HAMLIB_RIGPORT(rig)->parm.serial.rate = rigProfile.baudrate;
        QLOG_HAMLIB_RIGPORT(rig)->parm.serial.data_bits = rigProfile.databits;
        QLOG_HAMLIB_RIGPORT(rig)->parm.serial.stop_bits = rigProfile.stopbits;
        QLOG_HAMLIB_RIGPORT(rig)->parm.serial.handshake = stringToHamlibFlowControl(rigProfile.flowcontrol);
        QLOG_HAMLIB_RIGPORT(rig)->parm.serial.parity = stringToHamlibParity(rigProfile.parity);
        QLOG_HAMLIB_RIGPORT(rig)->parm.serial.dtr_state = stringToHamlibSerialSignal(rigProfile.dtr);
        QLOG_HAMLIB_RIGPORT(rig)->parm.serial.rts_state = stringToHamlibSerialSignal(rigProfile.rts);

        qCDebug(runtime) << "Using PTT Type" << rigProfile.pttType.toLocal8Bit().constData()
                         << "PTT Path" << rigProfile.pttPortPath;

        if ( !rigProfile.pttPortPath.isEmpty() )
        {
            strncpy(QLOG_HAMLIB_PTTPORT(rig)->pathname, rigProfile.pttPortPath.toLocal8Bit().constData(), HAMLIB_FILPATHLEN - 1);
        }

        if ( rig_set_conf(rig, rig_token_lookup(rig, "ptt_type"), rigProfile.pttType.toLocal8Bit().constData()) != RIG_OK )
        {
            lastErrorText = tr("Cannot set PTT Type");
            qCDebug(runtime) << "Rig Open Error" << lastErrorText;
            return false;
        }

        if ( rig_set_conf(rig, rig_token_lookup(rig, "ptt_share"), "1") != RIG_OK )
        {
            lastErrorText = tr("Cannot set PTT Share");
            qCDebug(runtime) << "Rig Open Error" << lastErrorText;
            return false;
        }

        if ( rigProfile.civAddr >= 0 )
        {
            const QString civAddrString = QString::number(rigProfile.civAddr);
            const QString civAddrHexString = QString::number(rigProfile.civAddr, 16);

            qCDebug(runtime) << "Setting CIV Addr to" << civAddrString << "0x" + civAddrHexString;
            if ( rig_set_conf(rig, rig_token_lookup(rig, "civaddr"), civAddrString.toUtf8().constData()) != RIG_OK )
            {
                lastErrorText = tr("Cannot set CIV Addr") + " 0x" + civAddrHexString;
                qCDebug(runtime) << "Rig Open Error" << lastErrorText;
                return false;
            }
        }
    }
    else
    {
        lastErrorText = tr("Unsupported Rig Driver");
        qCDebug(runtime) << "Rig Open Error" << lastErrorText;
        return false;
    }

    if ( rig_set_conf(rig, rig_token_lookup(rig, "auto_power_on"), "1") != RIG_OK )
    {
        lastErrorText = tr("Cannot set auto_power_on");
        qCDebug(runtime) << "Rig Open Error" << lastErrorText;
        // return false; ignore the error - no critical
    }

#ifdef RIG_MODEL_FT950
    // Tentative workaround for #1017: FT-950 was reported to jump to VFO-B and
    // back on band changes. This is untested on a real FT-950, but Hamlib
    // sources suggest that disabling Yaesu band-select restore should avoid
    // extra VFO queries after set_freq().
    if ( rigProfile.model == RIG_MODEL_FT950 )
    {
        const auto token = rig_token_lookup(rig, "disable_yaesu_bandselect");

        if ( token != RIG_CONF_END && rig_set_conf(rig, token, "1") != RIG_OK )
        {
            qCDebug(runtime) << "Cannot set disable_yaesu_bandselect to 1";
        }
    }
#endif

#if 0
    if ( rig_set_conf(rig, rig_token_lookup(rig, "no_xchg"), "1") != RIG_OK )
    {
        lastErrorText = tr("Cannot set no_xchg to 1");
        qCDebug(runtime) << "Rig Open Error" << lastErrorText;
        // return false; ignore the error - no critical
    }
#endif
    int status = rig_open(rig);

    if ( !isRigRespOK(status, tr("Rig Open Error"), false) )
        return false;

    qCDebug(runtime) << "Rig Open - OK";

    opened = true;
    currRIT = MHz2Hz(rigProfile.ritOffset);
    currXIT = MHz2Hz(rigProfile.xitOffset);
    morseOverCatSupported = ( rig->caps->send_morse != nullptr );

    rmode_t localRigModes = RIG_MODE_NONE;
    localRigModes = static_cast<rmode_t>(QLOG_HAMLIB_STATE(rig)->mode_list); // static_cast is due to the old Hamlib versions
                                                                // where mode_list is defined as INT
    /* hamlib 3.x and 4.x are very different - workaround */
    for ( unsigned char i = 0; i < (sizeof(rmode_t)*8)-1; i++ )
    {
        /* hamlib 3.x and 4.x are very different - workaround */
        const char *ms = rig_strrmode(static_cast<rmode_t>(localRigModes & rig_idx2setting(i)));

        if (!ms || !ms[0]) continue;

        qCDebug(runtime) << "Supported Mode :" << ms;
        modeList.append(QString(ms));
    }

    connect(&timer, &QTimer::timeout, this, &HamlibRigDrv::checkRigStateChange);
    timer.start(rigProfile.pollInterval);
    emit rigIsReady();
    return true;
}

bool HamlibRigDrv::isMorseOverCatSupported()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    return morseOverCatSupported;
}

QStringList HamlibRigDrv::getAvailableModes()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    return modeList;
}

vfo_t HamlibRigDrv::getTxVfo() const
{
    FCT_IDENTIFICATION;

    // TX VFO is always B/SUB — setSplit() forces RX to A/MAIN before
    // enabling split, so we always know where TX lives.
    vfo_t txVfo = (QLOG_HAMLIB_STATE(rig)->vfo_list & RIG_VFO_B) ? RIG_VFO_B : RIG_VFO_SUB;

    qCDebug(runtime) << "txVfo:" << hamlibVFO2String(txVfo);

    return txVfo;
}

void HamlibRigDrv::setFrequency(double newFreq)
{
    FCT_IDENTIFICATION;

    setFrequency(VFO1, newFreq);
}

void HamlibRigDrv::setFrequency(VFOID vfoid, double newFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << vfoid << newFreq;

    if ( !rigProfile.getFreqInfo )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( vfoid == VFO1 && newFreq == currFreq )
        return;

    if ( vfoid == VFO2 && newFreq == currTxFreq )
        return;

    if ( vfoid == VFO2 )
    {
        int status = rig_set_freq(rig, RIG_VFO_TX, newFreq);
        isRigRespOK(status, tr("Set TX Frequency Error"), false);
    }
    else
    {
        int status = rig_set_freq(rig, RIG_VFO_CURR, newFreq);

        if ( isRigRespOK(status, tr("Set Frequency Error"), false) )
            freqRequested = newFreq;
    }

    commandSleep();
}

void HamlibRigDrv::setSplit(bool enabled)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << enabled;

    if ( !rigProfile.getSplitInfo )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    vfo_t rxVfo = QLOG_HAMLIB_STATE(rig)->current_vfo;

    if ( enabled )
    {
        // Force RX to A/MAIN before enabling split — this guarantees
        // a known VFO state regardless of rig's get_vfo support.
        // Same strategy as WSJT-X (HamlibTransceiver::do_start).
        rxVfo = (QLOG_HAMLIB_STATE(rig)->vfo_list & RIG_VFO_A) ? RIG_VFO_A
                                                               : RIG_VFO_MAIN;
        int rcVfo = rig_set_vfo(rig, rxVfo);
        qCDebug(runtime) << "Forced RX VFO to" << hamlibVFO2String(rxVfo)
                         << "result:" << rcVfo;
        commandSleep();
    }
    else if ( rxVfo == RIG_VFO_NONE )
        rxVfo = RIG_VFO_CURR;

    vfo_t txVfo = enabled ? getTxVfo() : rxVfo;
    split_t splitVal = enabled ? RIG_SPLIT_ON : RIG_SPLIT_OFF;
    int status = rig_set_split_vfo(rig, rxVfo, splitVal, txVfo);
    isRigRespOK(status, tr("Set Split Error"), false);
    futureSplit = (status == RIG_OK && enabled);

    commandSleep();
}

void HamlibRigDrv::setRawMode(const QString &rawMode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << rawMode;

    if ( !rigProfile.getModeInfo )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    __setMode(rig_parse_mode(rawMode.toLatin1()));
}

void HamlibRigDrv::setMode(const QString &mode, const QString &subMode, bool digiVariant)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << mode << subMode << digiVariant;
    setRawMode(getRawMode(mode, subMode, digiVariant));
}

QString HamlibRigDrv::getRawMode(const QString &mode, const QString &subMode, bool digiVariant) const
{
    FCT_IDENTIFICATION;

    QString innerSubmode(subMode);

    if ( digiVariant
        && (innerSubmode == "USB" || innerSubmode == "LSB")
        && modeList.contains("PKT" + subMode) )
        innerSubmode.prepend("PKT");

    return innerSubmode.isEmpty() ? mode : innerSubmode;
}

void HamlibRigDrv::setFrequencyAndMode(double frequency, const QString &mode,
                                      const QString &subMode, bool digiVariant)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << frequency << mode << subMode << digiVariant;

    if ( !rigProfile.getFreqInfo || !rigProfile.getModeInfo )
    {
        GenericRigDrv::setFrequencyAndMode(frequency, mode, subMode, digiVariant);
        return;
    }

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    const rmode_t modeId = rig_parse_mode(getRawMode(mode, subMode, digiVariant).toLatin1());
    const bool frequencyChanged = frequency != currFreq;
    // An identical spot needs no commands, including on rigs requiring correction.
    if ( !frequencyChanged && (modeId == RIG_MODE_NONE || modeId == currModeId) )
        return;

#ifdef RIG_MODEL_FTDX101D
    const bool correctFrequency = controlledRigModel == RIG_MODEL_FTDX101D;
#else
    const bool correctFrequency = false;
#endif

    // Keep the complete F-M-F sequence for FTDX-101D whenever tuning is needed.
    if ( frequencyChanged || correctFrequency )
    {
        const int status = rig_set_freq(rig, RIG_VFO_CURR, frequency);
        commandSleep();
        if ( !isRigRespOK(status, tr("Set Frequency Error"), false) )
            return;
    }

    if ( modeId == RIG_MODE_NONE )
        return;

    // Setting frequency can recall another mode, making currModeId stale.
    // Without a frequency command, keep the usual mode deduplication (#453).
    int status = rig_set_mode(rig, RIG_VFO_CURR, modeId, RIG_PASSBAND_NOCHANGE);
    commandSleep();
    if ( !isRigRespOK(status, tr("Set Mode Error"), false) )
        return;

    if ( correctFrequency )
    {
        // FTDX-101D with CW FREQ DISPLAY=PITCH OFFSET moves the dial on SSB/CW
        // changes (#453). Limit this workaround to the tested model and this
        // tuning request: a later mode-only change must not replay an old frequency.
        // Immediate readback can return Hamlib's cached frequency and hide the shift.
        status = rig_set_freq(rig, RIG_VFO_CURR, frequency);
        isRigRespOK(status, tr("Set Frequency Error"), false);
        commandSleep();
    }
}

void HamlibRigDrv::__setMode(rmode_t newModeID)
{
    FCT_IDENTIFICATION;

    if ( newModeID != RIG_MODE_NONE
         && newModeID != currModeId )
    {
        int status = rig_set_mode(rig, RIG_VFO_CURR, newModeID, RIG_PASSBAND_NOCHANGE);
        const bool modeSet = isRigRespOK(status, tr("Set Mode Error"), false);
        commandSleep();

        // Some rigs move the dial together with the mode, e.g. the Yaesu FTDX
        // series by the CW pitch when switching between SSB and CW (issue #453).
        // When QLog itself put the rig on a frequency and the operator has not
        // tuned away since, that frequency is sent once more, so that the rig
        // ends up exactly there. Reading the dial back instead would not help:
        // Hamlib answers from its cache for a while after a set command, on
        // the client and in rigctld.
        if ( modeSet && freqRequested != Hz(0) )
        {
            status = rig_set_freq(rig, RIG_VFO_CURR, freqRequested);
            isRigRespOK(status, tr("Set Frequency Error"), false);
            commandSleep();
        }
    }

#if 0 // SPLIT MODE
    // sync Split VFO mode

    // The information about the split change may not
    // have arrived yet, but the VFO can now be set.
    // That's why futureSplit was used
    if ( futureSplit )
    {
        // There muse be VFO_B otherwise it does not work on 4.5.x. RIG_VFO_TX does not work too.
        // But no problem because primary is switched to VFOA
        int status = rig_set_split_mode(rig, RIG_VFO_B, newModeID, RIG_PASSBAND_NOCHANGE);
        isRigRespOK(status, tr("Set Split Mode Error"), false);
        commandSleep();
    }
#endif
}

void HamlibRigDrv::setPTT(bool newPTTState)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << newPTTState;

    if ( !rigProfile.getPTTInfo || QLOG_HAMLIB_PTTPORT(rig)->type.ptt == RIG_PTT_NONE )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    int status = rig_set_ptt(rig, RIG_VFO_CURR, (newPTTState ? RIG_PTT_ON : RIG_PTT_OFF));
    isRigRespOK(status, tr("Set PTT Error"), false);

    // wait a moment because Rigs are slow and they are not possible to set and get
    // mode so quickly
    commandSleep();
}

void HamlibRigDrv::setKeySpeed(qint16 wpm)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << wpm;

    if ( !rigProfile.getKeySpeed )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    __setKeySpeed(wpm);
}

void HamlibRigDrv::syncKeySpeed(qint16 wpm)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << wpm;

    if ( !rigProfile.keySpeedSync )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    __setKeySpeed(wpm);
}

void HamlibRigDrv::sendMorse(const QString &text)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << text;

    QString chpString(text);
    chpString.remove("\n");

    if ( chpString.isEmpty() )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    int status = rig_send_morse(rig, RIG_VFO_CURR, chpString.toLocal8Bit().constData());
    isRigRespOK(status, tr("Cannot sent Morse"), false);

    commandSleep();
}

void HamlibRigDrv::stopMorse()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,0,0)
    int status = rig_stop_morse(rig, RIG_VFO_CURR);
    isRigRespOK(status, tr("Cannot stop Morse"), false);
#endif
    commandSleep();
}

void HamlibRigDrv::sendState()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    forceSendState = true;
}

void HamlibRigDrv::stopTimers()
{
    FCT_IDENTIFICATION;

    timer.stop();
    errorTimer.stop();
}

void HamlibRigDrv::sendDXSpot(const DxSpot &spot)
{
    FCT_IDENTIFICATION;

    if ( currFreq == 0 ) return; // empty DXSpot;

    if ( !rig || !opened )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( isSmartSDRSlice(rig->caps) )
    {
#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,5,0)
        const QString freqStr = QString::number(spot.freq, 'f', 3);
        const QString call = spot.callsign.trimmed().toUpper();
        const QColor spotColor = Data::statusToColor(spot.status, spot.dupeCount, QColor(187,194,195));

        const QString command = QString("C%1|spot add rx_freq=%2 callsign=%3 color=%4 source=QLog timestamp=%5 lifetime_seconds=300 priority=4\n")
                              .arg(++SmartSDRSpotCounter)
                              .arg(freqStr)
                              .arg(call)
                              .arg(spotColor.name(QColor::HexArgb).toUpper())
                              .arg(spot.dateTime.toSecsSinceEpoch());


        qCDebug(runtime) << "Sending DX Spot command:" << command;

        QByteArray cmdBytes = command.toUtf8();
        unsigned char terminator = '\n';
        const unsigned char* dataPtr = reinterpret_cast<const unsigned char*>(cmdBytes.constData());

        int status = rig_send_raw(
            rig,
            dataPtr,
            cmdBytes.length(),
            nullptr,
            0,
            &terminator
            );

        if (status != RIG_OK)
        {
            qCDebug(runtime) << "rig_send_raw failed:" << status;
            qCDebug(runtime) << hamlibErrorString(status);
        }
#else
        qCWarning(runtime) << "Hamlib version does not support rig_send_raw. DX Spot not sent.";
#endif
    }
}


void HamlibRigDrv::checkChanges()
{
    FCT_IDENTIFICATION;

    checkVFOChange();

    if ( !checkFreqChange() )
        return;

    checkPTTChange();

    if ( !checkModeChange() )
        return;

    checkSplitChange();
    checkPWRChange();
    checkRITChange();
    checkXITChange();
    checkKeySpeedChange();
}

void HamlibRigDrv::checkRigStateChange()
{
    FCT_IDENTIFICATION;

    if ( !drvLock.tryLock(200) )
    {
        qCDebug(runtime) << "Waited too long";
        return;
    }

    qCDebug(runtime) << "Getting Rig state";

    checkChanges();

    forceSendState = false;

    // restart timer
    timer.start(rigProfile.pollInterval);
    drvLock.unlock();
}

void HamlibRigDrv::checkErrorCounter()
{
    FCT_IDENTIFICATION;

    if ( postponedErrors.isEmpty() )
        return;

    qCDebug(runtime) << postponedErrors;

    // emit only one error
    auto it = postponedErrors.constBegin();
    emit errorOccurred(it.key(), it.value());
    postponedErrors.clear();
}

void HamlibRigDrv::checkPTTChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigProfile.getPTTInfo
         && rig->caps->get_ptt
         && ( rig->caps->ptt_type == RIG_PTT_RIG
              || rig->caps->ptt_type == RIG_PTT_RIG_MICDATA)
       )
    {
        ptt_t pttHamlib;
        int status = rig_get_ptt(rig, RIG_VFO_CURR, &pttHamlib);

        if ( isRigRespOK(status, tr("Get PTT Error"), false) )
        {
            bool ptt = ( pttHamlib == RIG_PTT_OFF ) ? false : true;

            qCDebug(runtime) << "Rig PTT:"<< ptt;
            qCDebug(runtime) << "Object PTT:"<< currPTT;

            if ( ptt != currPTT || forceSendState )
            {
                currPTT = ptt;
                qCDebug(runtime) << "emitting PTT changed" << currPTT;
                emit pttChanged(currPTT);
            }
        }
    }
    else
        qCDebug(runtime) << "Get PTT is disabled";
}

bool HamlibRigDrv::checkFreqChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return false;
    }

    if ( rigProfile.getFreqInfo
         && rig->caps->get_freq )
    {
        freq_t vfo_freq;
        int status = rig_get_freq(rig, RIG_VFO_CURR, &vfo_freq);

        if ( isRigRespOK(status, tr("Get Frequency Error")) )
        {
            qCDebug(runtime) << "Rig Freq: "<< QSTRING_FREQ(Hz2MHz(vfo_freq));
            qCDebug(runtime) << "Object Freq: "<< QSTRING_FREQ(Hz2MHz(currFreq));

            // the operator tuned the rig away from the frequency QLog asked for
            if ( vfo_freq != freqRequested )
                freqRequested = Hz(0);

            if ( vfo_freq != currFreq || forceSendState )
            {
                currFreq = vfo_freq;
                qCDebug(runtime) << "emitting FREQ changed";
                emit frequencyChanged(Hz2MHz(currFreq),
                                      Hz2MHz(getRITFreq()),
                                      Hz2MHz(getXITFreq()));
            }
        }
        else
            return false;
    }
    else
        qCDebug(runtime) << "Get Freq is disabled";

    return true;
}

bool HamlibRigDrv::checkModeChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return false;
    }

    if ( rigProfile.getModeInfo
         && rig->caps->get_mode )
    {
        pbwidth_t pbwidth;
        rmode_t curr_modeId;
        /*
         * #999
         * This is a workaround for Yaesu FTDx10 to work properly.
         */
        vfo_t modeVFO = ( controlledRigModel == RIG_MODEL_FTDX10 ) ? RIG_VFO_NONE : RIG_VFO_CURR;

        int status = rig_get_mode(rig, modeVFO, &curr_modeId, &pbwidth);

        if ( isRigRespOK(status, tr("Get Mode Error")) )
        {
            qCDebug(runtime) << "Rig Mode: "<< curr_modeId << "Rig Filter: "<< pbwidth;
            qCDebug(runtime) << "Object Mode: "<< currModeId << "Object Filter:" << currPBWidth;

            if ( curr_modeId != currModeId
                 || ( pbwidth != RIG_PASSBAND_NOCHANGE && pbwidth != currPBWidth )
                 || forceSendState )
            {
                // mode change
                currModeId = curr_modeId;
                currPBWidth = pbwidth;

                QString submode;
                const QString mode = getModeNormalizedText(currModeId, submode);
                const QString &rawModeText = hamlibMode2String(currModeId);

                qCDebug(runtime) << "emitting MODE changed" << rawModeText << mode << submode << currPBWidth;
                emit modeChanged(rawModeText,
                                 mode, submode,
                                 currPBWidth);
            }
        }
        else
            return false;
    }
    else
        qCDebug(runtime) << "Get Mode is disabled";

    return true;
}

void HamlibRigDrv::checkVFOChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigProfile.getVFOInfo
         && rig->caps->get_vfo )
    {
        vfo_t curr_vfo;

        int status = rig_get_vfo(rig, &curr_vfo);

        if ( isRigRespOK(status, tr("Get VFO Error"), false) )
        {
            qCDebug(runtime) << "Rig VFO: "<< curr_vfo;
            qCDebug(runtime) << "Object VFO: "<< currVFO;

            if ( curr_vfo != currVFO || forceSendState )
            {
                currVFO = curr_vfo;
                const QString rawVFOText = hamlibVFO2String(currVFO);

                qCDebug(runtime) << "emitting VFO changed" << rawVFOText;
                emit vfoChanged(rawVFOText);
            }
        }
    }
    else
        qCDebug(runtime) << "Get VFO is disabled";
}

void HamlibRigDrv::checkPWRChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigProfile.getPWRInfo
         && rig_has_get_level(rig, RIG_LEVEL_RFPOWER)
         && rig->caps->power2mW )
    {
        value_t rigPowerLevel;
        unsigned int rigPower;

        int status = rig_get_level(rig, RIG_VFO_CURR, RIG_LEVEL_RFPOWER, &rigPowerLevel);

        if ( isRigRespOK(status, tr("Get PWR Error"), false) )
        {
            status = rig_power2mW(rig, &rigPower, rigPowerLevel.f, currFreq, currModeId);

            if (  isRigRespOK(status, tr("Get PWR (power2mw) Error"), false) )
            {
                qCDebug(runtime) << "Rig PWR: "<< rigPower;
                qCDebug(runtime) << "Object PWR: "<< currPWR;

                if ( !powerKnown || rigPower != currPWR || forceSendState )
                {
                    powerKnown = true;
                    currPWR = rigPower;

                    qCDebug(runtime) << "emitting PWR changed " << mW2W(currPWR);
                    emit powerChanged(mW2W(currPWR));
                }
            }
        }   
    }
    else
        qCDebug(runtime) << "Get PWR is disabled";
}

void HamlibRigDrv::checkRITChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigProfile.getRITInfo
         && rig->caps->get_rit
         && rig_has_get_func(rig, RIG_FUNC_RIT) )
    {
        int ritStatus;
        shortfreq_t rit = s_Hz(0);

        int status = rig_get_func(rig, RIG_VFO_CURR, RIG_FUNC_RIT, &ritStatus);

        if (  isRigRespOK(status, tr("Get RIT Function Error"), false) )
        {
            if ( ritStatus )
            {
                /* RIT is on */
                status = rig_get_rit(rig, RIG_VFO_CURR, &rit);
                if ( !isRigRespOK(status, tr("Get RIT Error"), false) )
                    return;
            }
            else
            {
                /* RIT is off */
                rit = s_Hz(0);
            }

            qCDebug(runtime) << "Rig RIT:"<< rit << "Rig RIT Status:" << ritStatus;
            qCDebug(runtime) << "Object RIT: "<< currRIT;

            if ( !ritKnown || static_cast<double>(rit) != currRIT || forceSendState )
            {
                ritKnown = true;
                currRIT = static_cast<double>(rit);

                qCDebug(runtime) << "emitting RIT changed" << QSTRING_FREQ(Hz2MHz(currRIT));
                qCDebug(runtime) << "emitting FREQ changed " << QSTRING_FREQ(Hz2MHz(currFreq))
                                                             << QSTRING_FREQ(Hz2MHz(getRITFreq()))
                                                             << QSTRING_FREQ(Hz2MHz(getXITFreq()));

                emit ritChanged(Hz2MHz(currRIT));
                emit frequencyChanged(Hz2MHz(currFreq),
                                      Hz2MHz(getRITFreq()),
                                      Hz2MHz(getXITFreq()));
            }
        }
    }
    else
        qCDebug(runtime) << "Get RIT is disabled";
}

void HamlibRigDrv::checkXITChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigProfile.getXITInfo
         && rig->caps->get_xit
         && rig_has_get_func(rig, RIG_FUNC_XIT) )
    {
        int xitStatus;
        shortfreq_t xit = s_Hz(0);

        int status = rig_get_func(rig, RIG_VFO_CURR, RIG_FUNC_XIT, &xitStatus);

        if ( isRigRespOK(status, tr("Get XIT Function Error"), false) )
        {
            if ( xitStatus )
            {
                /* XIT is on */
                status = rig_get_xit(rig, RIG_VFO_CURR, &xit);
                if ( !isRigRespOK(status, tr("Get XIT Error"), false) )
                    return;
            }
            else
            {
                /* XIT is off */
                xit = s_Hz(0);
            }

            qCDebug(runtime) << "RIG XIT: "<< xit << "Rig XIT Status:" << xitStatus;;
            qCDebug(runtime) << "Object XIT: "<< currXIT;

            if ( !xitKnown || static_cast<double>(xit) != currXIT || forceSendState )
            {
                xitKnown = true;
                currXIT = static_cast<double>(xit);

                qCDebug(runtime) << "emitting XIT changed" << QSTRING_FREQ(Hz2MHz(currXIT));
                qCDebug(runtime) << "emitting FREQ changed " << QSTRING_FREQ(Hz2MHz(currFreq))
                                                             << QSTRING_FREQ(Hz2MHz(getRITFreq()))
                                                             << QSTRING_FREQ(Hz2MHz(getXITFreq()));

                emit xitChanged(Hz2MHz(currXIT));
                emit frequencyChanged(Hz2MHz(currFreq),
                                      Hz2MHz(getRITFreq()),
                                      Hz2MHz(getXITFreq()));
            }
        }
    }
    else
        qCDebug(runtime) << "Get XIT is disabled";
}

void HamlibRigDrv::checkSplitChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( !rigProfile.getSplitInfo )
    {
        qCDebug(runtime) << "Get SPLIT is disabled";
        return;
    }

    split_t splitStatus = RIG_SPLIT_OFF;
    vfo_t splitVfo = RIG_VFO_NONE;

    int status = rig_get_split_vfo(rig, RIG_VFO_CURR, &splitStatus, &splitVfo);

    if ( !isRigRespOK(status, tr("Get Split Error"), false) )
    {
        qCDebug(runtime) << "Get Split is not supported or failed";
        return;
    }

    bool newSplitEnabled = (splitStatus == RIG_SPLIT_ON);

    qCDebug(runtime) << "Rig Split:" << newSplitEnabled << "Split VFO:" << splitVfo;
    qCDebug(runtime) << "Object Split:" << currSplitEnabled;

    if ( newSplitEnabled != currSplitEnabled || forceSendState )
    {
        currSplitEnabled = newSplitEnabled;
        futureSplit = newSplitEnabled;

        qCDebug(runtime) << "emitting SPLIT changed" << currSplitEnabled;
        emit splitChanged(currSplitEnabled);
    }

    if ( currSplitEnabled )
    {
        // Use rig_get_split_freq instead of rig_get_freq(RIG_VFO_TX).
        // On rigs without get_vfo (e.g. Icom), rig_get_split_vfo returns
        // a hardcoded splitVfo, so rig_get_freq(RIG_VFO_TX)
        // reads the wrong VFO
        // rig_get_split_freq uses the backend's CI-V "unselected VFO" read,
        // which correctly returns the other VFO's frequency.
        freq_t txFreq;
        status = rig_get_split_freq(rig, RIG_VFO_CURR, &txFreq);

        if ( isRigRespOK(status, tr("Get TX Frequency Error"), false) )
        {
            qCDebug(runtime) << "Rig TX Freq:" << QSTRING_FREQ(Hz2MHz(txFreq));
            qCDebug(runtime) << "Object TX Freq:" << QSTRING_FREQ(Hz2MHz(currTxFreq));

            if ( txFreq != currTxFreq || forceSendState )
            {
                currTxFreq = txFreq;
                qCDebug(runtime) << "emitting TX FREQ changed";
                emit txFrequencyChanged(Hz2MHz(currTxFreq));
            }
        }
    }
    else if ( currTxFreq != Hz(0) )
    {
        // Split was turned off - reset TX freq
        currTxFreq = Hz(0);
    }
}

void HamlibRigDrv::checkKeySpeedChange()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigProfile.getKeySpeed
         && rig_has_get_level(rig, RIG_LEVEL_KEYSPD) )
    {
        value_t rigKeySpeed;

        int status = rig_get_level(rig, RIG_VFO_CURR, RIG_LEVEL_KEYSPD, &rigKeySpeed);

        if ( isRigRespOK(status, tr("Get KeySpeed Error"), false) )
        {
            qCDebug(runtime) << "RIG Key Speed: "<< rigKeySpeed.i;
            qCDebug(runtime) << "Object Key Speed: "<< keySpeed;

            if ( static_cast<unsigned int>(rigKeySpeed.i) != keySpeed || forceSendState )
            {
                keySpeed = static_cast<unsigned int>(rigKeySpeed.i);
                emit keySpeedChanged(keySpeed);
            }
        }
    }
    else
        qCDebug(runtime) << "Get KeySpeed is disabled";
}

double HamlibRigDrv::getRITFreq()
{
    FCT_IDENTIFICATION;

    return currFreq + currRIT;
}

void HamlibRigDrv::setRITFreq(double rit)
{
    currRIT = rit;
}

double HamlibRigDrv::getXITFreq()
{
    return currFreq + currXIT;
}

void HamlibRigDrv::setXITFreq(double xit)
{
    currXIT = xit;
}

void HamlibRigDrv::__setKeySpeed(qint16 wpm)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << wpm;

    if ( wpm < 0 )
    {
        return;
    }

    value_t hamlibWPM;
    hamlibWPM.i = wpm;
    int status = rig_set_level(rig, RIG_VFO_CURR, RIG_LEVEL_KEYSPD, hamlibWPM);
    isRigRespOK(status, tr("Set KeySpeed Error"), false);

    commandSleep();
}

void HamlibRigDrv::commandSleep()
{
    FCT_IDENTIFICATION;

    QThread::msleep(200);
}

bool HamlibRigDrv::isRigRespOK(int errorStatus,
                               const QString &errorName,
                               bool emitError)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << errorStatus << errorName << emitError;

    if ( errorStatus == RIG_OK )
    {
        if ( emitError )
        {
            postponedErrors.remove(errorName);

            if ( postponedErrors.isEmpty() )
                errorTimer.stop();
        }
        return true;
    }

    lastErrorText = hamlibErrorString(errorStatus);

    if ( emitError )
    {
        qCDebug(runtime) << "Emit Error detected";

        // Before Hamlib 4.7 the macro expected a positive error code;
        // since Hamlib 4.7 it expects the negative API return value.
        const bool isSoftError = RIG_IS_SOFT_ERRCODE(errorStatus)
                                 || RIG_IS_SOFT_ERRCODE(-errorStatus);

        if ( !isSoftError )
        {
            // hard error, emit error now
            qCDebug(runtime) << "Hard Error";
            emit errorOccurred(errorName, lastErrorText);
        }
        else
        {
            // soft error
            postponedErrors[errorName] = lastErrorText;

            if ( !errorTimer.isActive() )
            {
                qCDebug(runtime) << "Starting Error Timer";
                errorTimer.start(15 * 1000); //15s
            }
        }
    }
    return false;
}

bool HamlibRigDrv::isSmartSDRSlice(const rig_caps *caps)
{
#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,6,0) // Hamlib 4.6 implements SmartSDR Slices.
    return QString::fromLatin1(caps->model_name).contains("SmartSDR Slice", Qt::CaseInsensitive);
#else
    Q_UNUSED(caps)
    return false;
#endif
}

bool HamlibRigDrv::isCIVAddrRig(const rig_caps *caps)
{
    FCT_IDENTIFICATION;

    const QString &modelName = QString::fromLatin1(caps->mfg_name);
    return modelName.contains("Icom", Qt::CaseInsensitive)
            || modelName.contains("Ten-Tec", Qt::CaseInsensitive); /* rigctl: some Ten-Tec rigs
                                                                       so QLog will enable it for all Ten-Tec */
}

const QString HamlibRigDrv::getModeNormalizedText(const rmode_t mode,
                                                  QString &submode) const
{
    submode = QString();

    switch ( mode )
    {
    case RIG_MODE_AM: return "AM";
    case RIG_MODE_CW: return "CW";
    case RIG_MODE_USB: {submode = "USB"; return "SSB";}
    case RIG_MODE_LSB: {submode = "LSB"; return "SSB";}
    case RIG_MODE_RTTY: return "RTTY";
    case RIG_MODE_FM: return "FM";
    case RIG_MODE_WFM: return "FM";
    case RIG_MODE_CWR: return "CW";
    case RIG_MODE_RTTYR: return "RTTY";
    case RIG_MODE_AMS: return "AM";
    case RIG_MODE_PKTLSB: {submode = "LSB"; return "SSB";}
    case RIG_MODE_PKTUSB: {submode = "USB"; return "SSB";}
    case RIG_MODE_PKTFM: return "FM";
    case RIG_MODE_ECSSUSB: {submode = "USB"; return "SSB";}
    case RIG_MODE_ECSSLSB: {submode = "LSB"; return "SSB";}
    case RIG_MODE_FAX: return "";
    case RIG_MODE_SAM: return "";
    case RIG_MODE_SAL: return "AM";
    case RIG_MODE_SAH: return "AM";
    case RIG_MODE_DSB: return "";
    case RIG_MODE_FMN: return "FM";
    case RIG_MODE_PKTAM: return "AM";
    default :
        return QString();
    }
}

const QString HamlibRigDrv::hamlibMode2String(const rmode_t mode) const
{
    const char *rawMode = rig_strrmode(mode);

    return QString(rawMode);
}

const QString HamlibRigDrv::hamlibVFO2String(const vfo_t vfo) const
{
    const char *rawVFO = rig_strvfo(vfo);
    return QString(rawVFO);
}

QString HamlibRigDrv::hamlibFlowControl2String(serial_handshake_e flowControl)
{
    switch ( flowControl )
    {
    case RIG_HANDSHAKE_XONXOFF:
        return SerialPort::SERIAL_FLOWCONTROL_SOFTWARE;
    case RIG_HANDSHAKE_HARDWARE:
        return SerialPort::SERIAL_FLOWCONTROL_HARDWARE;
    case RIG_HANDSHAKE_NONE:
    default:
        return SerialPort::SERIAL_FLOWCONTROL_NONE;
    }
}

QString HamlibRigDrv::hamlibParity2String(serial_parity_e parity)
{
    switch ( parity )
    {
    case RIG_PARITY_ODD:
        return SerialPort::SERIAL_PARITY_ODD;
    case RIG_PARITY_EVEN:
        return SerialPort::SERIAL_PARITY_EVEN;
    case RIG_PARITY_MARK:
        return SerialPort::SERIAL_PARITY_MARK;
    case RIG_PARITY_SPACE:
        return SerialPort::SERIAL_PARITY_SPACE;
    case RIG_PARITY_NONE:
    default:
        return SerialPort::SERIAL_PARITY_NO;
    }
}

QString HamlibRigDrv::hamlibPTTType2String(ptt_type_t pttType)
{
    switch ( pttType )
    {
    case RIG_PTT_NONE:
        return "None";
    case RIG_PTT_RIG:
    case RIG_PTT_RIG_MICDATA:
        return "RIG";
    case RIG_PTT_SERIAL_DTR:
        return "DTR";
    case RIG_PTT_SERIAL_RTS:
        return "RTS";
    default:
        return QString();
    }
}

serial_handshake_e HamlibRigDrv::stringToHamlibFlowControl(const QString &in_flowcontrol)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << in_flowcontrol;

    const QString &flowcontrol = in_flowcontrol.toLower();

    if ( flowcontrol == SerialPort::SERIAL_FLOWCONTROL_SOFTWARE )
        return RIG_HANDSHAKE_XONXOFF;
    if ( flowcontrol == SerialPort::SERIAL_FLOWCONTROL_HARDWARE )
        return RIG_HANDSHAKE_HARDWARE;

    return RIG_HANDSHAKE_NONE;
}

serial_parity_e HamlibRigDrv::stringToHamlibParity(const QString &in_parity)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << in_parity;

    const QString &parity = in_parity.toLower();

    if ( parity == SerialPort::SERIAL_PARITY_EVEN )
        return RIG_PARITY_EVEN;
    if ( parity == SerialPort::SERIAL_PARITY_ODD )
        return RIG_PARITY_ODD;
    if ( parity == SerialPort::SERIAL_PARITY_MARK )
        return RIG_PARITY_MARK;
    if ( parity == SerialPort::SERIAL_PARITY_SPACE )
        return RIG_PARITY_SPACE;

    return RIG_PARITY_NONE;
}

serial_control_state_e HamlibRigDrv::stringToHamlibSerialSignal(const QString &signalString)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << signalString;

    if ( signalString == SerialPort::SERIAL_SIGNAL_HIGH )
        return RIG_SIGNAL_ON;
    if ( signalString == SerialPort::SERIAL_SIGNAL_LOW )
        return RIG_SIGNAL_OFF;

    return RIG_SIGNAL_UNSET;
}


QString HamlibRigDrv::hamlibErrorString(int errorCode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << errorCode;

    QString ret;
    QString detail(rigerror(errorCode));

#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,5,0)
    // The rigerror has different behavior since 4.5. It contains the stack trace in the first part
    // Need to use rigerror2
    ret = QString(rigerror2(errorCode));
#else
    static QRegularExpression re("[\r\n]");
    QStringList errorList = detail.split(re);

    if ( errorList.size() >= 1 )
        ret = errorList.at(0);
#endif
    qWarning() << "Detail" << detail;
    qCWarning(runtime) << ret;

    return ret;
}

#undef HAMLIB_FILPATHLEN
#undef RIG_IS_SOFT_ERRCODE
#undef MUTEXLOCKER
