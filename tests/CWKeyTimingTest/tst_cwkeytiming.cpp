#include <QtTest>
#include "cwkey/drivers/CWKey.h"

class CWKeyTimingTest : public QObject
{
    Q_OBJECT
private slots:
    void normalization()
    {
        bool enabled = true;
        QVariant lead = 100;
        QVariant tail = 50;
        QVERIFY(CWKey::normalizePTTTiming(CWKey::WINKEY_KEYER, enabled, lead, tail));
        QCOMPARE(lead.toInt(), 100);
        enabled = false;
        QVERIFY(CWKey::normalizePTTTiming(CWKey::WINKEY_KEYER, enabled, lead, tail));
        QVERIFY(lead.isNull());
        QVERIFY(tail.isNull());
        enabled = true;
        QVERIFY(!CWKey::normalizePTTTiming(CWKey::WINKEY_KEYER, enabled, lead, tail));
        lead = 0;
        tail = 0;
        QVERIFY(CWKey::normalizePTTTiming(CWKey::WINKEY_KEYER, enabled, lead, tail));
        QVERIFY(!lead.isNull());
        QCOMPARE(lead.toInt(), 0);
        lead = 40;
        tail = 100;
        QVERIFY(CWKey::normalizePTTTiming(CWKey::CWDAEMON_KEYER, enabled, lead, tail));
        QVERIFY(tail.isNull());
        lead = 100;
        QVERIFY(!CWKey::normalizePTTTiming(CWKey::CWDAEMON_KEYER, enabled, lead, tail));
        QCOMPARE(lead.toInt(), 100);
        const CWKey::CWKeyTypeID unsupported[] = {CWKey::DUMMY_KEYER, CWKey::MORSEOVERCAT, CWKey::FLDIGI_KEYER};
        for ( CWKey::CWKeyTypeID type : unsupported )
        {
            enabled = true;
            lead = 100;
            tail = 50;
            QVERIFY(CWKey::normalizePTTTiming(type, enabled, lead, tail));
            QVERIFY(!enabled);
            QVERIFY(lead.isNull());
            QVERIFY(tail.isNull());
        }
    }
    void limits()
    {
        QVERIFY(CWKey::isPTTTimingValid(CWKey::WINKEY_KEYER, 0, 0));
        QVERIFY(CWKey::isPTTTimingValid(CWKey::WINKEY_KEYER, 2500, 2500));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::WINKEY_KEYER, -1, 0));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::WINKEY_KEYER, 2501, 0));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::WINKEY_KEYER, 15, 0));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::WINKEY_KEYER, 0, 15));
        QVERIFY(CWKey::isPTTTimingValid(CWKey::CWDAEMON_KEYER, 0, 2500));
        QVERIFY(CWKey::isPTTTimingValid(CWKey::CWDAEMON_KEYER, 50, -1));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::CWDAEMON_KEYER, -1, 0));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::CWDAEMON_KEYER, 51, 0));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::FLDIGI_KEYER, 0, 0));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::MORSEOVERCAT, 0, 0));
        QVERIFY(!CWKey::isPTTTimingValid(CWKey::DUMMY_KEYER, 0, 0));
    }
};
QTEST_GUILESS_MAIN(CWKeyTimingTest)
#include "tst_cwkeytiming.moc"
