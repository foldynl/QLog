#ifndef QLOG_SERVICE_QRZ_QRZ_H
#define QLOG_SERVICE_QRZ_QRZ_H

#include <QObject>
#include <QString>
#include <QSqlRecord>
#include "service/GenericCallbook.h"
#include "service/GenericQSOUploader.h"
#include "core/CredentialStore.h"

class QNetworkAccessManager;
class QNetworkReply;

class QRZBase : public SecureServiceBase<QRZBase>
{
protected:
    const static QString SECURE_STORAGE_KEY;
    const static QString SECURE_STORAGE_API_KEY;
    const static QString CONFIG_USERNAME_API_CONST;

public:
    explicit QRZBase() {};
    virtual ~QRZBase() {};

    DECLARE_SECURE_SERVICE(QRZBase);

    static const QString getUsername();
    static const QString getPasswd(const QString &username);
    static void saveUsernamePassword(const QString&, const QString&);
    static QString getInternalAPIUsername();
    static const QString getLogbookAPIKey(const QString& username);
    static const QStringList getLogbookAPIAddlCallsigns();
    static void setLogbookAPIAddlCallsigns(const QStringList &list);
    static void saveLogbookAPIKey(const QString& newKey, const QString &username);
};

class QRZCallbook : public GenericCallbook, private QRZBase
{
    Q_OBJECT

public:
    const static QString CALLBOOK_NAME;

    explicit QRZCallbook(QObject *parent = nullptr);

    QString getDisplayName() override;

public slots:
    virtual void queryCallsign(const QString &callsign) override;

protected:
    virtual void processReply(QNetworkReply* reply) override;

private:
    QString sessionId;
    bool incorrectLogin;
    QString lastSeenPassword;
    const QString API_URL = "https://xmldata.qrz.com/xml/current/";

    void authenticate();
};

class QRZUploader : public GenericQSOUploader, private QRZBase
{
    Q_OBJECT

public:
    explicit QRZUploader(QObject *parent = nullptr);
    virtual ~QRZUploader();

    void uploadContact(const QSqlRecord &record);
    virtual void uploadQSOList(const QList<QSqlRecord>& qsos, const QVariantMap &addlParams) override;

public slots:
    virtual void abortRequest() override;

protected:
    virtual void processReply(QNetworkReply* reply) override;

private:
    QNetworkReply *currentReply;
    QList<QSqlRecord> queuedContacts4Upload;
    QStringList addlCallsign;
    bool cancelUpload;
    const QString API_LOGBOOK_URL = "https://logbook.qrz.com/api";

    void actionInsert(const QString &logbookAPIKey, QByteArray& data, const QString &insertPolicy);
    QMap<QString, QString> parseActionResponse(const QString&) const;
};

#endif // QLOG_SERVICE_QRZ_QRZ_H
