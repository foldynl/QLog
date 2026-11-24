#ifndef QLOG_DATA_GRIDSTATUS_H
#define QLOG_DATA_GRIDSTATUS_H

#include <QStringList>

class QSqlQuery;
class QThread;

struct GridStatus
{
    bool read(QSqlQuery &query, const QThread *task = nullptr);

    QStringList confirmed;
    QStringList worked;
};

#endif // QLOG_DATA_GRIDSTATUS_H
