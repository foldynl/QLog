#ifndef QLOG_SERVICE_EQSL_EQSL_H
#define QLOG_SERVICE_EQSL_EQSL_H

#include <QObject>
#include <logformat/LogFormat.h>

#include "core/QSLStorage.h"
#include "service/GenericQSOUploader.h"
#include "service/GenericQSLDownloader.h"
#include "core/CredentialStore.h"

class QNetworkAccessManager;
class QNetworkReply;

class EQSLBase : public SecureServiceBase<EQSLBase>
{
protected:
    static const QString SECURE_STORAGE_KEY;

public:
    explicit EQSLBase() {};
    virtual ~EQSLBase() {};

    DECLARE_SECURE_SERVICE(EQSLBase);

    static const QString getUsername();
    static const QString getPasswd();
    static void saveUsernamePassword(const QString&, const QString&);
};

class EQSLUploader : public GenericQSOUploader, private EQSLBase
{
    Q_OBJECT
public:
    static QStringList uploadedFields;
    static QVariantMap generateUploadConfigMap(const QString qthProfile, bool disableQSLMSG, bool commentAsQSLMSG)
    {
        return QVariantMap({{"qthprofile", qthProfile},
                            {"disableqslmsg", disableQSLMSG},
                            {"commentasqslmsg", commentAsQSLMSG}});
    }

    explicit EQSLUploader(QObject *parent = nullptr);
    virtual ~EQSLUploader();

    virtual void uploadQSOList(const QList<QSqlRecord>& qsos, const QVariantMap &addlParams) override;
    const QString &getUploadSummary() const {return uploadSummary;}
    const QStringList &getUploadDetails() const {return uploadDetails;}

signals:
    void uploadProgress(int processed);

public slots:
    virtual void abortRequest() override;

protected:
    EQSLUploader(QObject *parent, QNetworkAccessManager *network);
    virtual const QSqlRecord stripRecord(const QSqlRecord &record) override;

private:
    enum UploadResult
    {
        ACCEPTED,
        DUPLICATE,
        REJECTED,
        FAILED
    };

    const QString UPLOAD_ADIF_PAGE = "https://www.eQSL.cc/qslcard/ImportADIF.cfm";
    QNetworkReply *currentReply;
    bool commentAsQSLMSG;
    bool disableqslmsg;
    QList<QSqlRecord> queuedContacts;
    int currentContactIndex = -1;
    int uploadedCount = 0;
    int duplicateCount = 0;
    int rejectedCount = 0;
    QString uploadUsername;
    QString uploadPassword;
    QString qthProfile;
    QString uploadSummary;
    QStringList uploadDetails;
    void uploadNextQSO();
    void finishUpload(const QString &error = QString());
    static UploadResult parseUploadResponse(QString response, QStringList &messages);
    virtual void processReply(QNetworkReply*) override;
};

class EQSLQSLDownloader : public GenericQSLDownloader, private EQSLBase
{
    Q_OBJECT

public:
    explicit EQSLQSLDownloader(QObject *parent = nullptr);
    virtual ~EQSLQSLDownloader();

    virtual void receiveQSL(const QDate &, bool, const QString &) override;
    void receiveQSL(const QDate &startDate, const QDate &endDate, const QString &qthNick);
    void getQSLImage(const QSqlRecord&);

signals:
    void QSLImageFound(QString);
    void QSLImageError(QString);

public slots:
    virtual void abortDownload() override;

private:
    QNetworkReply *currentReply;
    QSLStorage *qslStorage;
    QString downloadCallsign;
    bool aborted = false;
    const QString DOWNLOAD_1ST_PAGE = "https://www.eQSL.cc/qslcard/DownloadInBox.cfm";
    const QString DOWNLOAD_2ND_PAGE = "https://www.eQSL.cc/downloadedfiles/";
    const QString QSL_IMAGE_FILENAME_PAGE = "https://www.eQSL.cc/qslcard/GeteQSL.cfm";
    const QString QSL_IMAGE_DOWNLOAD_PAGE = "https://www.eQSL.cc";

    virtual void processReply(QNetworkReply* reply) override;
    void get(const QList<QPair<QString, QString> > &);
    void downloadADIF(const QString &);
    void downloadImage(const QString &, const QString &, const qulonglong);
    QString QSLImageFilename(const QSqlRecord &);
    bool isQSLImageInCache(const QSqlRecord &, QString &);
};

#endif // QLOG_SERVICE_EQSL_EQSL_H
