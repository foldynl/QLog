
// This module is compiled only under Windows - therefore no ifdef related to Windows is needed

#include <windows.h>
#include <ocidl.h>
#include <oleauto.h>
#include <comdef.h>

#include <QTimer>
#include <QThread>
#include <QMutexLocker>

#include "OmnirigRigDrv.h"
#include "core/debug.h"
#include "rig/macros.h"

#if 0
#define MUTEXLOCKER     qCDebug(runtime) << "Waiting for Drv mutex"; \
                        QMutexLocker locker(&drvLock); \
                        qCDebug(runtime) << "Using Drv"
#else
#define MUTEXLOCKER     qCDebug(runtime) << "Mutex-free";
#endif

MODULE_IDENTIFICATION("qlog.rig.driver.omnirigdrv");

// import omnirigv1
#import "C:\\Program Files (x86)\\Afreet\\OmniRig\\OmniRig.exe" raw_interfaces_only named_guids rename_namespace("OmnirigV1")
#include "OmniRigEventSink.h"

static QString bstrToQString(BSTR b)
{
    if ( !b ) return QString();
    QString s = QString::fromWCharArray(b, SysStringLen(b));
    SysFreeString(b);
    return s;
}

using OmniRigEventSinkV1 = OmniRigEventSink<OmnirigRigDrv, OmnirigV1::IOmniRigXEvents>;

QList<QPair<int, QString> > OmnirigRigDrv::getModelList()
{
    FCT_IDENTIFICATION;

    QList<QPair<int, QString>> ret;

    ret << QPair<int, QString>(1, tr("Rig 1"))
        << QPair<int, QString>(2, tr("Rig 2"));

    return ret;
}

RigCaps OmnirigRigDrv::getCaps(int)
{
    FCT_IDENTIFICATION;

    RigCaps ret;

    ret.isNetworkOnly = true;

    ret.canGetFreq = true;
    ret.canGetMode = true;
    ret.canGetVFO = true;
    //ret.canGetRIT = true; // temporary disabled because there is not rig with the implemented RitOffset
    //XIT is not supported by Omnirig lib now
    ret.canGetPTT = true;
    ret.canGetSplit = true;

    return ret;
}

