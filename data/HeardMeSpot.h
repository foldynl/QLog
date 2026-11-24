#ifndef QLOG_DATA_HEARDMESPOT_H
#define QLOG_DATA_HEARDMESPOT_H

#include <QString>
#include <QDateTime>

#include "data/Dxcc.h"

class HeardMeSpot
{
public:
    static constexpr int PSK_RETENTION_MINUTES = 45;
    static constexpr int RBN_RETENTION_MINUTES = 10;

    enum class DisplayGroup
    {
        PskReporter,
        CW,
        RTTY
    };

    QString callsign;
    QString locator;
    QString transmitterLocator;
    QString mode;
    QDateTime reportedAt;
    QDateTime transmittedAt;
    qint32 receiverDxcc = 0;
    double frequency = 0.0;
    qint32 report = 0;
    bool hasSnr = false;
    DxccStatus status = DxccStatus::UnknownStatus;
    qulonglong dupeCount = 0;
    DisplayGroup displayGroup = DisplayGroup::PskReporter;
};

#endif // QLOG_DATA_HEARDMESPOT_H
