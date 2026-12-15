#ifndef RIG_DRIVERS_HAMLIBRIGDRV_H
#define RIG_DRIVERS_HAMLIBRIGDRV_H

#include <QObject>
#include <QTimer>
#include <hamlib/rig.h>

#include "GenericRigDrv.h"
#include "rig/RigCaps.h"
#include "rig/drivers/HamlibCompat.h"

class HamlibRigDrv : public GenericRigDrv
{
public:
    static QList<QPair<int, QString>> getModelList();
    static QList<QPair<QString, QString> > getPTTTypeList();
    static RigCaps getCaps(int model);
    static int RIGCTLD_MODEL;
    static int DUMMY_MODEL;
    static bool isSmartSDRSlice(const struct rig_caps *caps);
    static bool isCIVAddrRig(const struct rig_caps *caps);
    explicit HamlibRigDrv(const RigProfile &profile,
                          qint32 controlledRigModel,
                          QObject *parent = nullptr);
    virtual ~HamlibRigDrv();

    virtual bool open() override;
    virtual bool isMorseOverCatSupported() override;
    virtual QStringList getAvailableModes() override;

    virtual void setFrequency(double) override;
    virtual void setFrequency(VFOID, double) override;
    virtual void setSplit(bool) override;
    virtual void setRawMode(const QString &) override;
    virtual void setMode(const QString &, const QString &, bool) override;
    virtual void setFrequencyAndMode(double, const QString &, const QString &, bool) override;
    virtual void setPTT(bool) override;
    virtual void setKeySpeed(qint16 wpm) override;
    virtual void syncKeySpeed(qint16 wpm) override;
    virtual void sendMorse(const QString &) override;
    virtual void stopMorse() override;
    virtual void sendState() override;
    virtual void stopTimers() override;
    virtual void sendDXSpot(const DxSpot &spot) override;

private slots:
    void checkRigStateChange();
    void checkErrorCounter();

private:
    friend class RigReportingTest;


// https://github.com/Hamlib/Hamlib/issues/1647
// use a newer HAMLIB API rig_list_foreach_model from 4.2
#if HAMLIB_VERSION >= HAMLIB_VERSION_CHECK(4,2,0)
    static int addRig (const rig_model_t rigModel, void *data);
#else
    static int addRig(const rig_caps *caps, void* data);
#endif
    void checkPTTChange();
    bool checkFreqChange();
    bool checkModeChange();
    void checkVFOChange();
    void checkSplitChange();
    void checkPWRChange();
    void checkRITChange();
    void checkXITChange();
    void checkKeySpeedChange();
    void checkChanges();

    double getRITFreq();
    void setRITFreq(double);
    double getXITFreq();
    void setXITFreq(double);

    void __setKeySpeed(qint16 wpm);
    void __setMode(rmode_t newModeID);
    QString getRawMode(const QString &mode, const QString &subMode, bool digiVariant) const;
    void commandSleep();
    bool isRigRespOK(int errorStatus,
                     const QString &errorName,
                     bool emitError = true);

    const QString getModeNormalizedText(const rmode_t mode,
                                        QString &submode) const;
    const QString hamlibMode2String(const rmode_t mode) const;
    const QString hamlibVFO2String(const vfo_t vfo) const;
    static QString hamlibFlowControl2String(serial_handshake_e flowControl);
    static QString hamlibParity2String(serial_parity_e parity);
    static QString hamlibPTTType2String(ptt_type_t pttType);
    vfo_t getTxVfo() const;
    serial_handshake_e stringToHamlibFlowControl(const QString &in_flowcontrol);
    serial_parity_e stringToHamlibParity(const QString &in_parity);
    serial_control_state_e stringToHamlibSerialSignal(const QString &signalString);
    QString hamlibErrorString(int);
    const qint32 controlledRigModel;
    RIG* rig;
    QTimer timer;
    QTimer errorTimer;
    quint32 SmartSDRSpotCounter;
    bool forceSendState;
    bool currPTT;
    double currFreq;
    double freqRequested; // last frequency QLog asked for, 0 once the operator tuned away
    pbwidth_t currPBWidth;
    rmode_t currModeId;
    vfo_t currVFO;
    unsigned int currPWR;
    double currRIT;
    double currXIT;
    // A successful first zero must be emitted even after the initial read failed.
    bool powerKnown;
    bool ritKnown;
    bool xitKnown;
    unsigned int keySpeed;
    bool morseOverCatSupported;
    bool currSplitEnabled;
    bool futureSplit;
    double currTxFreq;
    QMutex drvLock;
    QHash<QString, QString>postponedErrors;
    QStringList modeList;
};

#endif // RIG_DRIVERS_HAMLIBRIGDRV_H