OmnirigRigDrv::OmnirigRigDrv(const RigProfile &profile,
                       QObject *parent)
    : GenericRigDrv(profile, parent),
      currFreq(0),
      currTxFreq(0),
      lastCwMode(0),
      pendingCwMode(0),
      currRIT(0.0),
      currXIT(0.0),
      currPTT(false),
      currSplitEnabled(false),
      futureSplit(false),
      omniInterface(nullptr),
      rig(nullptr),
      eventSink(nullptr),
      connPoint(nullptr),
      readableParams(0),
      writableParams(0),
      FREQMASK(OmnirigV1::PM_FREQA | OmnirigV1::PM_FREQB | OmnirigV1::PM_FREQ),
      VFO_A_MASK(OmnirigV1::PM_VFOA | OmnirigV1::PM_VFOAA | OmnirigV1::PM_VFOAB),
      VFO_B_MASK(OmnirigV1::PM_VFOB | OmnirigV1::PM_VFOBA | OmnirigV1::PM_VFOBB),
      VFO_SPLIT_MASK(OmnirigV1::PM_VFOAB | OmnirigV1::PM_VFOBA),
      VFO_SIMPLEX_MASK(OmnirigV1::PM_VFOAA | OmnirigV1::PM_VFOBB),
      VFO_SPEC_MASK(OmnirigV1::PM_VFOEQUAL | OmnirigV1::PM_VFOSWAP),
      ALLVFOsMASK(VFO_A_MASK | VFO_B_MASK | VFO_SPEC_MASK),
      SPLIT_MASK(OmnirigV1::PM_SPLITON | OmnirigV1::PM_SPLITOFF)
{
    FCT_IDENTIFICATION;

    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    if ( FAILED(hr) )
        qCWarning(runtime) << "CoInitializeEx failed, hr =" << QString::number(hr, 16);

    modeMap.insert(OmnirigV1::PM_CW_U,  "CW_U");
    modeMap.insert(OmnirigV1::PM_CW_L,  "CW_L");
    modeMap.insert(OmnirigV1::PM_SSB_U, "USB");
    modeMap.insert(OmnirigV1::PM_SSB_L, "LSB");
    modeMap.insert(OmnirigV1::PM_DIG_U, "DIG_U");
    modeMap.insert(OmnirigV1::PM_DIG_L, "DIG_L");
    modeMap.insert(OmnirigV1::PM_AM,    "AM");
    modeMap.insert(OmnirigV1::PM_FM,    "FM");

    // OmniRig configuration is platform-dependent, so keep this local state in QSettings.
    // Hex-encode profile names to preserve case in Windows settings keys.
    cwSettings.beginGroup(QStringLiteral("omnirig/cw/%1/%2/%3")
                          .arg(rigProfile.driver).arg(rigProfile.model)
                          .arg(QString::fromLatin1(rigProfile.profileName.toUtf8().toHex())));

    // Timer
    offlineTimer.setSingleShot(true);
    QObject::connect(&offlineTimer, &QTimer::timeout, this, [this]()
    {
        qCDebug(runtime) << "Offline timer exceeded";
        emitDisconnect();
    });

    hr = CoCreateInstance(__uuidof(OmnirigV1::OmniRigX),
                          nullptr,
                          CLSCTX_LOCAL_SERVER,
                          __uuidof(OmnirigV1::IOmniRigX),
                          reinterpret_cast<void **>(&omniInterface));

    if ( FAILED(hr) || !omniInterface )
    {
        qCWarning(runtime) << "CoCreateInstance(OmniRig.OmniRigX) failed, hr =" << QString::number(hr, 16);
        lastErrorText = tr("Initialization Error");
        omniInterface = nullptr;
        return;
    }

    // Event sink
    eventSink = new OmniRigEventSinkV1(this);

    IConnectionPointContainer *cpc = nullptr;
    hr = omniInterface->QueryInterface(IID_IConnectionPointContainer, reinterpret_cast<void **>(&cpc));

    qCDebug(runtime) << "QI(IConnectionPointContainer) hr =" << QString::number(hr, 16);

    if ( SUCCEEDED(hr) && cpc )
    {
        hr = cpc->FindConnectionPoint(__uuidof(OmnirigV1::IOmniRigXEvents), &connPoint);
        qCDebug(runtime) << "FindConnectionPoint(IOmniRigXEvents) hr =" << QString::number(hr, 16);

        if (SUCCEEDED(hr) && connPoint)
        {
            hr = connPoint->Advise(eventSink, &connCookie);

            qCDebug(runtime) << "Advise(IOmniRigXEvents) hr =" << QString::number(hr, 16)
                             << "cookie =" << connCookie;

            if ( FAILED(hr) )
            {
                qCWarning(runtime) << "IConnectionPoint::Advise failed";
                connPoint->Release();
                connPoint = nullptr;
                connCookie = 0;
            }
        }
        cpc->Release();
    }
}

OmnirigRigDrv::~OmnirigRigDrv()
{
    FCT_IDENTIFICATION;

    if ( !drvLock.tryLock(200) )
    {
        qCDebug(runtime) << "Waited too long";
        // better to make a memory leak
        CoUninitialize();
        return;
    }

    if ( connPoint && connCookie )
    {
        connPoint->Unadvise(connCookie);
        connCookie = 0;
    }

    if ( connPoint )
    {
        connPoint->Release();
        connPoint = nullptr;
    }

    if ( eventSink )
    {
        eventSink->Release();
        eventSink = nullptr;
    }

    if ( rig )
    {
        rig->Release();
        rig = nullptr;
    }

    if ( omniInterface )
    {
        omniInterface->Release();
        omniInterface = nullptr;
    }

    CoUninitialize();

    drvLock.unlock();
}

