#include <QHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QThread>
#include "GridStatus.h"
#include "Gridsquare.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.data.gridstatus");

bool GridStatus::read(QSqlQuery &query, const QThread *task)
{
    FCT_IDENTIFICATION;

    confirmed.clear();
    worked.clear();
    if ( !query.isActive() )
        return false;

    // Both queries return locator and confirmation first. Online Map also supplies VUCC_GRIDS.
    const int vuccColumn = query.record().indexOf(QStringLiteral("vucc_grids"));
    QHash<QString, bool> squares;
    const auto merge = [&squares](const QString &key, bool isConfirmed)
    {
        bool &status = squares[key];
        status = status || isConfirmed;
    };

    while ( query.next() )
    {
        if ( task && task->isInterruptionRequested() )
            return false;

        const bool isConfirmed = query.value(1).toInt() > 0;
        const QString vuccGrids = vuccColumn < 0 ? QString() : query.value(vuccColumn).toString();
        // A valid VUCC_GRIDS list describes the full coverage of a boundary QSO.
        if ( !vuccGrids.isEmpty()
             && Gridsquare::gridVUCCRegEx().match(vuccGrids).capturedLength() == vuccGrids.size() )
        {
            for ( const QString &entry : vuccGrids.split(QLatin1Char(',')) )
                merge(entry.trimmed().left(4).toUpper(), isConfirmed);
            continue;
        }

        const Gridsquare grid = Gridsquare::mapDisplayGrid(query.value(0).toString());
        if ( grid.isValid() && grid.getGrid().size() >= 4 )
            merge(grid.getGrid().left(4), isConfirmed);
    }

    if ( query.lastError().isValid() )
        return false;
    for ( QHash<QString, bool>::const_iterator square = squares.constBegin(); square != squares.constEnd(); ++square )
        (square.value() ? confirmed : worked) << square.key();
    return true;
}
