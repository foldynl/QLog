#ifndef QLOG_SERVICE_UPLOADSELECTION_H
#define QLOG_SERVICE_UPLOADSELECTION_H

#include <QCoreApplication>
#include <QSet>
#include <QString>

class UploadSelection
{
    Q_DECLARE_TR_FUNCTIONS(UploadSelection)
public:
    // Numeric IDs preserve the dialog's producer-before-consumer upload order.
    enum ServiceID
    {
        UNKNOWN = 0,
        LOTWID = 1,
        EQSLID = 2,
        CLUBLOGID = 3,
        HRDLOGID = 4,
        QRZCOMID = 5,
        WAVELOGID = 6
    };

    struct Options
    {
        bool includeNo = false;
        bool includeIgnored = false;
        bool clearClublog = false;
        bool reuploadWavelog = false;
    };

    static QString statusField(ServiceID service);
    static QString serviceKey(ServiceID service);
    static QString serviceName(ServiceID service);
    static QString ownCondition(ServiceID service);
    static QString ownCondition(ServiceID service, const Options &options);
    static QString callsignCondition();
    static QSet<ServiceID> selectedServices(const QSet<ServiceID> &selected,
                                          const QSet<ServiceID> &ownEligible,
                                          const QSet<ServiceID> &blocked);
};

#endif