bool OmnirigRigDrv::open()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( !omniInterface )
    {
        lastErrorText = tr("Initialization Error");
        qCDebug(runtime) << "Rig is not initialized";
        return false;
    }

    if ( !connPoint || !connCookie )
    {
        lastErrorText = tr("Initialization Error");
        qCWarning(runtime) << "OmniRig event subscription is not initialized";
        return false;
    }

    long ifaceVer = 0;
    long swVer    = 0;

    omniInterface->get_InterfaceVersion(&ifaceVer);
    omniInterface->get_SoftwareVersion(&swVer);

    quint16 swMajor = static_cast<quint16>(swVer >> 16);
    quint16 swMinor = static_cast<quint16>(swVer & 0xFFFF);
    quint16 ifMajor = static_cast<quint16>(ifaceVer >> 8);
    quint16 ifMinor = static_cast<quint16>(ifaceVer & 0xFF);

    qCDebug(runtime) << "Omnirig Version"
                     << swMajor << "." << swMinor
                     << "Interface Version"
                     << ifMajor << "." << ifMinor;

    if ( rig )
    {
        rig->Release();
        rig = nullptr;
    }

    HRESULT hr = E_FAIL;

    switch (rigProfile.model)
    {
    case 1: hr = omniInterface->get_Rig1(&rig); break;
    case 2: hr = omniInterface->get_Rig2(&rig); break;
    default:
        hr = E_INVALIDARG;
        break;
    }

    if ( FAILED(hr) || !rig )
    {
        lastErrorText = tr("Initialization Error");
        qCDebug(runtime) << "Cannot get Rig Instance, hr =" << QString::number(hr, 16);
        return false;
    }

    currRIT = MHz2Hz(rigProfile.ritOffset);
    currXIT = MHz2Hz(rigProfile.xitOffset);

    __rigTypeChange(rigProfile.model);

    QTimer::singleShot(500, this, [this]()
                       {
                           this->rigStatusChange(rigProfile.model);
                       });

    return true;
}

bool OmnirigRigDrv::isMorseOverCatSupported()
{
    FCT_IDENTIFICATION;

    return false;
}

QStringList OmnirigRigDrv::getAvailableModes()
{
    FCT_IDENTIFICATION;

    QStringList ret;

    for ( auto it = modeMap.constBegin(); it != modeMap.constEnd(); ++it )
        if ( it.key() & writableParams )
            ret.append(it.value());

    return ret;
}

void OmnirigRigDrv::setFrequency(double newFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << QSTRING_FREQ(newFreq);

    if ( !rigProfile.getFreqInfo || !rig ) return;

    long internalFreq = static_cast<long>(newFreq);

    qCDebug(runtime) << "Received freq" << internalFreq << "current" << currFreq;

    if ( internalFreq == currFreq ) return;

    MUTEXLOCKER;

    OmnirigV1::RigParamX vfo = OmnirigV1::PM_UNKNOWN;

    rig->get_Vfo(&vfo);

    if ( (vfo & VFO_B_MASK) && (writableParams & OmnirigV1::PM_FREQB) )
    {
        qCDebug(runtime) << "Setting VFO B Freq";
        rig->put_FreqB(internalFreq);
    }
    else if ( !(vfo & VFO_B_MASK) && (writableParams & OmnirigV1::PM_FREQA) )
    {
        qCDebug(runtime) << "Setting VFO A Freq";
        rig->put_FreqA(internalFreq);
    }
    else
    {
        qCDebug(runtime) << "Setting Generic VFO Freq";
        rig->put_Freq(internalFreq);
    }

    commandSleep();
}

void OmnirigRigDrv::setFrequency(VFOID vfoid, double newFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << vfoid << QSTRING_FREQ(newFreq);

    if ( !rigProfile.getFreqInfo || !rig ) return;

    if ( vfoid == VFO1 )
    {
        setFrequency(newFreq);
        return;
    }

    // VFO2 — TX frequency (set the non-active VFO)
    long internalFreq = static_cast<long>(newFreq);

    MUTEXLOCKER;

    OmnirigV1::RigParamX currentVfo = OmnirigV1::PM_UNKNOWN;
    rig->get_Vfo(&currentVfo);

    const bool isBActive = (currentVfo & VFO_B_MASK);
    const bool targetIsA = isBActive;

    qCDebug(runtime) << "Active VFO is" << (isBActive ? "B" : "A")
                     << ", setting TX freq to VFO" << (targetIsA ? "A" : "B");

    const bool canDirect =targetIsA ? (writableParams & OmnirigV1::PM_FREQA)
                                    : (writableParams & OmnirigV1::PM_FREQB);

    if ( canDirect )
    {
        if ( targetIsA )
        {
            qCDebug(runtime) << "Direct FreqA";
            rig->put_FreqA(internalFreq);
        }
        else
        {
            qCDebug(runtime) << "Direct FreqB";
            rig->put_FreqB(internalFreq);
        }
    }
    else
    {
        qCDebug(runtime) << "Swap VFOs";
        rig->put_Vfo(OmnirigV1::PM_VFOSWAP);
        rig->put_Freq(internalFreq);
        rig->put_Vfo(OmnirigV1::PM_VFOSWAP);
    }

    commandSleep();
}

