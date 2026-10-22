#include <QtTest>
#include <QSqlDatabase>
#include <QSqlQuery>
#include "service/UploadSelection.h"

class UploadSelectionTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(":memory:");
        QVERIFY(db.open());
        QSqlQuery query;
        QVERIFY(query.exec("CREATE TABLE contacts (lotw_qsl_sent, eqsl_qsl_sent, "
                           "clublog_qso_upload_status, hrdlog_qso_upload_status, "
                           "qrzcom_qso_upload_status, prop_mode)"));
        QVERIFY(query.exec("CREATE TABLE contacts_autovalue (wavelog_qso_upload_status)"));
        QVERIFY(query.exec("INSERT INTO contacts DEFAULT VALUES"));
        QVERIFY(query.exec("INSERT INTO contacts_autovalue DEFAULT VALUES"));
    }

    void eligibility()
    {
        const QList<QVariant> statuses = {QVariant(), "Q", "m", "R", "N", "I", "Y", ""};
        for ( int id = 1; id <= 6; ++id )
        {
            const auto service = static_cast<UploadSelection::ServiceID>(id);
            for ( const QVariant &status : statuses )
            {
                QSqlQuery update;
                QVERIFY(update.prepare("UPDATE " + QString(id == 6 ? "contacts_autovalue" : "contacts")
                                       + " SET " + UploadSelection::statusField(service).section('.', -1) + " = ?"));
                update.addBindValue(status);
                QVERIFY(update.exec());
                for ( int flags = 0; flags < 16; ++flags )
                {
                    UploadSelection::Options options;
                    options.includeNo = flags & 1;
                    options.includeIgnored = flags & 2;
                    options.clearClublog = flags & 4;
                    options.reuploadWavelog = flags & 8;
                    const QString value = status.toString().toUpper();
                    bool expected = status.isNull() || value == "Q" || value == "R"
                                    || (value == "M" && (id != 6 || options.reuploadWavelog))
                                    || (value == "N" && options.includeNo)
                                    || (value == "I" && options.includeIgnored)
                                    || (value == "Y" && ((id == 3 && options.clearClublog)
                                                        || (id == 6 && options.reuploadWavelog)));
                    QSqlQuery query;
                    QVERIFY(query.exec("SELECT " + UploadSelection::ownCondition(service, options)
                                       + " FROM contacts CROSS JOIN contacts_autovalue"));
                    QVERIFY(query.next());
                    QCOMPARE(query.value(0).toBool(), expected);
                }
            }
        }
    }

    void lotwPropagation()
    {
        for ( const QString &mode : {QString(), QString("INTERNET"), QString("rpt"), QString("ECH"), QString("IRL"), QString("SAT")} )
        {
            QSqlQuery query;
            QVERIFY(query.prepare("UPDATE contacts SET lotw_qsl_sent = 'Q', prop_mode = ?"));
            query.addBindValue(mode);
            QVERIFY(query.exec());
            QVERIFY(query.exec("SELECT " + UploadSelection::ownCondition(UploadSelection::LOTWID)
                               + " FROM contacts"));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toBool(), mode.isEmpty() || mode == "SAT");
        }
    }

    void dependencies()
    {
        using S = UploadSelection;
        const QSet<S::ServiceID> all = {S::LOTWID, S::EQSLID, S::CLUBLOGID, S::HRDLOGID, S::QRZCOMID, S::WAVELOGID};
        QCOMPARE(S::selectedServices(all, {S::LOTWID}, {}), (QSet<S::ServiceID>{S::LOTWID, S::HRDLOGID, S::QRZCOMID}));
        QCOMPARE(S::selectedServices(all, {S::EQSLID}, {S::HRDLOGID}), (QSet<S::ServiceID>{S::EQSLID, S::QRZCOMID}));
        QCOMPARE(S::selectedServices(all, {S::CLUBLOGID}, {S::QRZCOMID}), (QSet<S::ServiceID>{S::CLUBLOGID}));
        QCOMPARE(S::selectedServices(all, {S::WAVELOGID}, {}), (QSet<S::ServiceID>{S::WAVELOGID}));
        QCOMPARE(S::selectedServices({S::QRZCOMID}, {S::LOTWID}, {}), (QSet<S::ServiceID>{}));
        QCOMPARE(S::selectedServices(all, {}, {}), (QSet<S::ServiceID>{}));
    }
};

QTEST_GUILESS_MAIN(UploadSelectionTest)
#include "tst_uploadselection.moc"
