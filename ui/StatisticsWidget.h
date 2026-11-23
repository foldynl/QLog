#ifndef QLOG_UI_STATISTICSWIDGET_H
#define QLOG_UI_STATISTICSWIDGET_H

#include <QWidget>
#include <QSqlQuery>
#include <QPieSeries>
#include <QComboBox>
#include <QPointer>

#include "ui/MapPageController.h"
#include "core/LogLocale.h"

namespace Ui {
class StatisticsWidget;
}

#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
using namespace QtCharts;
#endif

class StatisticsWidget : public QWidget
{
    Q_OBJECT

public slots:
    void mainStatChanged(int);
    void dateRangeCheckBoxChanged(int);
    void changeTheme(int, bool isDark);
    void refreshWidget();

private slots:
    void refreshGraph();

public:
    explicit StatisticsWidget(QWidget *parent = nullptr);
    ~StatisticsWidget();

protected:
    bool event(QEvent *event) override;

private:

    void drawBarGraphs(const QString &title, QSqlQuery &query);
    void drawPieGraph(const QString &title, QPieSeries* series);
    void drawMyLocationsOnMap(QSqlQuery &query, bool centerMap);
    void drawPointsOnMap(QSqlQuery&);
    bool drawFilledGridsOnMap(QSqlQuery &query);
    void refreshCombos();
    void setSubTypesCombo(int mainTypeIdx);
    void refreshCombo(QComboBox * combo, const QString &sqlQeury);
    void initializeWidget();
    QString currentMapRenderKey(const QStringList &genericFilter) const;

private:
    Ui::StatisticsWidget *ui;
    QPointer<MapPageController> mapController;
    LogLocale locale;
    bool initialized = false;
    bool pendingRefresh = true;
    bool mapRenderDirty = true;
    QString mapRenderKey;


    // default statistics interval [in days]
    const int DEFAULT_STAT_RANGE = -1;

};

#endif // QLOG_UI_STATISTICSWIDGET_H