void OmnirigRigDrv::setSplit(bool enabled)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << enabled;

    if ( !rigProfile.getSplitInfo || !rig ) return;

    MUTEXLOCKER;

    const OmnirigV1::RigParamX splitParam = enabled ? OmnirigV1::PM_SPLITON
                                                     : OmnirigV1::PM_SPLITOFF;

    if ( writableParams & splitParam )
    {
        rig->put_Split(splitParam);
    }
    else if ( !enabled )
    {
        OmnirigV1::RigParamX vfo = OmnirigV1::PM_UNKNOWN;
        rig->get_Vfo(&vfo);

        if ( (vfo & OmnirigV1::PM_VFOAB)
             && (writableParams & OmnirigV1::PM_VFOAA) )
        {
            rig->put_Vfo(OmnirigV1::PM_VFOAA);
        }
        else if ( (vfo & OmnirigV1::PM_VFOBA)
                  && (writableParams & OmnirigV1::PM_VFOBB) )
        {
            rig->put_Vfo(OmnirigV1::PM_VFOBB);
        }
    }

    futureSplit = enabled;

    commandSleep();
}

void OmnirigRigDrv::setRawMode(const QString &rawMode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << rawMode;

    if ( !rigProfile.getModeInfo || !rig ) return;

    MUTEXLOCKER;

    const QList<int> mappedMode = modeMap.keys(rawMode);

    if (!mappedMode.isEmpty())
    {
        OmnirigV1::RigParamX m = static_cast<OmnirigV1::RigParamX>(mappedMode.at(0));
        qCDebug(runtime) << "Mode Found" << m;
        if ( !(m & writableParams) ) return;

        qCDebug(runtime) << "Setting Mode";
        const HRESULT hr = rig->put_Mode(m);
        if ( FAILED(hr) )
        {
            qCWarning(runtime) << "Cannot set OmniRig mode, hr =" << QString::number(hr, 16);
            return;
        }

        pendingCwMode = (m == OmnirigV1::PM_CW_U || m == OmnirigV1::PM_CW_L) ? m : 0;

        // Without mode reports, a successful explicit choice is the only way to learn CW.
        if ( !(readableParams & (OmnirigV1::PM_CW_U | OmnirigV1::PM_CW_L)) )
            rememberCwMode(m);

#if 0 // SPLIT MODE
        // sync Split VFO mode

        // The information about the split change may not
        // have arrived yet, but the VFO can now be set.
        // That's why futureSplit was used

        if ( futureSplit )
        {
            if (writableParams & (OmnirigV1::PM_VFOA | OmnirigV1::PM_VFOB))
            {
                OmnirigV1::RigParamX currentVfo = OmnirigV1::PM_UNKNOWN;
                rig->get_Vfo(&currentVfo);
                const bool isA = (currentVfo & VFO_A_MASK);
                const auto targetVfo = isA ? OmnirigV1::PM_VFOB : OmnirigV1::PM_VFOA;
                const auto returnVfo = isA ? OmnirigV1::PM_VFOA : OmnirigV1::PM_VFOB;

                rig->put_Vfo(targetVfo);
                rig->put_Mode(m);
                rig->put_Vfo(returnVfo);
            }
        }
#endif
        commandSleep();
    }
}

