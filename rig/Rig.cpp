#include "Rig.h"
#include "RigctldManager.h"
#include "RigRuntimeProvider.h"
#include "core/debug.h"
#include "rig/macros.h"

#include <QCoreApplication>
#include <QSemaphore>
#include <QSharedPointer>
#include <QThread>
#include <limits>

#include "rig/drivers/HamlibRigDrv.h"
#ifdef Q_OS_WIN
#include "rig/drivers/OmnirigRigDrv.h"
#include "rig/drivers/Omnirigv2RigDrv.h"
#endif
#include "rig/drivers/TCIRigDrv.h"
#include "rig/drivers/FlrigRigDrv.h"

MODULE_IDENTIFICATION("qlog.rig.rig");

#define MUTEXLOCKER     qCDebug(runtime) << "Waiting for Rig mutex"; \
                        QMutexLocker locker(&rigLock); \
                        qCDebug(runtime) << "Using Rig"

int Rig::DEFAULT_MODEL = HamlibRigDrv::DUMMY_MODEL;

Rig::Rig(QObject *parent)
    : QObject{parent},
    rigDriver(nullptr),
    connected(false),
    heartBeatTimer(new QTimer(this))
{
    FCT_IDENTIFICATION;

    statusProvider = createRigRuntimeProvider(this, rigStatus);

    drvMapping[HAMLIB_DRIVER] = DrvParams(HAMLIB_DRIVER,
                                          "Hamlib",
                                          &HamlibRigDrv::getModelList,
                                          &HamlibRigDrv::getCaps,
                                          &HamlibRigDrv::getPTTTypeList);
#ifdef Q_OS_WIN
    drvMapping[OMNIRIG_DRIVER] = DrvParams(OMNIRIG_DRIVER,
                                           "Omnirig v1",
                                           &OmnirigRigDrv::getModelList,
                                           &OmnirigRigDrv::getCaps,
                                           nullptr);

    drvMapping[OMNIRIGV2_DRIVER] = DrvParams(OMNIRIGV2_DRIVER,
                                             "Omnirig v2",
                                             &OmnirigV2RigDrv::getModelList,
                                             &OmnirigV2RigDrv::getCaps,
                                             nullptr);
#endif
    drvMapping[TCI_DRIVER] = DrvParams(TCI_DRIVER,
                                       "TCI",
                                       &TCIRigDrv::getModelList,
                                       &TCIRigDrv::getCaps,
                                       nullptr);

    drvMapping[FLRIG_DRIVER] = DrvParams(FLRIG_DRIVER,
                                         "FLRig",
                                         &FlrigRigDrv::getModelList,
                                         &FlrigRigDrv::getCaps,
                                         nullptr);

    connect(heartBeatTimer, &QTimer::timeout, this, &Rig::sendHeartBeat);
    setTuningMode(QString(), QString(), BANDWIDTH_UNKNOWN);
}

RuntimeProvider *Rig::getRuntimeProvider() const
{
    FCT_IDENTIFICATION;

    return statusProvider;
}

qint32 Rig::getNormalBandwidth(const QString &mode, const QString &)
{
    FCT_IDENTIFICATION;

    if ( mode == "CW" )
        return 1000;

    if ( mode == "SSB"
         || mode == "PSK"
         || mode == "MFSK"
         || mode == "FT8"
         || mode == "SSTV" )
        return 2500;

    if ( mode == "AM" )
        return 6000;

    if ( mode == "RTTY" )
        return 2400;

    if ( mode == "FM" )
        return 12500;

    return 6000;
}

qint32 Rig::getTuningToleranceHz() const
{
    FCT_IDENTIFICATION;

    Q_ASSERT( QThread::currentThread() == QCoreApplication::instance()->thread() );
    return tuningToleranceHz;
}

