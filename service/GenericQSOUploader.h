#ifndef QLOG_SERVICE_GENERICQSOUPLOADER_H
#define QLOG_SERVICE_GENERICQSOUPLOADER_H

#include <QObject>
#include <QSqlRecord>
#include <QNetworkAccessManager>

class GenericQSOUploader : public QObject
{
    Q_OBJECT
public:
    virtual void uploadQSOList(const QList<QSqlRecord>& qsos, const QVariantMap &addlParams) = 0;

signals:
    void uploadFinished();
    void uploadError(QString);
    void uploadedQSO(qulonglong qsoID, bool updateUploadDate = true);

public slots:
    virtual void abortRequest() = 0;

protected:
    // The uploader takes ownership of the supplied manager, which must live in the same thread.
    explicit GenericQSOUploader(const QStringList &uploadedFields, QObject *parent = nullptr,
                                QNetworkAccessManager *network = nullptr);

    virtual const QByteArray generateADIF(const QList<QSqlRecord> &qsos, QMap<QString,
                                          QString> *applTags = nullptr);
    virtual const QSqlRecord stripRecord(const QSqlRecord &inRecord);
    virtual void processReply(QNetworkReply *reply) = 0;
    QNetworkAccessManager* getNetworkAccessManager() {return nam;};

private:
    QNetworkAccessManager* nam;
    QStringList uploadedFields;
};

#endif // QLOG_SERVICE_GENERICQSOUPLOADER_H