void OmnirigRigDrv::setMode(const QString &mode, const QString &submode, bool digiVariant)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << mode << submode << digiVariant;

    if ( mode.compare(QLatin1String("CW"), Qt::CaseInsensitive) == 0 && submode.isEmpty() )
    {
        if ( !rigProfile.getModeInfo || !rig ) return;

        const int supportedCwModes = writableParams & (OmnirigV1::PM_CW_U | OmnirigV1::PM_CW_L);
        if ( !supportedCwModes ) return;

        OmnirigV1::RigParamX currentMode = OmnirigV1::PM_UNKNOWN;
        const HRESULT hr = rig->get_Mode(&currentMode);
        if ( FAILED(hr) )
        {
            qCWarning(runtime) << "Cannot read OmniRig mode, hr =" << QString::number(hr, 16);
            return;
        }

        // Preserve a queued CW choice until a fresh report supersedes it.
        int cwMode = pendingCwMode ? pendingCwMode : lastCwMode;
        if ( !pendingCwMode && (currentMode & readableParams)
             && (currentMode == OmnirigV1::PM_CW_U || currentMode == OmnirigV1::PM_CW_L) )
        {
            rememberCwMode(currentMode);
            cwMode = currentMode;
        }

        if ( !(cwMode & supportedCwModes) )
            cwMode = (supportedCwModes & OmnirigV1::PM_CW_U) ? OmnirigV1::PM_CW_U : OmnirigV1::PM_CW_L;

        // OmniRig reports can lag queued writes; always send the latest request.
        setRawMode(modeMap.value(cwMode));
        return;
    }

    QString innerSubmode(submode);

    if ( digiVariant )
    {
        const QString digMode = QLatin1String("DIG_") + innerSubmode.at(0);
        if ( modeMap.key(digMode) & writableParams )
            innerSubmode = digMode;
    }

    setRawMode((submode.isEmpty()) ? mode.toUpper() : innerSubmode.toUpper());
}

void OmnirigRigDrv::setPTT(bool newPTTState)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << newPTTState;

    if ( !rigProfile.getPTTInfo || !rig ) return;

    MUTEXLOCKER;

    rig->put_Tx(newPTTState ? OmnirigV1::PM_TX : OmnirigV1::PM_RX);

    commandSleep();
}

void OmnirigRigDrv::setKeySpeed(qint16)
{
    FCT_IDENTIFICATION;
    //not implemented
    return;
}

void OmnirigRigDrv::syncKeySpeed(qint16)
{
    FCT_IDENTIFICATION;
    //not implemented
    return;
}

void OmnirigRigDrv::sendMorse(const QString &)
{
    FCT_IDENTIFICATION;
    //not implemented
    return;
}

void OmnirigRigDrv::stopMorse()
{
    FCT_IDENTIFICATION;
    //not implemented
    return;
}

void OmnirigRigDrv::sendState()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    checkChanges(0, true);
}

void OmnirigRigDrv::stopTimers()
{
    FCT_IDENTIFICATION;

    offlineTimer.stop();
}

void OmnirigRigDrv::sendDXSpot(const DxSpot &)
{
    FCT_IDENTIFICATION;

    //no action
}

void OmnirigRigDrv::__rigTypeChange(int rigID)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << "Rig ID" << rigID;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigID != rigProfile.model ) return;

    long r = 0;
    long w = 0;
    rig->get_ReadableParams(&r);
    rig->get_WriteableParams(&w);

    readableParams = static_cast<int>(r);
    writableParams = static_cast<int>(w);

    qCDebug(runtime) << "R-params" << QString::number(readableParams, 16)
                     << "W-params" << QString::number(writableParams, 16);

    lastCwMode = 0;
    pendingCwMode = 0;
    BSTR type = nullptr;
    const HRESULT hr = rig->get_RigType(&type);
    rigType = bstrToQString(type);
    if ( FAILED(hr) || rigType.isEmpty() || rigType == QLatin1String("NONE") )
    {
        rigType.clear();
        qCWarning(runtime) << "Cannot identify OmniRig rig type, hr =" << QString::number(hr, 16);
        return;
    }

    const QStringList state = cwSettings.value("lastCwMode").toStringList();
    if ( state.size() == 2 && state.first() == rigType )
    {
        const int cwMode = modeMap.key(state.last(), 0);
        if ( cwMode == OmnirigV1::PM_CW_U || cwMode == OmnirigV1::PM_CW_L )
            lastCwMode = cwMode;
    }
    else if ( !state.isEmpty() )
    {
        cwSettings.remove("lastCwMode");
        cwSettings.sync();
        if ( cwSettings.status() != QSettings::NoError )
            qCWarning(runtime) << "Cannot clear OmniRig CW mode preference";
    }
}