const QList<QPair<int, QString>> Rig::getModelList(const DriverID &id) const
{
    FCT_IDENTIFICATION;

    QList<QPair<int, QString>> ret;

    if ( drvMapping.contains(id)
         && drvMapping.value(id).getModeslListFunction != nullptr )
    {
        ret = (drvMapping.value(id).getModeslListFunction)();
    }
    return ret;
}

const QList<QPair<QString, QString> > Rig::getPTTTypeList(const DriverID &id) const
{
    FCT_IDENTIFICATION;

    QList<QPair<QString, QString>> ret;

    if ( drvMapping.contains(id)
         && drvMapping.value(id).getPTTTypeListFunction != nullptr )
    {
        ret = (drvMapping.value(id).getPTTTypeListFunction)();
    }
    return ret;
}

const QList<QPair<int, QString>> Rig::getDriverList() const
{
    FCT_IDENTIFICATION;

    QList<QPair<int, QString>> ret;

    const QList<int> &keys = drvMapping.keys();

    for ( const int &key : keys )
    {
        ret << QPair<int, QString>(key, drvMapping[key].driverName);
    }

    return ret;
}

const RigCaps Rig::getRigCaps(const DriverID &id, int model) const
{
    FCT_IDENTIFICATION;

    if ( drvMapping.contains(id)
         && drvMapping.value(id).getCapsFunction != nullptr)
    {
        return (drvMapping.value(id).getCapsFunction)(model);
    }
    return RigCaps();

}

void Rig::stopTimer()
{
    FCT_IDENTIFICATION;
    bool check = QMetaObject::invokeMethod(Rig::instance(), &Rig::stopTimerImplt,
                                           Qt::QueuedConnection);
    Q_ASSERT( check );
}

void Rig::shutdown()
{
    FCT_IDENTIFICATION;

    if ( QThread::currentThread() == thread() )
    {
        shutdownImpl();
        return;
    }

    if ( !thread() || !thread()->isRunning() )
    {
        qCWarning(runtime) << "Cannot shut down Rig because owner thread is not running";
        return;
    }

    QSharedPointer<QSemaphore> shutdownDone = QSharedPointer<QSemaphore>::create();
    bool check = QMetaObject::invokeMethod(this, [this, shutdownDone]()
    {
        shutdownImpl();
        shutdownDone->release();
    }, Qt::QueuedConnection);

    if ( !check )
    {
        qCWarning(runtime) << "Cannot queue Rig shutdown";
        return;
    }

    if ( !shutdownDone->tryAcquire(1, SHUTDOWN_TIMEOUT_MS) )
    {
        qCWarning(runtime) << "Rig shutdown did not finish within"
                           << SHUTDOWN_TIMEOUT_MS << "ms";
    }
}

void Rig::stopTimerImplt()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    heartBeatTimer->stop();

    if ( rigDriver )
        rigDriver->stopTimers();
}

void Rig::start()
{
    FCT_IDENTIFICATION;
}


void Rig::open()
{
    FCT_IDENTIFICATION;

    QMetaObject::invokeMethod(this, &Rig::openImpl, Qt::QueuedConnection);
}

void Rig::openImpl()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;
    __openRig();
}

