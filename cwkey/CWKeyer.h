#ifndef QLOG_CWKEY_CWKEYER_H
#define QLOG_CWKEY_CWKEYER_H

#include <QObject>

#include "cwkey/drivers/CWKey.h"
#include "data/CWKeyProfile.h"

class CWKeyer : public QObject
{
    Q_OBJECT

public:
    static CWKeyer* instance()
    {
        static CWKeyer instance;
        return &instance;
    };
    void stopTimer();

signals:
    void cwKeyerError(QString, QString);
    void cwKeyConnected(QString);
    void cwKeyDisconnected();
    void cwKeyWPMChanged(qint32);
    void cwKeyEchoText(QString);
    void cwKeyPaddleBreakIn();
    void cwKeyHWButton(int);
    void cwKeyHWHaltPressed();

public slots:
    void start();
    void update();
    void open();
    void open(qint32 cwKeyOutput);
    void open(const CWKeyProfile &profile,
              qint32 cwKeyOutput,
              bool timingEnabled,
              qint32 leadInMs,
              qint32 tailMs);
    void close();
    void shutdown();
    bool canStopSending();
    bool canEchoChar();
    bool rigMustConnected();
    bool canSetSpeed();

    void setSpeed(const qint16 wpm);
    void sendText(const QString&);
    void immediatelyStop();

private slots:
    void openImpl(const CWKeyProfile &profile, qint32 cwKeyOutput);
    void closeImpl();
    void shutdownImpl();
    void setSpeedImpl(const qint16 wpm);
    void sendTextImpl(const QString&);
    void immediatelyStopImpl();
    void stopTimerImplt();
    void keyErrorHandler(const QString&, const QString&);
    void cwKeyWPMChangedHandler(qint32);
    void cwKeyEchoTextHandler(const QString&);
    void cwKeyHWButton1PressedHandler();
    void cwKeyHWButton2PressedHandler();
    void cwKeyHWButton3PressedHandler();
    void cwKeyHWButton4PressedHandler();

private:
    static const int SHUTDOWN_TIMEOUT_MS = 5000;

    explicit CWKeyer(QObject *parent = nullptr);
    ~CWKeyer();

    void __closeCWKey();
    void __openCWKey(const CWKeyProfile &profile, CWKey::CWKeyOutputID cwKeyOutput);
    bool applyPTTTiming(CWKey::CWKeyTypeID type);
    bool timingEnabled = false;
    qint32 leadInMs = 0;
    qint32 tailMs = 0;
    bool setCWKeyOutput(CWKey::CWKeyOutputID cwKeyOutput);

    CWKey *cwKey;
    CWKeyProfile connectedCWKeyProfile;
    CWKey::CWKeyOutputID connectedCWKeyOutput;
    QMutex cwKeyLock;
    QTimer* timer;
};

#endif // QLOG_CWKEY_CWKEYER_H