void OmnirigRigDrv::commandSleep()
{
    QThread::msleep(200);
}

const QString OmnirigRigDrv::getModeNormalizedText(const QString &rawMode, QString &submode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << rawMode;

    submode = QString();

    if ( rawMode.contains("CW") )
        return "CW";

    if ( rawMode == "USB" )
    {
        submode = "USB";
        return "SSB";
    }

    if ( rawMode == "LSB" )
    {
        submode = "LSB";
        return "SSB";
    }

    if ( rawMode == "AM" )
        return "AM";

    if ( rawMode == "FM" )
        return "FM";

    // maybe bad maybe good
    if ( rawMode == "DIG_U" )
    {
        submode = "USB";
        return "SSB";
    }

    // maybe bad maybe good
    if ( rawMode == "DIG_L" )
    {
        submode = "LSB";
        return "SSB";
    }

    return QString();
}

void OmnirigRigDrv::rigTypeChange(int rigID)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << "Rig ID" << rigID;

    if ( rigID != rigProfile.model )
        return;

    MUTEXLOCKER;

    __rigTypeChange(rigID);
}

void OmnirigRigDrv::rigStatusChange(int rigID)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << "Rig ID" << rigID;

    if ( rigID != rigProfile.model ) return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    OmnirigV1::RigStatusX st = OmnirigV1::ST_NOTCONFIGURED;
    rig->get_Status(&st);

    BSTR statusStr = nullptr;
    rig->get_StatusStr(&statusStr);
    QString qStatusStr = bstrToQString(statusStr);

    qCDebug(runtime) << "Rig ID " << rigID;
    qCDebug(runtime) << "New Status" << st << qStatusStr;

    if ( OmnirigV1::ST_ONLINE != st )
    {
        qCDebug(runtime) << "New status" << qStatusStr;
        if (!offlineTimer.isActive())
            offlineTimer.start(OFFLINETIMER_TIME_MS);
    }
    else
    {
        offlineTimer.stop();
        emit rigIsReady();
    }
}

void OmnirigRigDrv::checkChanges(int params, bool force)
{
    FCT_IDENTIFICATION;

    checkSplitChange(params, force);
    checkFreqChange(params, force);
    checkModeChange(params, force);
    checkPTTChange(params, force);
    checkVFOChange(params, force);
    checkRITChange(params, force);
}


void OmnirigRigDrv::rigParamsChange(int rigID, int params)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << rigID << params;

    if ( rigID != rigProfile.model )
        return;

    MUTEXLOCKER;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    checkChanges(params);
}

bool OmnirigRigDrv::checkFreqChange(int params, bool force)
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return false;
    }

    if ( !rigProfile.getFreqInfo ) return true;
    if ( !force && !(params & (FREQMASK | ALLVFOsMASK | SPLIT_MASK) ) ) return true;

    unsigned int vfo_freq = 0;
    OmnirigV1::RigParamX vfo = OmnirigV1::PM_UNKNOWN;
    rig->get_Vfo(&vfo);
    const bool vfoIsB = (vfo & VFO_B_MASK);

    long tmp = 0L;
    if ( vfoIsB )
    {
        qCDebug(runtime) << "Getting VFO B Freq";
        rig->get_FreqB(&tmp);
        if ( !tmp )
        {
            qCDebug(runtime) << "FreqB returned 0, falling back to Freq()";
            rig->get_Freq(&tmp);
        }
    }
    else
    {
        qCDebug(runtime) << "Getting VFO A Freq";
        rig->get_FreqA(&tmp);
        if ( !tmp )
        {
            qCDebug(runtime) << "FreqA returned 0, falling back to Freq()";
            rig->get_Freq(&tmp);
        }
    }

    vfo_freq = static_cast<unsigned int>(tmp);

    qCDebug(runtime) << "Rig Freq: "<< vfo_freq;
    qCDebug(runtime) << "Object Freq: "<< currFreq;

    if ( vfo_freq != currFreq || force )
    {
        currFreq = vfo_freq;
        qCDebug(runtime) << "emitting FREQ changed" << currFreq << Hz2MHz(currFreq);
        emit frequencyChanged(Hz2MHz(currFreq),
                              Hz2MHz(getRITFreq()),
                              Hz2MHz(getXITFreq()));
    }

    // TX frequency (the non-active VFO) when split is active
    if ( rigProfile.getSplitInfo && currSplitEnabled )
    {
        long txTmp = 0L;
        if ( vfoIsB )
            rig->get_FreqA(&txTmp);
        else
            rig->get_FreqB(&txTmp);

        unsigned int txFreq = static_cast<unsigned int>(txTmp);

        if ( txFreq != currTxFreq || force )
        {
            currTxFreq = txFreq;
            qCDebug(runtime) << "emitting TX FREQ changed" << currTxFreq << Hz2MHz(currTxFreq);
            emit txFrequencyChanged(Hz2MHz(currTxFreq));
        }
    }

    return true;
}