void Rig::__openRig()
{
    FCT_IDENTIFICATION;

    RigProfile newRigProfile = RigProfilesManager::instance()->getCurProfile1();

    bool cwKeyPreserved = false;
    if ( rigDriver )
    {
        const QString connectedCWKey = rigDriver->getCurrRigProfile().assignedCWKey;
        cwKeyPreserved = !connectedCWKey.isEmpty()
                         && connectedCWKey != " "
                         && connectedCWKey == newRigProfile.assignedCWKey;
    }

    // if rig is active then close it
    __closeRig(newRigProfile.assignedCWKey);

    if ( newRigProfile == RigProfile() )
    {
        emit rigErrorPresent(tr("No Rig Profile selected"),
                             QString());
        return;
    }

    const qint32 controlledRigModel = newRigProfile.model;

    qCDebug(runtime) << "Opening profile name: " << newRigProfile.profileName;

    // If rig sharing is enabled, start rigctld and modify profile to connect via network
    if ( newRigProfile.shareRigctld
         && newRigProfile.driver == HAMLIB_DRIVER
         && newRigProfile.getPortType() == RigProfile::SERIAL_ATTACHED)
    {
        qCDebug(runtime) << "Starting rigctld for rig sharing";

        if ( !rigctldManager )
        {
            rigctldManager = new RigctldManager(this);
            connect(rigctldManager, &RigctldManager::errorOccurred, this, [this](const QString &error)
            {
                close();
                emit rigErrorPresent(tr("Rigctld Error"), error);
            });
        }

        if ( !rigctldManager->start(newRigProfile) )
        {
            if ( cwKeyPreserved )
                emit rigCWKeyCloseRequest(newRigProfile.assignedCWKey);
            return;
        }

        // Modify profile to connect via network to rigctld
        newRigProfile.hostname = rigctldManager->getConnectHost();
        newRigProfile.netport = rigctldManager->getConnectPort();
        newRigProfile.portPath.clear();  // Clear serial port to force network connection
        newRigProfile.model = HamlibRigDrv::RIGCTLD_MODEL;

        qCDebug(runtime) << "Connecting to rigctld at" << newRigProfile.hostname << ":" << newRigProfile.netport;
    }

    rigDriver = getDriver(newRigProfile, controlledRigModel);

    if ( !rigDriver )
    {
        // initialization failed
        emit rigErrorPresent(tr("Initialization Error"),
                             tr("Internal Error"));
        if ( cwKeyPreserved )
            emit rigCWKeyCloseRequest(newRigProfile.assignedCWKey);
        return;
    }

    connect( rigDriver, &GenericRigDrv::frequencyChanged, this, [this](double vfoFreq, double rxFreq, double txFreq)
    {
        rigStatus.freq = vfoFreq;
        rigStatus.rxFreq = rxFreq;
        rigStatus.mainTxFreq = txFreq;
        emit frequencyChanged(VFO1, vfoFreq, rxFreq, txFreq);
        emitRigStatusChanged();
    });

    const RigCaps caps = getRigCaps(static_cast<DriverID>(newRigProfile.driver), controlledRigModel);
    const bool readSplit = newRigProfile.getSplitInfo && caps.canGetSplit;
    connect( rigDriver, &GenericRigDrv::txFrequencyChanged, this, [this, readSplit](double txFreq)
    {
        rigStatus.txFreq = txFreq;
        rigStatus.txFrequencyKnown = readSplit && rigStatus.splitKnown && rigStatus.splitEnabled;
        emit frequencyChanged(VFO2, txFreq, txFreq, txFreq);
        emitRigStatusChanged();
    });

    connect( rigDriver, &GenericRigDrv::splitChanged, this, [this, readSplit](bool enabled)
    {
        // TX VFO values belong to this split session; an old frequency must not
        // reappear when split is enabled again before its new TX report arrives.
        if ( !enabled || enabled != rigStatus.splitEnabled )
            rigStatus.txFrequencyKnown = false;
        rigStatus.splitEnabled = enabled;
        rigStatus.splitKnown = readSplit;
        emit splitChanged(VFO1, enabled);
        emitRigStatusChanged();
    });

    connect( rigDriver, &GenericRigDrv::pttChanged, this, [this](bool a)
    {
        rigStatus.ptt = (a) ? 1 : 0;
        emit pttChanged(VFO1, a);
        emitRigStatusChanged();
    });

    const bool readBandwidth = newRigProfile.getModeInfo && caps.canGetMode;
    connect( rigDriver, &GenericRigDrv::modeChanged, this, [this, readBandwidth](const QString &a,
                                                                  const QString &b,
                                                                  const QString &c,
                                                                  qint32 d)
    {
        rigStatus.rawmode = a;
        rigStatus.mode = b;
        rigStatus.submode = c;
        rigStatus.bandwidth = d;
        rigStatus.bandwidthKnown = readBandwidth;
        emit modeChanged(VFO1, a, b, c, d);
        emitRigStatusChanged();
    });

    const bool readVfo = newRigProfile.getVFOInfo && caps.canGetVFO;
    connect( rigDriver, &GenericRigDrv::vfoChanged, this, [this, readVfo](const QString &a)
    {
        rigStatus.vfo = a;
        rigStatus.vfoKnown = readVfo;
        emit vfoChanged(VFO1, a);
        emitRigStatusChanged();
    });

    const bool readPower = newRigProfile.getPWRInfo && caps.canGetPWR;
    connect( rigDriver, &GenericRigDrv::powerChanged, this, [this, readPower](double a)
    {
        rigStatus.power = a;
        rigStatus.powerKnown = readPower;
        emit powerChanged(VFO1, a);
        emitRigStatusChanged();
    });

    const bool readRit = newRigProfile.getRITInfo && caps.canGetRIT;
    connect( rigDriver, &GenericRigDrv::ritChanged, this, [this, readRit](double a)
    {
        rigStatus.rit = a;
        rigStatus.ritKnown = readRit;
        emit ritChanged(VFO1, a);
        emitRigStatusChanged();
    });

    const bool readXit = newRigProfile.getXITInfo && caps.canGetXIT;
    connect( rigDriver, &GenericRigDrv::xitChanged, this, [this, readXit](double a)
    {
        rigStatus.xit = a;
        rigStatus.xitKnown = readXit;
        emit xitChanged(VFO1, a);
        emitRigStatusChanged();
    });

    const bool readKeySpeed = newRigProfile.getKeySpeed && caps.canGetKeySpeed;
    connect( rigDriver, &GenericRigDrv::keySpeedChanged, this, [this, readKeySpeed](unsigned int a)
    {
        if ( a == 0 || a > std::numeric_limits<quint16>::max() )
            return;
        rigStatus.keySpeed = a;
        rigStatus.keySpeedKnown = readKeySpeed;
        emit keySpeedChanged(VFO1, a);
        emitRigStatusChanged();
    });

    connect( rigDriver, &GenericRigDrv::errorOccurred, this, [this](const QString &a,
                                                                const QString &b)
    {
        close();
        emit rigErrorPresent(a, b);
    });

    connect( rigDriver, &GenericRigDrv::rigIsReady, this, [this, newRigProfile, controlledRigModel]()
    {
        connected = true;

        // Change Assigned CW Key
        if ( !newRigProfile.assignedCWKey.isEmpty()
             && newRigProfile.assignedCWKey != " ")
        {
            qCDebug(runtime) << "Rig profile" << newRigProfile.profileName
                             << "requests CW keyer profile" << newRigProfile.assignedCWKey
                             << "output"
                             << CWKey::outputName(CWKey::intToOutputID(newRigProfile.cwKeyOutput));
            emit rigCWKeyOpenRequest(newRigProfile.assignedCWKey,
                                     newRigProfile.cwKeyOutput, newRigProfile.cwPTTTimingEnabled,
                                     newRigProfile.cwPTTLeadInMs.isNull() ? -1 : newRigProfile.cwPTTLeadInMs.toInt(),
                                     newRigProfile.cwPTTTailMs.isNull() ? -1 : newRigProfile.cwPTTTailMs.toInt());
        }

        rigStatus.profile = newRigProfile.profileName;
        rigStatus.cwPTTTimingEnabled = newRigProfile.cwPTTTimingEnabled;
        rigStatus.cwPTTLeadInMs = newRigProfile.cwPTTLeadInMs;
        rigStatus.cwPTTTailMs = newRigProfile.cwPTTTailMs;
        rigStatus.rxOffset = newRigProfile.ritOffset;
        rigStatus.txOffset = newRigProfile.xitOffset;
        rigStatus.backend = drvMapping.value(newRigProfile.driver).driverName;
        if ( newRigProfile.driver == HAMLIB_DRIVER
             && controlledRigModel != HamlibRigDrv::RIGCTLD_MODEL )
        {
            // Use the original model when local rig sharing substitutes NET rigctl.
            for ( const QPair<int, QString> &model : getModelList(HAMLIB_DRIVER) )
            {
                if ( model.first == controlledRigModel )
                {
                    rigStatus.modelName = model.second;
                    break;
                }
            }
        }
        rigStatus.isConnected = true;
        heartBeatTimer->start(HEARTBEATPERIOD);
        emit rigConnected();

        sendState();
    });

    if ( !rigDriver->open() )
    {
        emit rigErrorPresent(tr("Cannot open Rig"),
                             rigDriver->lastError());
        qWarning() << rigDriver->lastError();
        __closeRig();
        return;
    }
}