bool OmnirigRigDrv::checkModeChange(int params, bool force)
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return false;
    }

    if ( rigProfile.getModeInfo )
    {
        int inParams = params;
        if ( force )
        {
            OmnirigV1::RigParamX m = OmnirigV1::PM_UNKNOWN;
            const HRESULT hr = rig->get_Mode(&m);
            if ( FAILED(hr) )
            {
                qCWarning(runtime) << "Cannot read OmniRig mode, hr =" << QString::number(hr, 16);
                return false;
            }
            inParams = m;
        }

        QMap<int, QString>::const_iterator it;
        for ( it = modeMap.begin(); it != modeMap.end(); ++it )
        {
            if ( inParams & it.key() )
            {
                pendingCwMode = 0;
                rememberCwMode(it.key());
                qCDebug(runtime) << "Rig Mode: "<< it.value();
                qCDebug(runtime) << "Object Mode: "<< currModeID;

                if ( currModeID != it.value() || force)
                {
                    currModeID = it.value();

                    QString submode;
                    const QString mode = getModeNormalizedText(currModeID, submode);
                    qCDebug(runtime) << "emitting MODE changed"
                                     << currModeID << mode << submode << 0;
                    emit modeChanged(currModeID,
                                     mode, submode,
                                     0);
                }
                break;
            }
        }
    }

    return true;
}

void OmnirigRigDrv::rememberCwMode(int mode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << mode;

    if ( (mode != OmnirigV1::PM_CW_U && mode != OmnirigV1::PM_CW_L) || mode == lastCwMode )
        return;

    lastCwMode = mode;
    if ( rigType.isEmpty() ) return;

    cwSettings.setValue("lastCwMode", QStringList{rigType, modeMap.value(mode)});
    cwSettings.sync();
    if ( cwSettings.status() != QSettings::NoError )
        qCWarning(runtime) << "Cannot save OmniRig CW mode preference";
}

void OmnirigRigDrv::checkPTTChange(int params, bool force)
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( rigProfile.getPTTInfo
        && (params & OmnirigV1::PM_RX
            || params & OmnirigV1::PM_TX
            || force) )
    {
        int inParams = params;
        if ( force )
        {
            OmnirigV1::RigParamX tx = OmnirigV1::PM_RX;
            rig->get_Tx(&tx);
            inParams = tx;
        }

        bool ptt = false;

        if ( inParams & OmnirigV1::PM_RX )
            ptt = false;

        if ( inParams & OmnirigV1::PM_TX )
            ptt = true;

        qCDebug(runtime) << "Rig PTT: "<< ptt;
        qCDebug(runtime) << "Object Mode: "<< currPTT;

        if ( ptt != currPTT || force )
        {
            currPTT = ptt;
            qCDebug(runtime) << "emitting PTT changed" << currPTT;
            emit pttChanged(currPTT);
        }
    }
}