void Rig::close()
{
    FCT_IDENTIFICATION;

    QMetaObject::invokeMethod(this, &Rig::closeImpl, Qt::QueuedConnection);
}

void Rig::closeImpl()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;
    __closeRig();
}

void Rig::shutdownImpl()
{
    FCT_IDENTIFICATION;

    closeImpl();
    stopTimerImplt();
}

void Rig::__closeRig(const QString &preservedCWKeyProfile)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << preservedCWKeyProfile;

    if ( !rigDriver )
    {
        qCDebug(runtime) << "Driver is not active";
        return;
    }

    const RigProfile &connectedRigProfile = rigDriver->getCurrRigProfile();

    // Change Assigned CW Key
    if ( !connectedRigProfile.assignedCWKey.isEmpty()
         && connectedRigProfile.assignedCWKey != " ")
    {
        if ( connectedRigProfile.assignedCWKey == preservedCWKeyProfile )
        {
            qCDebug(runtime) << "Keeping CW keyer profile"
                             << connectedRigProfile.assignedCWKey
                             << "connected while switching rig profile from"
                             << connectedRigProfile.profileName << "to"
                             << RigProfilesManager::instance()->getCurProfile1().profileName;
        }
        else
        {
            qCDebug(runtime) << "Rig profile" << connectedRigProfile.profileName
                             << "requests closing CW keyer profile"
                             << connectedRigProfile.assignedCWKey;
            emit rigCWKeyCloseRequest(connectedRigProfile.assignedCWKey);
        }
    }

    rigStatus.isConnected = false;
    heartBeatTimer->stop();
    emitRigStatusChanged();
    rigStatus.clear();

    delete rigDriver;
    rigDriver = nullptr;
    connected = false;

    // Stop and cleanup rigctld if it was running
    if ( rigctldManager )
    {
        qCDebug(runtime) << "Stopping rigctld";
        rigctldManager->stop();
        delete rigctldManager;
        rigctldManager = nullptr;
    }

    emit rigDisconnected();
}

bool Rig::isRigConnected()
{
    FCT_IDENTIFICATION;

    return connected;
}

bool Rig::isMorseOverCatSupported()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return false;

    return rigDriver->isMorseOverCatSupported();
}

void Rig::setFrequency(double newFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << newFreq;

    setFrequency(VFO1, newFreq);
}

void Rig::setFrequency(VFOID vfoid, double newFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << vfoid << newFreq;

    if ( newFreq > 0.0 )
    {
        QMetaObject::invokeMethod(this, "setVFOFrequencyImpl",
                                  Qt::QueuedConnection,
                                  Q_ARG(VFOID, vfoid),
                                  Q_ARG(double, newFreq));
    }
}

void Rig::setSplit(bool enabled)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << enabled;

    QMetaObject::invokeMethod(this, "setSplitImpl",
                              Qt::QueuedConnection,
                              Q_ARG(bool, enabled));
}

void Rig::setVFOFrequencyImpl(VFOID vfoid, double newFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << vfoid << newFreq;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->setFrequency(vfoid, newFreq);
}

void Rig::setSplitImpl(bool enabled)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << enabled;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->setSplit(enabled);
}

void Rig::setRawMode(const QString& rawMode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << rawMode;

    if ( rawMode.isEmpty() )
        return;

    QMetaObject::invokeMethod(this, "setRawModeImpl",
                              Qt::QueuedConnection, Q_ARG(QString, rawMode));
}