void OmnirigRigDrv::checkVFOChange(int params, bool force)
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if ( !rigProfile.getVFOInfo ) return;

    if ( (params & ALLVFOsMASK) || force )
    {
        int inParams;
        if (force || (params & VFO_SPEC_MASK))
        {
            OmnirigV1::RigParamX v;
            rig->get_Vfo(&v);
            inParams = v;
        }
        else
        {
            inParams = params;
        }

        QString vfo;

        if ( inParams & VFO_A_MASK ) vfo = "VFOA";
        if ( inParams & VFO_B_MASK ) vfo = "VFOB";

        qCDebug(runtime) << "Rig VFO: "<< vfo;
        qCDebug(runtime) << "Object VFO: "<< currVFO;

        if ( vfo != currVFO || force )
        {
            currVFO = vfo;
            qCDebug(runtime) << "emitting VFO changed" << currVFO;
            emit vfoChanged(currVFO);
        }
    }
}

void OmnirigRigDrv::checkRITChange(int params, bool force)
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    if (rigProfile.getRITInfo
        && (params & OmnirigV1::PM_RITON
            || params & OmnirigV1::PM_RITOFF
            || force))
    {
        int inParams = params;
        if ( force )
        {
            OmnirigV1::RigParamX r;
            rig->get_Rit(&r);
            inParams = r;
        }

        long off = 0;
        rig->get_RitOffset(&off);
        const double rit = (inParams & OmnirigV1::PM_RITON)
                               ? static_cast<double>(off)
                               : 0.0;

        qCDebug(runtime) << "Rig RIT: "<< rit;
        qCDebug(runtime) << "Object RIT: "<< currRIT;

        if ( rit != currRIT || force )
        {
            currRIT = rit;
            qCDebug(runtime) << "emitting RIT changed" << QSTRING_FREQ(Hz2MHz(currRIT));
            qCDebug(runtime) << "emitting FREQ changed "
                             << QSTRING_FREQ(Hz2MHz(currFreq))
                             << QSTRING_FREQ(Hz2MHz(getRITFreq()))
                             << QSTRING_FREQ(Hz2MHz(getXITFreq()));
            emit ritChanged(Hz2MHz(currRIT));
            emit frequencyChanged(Hz2MHz(currFreq),
                                  Hz2MHz(getRITFreq()),
                                  Hz2MHz(getXITFreq()));
        }
    }
}

void OmnirigRigDrv::checkSplitChange(int params, bool force)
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

    const bool hasSplitParam = readableParams & SPLIT_MASK;
    const int relevantParams = hasSplitParam ? SPLIT_MASK
                                             : (VFO_SPLIT_MASK | VFO_SIMPLEX_MASK);

    if ( (params & relevantParams) || force )
    {
        int inParams = params;
        if ( force )
        {
            OmnirigV1::RigParamX state = OmnirigV1::PM_UNKNOWN;

            if ( hasSplitParam )
                rig->get_Split(&state);
            else
                rig->get_Vfo(&state);

            inParams = state;
        }

        const bool splitEnabled = hasSplitParam
                                      ? (inParams & OmnirigV1::PM_SPLITON)
                                      : (inParams & VFO_SPLIT_MASK);

        qCDebug(runtime) << "Rig Split:" << splitEnabled;
        qCDebug(runtime) << "Object Split:" << currSplitEnabled;

        if ( splitEnabled != currSplitEnabled || force )
        {
            currSplitEnabled = splitEnabled;
            futureSplit = splitEnabled;

            qCDebug(runtime) << "emitting SPLIT changed" << currSplitEnabled;
            emit splitChanged(currSplitEnabled);

            if ( !currSplitEnabled )
                currTxFreq = 0;
        }
    }
}

double OmnirigRigDrv::getRITFreq()
{
    FCT_IDENTIFICATION;

    return currFreq + currRIT;
}

void OmnirigRigDrv::setRITFreq(double rit)
{
    currRIT = rit;
}

double OmnirigRigDrv::getXITFreq()
{
    return currFreq + currXIT;
}

void OmnirigRigDrv::setXITFreq(double xit)
{
    currXIT = xit;
}

void OmnirigRigDrv::emitDisconnect()
{
    FCT_IDENTIFICATION;

    if ( !rig )
    {
        qCWarning(runtime) << "Rig is not active";
        return;
    }

    emit errorOccurred(tr("Rig status changed"),
                      tr("Rig is not connected"));
}

#undef MUTEXLOCKER