void Rig::setRawModeImpl(const QString &rawMode)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << rawMode;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->setRawMode(rawMode);
}

void Rig::setMode(const QString &newMode, const QString &newSubMode, bool digiVariant)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << newMode << newSubMode << digiVariant;

    if ( newMode.isEmpty()
         && newSubMode.isEmpty() )
        return;

    QMetaObject::invokeMethod(this, "setModeImpl",
                              Qt::QueuedConnection, Q_ARG(QString, newMode), Q_ARG(QString, newSubMode), Q_ARG(bool, digiVariant));
}

void Rig::setModeImpl(const QString &newMode, const QString &newSubMode, bool digiVariant)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << newMode << newSubMode << digiVariant;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->setMode(newMode, newSubMode, digiVariant);
}

void Rig::setFrequencyAndMode(double frequency, const QString &mode,
                              const QString &subMode, bool digiVariant)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << frequency << mode << subMode << digiVariant;

    if ( frequency <= 0.0 )
        return;

    // Keep one tuning request together in the rig thread, including driver workarounds.
    QMetaObject::invokeMethod(this, "setFrequencyAndModeImpl", Qt::QueuedConnection,
                              Q_ARG(double, frequency), Q_ARG(QString, mode),
                              Q_ARG(QString, subMode), Q_ARG(bool, digiVariant));
}

void Rig::setFrequencyAndModeImpl(double frequency, const QString &mode,
                                  const QString &subMode, bool digiVariant)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << frequency << mode << subMode << digiVariant;

    MUTEXLOCKER;

    if ( rigDriver )
        rigDriver->setFrequencyAndMode(frequency, mode, subMode, digiVariant);
}

void Rig::setTuningFallbackMode(const QString &mode, const QString &subMode)
{
    FCT_IDENTIFICATION;

    Q_ASSERT( QThread::currentThread() == QCoreApplication::instance()->thread() );
    setTuningMode(mode, subMode, reportedTuningBandwidthHz);
}

void Rig::setTuningMode(const QString &mode, const QString &subMode, qint32 bandwidth)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << mode << subMode << bandwidth;

    Q_ASSERT( QThread::currentThread() == QCoreApplication::instance()->thread() );
    reportedTuningBandwidthHz = bandwidth;
    const qint32 effectiveBandwidth = (bandwidth > BANDWIDTH_UNKNOWN)
                                      ? bandwidth : getNormalBandwidth(mode, subMode);
    // The QSY Wipe threshold was determined experimentally. Offsets are compared in whole Hz.
    const qint32 toleranceHz = static_cast<qint32>(effectiveBandwidth / 1.5);
    if ( tuningToleranceHz == toleranceHz )
        return;
    tuningToleranceHz = toleranceHz;
    emit tuningToleranceChanged();
}

void Rig::setPTT(bool active)
{
    FCT_IDENTIFICATION;
    QMetaObject::invokeMethod(this, "setPTTImpl", Qt::QueuedConnection,
                              Q_ARG(bool, active));

}

void Rig::setPTTImpl(bool active)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << active;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->setPTT(active);
}

void Rig::setKeySpeed(qint16 wpm)
{
    FCT_IDENTIFICATION;

    QMetaObject::invokeMethod(this, "setKeySpeedImpl", Qt::QueuedConnection,
                              Q_ARG(qint16, wpm));
}

void Rig::setKeySpeedImpl(qint16 wpm)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << wpm;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->setKeySpeed(wpm);
}

void Rig::syncKeySpeed(qint16 wpm)
{
    FCT_IDENTIFICATION;

    QMetaObject::invokeMethod(this, "syncKeySpeedImpl", Qt::QueuedConnection,
                              Q_ARG(qint16, wpm));
}

void Rig::syncKeySpeedImpl(qint16 wpm)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << wpm;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->syncKeySpeed(wpm);
}

void Rig::sendMorse(const QString &text)
{
    FCT_IDENTIFICATION;

    if ( text.isEmpty() )
        return;

    QMetaObject::invokeMethod(this, "sendMorseImpl", Qt::QueuedConnection,
                              Q_ARG(QString, text));
}

void Rig::sendMorseImpl(const QString &text)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << text;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->sendMorse(text);
}

void Rig::stopMorse()
{
    FCT_IDENTIFICATION;

    QMetaObject::invokeMethod(this, "stopMorseImpl", Qt::QueuedConnection);
}

void Rig::stopMorseImpl()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->stopMorse();
}

void Rig::sendState()
{
    FCT_IDENTIFICATION;

    QMetaObject::invokeMethod(this, "sendStateImpl", Qt::QueuedConnection);
}

void Rig::sendStateImpl()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->sendState();
}

void Rig::sendDXSpot(DxSpot spot)
{
    FCT_IDENTIFICATION;

    QMetaObject::invokeMethod(this, "sendDXSpotImpl", Qt::QueuedConnection,
                              Q_ARG(DxSpot, spot));
}

void Rig::sendDXSpotImpl(const DxSpot &spot)
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return;

    rigDriver->sendDXSpot(spot);
}

GenericRigDrv *Rig::getDriver(const RigProfile &profile, qint32 controlledRigModel)
{
    FCT_IDENTIFICATION;

    //(if) for testing purpose
#if 1
    qCDebug(runtime) << profile.driver;

    switch ( profile.driver )
    {
    case Rig::HAMLIB_DRIVER:
        return new HamlibRigDrv(profile, controlledRigModel, this);
        break;
#ifdef Q_OS_WIN
    case Rig::OMNIRIG_DRIVER:
        return new OmnirigRigDrv(profile, this);
        break;
    case Rig::OMNIRIGV2_DRIVER:
        return new OmnirigV2RigDrv(profile, this);
        break;
#endif
    case Rig::TCI_DRIVER:
        return new TCIRigDrv(profile, this);
        break;

    case Rig::FLRIG_DRIVER:
        return new FlrigRigDrv(profile, this);
        break;

    default:
        qWarning() << "Unsupported Rig Driver " << profile.driver;
        return nullptr;
    }
#else
#ifdef Q_OS_WIN
    return new OmnirigV2Drv(profile, this);
#endif
    return new HamlibDrv(profile, this);
#endif
}

void Rig::emitRigStatusChanged()
{
    FCT_IDENTIFICATION;

    // it can happen especially with TCI that Rig received information,
    // emit signals but rig is not connected.
    if ( rigStatus.profile.isEmpty() )
        return;

    emit rigStatusChanged(rigStatus);
}

const QStringList Rig::getAvailableRawModes()
{
    FCT_IDENTIFICATION;

    MUTEXLOCKER;

    if ( ! rigDriver )
        return QStringList();

    return rigDriver->getAvailableModes();;
}

Rig::~Rig()
{
    FCT_IDENTIFICATION;

    if ( !rigDriver && !rigctldManager )
        return;

    if ( QThread::currentThread() == thread() )
    {
        __closeRig();
    }
    else
    {
        qCWarning(runtime) << "Skipping Rig shutdown from non-owner thread";
    }
}

void Rig::sendHeartBeat()
{
    FCT_IDENTIFICATION;

    // The functionality is similar to emitRigStatusChanged, but emits
    // a different signal to distinguish these two cases for future use.

    if ( !rigStatus.isConnected || rigStatus.profile.isEmpty() )
        return;

    emit rigStatusHeartBeat(rigStatus);
}
#undef MUTEXLOCKER
