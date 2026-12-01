#include <QDebug>
#include <QColor>
#include <QMessageBox>
#include <QFontMetrics>
#include <QActionGroup>
#include <QAbstractItemView>
#include <QToolTip>
#include <QCursor>
#include <QPersistentModelIndex>
#include <QScrollBar>
#include <QPainter>
#include <QStyle>

#ifdef Q_OS_WIN
#include <Ws2tcpip.h>
#include <winsock2.h>
#include <Mstcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#endif
#include <QMenu>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>

#include "DxWidget.h"
#include "ui_DxWidget.h"
#include "data/Data.h"
#include "DxFilterDialog.h"
#include "core/debug.h"
#include "data/StationProfile.h"
#include "data/WCYSpot.h"
#include "data/WWVSpot.h"
#include "data/ToAllSpot.h"
#include "ui/ColumnSettingDialog.h"
#include "ui/component/StyleItemDelegate.h"
#include "core/CredentialStore.h"
#include "ui/InputPasswordDialog.h"
#include "ui/SpotCommentDialog.h"
#include "data/BandPlan.h"
#include "rig/macros.h"
#include "data/Callsign.h"
#include "core/LogParam.h"
#include "core/MacroExpander.h"
#include "core/PotaQE.h"

#define CONSOLE_VIEW 4
#define NUM_OF_RECONNECT_ATTEMPTS 3
#define RECONNECT_TIMEOUT 10000

MODULE_IDENTIFICATION("qlog.ui.dxwidget");

class DxSpotDelegate : public HoverRowDelegate<>
{
public:
    explicit DxSpotDelegate(QTableView *table) : HoverRowDelegate<>(table) {}

    void shiftStripePattern(int rows)
    {
        if ( rows % 2 )
            invertStripes = !invertStripes;
    }

    void resetStripePattern()
    {
        invertStripes = false;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        if ( !invertStripes )
        {
            HoverRowDelegate<>::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem adjusted(option);
        adjusted.features ^= QStyleOptionViewItem::Alternate;
        // QTableView paints the row background before calling the delegate.
        painter->fillRect(adjusted.rect, adjusted.palette.brush(
            adjusted.features.testFlag(QStyleOptionViewItem::Alternate) ? QPalette::AlternateBase : QPalette::Base));
        QStyle *style = adjusted.widget ? adjusted.widget->style() : QApplication::style();
        style->drawPrimitive(QStyle::PE_PanelItemViewRow, &adjusted, painter, adjusted.widget);
        HoverRowDelegate<>::paint(painter, adjusted, index);
    }

private:
    bool invertStripes = false;
};

QString dxClusterDefaultUsername()
{
    const StationProfile &profile = StationProfilesManager::instance()->getCurProfile1();
    return profile.callsign.toLower();
}

class DxClusterCredentials : public SecureServiceBase<DxClusterCredentials>
{
public:
    DxClusterCredentials() = default;
    ~DxClusterCredentials() override = default;

    DECLARE_SECURE_SERVICE(DxClusterCredentials);

    static QString loadPasswd(const DxServerString &server)
    {
        if (!server.isValid())
            return QString();

        return SecureServiceBase<DxClusterCredentials>::getPassword(server.getPasswordStorageKey(),
                                                                    server.getUsername());
    }

    static void storePasswd(const DxServerString &server, const QString &password)
    {
        if (!server.isValid() || password.isEmpty())
            return;

        SecureServiceBase<DxClusterCredentials>::savePassword(server.getPasswordStorageKey(),
                                                              server.getUsername(),
                                                              password);
    }

    static void removePasswd(const DxServerString &server)
    {
        if (!server.isValid())
            return;

        SecureServiceBase<DxClusterCredentials>::deletePassword(server.getPasswordStorageKey(),
                                                                server.getUsername());
    }

    static void refreshDescriptorCache(const QStringList &serverStrings,
                                       const QString &defaultUsername);

private:
    static QMutex cacheMutex;
    static QList<CredentialDescriptor> descriptorCache;
};

REGISTRATION_SECURE_SERVICE(DxClusterCredentials);

QMutex DxClusterCredentials::cacheMutex;
QList<CredentialDescriptor> DxClusterCredentials::descriptorCache;

void DxClusterCredentials::registerCredentials()
{
    CredentialRegistry::instance().add(QStringLiteral("DXCluster"), []() {
        QMutexLocker locker(&cacheMutex);
        return descriptorCache;
    });
}

void DxClusterCredentials::refreshDescriptorCache(const QStringList &serverStrings,
                                                  const QString &defaultUsername)
{
    QList<CredentialDescriptor> descriptors;
    descriptors.reserve(serverStrings.size());

    for (const QString &serverString : serverStrings)
    {
        DxServerString server(serverString, defaultUsername);

        if (!server.isValid())
            continue;

        const QString storageKey = server.getPasswordStorageKey();
        const QString username = server.getUsername();

        if (storageKey.isEmpty() || username.isEmpty())
            continue;

        const QString usernameCopy = username;
        descriptors.append({ storageKey, [usernameCopy]() { return usernameCopy; } });
    }

    QMutexLocker locker(&cacheMutex);
    descriptorCache = descriptors;
}

int DxTableModel::rowCount(const QModelIndex&) const
{
    return dxData.count();
}

int DxTableModel::columnCount(const QModelIndex&) const
{
    return 11;
}

QVariant DxTableModel::data(const QModelIndex& index, int role) const
{
    const DxSpot &spot = dxData.at(index.row());
    if ( role == Qt::DisplayRole )
    {
        switch ( index.column() )
        {
        case 0:
            return locale.toString(spot.dateTime, locale.formatTimeLongWithoutTZ());
        case 1:
            return spot.callsign;
        case 2:
            return QString::number(spot.freq, 'f', 4);
        case 3:
            return spot.modeGroupString;
        case 4:
            return spot.spotter;
        case 5:
            return spot.comment;
        case 6:
            return spot.dxcc.cont;
        case 7:
            return spot.dxcc_spotter.cont;
        case 8:
            return spot.band;
        case 9:
            return spot.memberList2StringList().join(", ");
        case 10:
            return QCoreApplication::translate("DBStrings", spot.dxcc.country.toUtf8().constData());
        default:
            return QVariant();
        }
    }
    else if (index.column() == 1 && role == Qt::BackgroundRole)
    {
        return Data::statusToColor(spot.status, spot.dupeCount, QColor(Qt::transparent));
    }
    else if (index.column() == 1 && role == Qt::ForegroundRole)
    {
        return Data::textColorForBackground(Data::statusToColor(spot.status,
                                                                spot.dupeCount,
                                                                QColor(Qt::transparent)));
    }
    else if (index.column() == 1 && role == Qt::ToolTipRole)
    {
        return QCoreApplication::translate("DBStrings", spot.dxcc.country.toUtf8().constData()) + " [" + Data::statusToText(spot.status) + "]";
    }
    return QVariant();
}

QVariant DxTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal) return QVariant();

    switch ( section )
    {
    case 0: return tr("Time");
    case 1: return tr("Callsign");
    case 2: return tr("Frequency");
    case 3: return tr("Mode");
    case 4: return tr("Spotter");
    case 5: return tr("Comment");
    case 6: return tr("Continent");
    case 7: return tr("Spotter Continent");
    case 8: return tr("Band");
    case 9: return tr("Member");
    case 10: return tr("Country");

    default: return QVariant();
    }
}

bool DxTableModel::addEntry(const DxSpot &entry, bool deduplicate,
                            qint16 dedup_interval, double dedup_freq_tolerance)
{
    bool shouldInsert = true;
    if ( deduplicate )
    {
        for (const DxSpot &record : static_cast<const QList<DxSpot>&>(dxData))
        {
            if ( record.dateTime.secsTo(entry.dateTime) > dedup_interval )
                break;

            if ( record.callsign == entry.callsign
                 && qAbs(MHz2Hz(record.freq) - MHz2Hz(entry.freq))
                    < dedup_freq_tolerance * 1000.0 )
            {
                qCDebug(runtime) << "Duplicate spot" << record.callsign << record.freq <<  entry.callsign << entry.freq;
                shouldInsert = false;
                break;
            }
        }
    }

    if ( shouldInsert )
    {
        beginInsertRows(QModelIndex(), 0, 0);
        dxData.prepend(entry);
        endInsertRows();
    }

    return shouldInsert;
}

void DxTableModel::clear()
{
    beginResetModel();
    dxData.clear();
    endResetModel();
}

void DxTableModel::refreshStatusColors()
{
    if ( dxData.isEmpty() )
        return;

    emit dataChanged(createIndex(0, 1),
                     createIndex(dxData.size() - 1, 1),
                     {Qt::BackgroundRole, Qt::ForegroundRole});
}

void DxTableModel::recalculateDxccStatus()
{
    if ( dxData.isEmpty() )
        return;

    const bool satellite = Data::instance()->isSatelliteDxccContext();

    for ( DxSpot &spot : dxData )
    {
        spot.status = Data::instance()->currentDxccStatus(spot.dxcc.dxcc,
                                                          spot.band,
                                                          spot.modeGroupString);
        spot.dxccStatusSatellite = satellite;
    }

    emit dataChanged(createIndex(0, 1),
                     createIndex(dxData.size() - 1, 1),
                     {Qt::BackgroundRole, Qt::ForegroundRole, Qt::ToolTipRole});
}

void DxTableModel::updateSpotsStatusWhenQSOAdded(const QSqlRecord &record)
{
    const qint32 dxcc = record.value("dxcc").toInt();
    const QString &band = record.value("band").toString();
    const QString &dxccModeGroup = BandPlan::modeToDXCCModeGroup(record.value("mode").toString());
    const QString &callsign = record.value("callsign").toString();
    const QString &propMode = record.value("prop_mode").toString();
    const bool satellite = Data::instance()->isSatelliteDxccContext();
    int changedRangeStart = -1;

    for ( int row = 0; row < dxData.size(); ++row )
    {
        DxSpot &spot = dxData[row];
        const DxccStatus oldStatus = spot.status;
        const qulonglong oldDupeCount = spot.dupeCount;

        if ( spot.dxcc.dxcc == dxcc )
        {
            const QString &spotDxccModeGroup =
                spot.modeGroupString == BandPlan::MODE_GROUP_STRING_FTx
                ? BandPlan::MODE_GROUP_STRING_DIGITAL
                : spot.modeGroupString;

            spot.status = Data::instance()->currentDxccNewStatusWhenQSOAdded(
                              spot.status,
                              spot.dxccStatusSatellite,
                              spot.dxcc.dxcc,
                              spot.band,
                              spotDxccModeGroup,
                              dxcc,
                              band,
                              dxccModeGroup,
                              propMode);
            spot.dxccStatusSatellite = satellite;
        }

        if ( spot.callsign == callsign )
        {
            spot.dupeCount = Data::dupeNewCountWhenQSOAdded(spot.dupeCount,
                                                            spot.band,
                                                            spot.modeGroupString,
                                                            band,
                                                            dxccModeGroup);
        }

        const bool changed = spot.status != oldStatus || spot.dupeCount != oldDupeCount;
        if ( changed && changedRangeStart < 0 )
        {
            changedRangeStart = row;
        }
        else if ( !changed && changedRangeStart >= 0 )
        {
            emit dataChanged(createIndex(changedRangeStart, 1),
                             createIndex(row - 1, 1),
                             {Qt::BackgroundRole, Qt::ForegroundRole, Qt::ToolTipRole});
            changedRangeStart = -1;
        }
    }

    if ( changedRangeStart >= 0 )
    {
        emit dataChanged(createIndex(changedRangeStart, 1),
                         createIndex(dxData.size() - 1, 1),
                         {Qt::BackgroundRole, Qt::ForegroundRole, Qt::ToolTipRole});
    }
}

void DxTableModel::updateSpotsDxccStatus(const QSet<uint> &entities)
{
    if ( entities.isEmpty() )
        return;

    const bool satellite = Data::instance()->isSatelliteDxccContext();
    int firstChangedRow = -1;
    int lastChangedRow = -1;

    for ( int row = 0; row < dxData.size(); ++row )
    {
        DxSpot &spot = dxData[row];

        if ( !entities.contains(spot.dxcc.dxcc) )
            continue;

        spot.status = Data::instance()->currentDxccStatus(spot.dxcc.dxcc,
                                                          spot.band,
                                                          spot.modeGroupString);
        spot.dxccStatusSatellite = satellite;

        if ( firstChangedRow < 0 )
            firstChangedRow = row;
        lastChangedRow = row;
    }

    if ( firstChangedRow >= 0 )
    {
        emit dataChanged(createIndex(firstChangedRow, 1),
                         createIndex(lastChangedRow, 1),
                         {Qt::BackgroundRole, Qt::ForegroundRole, Qt::ToolTipRole});
    }
}

int WCYTableModel::rowCount(const QModelIndex&) const
{
    return wcyData.count();
}

int WCYTableModel::columnCount(const QModelIndex&) const
{
    return 9;
}

QVariant WCYTableModel::data(const QModelIndex& index, int role) const
{
    if ( role == Qt::DisplayRole )
    {
        const WCYSpot &spot = wcyData.at(index.row());

        switch ( index.column() )
        {
        case 0:
            return locale.toString(spot.time, locale.formatTimeLongWithoutTZ());
        case 1:
            return spot.KIndex;
        case 2:
            return spot.expK;
        case 3:
            return spot.AIndex;
        case 4:
            return spot.RIndex;
        case 5:
            return spot.SFI;
        case 6:
            return spot.SA;
        case 7:
            return spot.GMF;
        case 8:
            return spot.Au;
        default:
            return QVariant();
        }
    }
    return QVariant();
}

QVariant WCYTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal) return QVariant();

    switch ( section )
    {
    case 0: return tr("Time");
    case 1: return tr("K");
    case 2: return tr("expK");
    case 3: return tr("A");
    case 4: return tr("R");
    case 5: return tr("SFI");
    case 6: return tr("SA");
    case 7: return tr("GMF");
    case 8: return tr("Au");

    default: return QVariant();
    }
}

void WCYTableModel::addEntry(const WCYSpot &entry)
{
    beginInsertRows(QModelIndex(), 0, 0);
    wcyData.prepend(entry);
    endInsertRows();
}

void WCYTableModel::clear()
{
    beginResetModel();
    wcyData.clear();
    endResetModel();
}

int WWVTableModel::rowCount(const QModelIndex&) const
{
    return wwvData.count();
}

int WWVTableModel::columnCount(const QModelIndex&) const
{
    return 5;
}

QVariant WWVTableModel::data(const QModelIndex& index, int role) const
{

    if ( role == Qt::DisplayRole )
    {
        const WWVSpot &spot = wwvData.at(index.row());

        switch ( index.column() )
        {
        case 0:
            return locale.toString(spot.time, locale.formatTimeLongWithoutTZ());
        case 1:
            return spot.SFI;
        case 2:
            return spot.AIndex;
        case 3:
            return spot.KIndex;
        case 4:
            return spot.info1 + " " + QChar(0x2192) + " " + spot.info2;
        default:
            return QVariant();
        }
    }
    return QVariant();
}

QVariant WWVTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal) return QVariant();

    switch ( section )
    {
    case 0: return tr("Time");
    case 1: return tr("SFI");
    case 2: return tr("A");
    case 3: return tr("K");
    case 4: return tr("Info");

    default: return QVariant();
    }
}

void WWVTableModel::addEntry(const WWVSpot &entry)
{
    beginInsertRows(QModelIndex(), 0, 0);
    wwvData.prepend(entry);
    endInsertRows();
}

void WWVTableModel::clear()
{
    beginResetModel();
    wwvData.clear();
    endResetModel();
}

int ToAllTableModel::rowCount(const QModelIndex&) const
{
    return toAllData.count();
}

int ToAllTableModel::columnCount(const QModelIndex&) const
{
    return 3;
}

QVariant ToAllTableModel::data(const QModelIndex& index, int role) const
{

    if ( role == Qt::DisplayRole )
    {
        const ToAllSpot &spot = toAllData.at(index.row());

        switch (index.column()) {
        case 0:
            return locale.toString(spot.time, locale.formatTimeLongWithoutTZ());
        case 1:
            return spot.spotter;
        case 2:
            return spot.message;
        default:
            return QVariant();
        }
    }
    return QVariant();
}

QVariant ToAllTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal) return QVariant();

    switch ( section )
    {
    case 0: return tr("Time");
    case 1: return tr("Spotter");
    case 2: return tr("Message");

    default: return QVariant();
    }
}

void ToAllTableModel::addEntry(const ToAllSpot &entry)
{
    beginInsertRows(QModelIndex(), 0, 0);
    toAllData.prepend(entry);
    endInsertRows();
}

void ToAllTableModel::clear()
{
    beginResetModel();
    toAllData.clear();
    endResetModel();
}

/****************************************************/
DxWidget::DxWidget(QWidget *parent) :
    QWidget(parent),
    socket(nullptr),
    ui(new Ui::DxWidget),
    deduplicateSpots(false),
    commandsMenu(new QMenu(this)),
    reconnectAttempts(0),
    connectionState(DISCONNECTED),
    connectedServerString(nullptr),
    trendBandList({"6m", "10m", "12m", "15m", "17m", "20m", "30m", "40m", "60m", "80m", "160m"}),
    trendTableCornerLabel(nullptr),
    newContactWidget(nullptr)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);

    ui->commandEdit->addAction(ui->actionCommandWarning, QLineEdit::LeadingPosition);
    ui->actionCommandWarning->setVisible(false);
    connect(ui->commandEdit, &QLineEdit::textChanged, this, [this](const QString &text)
    {
        if ( text.isEmpty() && ui->actionCommandWarning->isVisible() )
            setCommandWarning(QString());
    });

    setSearchClosed();

    ui->serverSelect->setStyleSheet(QStringLiteral("QLineEdit {color: red}"));

    wcyTableModel = new WCYTableModel(this);
    wwvTableModel = new WWVTableModel(this);
    toAllTableModel = new ToAllTableModel(this);

    dxTableProxyModel = new SearchFilterProxyModel(ui->dxTable);
    dxTableModel = new DxTableModel(dxTableProxyModel);
    dxTableProxyModel->setSourceModel(dxTableModel);

    QAction *separator = new QAction(this);
    separator->setSeparator(true);

    ui->dxTable->setModel(dxTableProxyModel);
    DxSpotDelegate *dxDelegate = new DxSpotDelegate(ui->dxTable);
    ui->dxTable->setItemDelegate(dxDelegate);
    connect(dxTableProxyModel, &QAbstractItemModel::modelReset, dxDelegate, &DxSpotDelegate::resetStripePattern);
    ui->dxTable->installEventFilter(this);
    ui->dxTable->addAction(ui->actionFilter);
    ui->dxTable->addAction(ui->actionSearch);
    ui->dxTable->addAction(ui->actionDisplayedColumns);
    ui->dxTable->addAction(ui->actionClear);
    ui->dxTable->addAction(separator);
    ui->dxTable->addAction(ui->actionKeepSpots);
    ui->dxTable->hideColumn(6);  //continent
    ui->dxTable->hideColumn(7);  //spotter continen
    ui->dxTable->hideColumn(8);  //band
    ui->dxTable->hideColumn(9);  //Memberships
    ui->dxTable->hideColumn(10); //Country
    ui->dxTable->horizontalHeader()->setSectionsMovable(true);

    ui->wcyTable->setModel(wcyTableModel);
    ui->wcyTable->addAction(ui->actionDisplayedColumns);
    ui->wcyTable->addAction(ui->actionClear);
    ui->wcyTable->horizontalHeader()->setSectionsMovable(true);

    ui->wwvTable->setModel(wwvTableModel);
    ui->wwvTable->addAction(ui->actionDisplayedColumns);
    ui->wwvTable->addAction(ui->actionClear);
    ui->wwvTable->horizontalHeader()->setSectionsMovable(true);

    ui->toAllTable->setModel(toAllTableModel);
    ui->toAllTable->addAction(ui->actionDisplayedColumns);
    ui->toAllTable->addAction(ui->actionClear);
    ui->toAllTable->horizontalHeader()->setSectionsMovable(true);

    ui->trendTable->setRowCount(trendBandList.size());
    ui->trendTable->setColumnCount(Data::getContinentList().size());
    ui->trendTable->setHorizontalHeaderLabels(Data::getContinentList());
    ui->trendTable->setVerticalHeaderLabels(trendBandList);
    ui->trendTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->trendTable->verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);

    moderegexp.setPatternOptions(QRegularExpression::CaseInsensitiveOption);
    contregexp.setPatternOptions(QRegularExpression::CaseInsensitiveOption);
    spottercontregexp.setPatternOptions(QRegularExpression::CaseInsensitiveOption);
    bandregexp.setPatternOptions(QRegularExpression::CaseInsensitiveOption);

    reloadSetting();
    serverSelectSetup();

    commandsMenu->addAction(ui->actionSpotQSO);
    commandsMenu->addAction(ui->actionSpotComment);
    commandsMenu->addSeparator();
    commandsMenu->addAction(ui->actionShowWCY);
    commandsMenu->addAction(ui->actionShowWWV);
    ui->commandButton->setMenu(commandsMenu);
    ui->commandButton->setDefaultAction(ui->actionSpotQSO);
    ui->commandButton->setEnabled(false);
    ui->commandButton->installEventFilter(this);
    connect(commandsMenu, &QMenu::aboutToShow, this, &DxWidget::updateSpotAction);
    updateSpotAction();

    QMenu *mainWidgetMenu = new QMenu(this);
    mainWidgetMenu->addAction(ui->actionDeleteServer);
    mainWidgetMenu->addAction(ui->actionForgetPassword);
    mainWidgetMenu->addAction(ui->actionSpotComment);
    mainWidgetMenu->addAction(ui->actionCommentTakeover);
    mainWidgetMenu->addSeparator();
    mainWidgetMenu->addAction(ui->actionConnectOnStartup);
    QMenu *trendContinentMenu = new QMenu(tr("My Continent"), mainWidgetMenu);
    QActionGroup *continentMenuGroup = new QActionGroup(trendContinentMenu);
    continentMenuGroup->setExclusive(true);
    const QString &myContinent = LogParam::getDXCTrendContinent(QString());

    QAction *actionAuto = new QAction(tr("Auto"), continentMenuGroup);
    actionAuto->setCheckable(true);
    actionAuto->setChecked(true);
    connect(actionAuto, &QAction::triggered, this, [this]()
    {
        LogParam::removeDXCTrendContinent();
        recalculateTrend();
    });
    trendContinentMenu->addAction(actionAuto);
    trendContinentMenu->addSeparator();

    for ( const QString &name : Data::getContinentList() )
    {
        QAction* action = new QAction(name, continentMenuGroup);
        action->setCheckable(true);
        action->setChecked((myContinent == name));
        connect(action, &QAction::triggered, this, [this, name]()
        {
            LogParam::setDXCTrendContinent(name);
            recalculateTrend();
        });
        trendContinentMenu->addAction(action);
    }
    mainWidgetMenu->addMenu(trendContinentMenu);
    ui->menuButton->setMenu(mainWidgetMenu);

    reconnectTimer.setInterval(RECONNECT_TIMEOUT);
    reconnectTimer.setSingleShot(true);
    connect(&reconnectTimer, &QTimer::timeout, this, &DxWidget::connectCluster);

    restoreWidgetSetting();

    ui->actionConnectOnStartup->setChecked(getAutoconnectServer());
    ui->actionCommentTakeover->setChecked(LogParam::getDXCCopyCommentToQSO());
    ui->actionKeepSpots->setChecked(getKeepQSOs());
    dxTableProxyModel->setSearchSkippedCols(dxcListHiddenCols());
}

void DxWidget::toggleConnect()
{
    FCT_IDENTIFICATION;

    if ( (socket && socket->isOpen())
         || reconnectAttempts )
    {
        disconnectCluster();
    }
    else
    {
        if ( !DxServerString::isValidServerString(ui->serverSelect->text()) )
        {
            QMessageBox::warning(this, QMessageBox::tr("DXC Server Name Error"),
                                          QMessageBox::tr("DXC Server address must be in format<p><b>[username@]hostname:port</b> (ex. hamqth.com:7300)</p>"));
            return;
        }
        connectCluster();
    }
}

void DxWidget::connectCluster()
{
    FCT_IDENTIFICATION;

    const Callsign connectCallsign(StationProfilesManager::instance()->getCurProfile1().callsign);
    connectedServerString = new DxServerString(ui->serverSelect->text(),
                                               connectCallsign.isValid() ? connectCallsign.getBase().toLower()
                                                                         : QString());

    if ( !connectedServerString )
    {
        qWarning() << "Cannot allocate currServerString";
        return;
    }

    if ( !connectedServerString->isValid() )
    {
        qWarning() << "DX Server address is not valid";
        return;
    }

    ui->serverSelect->setText(connectedServerString->getConnectString());

    qCDebug(runtime) << "username:" << connectedServerString->getUsername()
                     << "host:" << connectedServerString->getHostname()
                     << "port:" << connectedServerString->getPort();

    ui->commandEdit->setServer(QStringLiteral("%1:%2").arg(connectedServerString->getHostname().toLower())
                                                    .arg(connectedServerString->getPort()));

    socket = new QTcpSocket(this);

    connect(socket, &QTcpSocket::readyRead, this, &DxWidget::receive, Qt::QueuedConnection); // QueuedConnection is needed because error is send together with disconnect
                                                                                             // which causes creash because error destroid object during processing received signal
    connect(socket, &QTcpSocket::connected, this, &DxWidget::connected, Qt::QueuedConnection);
#if (QT_VERSION < QT_VERSION_CHECK(5, 15, 0))
    connect(socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
            this, &DxWidget::socketError, Qt::QueuedConnection);
#else
    connect(socket, &QTcpSocket::errorOccurred, this, &DxWidget::socketError, Qt::QueuedConnection);
#endif
    ui->connectButton->setEnabled(false);
    ui->connectButton->setText(tr("Connecting..."));

    if ( reconnectAttempts == 0 )
    {
        ui->log->clear();
        if ( ! getKeepQSOs() )
        {
            ui->dxTable->clearSelection();
            dxTableModel->clear();
            wcyTableModel->clear();
            wwvTableModel->clear();
            toAllTableModel->clear();
        }
        ui->dxTable->repaint();
    }

    socket->connectToHost(connectedServerString->getHostname(),
                          connectedServerString->getPort());
    connectionState = CONNECTING;
}

void DxWidget::disconnectCluster(bool tryReconnect)
{
    FCT_IDENTIFICATION;

    reconnectTimer.stop();
    setCommandWarning(QString());
    ui->commandEdit->clear();
    ui->commandEdit->setEnabled(false);
    ui->commandButton->setEnabled(false);
    ui->connectButton->setEnabled(true);

    if ( socket )
    {
       socket->disconnect();
       socket->close();

       socket->deleteLater();
       socket = nullptr;
    }

    if ( reconnectAttempts < NUM_OF_RECONNECT_ATTEMPTS
         && tryReconnect )
    {
        reconnectAttempts++;
        reconnectTimer.start();
        ui->commandEdit->setPlaceholderText(tr("DX Cluster is temporarily unavailable"));
    }
    else
    {
        reconnectAttempts = 0;
        ui->commandEdit->setPlaceholderText("");
        ui->connectButton->setText(tr("Connect"));
        ui->serverSelect->setStyleSheet(QStringLiteral("QLineEdit {color: red}"));
    }
    connectionState = DISCONNECTED;
    dxcType = DXCType::UNKNOWN;
    ui->commandEdit->setClusterType(dxcType);
    ui->commandEdit->setServer(QString());
    if ( connectedServerString )
    {
        delete connectedServerString;
        connectedServerString = nullptr;
    }

    clearAllPasswordIcons();
}

void DxWidget::saveDXCServers(const QString &server)
{
    FCT_IDENTIFICATION;

    QStringList servers = ui->serverSelect->userValues();
    if ( !server.isEmpty() && !servers.contains(server) )
    {
        servers.prepend(server);
        ui->serverSelect->setUserValues(servers);
    }
    LogParam::setDXCServerlist(servers);
    LogParam::setDXCLastServer(server.isEmpty() ? ui->serverSelect->text() : server);
    DxClusterCredentials::refreshDescriptorCache(servers, dxClusterDefaultUsername());
}

QString DxWidget::modeFilterRegExp()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCFilterModeRE();
}

QString DxWidget::contFilterRegExp()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCFilterContRE();
}

QString DxWidget::spotterContFilterRegExp()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCFilterSpotterContRE();
}

QString DxWidget::bandFilterRegExp()
{
    FCT_IDENTIFICATION;

    QString regexp("NOTHING");

    const QList<Band> &bands = BandPlan::bandsList(false, true);
    const QStringList exludedBandFilter = LogParam::getDXCExcludedBands();

    for ( const Band &band : bands )
        if ( !exludedBandFilter.contains(band.name) )
            regexp.append("|^" + QRegularExpression::escape(band.name) + "$");

    return regexp;
}

int DxWidget::getDedupTimeValue()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCFilterDedupTime(DEDUPLICATION_TIME);
}

int DxWidget::getDedupFreqValue()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCFilterDedupFreq(DEDUPLICATION_FREQ_TOLERANCE);
}

bool DxWidget::spotDedupValue()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCFilterDedup();
}

QStringList DxWidget::dxMemberList()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCFilterMemberlists();
}

bool DxWidget::getAutoconnectServer()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCAutoconnectServer();
}

void DxWidget::saveAutoconnectServer(bool state)
{
    FCT_IDENTIFICATION;

    LogParam::setDXCAutoconnectServer(state);
}

bool DxWidget::getKeepQSOs()
{
    FCT_IDENTIFICATION;

    return LogParam::getDXCKeepQSOs();
}

void DxWidget::saveKeepQSOs(bool state)
{
    FCT_IDENTIFICATION;

    LogParam::setDXCKeepQSOs(state);
}

bool DxWidget::sendCommand(const QString & command,
                           bool switchToConsole)
{
    FCT_IDENTIFICATION;

    const QByteArray payload = (command + QLatin1String("\r\n")).toLatin1();
    const bool sent = socket && socket->isOpen() && socket->write(payload) == payload.size();
    if ( !sent )
        qCWarning(runtime) << "Cannot send DX cluster command";

    // switch to raw mode to see a response
    if ( switchToConsole )
    {
        ui->viewModeCombo->setCurrentIndex(CONSOLE_VIEW);
    }
    return sent;
}

void DxWidget::saveWidgetSetting()
{
    FCT_IDENTIFICATION;

    LogParam::setDXCDXTableState(ui->dxTable->horizontalHeader()->saveState());
    LogParam::setDXCWCYTableState(ui->wcyTable->horizontalHeader()->saveState());
    LogParam::setDXCWWVTableState(ui->wwvTable->horizontalHeader()->saveState());
    LogParam::setDXCTOALLTableState(ui->toAllTable->horizontalHeader()->saveState());
    LogParam::setDXCConsoleFontSize(ui->log->font().pointSize());
}

void DxWidget::restoreWidgetSetting()
{
    FCT_IDENTIFICATION;

    QByteArray state = LogParam::getDXCDXTableState();
    if ( !state.isEmpty() ) ui->dxTable->horizontalHeader()->restoreState(state);

    state = LogParam::getDXCWCYTableState();
    if ( !state.isEmpty() ) ui->wcyTable->horizontalHeader()->restoreState(state);

    state = LogParam::getDXCWWVTableState();
    if ( !state.isEmpty() ) ui->wwvTable->horizontalHeader()->restoreState(state);

    state = LogParam::getDXCTOALLTableState();
    if ( !state.isEmpty() ) ui->toAllTable->horizontalHeader()->restoreState(state);

    int fontsize = LogParam::getDXCConsoleFontSize();
    QFont monospace(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    if ( fontsize > 0 ) monospace.setPointSize(fontsize);
    ui->log->setFont(monospace);
}

void DxWidget::send()
{
    FCT_IDENTIFICATION;

    const QString command = ui->commandEdit->text();
    if ( !sendCommand(command) )
        return;
    if ( connectionState == OPERATION )
        ui->commandEdit->rememberCommand(command);
    setCommandWarning(QString());
    ui->commandEdit->clear();
}

void DxWidget::receive()
{
    FCT_IDENTIFICATION;

    static QRegularExpression dxSpotRE(QStringLiteral("^DX de ([a-zA-Z0-9\\/]+).*:\\s+([0-9|.]+)\\s+([a-zA-Z0-9\\/]+)[^\\s]*\\s+(.*)\\s+(\\d{4}Z)"),
                                       QRegularExpression::CaseInsensitiveOption);

    static QRegularExpression wcySpotRE(QStringLiteral("^(WCY de) +([A-Z0-9\\-#]*) +<(\\d{2})> *: +K=(\\d{1,3}) expK=(\\d{1,3}) A=(\\d{1,3}) R=(\\d{1,3}) SFI=(\\d{1,3}) SA=([a-zA-Z]{1,3}) GMF=([a-zA-Z]{1,3}) Au=([a-zA-Z]{2}) *$"),
                                        QRegularExpression::CaseInsensitiveOption);

    static QRegularExpression wwvSpotRE(QStringLiteral("^(WWV de) +([A-Z0-9\\-#]*) +<(\\d{2})Z?> *: *SFI=(\\d{1,3}), A=(\\d{1,3}), K=(\\d{1,3}), (.*\\b) *-> *(.*\\b) *$"),
                                        QRegularExpression::CaseInsensitiveOption);

    static QRegularExpression toAllSpotRE(QStringLiteral("^(To ALL de) +([A-Z0-9\\-#]*)\\s?(<(\\d{4})Z>)?[ :]+(.*)?$"),
                                        QRegularExpression::CaseInsensitiveOption);

    static QRegularExpression SHDXFormatRE(QStringLiteral("^\\s{0,8}([0-9|.]+)\\s+([a-zA-Z0-9\\/]+)[^\\s]*\\s+(.*)\\s+(\\d{4}Z) (.*)<([a-zA-Z0-9\\/]+)>$"),
                                        QRegularExpression::CaseInsensitiveOption);

    static QRegularExpression splitLineRE(QStringLiteral("(\a|\n|\r)+"));
    static QRegularExpression loginRE(QStringLiteral("enter your call(sign)?:"));

    static const QString loginStr         = QStringLiteral("login");
    static const QString ccClusterStr     = QStringLiteral("Running CC Cluster software");
    static const QString invalidCallsign  = QStringLiteral("is an invalid callsign");
    static const QString passwordStr      = QStringLiteral("password");
    static const QString sorryStr         = QStringLiteral("sorry");
    static const QString dxSpiderStr      = QStringLiteral("dxspider");
    static const QString dxPrefix         = QStringLiteral("DX");
    static const QString wcyPrefix        = QStringLiteral("WCY de");
    static const QString wwvPrefix        = QStringLiteral("WWV de");
    static const QString toAllPrefix      = QStringLiteral("To ALL de");

    reconnectAttempts = 0;

    if ( !socket || !connectedServerString )
    {
        qCDebug(runtime) << "socket or connection string is null";
        return;
    }

    const QByteArray rawData = socket->readAll();

    if ( rawData.isEmpty() ) return;

    const QString data = QString::fromUtf8(rawData);

#if (QT_VERSION >= QT_VERSION_CHECK(5, 15, 0))
    const QStringList lines = data.split(splitLineRE, Qt::SkipEmptyParts);
#else /* Due to ubuntu 20.04 where qt5.12 is present */
    const QStringList lines = data.split(splitLineRE, QString::SkipEmptyParts);
#endif

    const auto sendLine = [this](const QString &s)
    {
        socket->write((s + QLatin1String("\r\n")).toUtf8());
    };

    for ( const QString &line : lines )
    {
        qCDebug(runtime) << connectionState << line;

        // Skip empty lines
        if ( line.isEmpty() ) continue;

        // Banners may arrive before login or after the first spot, but spot/chat text is not a banner.
        if ( dxcType == DXCType::UNKNOWN
             && !line.startsWith(QLatin1String("DX de "), Qt::CaseInsensitive)
             && !line.startsWith(QLatin1String("To "), Qt::CaseInsensitive)
             && !line.startsWith(wcyPrefix, Qt::CaseInsensitive)
             && !line.startsWith(wwvPrefix, Qt::CaseInsensitive) )
        {
            if ( line.contains(dxSpiderStr, Qt::CaseInsensitive) )
                dxcType = DXCType::DXSPIDER;
            else if ( line.contains(ccClusterStr, Qt::CaseInsensitive) )
                dxcType = DXCType::CC_CLUSTER;
            if ( dxcType != DXCType::UNKNOWN )
            {
                qCDebug(runtime) << "DX cluster type detected" << dxcType;
                updateCommandsMenu();
            }
        }

        if ( connectionState == CONNECTED )
        {
            if ( line.startsWith(loginStr, Qt::CaseInsensitive) || line.contains(loginRE) )
            {
                // username requested
                sendLine(connectedServerString->getUsername());
                connectionState = LOGIN_SENT;
                qCDebug(runtime) << "Login sent";
                continue;
            }
        }

        if ( connectionState == LOGIN_SENT && line.contains(invalidCallsign) )
        {
            // invalid login
            disconnectCluster();
            QMessageBox::warning(this,
                                 tr("DXC Server Error"),
                                 tr("An invalid callsign"));
            return;
        }

        if ( connectionState == LOGIN_SENT && line.startsWith(passwordStr, Qt::CaseInsensitive) )
        {
            // password requested
            QString password = DxClusterCredentials::loadPasswd(*connectedServerString);

            if ( password.isEmpty() )
            {
                InputPasswordDialog passwordDialog(tr("DX Cluster Password"),
                                                   "<b>" + tr("Security Notice") + ":</b> " + tr("The password can be sent via an unsecured channel") +
                                                   "<br/><br/>" +
                                                   "<b>" + tr("Server") + ":</b> " + socket->peerName() + ":" + QString::number(socket->peerPort()) +
                                                   "<br/>" +
                                                   "<b>" + tr("Username") + "</b>: " + connectedServerString->getUsername(), this);
                if ( passwordDialog.exec() == QDialog::Accepted )
                {
                    password = passwordDialog.getPassword();
                    if ( passwordDialog.getRememberPassword() && !password.isEmpty() )
                    {
                        DxClusterCredentials::storePasswd(*connectedServerString, password);
                    }
                }
                else
                {
                    disconnectCluster(false);
                    return;
                }
            }
            activateCurrPasswordIcon();
            sendLine(password);
            connectionState = PASSWORD_SENT;
            qCDebug(runtime) << "Password sent";
            continue;
        }

        if ( connectionState == PASSWORD_SENT && line.startsWith(sorryStr, Qt::CaseInsensitive ) )
        {
            // invalid password
            DxClusterCredentials::removePasswd(*connectedServerString);
            disconnectCluster();
            QMessageBox::warning(this,
                                 QMessageBox::tr("DX Cluster Password"),
                                 QMessageBox::tr("Invalid Password"));
            return;
        }

        if ( (connectionState == LOGIN_SENT || connectionState == PASSWORD_SENT)
             && (dxcType == DXCType::CC_CLUSTER || line.contains(dxSpiderStr, Qt::CaseInsensitive)) )
        {
            connectionState = OPERATION;
            ui->commandButton->setEnabled(true);
            saveDXCServers(connectedServerString->getConnectString());
        }

        /********************/
        /* Received DX SPOT */
        /********************/
        if ( line.startsWith(dxPrefix) )
        {
            if ( connectionState == LOGIN_SENT || connectionState == PASSWORD_SENT )
            {
                connectionState = OPERATION;
                ui->commandButton->setEnabled(true);
                saveDXCServers(connectedServerString->getConnectString());
            }

            const QRegularExpressionMatch dxSpotMatch = dxSpotRE.match(line);

            if ( dxSpotMatch.hasMatch() )
            {
                //DX de N9EN/4:    18077.0  OS5Z         op. Marc; tnx QSO!             1359Z
                processDxSpot(dxSpotMatch.captured(1),   //spotter
                              dxSpotMatch.captured(2),   //freq
                              dxSpotMatch.captured(3),   //call
                              dxSpotMatch.captured(4));  //comment
            }
        }
        /************************/
        /* Received WCY Info */
        /************************/
        else if ( line.startsWith(wcyPrefix) )
        {
            const QRegularExpressionMatch wcySpotMatch = wcySpotRE.match(line);

            if ( wcySpotMatch.hasMatch() )
            {
                WCYSpot spot;

                spot.time = QDateTime::currentDateTime().toTimeZone(QTimeZone::utc());
                spot.KIndex = wcySpotMatch.captured(4).toUInt();
                spot.expK = wcySpotMatch.captured(5).toUInt();
                spot.AIndex = wcySpotMatch.captured(6).toUInt();
                spot.RIndex = wcySpotMatch.captured(7).toUInt();
                spot.SFI = wcySpotMatch.captured(8).toUInt();
                spot.SA = wcySpotMatch.captured(9);
                spot.GMF = wcySpotMatch.captured(10);
                spot.Au = wcySpotMatch.captured(11);

                emit newWCYSpot(spot);
                wcyTableModel->addEntry(spot);
            }
        }
        /*********************/
        /* Received WWV Info */
        /*********************/
        else if ( line.startsWith(wwvPrefix) )
        {
            const QRegularExpressionMatch wwvSpotMatch = wwvSpotRE.match(line);

            if ( wwvSpotMatch.hasMatch() )
            {
                WWVSpot spot;

                spot.time = QDateTime::currentDateTime().toTimeZone(QTimeZone::utc());
                spot.SFI = wwvSpotMatch.captured(4).toUInt();
                spot.AIndex = wwvSpotMatch.captured(5).toUInt();
                spot.KIndex = wwvSpotMatch.captured(6).toUInt();
                spot.info1 = wwvSpotMatch.captured(7);
                spot.info2 = wwvSpotMatch.captured(8);

                emit newWWVSpot(spot);
                wwvTableModel->addEntry(spot);
            }
        }
        /*************************/
        /* Received Generic Info */
        /*************************/
        else if ( line.startsWith(toAllPrefix) )
        {
            const QRegularExpressionMatch toAllSpotMatch = toAllSpotRE.match(line);

            if ( toAllSpotMatch.hasMatch() )
            {
                ToAllSpot spot;

                spot.time = QDateTime::currentDateTime().toTimeZone(QTimeZone::utc());
                spot.spotter = toAllSpotMatch.captured(2);
                DxccEntity spotter_info = Data::instance()->lookupDxcc(spot.spotter);
                spot.dxcc_spotter = spotter_info;
                spot.message = toAllSpotMatch.captured(5);

                emit newToAllSpot(spot);
                toAllTableModel->addEntry(spot);
            }
        }
        /****************/
        /* SH/DX format  */
        /****************/
        else if ( line.contains(SHDXFormatRE) )
        {
            const QRegularExpressionMatch SHDXFormatMatch = SHDXFormatRE.match(line);

            if ( SHDXFormatMatch.hasMatch() )
            {
                //14045.6 K5UV         6-Dec-2023 1359Z CWops CWT Contest             <VE4DL>
                const QDateTime &dateTime = QDateTime::fromString(SHDXFormatMatch.captured(3) +
                                                                  " " +
                                                                  SHDXFormatMatch.captured(4), "d-MMM-yyyy hhmmt");
                processDxSpot(SHDXFormatMatch.captured(6),   //spotter
                              SHDXFormatMatch.captured(1),   //freq
                              SHDXFormatMatch.captured(2),   //call
                              SHDXFormatMatch.captured(5),
                              dateTime);  //comment
            }
        }
        ui->log->appendPlainText(line);
    }
}

void DxWidget::socketError(QAbstractSocket::SocketError socker_error)
{
    FCT_IDENTIFICATION;

    bool reconectRequested = (reconnectAttempts > 0 ) ? true : false;

    QString error_msg = QObject::tr("Cannot connect to DXC Server <p>Reason <b>: ");

    qCDebug(runtime) << socker_error;

    switch (socker_error)
    {
    case QAbstractSocket::ConnectionRefusedError:
        error_msg.append(QObject::tr("Connection Refused"));
        break;
    case QAbstractSocket::RemoteHostClosedError:
        error_msg.append(QObject::tr("Host closed the connection"));
        reconectRequested = (connectionState != LOGIN_SENT
                             && connectionState != PASSWORD_SENT);
        break;
    case QAbstractSocket::HostNotFoundError:
        error_msg.append(QObject::tr("Host not found"));
        break;
    case QAbstractSocket::SocketTimeoutError:
        error_msg.append(QObject::tr("Timeout"));
        reconectRequested = true;
        break;
    case QAbstractSocket::NetworkError:
        error_msg.append(QObject::tr("Network Error"));
        break;
    default:
        error_msg.append(QObject::tr("Internal Error"));

    }
    error_msg.append("</b></p>");

    qInfo() << "Detailed Error: " << socker_error;

    if ( connectionState != LOGIN_SENT
         && connectionState != PASSWORD_SENT
         && (! reconectRequested || reconnectAttempts == NUM_OF_RECONNECT_ATTEMPTS))
    {
        QMessageBox::warning(this,
                             QMessageBox::tr("DXC Server Connection Error"),
                             error_msg);
    }
    disconnectCluster(reconectRequested);
}

void DxWidget::connected()
{
    FCT_IDENTIFICATION;

    if ( !socket )
    {
        qWarning() << "Socket is not opened";
        return;
    }

    int fd = socket->socketDescriptor();

#ifdef Q_OS_WIN
    DWORD  dwBytesRet = 0;

    struct tcp_keepalive   alive;    // your options for "keepalive" mode
    alive.onoff = TRUE;              // turn it on
    alive.keepalivetime = 10000;     // delay (ms) between requests, here is 10s, default is 2h (7200000)
    alive.keepaliveinterval = 5000;  // delay between "emergency" ping requests, their number (6) is not configurable
      /* So with this config  socket will send keepalive requests every 30 seconds after last data transaction when everything is ok.
          If there is no reply (wire plugged out) it'll send 6 requests with 5s delay  between them and then close.
          As a result we will get disconnect after approximately 1 min timeout.
       */
    if (WSAIoctl(fd, SIO_KEEPALIVE_VALS, &alive, sizeof(alive), NULL, 0, &dwBytesRet, NULL, NULL) == SOCKET_ERROR) {
           qWarning() << "WSAIotcl(SIO_KEEPALIVE_VALS) failed with err#" <<  WSAGetLastError();
    }
#else
    int enableKeepAlive = 1;
    int maxIdle = 10;
    int count = 3;
    int interval = 10;

    if ( setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &enableKeepAlive, sizeof(enableKeepAlive)) !=0 )
    {
         qWarning() << "Cannot set keepalive for DXC";
    }
    else
    {
#ifndef Q_OS_MACOS
        if ( setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &maxIdle, sizeof(maxIdle)) != 0 )
#else
        if ( setsockopt(fd, IPPROTO_TCP, TCP_KEEPALIVE, &maxIdle, sizeof(maxIdle)) != 0 )
#endif /* Q_OS_MACOS */
        {
            qWarning() << "Cannot set keepalive idle for DXC";
        }

        if ( setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof(count)) != 0 )
        {
            qWarning() << "Cannot set keepalive counter for DXC";
        }

        if ( setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof(interval)) != 0 )
        {
            qWarning() << "Cannot set keepalive interval for DXC";
        }

        // TODO: setup TCP_USER_TIMEOUT????
    }
#endif
    ui->commandEdit->setEnabled(true);
    ui->connectButton->setEnabled(true);
    ui->connectButton->setText(tr("Disconnect"));
    ui->commandEdit->setPlaceholderText(tr("DX Cluster Command"));
    ui->serverSelect->setStyleSheet("QLineEdit {color: green}");
    connectionState = CONNECTED;
}

void DxWidget::viewModeChanged(int index)
{
    FCT_IDENTIFICATION;

    ui->stack->setCurrentIndex(index);
}

void DxWidget::entryDoubleClicked(QModelIndex index)
{
    FCT_IDENTIFICATION;

    const QModelIndex &source_index = dxTableProxyModel->mapToSource(index);
    emit tuneDx(dxTableModel->getSpot(source_index));
}

void DxWidget::actionFilter()
{
    FCT_IDENTIFICATION;

    DxFilterDialog dialog;

    if (dialog.exec() == QDialog::Accepted)
        reloadSetting();
}

void DxWidget::adjusteServerSelectSize(QString input)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << input;

    const QFontMetrics met(ui->serverSelect->font());

    ui->serverSelect->setMinimumWidth(met.horizontalAdvance(input) + 35);
    ui->serverSelect->update();
    ui->serverSelect->repaint();
}

void DxWidget::serverSelectChanged()
{
    FCT_IDENTIFICATION;

    if ( connectedServerString && ui->serverSelect->text() == connectedServerString->getConnectString() )
        return;
    if ( (socket && socket->isOpen()) || reconnectAttempts )
    {
        disconnectCluster();
        if ( !ui->serverSelect->text().isEmpty() )
            toggleConnect();
    }
}

void DxWidget::setLastQSO(QSqlRecord qsoRecord)
{
    FCT_IDENTIFICATION;

    lastQSO = qsoRecord;
    updateSpotAction();
}

void DxWidget::updateSpotsStatusWhenQSOAdded(const QSqlRecord &record)
{
    FCT_IDENTIFICATION;

    dxTableModel->updateSpotsStatusWhenQSOAdded(record);
}

void DxWidget::reloadSetting()
{
    FCT_IDENTIFICATION;

    moderegexp.setPattern(modeFilterRegExp());
    contregexp.setPattern(contFilterRegExp());
    spottercontregexp.setPattern(spotterContFilterRegExp());
    bandregexp.setPattern(bandFilterRegExp());
    logStatusFilter = LogParam::getDXCFilterLogStatus();
    if ( logStatusFilter.isInvalid() )
        qCWarning(runtime) << "Invalid DX Cluster Log Status filter";
    deduplicateSpots = spotDedupValue();
    deduplicatetime = getDedupTimeValue();
    deduplicatefreq = getDedupFreqValue();
    QStringList tmp = dxMemberList();
#if (QT_VERSION >= QT_VERSION_CHECK(5, 15, 0))
    dxMemberFilter = QSet<QString>(tmp.begin(), tmp.end());
#else /* Due to ubuntu 20.04 where qt5.12 is present */
    dxMemberFilter = QSet<QString>(QSet<QString>::fromList(tmp));
#endif

    ui->filteredLabel->setHidden(!isFilterEnabled());
}

void DxWidget::refreshStatusColors()
{
    FCT_IDENTIFICATION;

    dxTableModel->refreshStatusColors();
}

void DxWidget::recalculateDxccStatus()
{
    FCT_IDENTIFICATION;

    dxTableModel->recalculateDxccStatus();
}

void DxWidget::updateSpotsDxccStatus(const QSet<uint> &entities)
{
    FCT_IDENTIFICATION;

    dxTableModel->updateSpotsDxccStatus(entities);
}

void DxWidget::prepareQSOSpot(QSqlRecord qso)
{
    FCT_IDENTIFICATION;

    qCDebug(runtime) << "QSO" << qso;

    if ( !qso.contains(QStringLiteral("start_time"))
         || !qso.contains(QStringLiteral("freq"))
         || !qso.contains(QStringLiteral("callsign")) )
        return;

    const double frequency = qso.value("freq_rx").toDouble() != 0.0 ? qso.value("freq_rx").toDouble()
                                                                    : qso.value("freq").toDouble();
    prepareSpot(frequency, MacroExpander::fromQSO(qso));
}

void DxWidget::prepareSpot(double frequency, const MacroExpander::Context &context)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << frequency;

    if ( !ui->commandEdit->isEnabled() )
        return;

    const QString callsign = context.value(QStringLiteral("callsign")).trimmed();
    if ( callsign.isEmpty() )
    {
        setCommandWarning(tr("A callsign is required to spot a QSO."));
        return;
    }

    if ( !qIsFinite(frequency) || frequency <= 0.0 )
    {
        setCommandWarning(tr("An exact frequency is required to spot a QSO"));
        return;
    }

    // kHz values also work reliably on SHF bands, unlike DX Spider's MHz shorthand.
    QString command = QStringLiteral("dx %1 %2 ").arg(QString::number(Hz2kHz(MHz2Hz(frequency)), 'f', 1), callsign);
    const MacroExpander::Result result = MacroExpander::expandSpotComment(LogParam::getDXCSpotCommentTemplate(), context);
    if ( result.missingMacros.isEmpty() )
        command += result.text;

    ui->commandEdit->setText(command);
    ui->commandEdit->setFocus();

    setCommandWarning(result.missingMacros.isEmpty() ? QString()
                      : tr("Comment not added: missing %1.")
                        .arg(result.missingMacros.join(QStringLiteral(", "))));
}

void DxWidget::setCommandWarning(const QString &warning)
{
    FCT_IDENTIFICATION;

    if ( QToolTip::text() == ui->actionCommandWarning->toolTip() )
        QToolTip::hideText();
    const QString tooltip = warning.isEmpty() ? QString()
                            : QStringLiteral("<qt>%1</qt>").arg(warning.toHtmlEscaped());
    ui->actionCommandWarning->setToolTip(tooltip);
    ui->actionCommandWarning->setVisible(!warning.isEmpty());
    if ( !warning.isEmpty() )
        QToolTip::showText(ui->commandEdit->mapToGlobal(QPoint(0, ui->commandEdit->height())),
                          tooltip, ui->commandEdit, QRect(), 5000);
}

void DxWidget::actionSpotComment()
{
    FCT_IDENTIFICATION;

    const bool currentQSO = hasCurrentQSO();
    const MacroExpander::Context context = currentQSO ? newContactWidget->getMacroContext()
                                                    : MacroExpander::fromQSO(lastQSO);
    SpotCommentDialog dialog(context, currentQSO, this);
    dialog.exec();
}

void DxWidget::actionCommentTakeover(bool enabled)
{
    FCT_IDENTIFICATION;
    qCDebug(function_parameters) << enabled;

    if ( !LogParam::setDXCCopyCommentToQSO(enabled) )
        ui->actionCommentTakeover->setChecked(LogParam::getDXCCopyCommentToQSO());
}

bool DxWidget::hasCurrentQSO() const
{
    FCT_IDENTIFICATION;

    // Band-only must not switch the spot to another station from the logbook.
    return newContactWidget && !newContactWidget->getCallsign().trimmed().isEmpty();
}

void DxWidget::updateSpotAction()
{
    FCT_IDENTIFICATION;

    const bool currentQSO = hasCurrentQSO();
    QString tooltip;
    if ( !currentQSO && !lastQSO.contains(QStringLiteral("start_time")) )
        tooltip = tr("No last QSO is available. Log a QSO first.");
    else
    {
        const QString callsign = currentQSO ? newContactWidget->getCallsign().trimmed()
                                           : lastQSO.value(QStringLiteral("callsign")).toString().trimmed();
        const double frequency = currentQSO ? newContactWidget->getRXFrequency()
                                           : (lastQSO.value(QStringLiteral("freq_rx")).toDouble() != 0.0
                                              ? lastQSO.value(QStringLiteral("freq_rx")).toDouble()
                                              : lastQSO.value(QStringLiteral("freq")).toDouble());
        tooltip = qIsFinite(frequency) && frequency > 0.0
                  ? tr("Prepare a spot for %1 at %2 kHz.")
                    .arg(callsign, QString::number(Hz2kHz(MHz2Hz(frequency)), 'f', 1))
                  : tr("Prepare a spot for %1. An exact frequency is required.").arg(callsign);
    }

    // QAction changes also copy its enabled state to the default tool button.
    const bool buttonEnabled = ui->commandButton->isEnabledTo(this);
    ui->actionSpotQSO->setText(currentQSO ? tr("Spot QSO") : tr("Last QSO"));
    ui->actionSpotQSO->setToolTip(tooltip);
    ui->commandButton->setEnabled(buttonEnabled);
}

bool DxWidget::eventFilter(QObject *object, QEvent *event)
{
    FCT_IDENTIFICATION;

    if ( object == ui->dxTable && event->type() == QEvent::Leave )
    {
        static_cast<DxSpotDelegate *>(ui->dxTable->itemDelegate())->resetStripePattern();
        ui->dxTable->scrollToTop();
        ui->dxTable->viewport()->update();
    }

    if ( (object == ui->serverSelect || object == ui->serverSelect->popup())
         && event->type() == QEvent::KeyPress )
    {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        if ( keyEvent->key() == Qt::Key_Delete && keyEvent->modifiers() == Qt::ControlModifier )
        {
            actionDeleteServer();
            return true;
        }
    }

    // Read pending frequency input just before Qt displays the tooltip.
    if ( event->type() == QEvent::ToolTip && object == ui->commandButton )
        updateSpotAction();

    return QWidget::eventFilter(object, event);
}

void DxWidget::setSearch(const QString &text)
{
    FCT_IDENTIFICATION;

    dxTableProxyModel->setSearchString(text);
}

void DxWidget::setSearchStatus(bool visible)
{
    FCT_IDENTIFICATION;

    ui->searchEdit->setVisible(visible);
    ui->searchEdit->setFocus();
    ui->searchCloseButton->setVisible(visible);

    ui->searchEdit->setText(visible && newContactWidget
                            ? newContactWidget->getCallsign()
                            : QString());
}

void DxWidget::setSearchVisible()
{
    FCT_IDENTIFICATION;
    setSearchStatus(!ui->searchEdit->isVisible());
}

void DxWidget::setSearchClosed()
{
    FCT_IDENTIFICATION;
    setSearchStatus(false);
}

void DxWidget::trendDoubleClicked(int row, int column)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << row << column;
    emit tuneBand(trendBandList[row]);
}

void DxWidget::setTunedFrequency(VFOID vfoid, double vfoFreq, double ritFreq, double xitFreq)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << vfoid << vfoFreq << ritFreq << xitFreq;

    // DX widget tracks the RX frequency only
    if ( vfoid == VFO2 )
        return;

    const QString& newBand = BandPlan::freq2Band(xitFreq).name;
    const QBrush &defaultBrush = ui->trendTable->horizontalHeaderItem(0)->background();

    for ( int i = 0; i < ui->trendTable->rowCount(); i++ )
    {
        QTableWidgetItem *bandItem = ui->trendTable->verticalHeaderItem(i);
        if (!bandItem) continue;
        bandItem->setBackground(((bandItem->text() == newBand) ? QBrush(Qt::darkGray)
                                                               : defaultBrush));
    }
}

void DxWidget::registerContactWidget(const NewContactWidget *contactWidget)
{
    FCT_IDENTIFICATION;

    newContactWidget = contactWidget;
    if ( newContactWidget )
    {
        connect(newContactWidget, &NewContactWidget::callsignChanged, this, &DxWidget::updateSpotAction);
        connect(newContactWidget, &NewContactWidget::contactReset, this, &DxWidget::updateSpotAction);
    }
    updateSpotAction();
}

void DxWidget::setDxTrend(QHash<QString, QHash<QString, QHash<QString, int>>> trend)
{
    FCT_IDENTIFICATION;

    receivedTrendData = trend;
    recalculateTrend();
}

QColor DxWidget::getHeatmapColor(int value, int maxValue)
{
    if (maxValue == 0)
        return QColor(0,0,0,0);

    //double normalized = static_cast<double>(value) / maxValue;
    double normalized = log(1 + value) / log(1 + maxValue);

    int g = 255;
    int r =  static_cast<int>(255 * normalized);
    int b = 0;
    int a = ( value == 0 ? 0 : 255);

    return QColor(r, g, b, a);
}

bool DxWidget::isFilterEnabled() const
{
    FCT_IDENTIFICATION;

    return logStatusFilter.isFiltered()
        || contregexp.pattern().count("|") != 7
        || !dxMemberFilter.isEmpty()
        // || deduplicateSpots  // deduplication does not mean filtring.
        || spottercontregexp.pattern().count("|") != 7
        || moderegexp.pattern().count("|") != 4
        || BandPlan::bandsList(false, true).size() != bandregexp.pattern().count("|");
}

void DxWidget::recalculateTrend()
{
    FCT_IDENTIFICATION;

    const DxccEntity &myDxccEntity = Data::instance()->lookupDxcc(StationProfilesManager::instance()->getCurProfile1().callsign);
    const QString &myContinent = LogParam::getDXCTrendContinent(myDxccEntity.cont);
    bool myContinentChanged = false;

    // Create Left Top Corner Label
    if ( ! trendTableCornerLabel )
    {
        // this part must not be called in the class constructor. Geometry is not determined in QT
        trendTableCornerLabel = new QLabel(myContinent + " →", ui->trendTable);
        trendTableCornerLabel->setAlignment(Qt::AlignCenter);
        trendTableCornerLabel->setGeometry(0, 0,
                                           ui->trendTable->verticalHeader()->width(),
                                           ui->trendTable->horizontalHeader()->height());
        trendTableCornerLabel->show();
    }
    else
    {
        myContinentChanged = !trendTableCornerLabel->text().contains(myContinent);
        trendTableCornerLabel->setText(myContinent + " →");
    }

    //Clear Table
    for (int row = 0; row < ui->trendTable->rowCount(); ++row)
    {
        for (int col = 0; col < ui->trendTable->columnCount(); ++col)
        {
            QTableWidgetItem *item = ui->trendTable->takeItem(row, col);
            if (item) delete item;
        }
    }
    ui->trendTable->clearContents();

    // get my continent data
    trendDataForMyCont = receivedTrendData.value(myContinent);

    // update bidirections EU->OC and OC->EU
    for ( auto continentData = receivedTrendData.cbegin(); continentData != receivedTrendData.cend(); ++continentData )
    {
        if (continentData.key() == myContinent )
            continue;

        for ( auto band = continentData.value()[myContinent].cbegin(); band != continentData.value()[myContinent].cend(); ++band )
            trendDataForMyCont[continentData.key()][band.key()] += band.value();
    }

    int maxValue = 0;

    // find the max value for heatmap
    for ( const auto &outer : static_cast<const QHash<QString, QHash<QString, int>>&>(trendDataForMyCont) )
        for ( const auto &inner : outer )
            if ( inner > maxValue )
                maxValue = inner;

    // fill the table
    for ( int row = 0; row < trendBandList.size(); ++row )
    {
        const QString &band = trendBandList[row];

        for ( int col = 0; col < Data::getContinentList().size(); ++col )
        {
            const QString &toContinent = Data::getContinentList()[col];
            int currentSpots = trendDataForMyCont.value(toContinent).value(band);
            int prevSpots = prevTrendDataForMyCont.value(toContinent).value(band);
            int diff = currentSpots - prevSpots;

            QString displayText = ( currentSpots == 0 ) ? "" : QString::number(currentSpots);

            if ( !prevTrendDataForMyCont.isEmpty() && !myContinentChanged )
            {
                if (diff > 0)
                    displayText += " (\u2197)";
                else if (diff < 0)
                    displayText += " (\u2198)";
            }

            QTableWidgetItem *item = new QTableWidgetItem(displayText);
            item->setBackground(getHeatmapColor(currentSpots, maxValue));
            item->setForeground(QColor(Qt::black));
            item->setTextAlignment(Qt::AlignCenter);
            ui->trendTable->setItem(row, col, item);
        }
    }

    prevTrendDataForMyCont = trendDataForMyCont;
}

void DxWidget::actionCommandSpotQSO()
{
    FCT_IDENTIFICATION;

    if ( hasCurrentQSO() )
        prepareSpot(newContactWidget->getRXFrequency(), newContactWidget->getMacroContext());
    else if ( !lastQSO.contains(QStringLiteral("start_time")) )
        setCommandWarning(tr("No last QSO is available. Log a QSO first."));
    else
        prepareQSOSpot(lastQSO);
    ui->commandButton->setDefaultAction(ui->actionSpotQSO);
}

void DxWidget::actionCommandShowHFStats()
{
    FCT_IDENTIFICATION;

    sendCommand(QStringLiteral("sh/hfstats"), true);
    ui->commandButton->setDefaultAction(ui->actionShowHFStats);
}

void DxWidget::actionCommandShowVHFStats()
{
    FCT_IDENTIFICATION;

    sendCommand(QStringLiteral("sh/vhfstats"), true);
    ui->commandButton->setDefaultAction(ui->actionShowVHFStats);
}

void DxWidget::actionCommandShowWCY()
{
    FCT_IDENTIFICATION;

    sendCommand(QStringLiteral("sh/wcy"), true);
    ui->commandButton->setDefaultAction(ui->actionShowWCY);
}

void DxWidget::actionCommandShowWWV()
{
    FCT_IDENTIFICATION;

    sendCommand(QStringLiteral("sh/wwv"), true);
    ui->commandButton->setDefaultAction(ui->actionShowWWV);
}

void DxWidget::actionConnectOnStartup()
{
    FCT_IDENTIFICATION;

    saveAutoconnectServer(ui->actionConnectOnStartup->isChecked());

    if ( ui->actionConnectOnStartup->isChecked() && socket == nullptr)
    {
        // dxc is not connected, connnet it
        toggleConnect();
    }
}

void DxWidget::actionDeleteServer()
{
    FCT_IDENTIFICATION;

    QAbstractItemView *popup = ui->serverSelect->popup();
    const QModelIndex selected = popup->isVisible() ? popup->currentIndex() : QModelIndex();
    if ( popup->isVisible() && !(selected.flags() & Qt::ItemIsSelectable) )
        return;
    const QString server = selected.flags() & Qt::ItemIsSelectable
                           ? selected.data(Qt::UserRole).toString() : ui->serverSelect->text();
    QStringList servers = ui->serverSelect->userValues();
    const int index = servers.indexOf(server);
    if ( index < 0 )
        return;
    const bool currentServer = server == ui->serverSelect->text();
    DxClusterCredentials::removePasswd(DxServerString(server, dxClusterDefaultUsername()));
    servers.removeAt(index);
    ui->serverSelect->setUserValues(servers);
    if ( currentServer )
    {
        ui->serverSelect->setText(servers.isEmpty() ? QString() : servers.at(qMin<int>(index, servers.size() - 1)));
        ui->serverSelect->setMinimumWidth(0);
    }
    saveDXCServers();
    if ( currentServer )
        serverSelectChanged();
}

void DxWidget::actionForgetPassword()
{
    FCT_IDENTIFICATION;

    DxServerString serverName(ui->serverSelect->text(),
                              StationProfilesManager::instance()->getCurProfile1().callsign.toLower());

    if ( serverName.isValid() )
    {
        DxClusterCredentials::removePasswd(serverName);
    }
    else
    {
        qCDebug(runtime) << "Cannot remove record from Secure Store, server name is not valid"
                         << ui->serverSelect->text();
    }
    if ( !connectedServerString
         || ui->serverSelect->text() == connectedServerString->getConnectString() )
        clearAllPasswordIcons();
}

void DxWidget::actionKeepSpots()
{
    FCT_IDENTIFICATION;

    saveKeepQSOs(ui->actionKeepSpots->isChecked());
}

void DxWidget::actionClear()
{
    FCT_IDENTIFICATION;

    QTableView *view = nullptr;

    switch ( ui->stack->currentIndex() )
    {
    case 0: dxTableModel->clear(); view = ui->dxTable; break;
    case 1: wcyTableModel->clear(); view = ui->wcyTable; break;
    case 2: wwvTableModel->clear(); view = ui->wwvTable; break;
    case 3: toAllTableModel->clear(); view = ui->toAllTable; break;
    default: view = nullptr;
    }

    if ( view )
    {
        view->repaint();
    }
}

void DxWidget::displayedColumns()
{
    FCT_IDENTIFICATION;

    QTableView *view = nullptr;

    switch ( ui->stack->currentIndex() )
    {
    case 0: view = ui->dxTable; break;
    case 1: view = ui->wcyTable; break;
    case 2: view = ui->wwvTable; break;
    case 3: view = ui->toAllTable; break;
    default: view = nullptr;
    }

    if ( view )
    {
        ColumnSettingSimpleDialog dialog(view);
        dialog.exec();
        saveWidgetSetting();
        if ( view == ui->dxTable )
            dxTableProxyModel->setSearchSkippedCols(dxcListHiddenCols());
    }
}

void DxWidget::serverSelectSetup()
{
    FCT_IDENTIFICATION;

    ui->serverSelect->setUserValues(LogParam::getDXCServerlist());
    ui->serverSelect->installEventFilter(this);
    ui->serverSelect->popup()->installEventFilter(this);
    ui->serverSelect->addAction(ui->actionServerPassword, QLineEdit::LeadingPosition);
    ui->actionServerPassword->setVisible(false);
    connect(ui->serverSelect, &SuggestionEdit::suggestionSelected, this, &DxWidget::serverSelectChanged);

    const QStringList servers = ui->serverSelect->userValues();
    const QString lastServer = LogParam::getDXCLastServer();
    ui->serverSelect->setText(servers.contains(lastServer) ? lastServer : servers.value(0));
    DxClusterCredentials::refreshDescriptorCache(servers, dxClusterDefaultUsername());
}

void DxWidget::clearAllPasswordIcons()
{
    FCT_IDENTIFICATION;

    ui->actionServerPassword->setVisible(false);
}

void DxWidget::activateCurrPasswordIcon()
{
    FCT_IDENTIFICATION;

    ui->actionServerPassword->setVisible(true);
}

void DxWidget::updateCommandsMenu()
{
    FCT_IDENTIFICATION;

    ui->commandEdit->setClusterType(dxcType);

    switch (dxcType)
    {
    case DXCType::CC_CLUSTER:
        if ( ui->commandButton->defaultAction() == ui->actionShowHFStats
             || ui->commandButton->defaultAction() == ui->actionShowVHFStats )
            ui->commandButton->setDefaultAction(ui->actionSpotQSO);

        commandsMenu->removeAction(ui->actionShowHFStats);
        commandsMenu->removeAction(ui->actionShowVHFStats);
        break;

    case DXCType::DXSPIDER:
        commandsMenu->addAction(ui->actionShowHFStats);
        commandsMenu->addAction(ui->actionShowVHFStats);
        break;

    default:
        qCDebug(runtime) << "no change";
    }
}

void DxWidget::processDxSpot(const QString &spotter,
                             const QString &freq,
                             const QString &call,
                             const QString &comment,
                             const QDateTime &dateTime)
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << spotter << freq << call << comment << dateTime << dateTime.isNull();

    DxSpot spot;

    spot.dateTime = (!dateTime.isValid()) ? QDateTime::currentDateTime().toTimeZone(QTimeZone::utc())
                                    : dateTime;
    spot.callsign = call;
    spot.freq = freq.toDouble() / 1000;
    spot.band = BandPlan::freq2Band(spot.freq).name;
    spot.spotter = spotter;
    spot.comment = comment.trimmed();
    spot.bandPlanMode = modeGroupFromComment(spot.comment);
    if ( spot.bandPlanMode == BandPlan::BAND_MODE_UNKNOWN )
    {
        spot.bandPlanMode = BandPlan::freq2BandMode(spot.freq);
    }
    if ( spot.bandPlanMode == BandPlan::BAND_MODE_PHONE )
    {
        spot.bandPlanMode = (MHz2Hz(spot.freq) < MHz2Hz(10.0)) ? BandPlan::BAND_MODE_LSB
                                                               : BandPlan::BAND_MODE_USB;
    }
    spot.modeGroupString = BandPlan::bandMode2BandModeGroupString(spot.bandPlanMode);
    spot.dxcc = Data::instance()->lookupDxcc(call);
    spot.dxcc_spotter = Data::instance()->lookupDxcc(spotter);
    spot.status = Data::instance()->currentDxccStatus(spot.dxcc.dxcc,
                                                      spot.band,
                                                      spot.modeGroupString);
    spot.dxccStatusSatellite = Data::instance()->isSatelliteDxccContext();
    spot.callsign_member = MembershipQE::instance()->query(spot.callsign);
    spot.dupeCount = Data::countDupe(spot.callsign, spot.band, spot.modeGroupString);
    wwffRefFromComment(spot);
    potaRefFromComment(spot);
    sotaRefFromComment(spot);
    iotaRefFromComment(spot);
    splitFreqFromComment(spot);

#if 0
    if ( !spot.sotaRef.isEmpty() )
        qInfo() << "SOTA" << spot.sotaRef << spot.comment;

    if ( !spot.wwffRef.isEmpty() )
        qInfo() << "WWFF" << spot.wwffRef << spot.comment;

    if ( !spot.potaRef.isEmpty() )
        qInfo() << "POTA" << spot.potaRef << spot.comment;

    if ( !spot.iotaRef.isEmpty() )
        qInfo() << "IOTA" << spot.iotaRef << spot.comment;
#endif

    emit newSpot(spot);

    if ( spot.modeGroupString.contains(moderegexp)
         && spot.dxcc.cont.contains(contregexp)
         && spot.dxcc_spotter.cont.contains(spottercontregexp)
         && spot.band.contains(bandregexp)
         && ( dxMemberFilter.size() == 0
            || (dxMemberFilter.size() && spot.memberList2Set().intersects(dxMemberFilter)) )
         && spot.dupeCount == 0
         && Data::instance()->matchesDxccLogStatus(spot, logStatusFilter)
        )
    {
        QPersistentModelIndex hoveredSpot;
        int hoveredTop = 0;
        if ( ui->dxTable->viewport()->underMouse() )
        {
            hoveredSpot = ui->dxTable->indexAt(ui->dxTable->viewport()->mapFromGlobal(QCursor::pos()));
            hoveredTop = ui->dxTable->visualRect(hoveredSpot).top();
        }
        const int hoveredRow = hoveredSpot.row();

        if ( dxTableModel->addEntry(spot, deduplicateSpots, deduplicatetime, deduplicatefreq) )
        {
            if ( hoveredSpot.isValid() )
            {
                static_cast<DxSpotDelegate *>(ui->dxTable->itemDelegate())->shiftStripePattern(hoveredSpot.row() - hoveredRow);
                // Preserve the spot's pixel position, including partially visible rows.
                const int scrollDelta = ui->dxTable->visualRect(hoveredSpot).top() - hoveredTop;
                QScrollBar *scrollBar = ui->dxTable->verticalScrollBar();
                scrollBar->setValue(scrollBar->value() + scrollDelta);
            }
            emit newFilteredSpot(spot);
        }
    }
}

QVector<int> DxWidget::dxcListHiddenCols() const
{
    QVector<int> ret;
    ret.reserve(dxTableModel->columnCount());

    for ( int i = 0; i < dxTableModel->columnCount(); ++i )
    {
        if (ui->dxTable->isColumnHidden(i))
            ret.append(i);
    }

    return ret;
}

BandPlan::BandPlanMode DxWidget::modeGroupFromComment(const QString &comment) const
{
    FCT_IDENTIFICATION;

    qCDebug(function_parameters) << comment;

#if (QT_VERSION >= QT_VERSION_CHECK(5, 15, 0))
    const QStringList &tokenizedComment = comment.split(" ", Qt::SkipEmptyParts);
#else /* Due to ubuntu 20.04 where qt5.12 is present */
    const QStringList &tokenizedComment = comment.split(" ", QString::SkipEmptyParts);
#endif

    if ( tokenizedComment.contains("CW", Qt::CaseInsensitive)
         || tokenizedComment.contains("<CW>", Qt::CaseInsensitive)
        )
        return BandPlan::BAND_MODE_CW;

    if ( tokenizedComment.contains("FT8", Qt::CaseInsensitive)
         || tokenizedComment.contains("<FT8>", Qt::CaseInsensitive)
        )
        return BandPlan::BAND_MODE_FT8;

    if ( tokenizedComment.contains("FT4", Qt::CaseInsensitive)
         || tokenizedComment.contains("<FT4>", Qt::CaseInsensitive)
       )
        return BandPlan::BAND_MODE_FT4;

    if ( tokenizedComment.contains("FT2", Qt::CaseInsensitive)
        || tokenizedComment.contains("<FT2>", Qt::CaseInsensitive )
       )
        return BandPlan::BAND_MODE_FT2;

    if ( tokenizedComment.contains("MSK144", Qt::CaseInsensitive) )
        return BandPlan::BAND_MODE_DIGITAL;

    if ( tokenizedComment.contains("RTTY", Qt::CaseInsensitive) )
        return BandPlan::BAND_MODE_DIGITAL;

    if ( tokenizedComment.contains("SSTV", Qt::CaseInsensitive) )
        return BandPlan::BAND_MODE_DIGITAL;

    if ( tokenizedComment.contains("PACKET", Qt::CaseInsensitive) )
        return BandPlan::BAND_MODE_DIGITAL;

    if ( tokenizedComment.contains("SSB", Qt::CaseInsensitive)
         || tokenizedComment.contains("<SSB>", Qt::CaseInsensitive)
        )
        return BandPlan::BAND_MODE_PHONE;

    if ( tokenizedComment.contains("USB", Qt::CaseInsensitive) )
        return BandPlan::BAND_MODE_USB;

    if ( tokenizedComment.contains("LSB", Qt::CaseInsensitive) )
        return BandPlan::BAND_MODE_LSB;

    if ( tokenizedComment.contains("<FM>", Qt::CaseInsensitive) )
        return BandPlan::BAND_MODE_PHONE;

    return BandPlan::BAND_MODE_UNKNOWN;
}

QString DxWidget::refFromComment(const QString &comment,
                                 bool &flag,
                                 const QRegularExpression &regEx,
                                 const QString &refType,
                                 int justified = 0) const
{
    FCT_IDENTIFICATION;

    QRegularExpressionMatch stringMatch = regEx.match(comment);
    QString ref;

    if (stringMatch.hasMatch())
    {
        flag = true;
        ref = stringMatch.captured(1).toUpper() + "-" + stringMatch.captured(2).rightJustified(justified, '0');
        qCDebug(runtime) << refType << ":" << ref << "in comment:" << comment;
    }

    return ref;
}

void DxWidget::wwffRefFromComment(DxSpot &spot) const
{
    FCT_IDENTIFICATION;

    static QRegularExpression wwffRegEx(QStringLiteral("(?:^|\\s)([A-Za-z0-9]{1,3}[Ff]{2})[- ]?(\\d{1,4})(?:\\s|$)"),
                                        QRegularExpression::CaseInsensitiveOption);

    spot.containsWWFF = spot.comment.contains("WWFF", Qt::CaseInsensitive);
    spot.wwffRef = refFromComment(spot.comment, spot.containsWWFF,
                                  wwffRegEx, QStringLiteral("WWFF"), 4);
}

void DxWidget::potaRefFromComment(DxSpot &spot) const
{
    FCT_IDENTIFICATION;

    spot.containsPOTA = spot.comment.contains("POTA", Qt::CaseInsensitive);

    if ( spot.dxcc.dxcc == 0 )
        return;

    // The flag code is also used as a POTA country prefix. This is semantic
    // data and must remain available when flag images are hidden in the GUI.
    QString flagA2Code = Data::instance()->dxccFlagCode(spot.dxcc.dxcc);

    if ( flagA2Code == "england" || flagA2Code == "scotland"
         || flagA2Code == "wales")
        flagA2Code = "GB";

    static QHash<QString, QRegularExpression> countryExpressions;
    QHash<QString, QRegularExpression>::iterator countryExpression = countryExpressions.find(flagA2Code);
    if ( countryExpression == countryExpressions.end() )
    {
        countryExpression = countryExpressions.insert(flagA2Code,
                                                      QRegularExpression(QStringLiteral("(?:^|\\s)(%0)-(\\d{1,5})(?:\\s|@|$)").arg(flagA2Code),
                                                      QRegularExpression::CaseInsensitiveOption));
    }

    spot.potaRef = refFromComment(spot.comment, spot.containsPOTA,
                                  countryExpression.value(), QStringLiteral("POTA_alternative"), 4);
    if ( !spot.containsPOTA )
    {
        Callsign dxSpotCallsign(spot.callsign);
        // If POTA Info is not present in the comment, try to find it using POTAQE
        const QString &ref = PotaQE::instance()->findReferenceId(dxSpotCallsign, spot.freq).reference;
        if ( !ref.isEmpty() )
        {
            spot.potaRef = ref;
            spot.containsPOTA = true;
            qCDebug(runtime) << "Found POTA" << spot.callsign << ref;
            spot.comment.append(" [+] POTA " + ref);
        }
    }
}

void DxWidget::sotaRefFromComment(DxSpot &spot) const
{
    FCT_IDENTIFICATION;

    static QRegularExpression sotaRefRegEx(QStringLiteral("(?:^|\\s)([A-Za-z0-9]{1,3}/[A-Za-z]{2})-?(\\d{1,3})(?:\\s|$)"),
                                           QRegularExpression::CaseInsensitiveOption);

    spot.containsSOTA = spot.comment.contains("SOTA", Qt::CaseInsensitive);

    if ( spot.comment.contains("FT8", Qt::CaseInsensitive)  // a false detection in case of TNX/FT8 comments
        || spot.comment.contains("FT4",Qt::CaseInsensitive) )
        return;

    spot.sotaRef = refFromComment(spot.comment, spot.containsSOTA,
                                  sotaRefRegEx, QStringLiteral("SOTA"), 3);
}

void DxWidget::iotaRefFromComment(DxSpot &spot) const
{
    FCT_IDENTIFICATION;

    spot.containsIOTA = spot.comment.contains("IOTA", Qt::CaseInsensitive);

    if ( spot.dxcc.cont.isEmpty() )
        return;

    static QHash<QString, QRegularExpression> continentExpressions;
    QHash<QString, QRegularExpression>::iterator continentExpression = continentExpressions.find(spot.dxcc.cont);
    if ( continentExpression == continentExpressions.end() )
    {
        continentExpression = continentExpressions.insert(spot.dxcc.cont,
                                                          QRegularExpression(QStringLiteral("(?:^|\\s)(%0)[- ]?(\\d{1,3})(?:\\s|$)").arg(spot.dxcc.cont),
                                                          QRegularExpression::CaseInsensitiveOption));
    }

    spot.iotaRef = refFromComment(spot.comment, spot.containsIOTA,
                                  continentExpression.value(), QStringLiteral("IOTA"), 3);
}

void DxWidget::splitFreqFromComment(DxSpot &spot) const
{
    FCT_IDENTIFICATION;

    if ( spot.comment.isEmpty() || spot.freq <= 0.0 )
        return;

    // Absolute TX frequency: "QSX 14250", "QSX 14.250", "LISTENING 28510", "LSN 28.510"
    static QRegularExpression absFreqRx(QStringLiteral("\\b(?:QSX|LISTENING|LSN)\\s+(\\d+\\.?\\d*)\\b"),
                                        QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch match = absFreqRx.match(spot.comment);
    if ( match.hasMatch() )
    {
        double freq = match.captured(1).toDouble();
        if ( freq > 1000.0 )
            freq = freq / 1000.0; // kHz → MHz
        if ( freq > 0.0 )
        {
            spot.freqTX = freq;
            qCDebug(runtime) << "Split absolute TX:" << spot.freqTX << "from:" << spot.comment;
            return;
        }
    }

    // Relative offset UP: "UP 5", "UP 5-10", "UP5" (kHz above spot freq)
    static QRegularExpression upNRx(QStringLiteral("\\bUP\\s*(\\d+(?:\\.\\d+)?)(?:\\s*[-/]\\s*\\d+(?:\\.\\d+)?)?\\b"),
                                    QRegularExpression::CaseInsensitiveOption);
    match = upNRx.match(spot.comment);
    if ( match.hasMatch() )
    {
        double offsetKHz = match.captured(1).toDouble();
        if ( offsetKHz > 0.0 )
        {
            spot.freqTX = spot.freq + offsetKHz / 1000.0;
            qCDebug(runtime) << "Split UP" << offsetKHz << "kHz, TX:" << spot.freqTX;
            return;
        }
    }

    // Relative offset UP reversed: "1 UP", "5 UP", "5UP"
    static QRegularExpression nUpRx(QStringLiteral("\\b(\\d+(?:\\.\\d+)?)\\s*UP\\b"),
                                    QRegularExpression::CaseInsensitiveOption);
    match = nUpRx.match(spot.comment);
    if ( match.hasMatch() )
    {
        double offsetKHz = match.captured(1).toDouble();
        if ( offsetKHz > 0.0 )
        {
            spot.freqTX = spot.freq + offsetKHz / 1000.0;
            qCDebug(runtime) << "Split" << offsetKHz << "UP kHz, TX:" << spot.freqTX;
            return;
        }
    }

    // Relative offset DOWN: "DN 5", "DOWN 5", "DWN 5"
    static QRegularExpression dnNRx(QStringLiteral("\\b(?:DN|DOWN|DWN)\\s*(\\d+(?:\\.\\d+)?)\\b"),
                                    QRegularExpression::CaseInsensitiveOption);
    match = dnNRx.match(spot.comment);
    if ( match.hasMatch() )
    {
        double offsetKHz = match.captured(1).toDouble();
        if ( offsetKHz > 0.0 )
        {
            spot.freqTX = spot.freq - offsetKHz / 1000.0;
            qCDebug(runtime) << "Split DOWN" << offsetKHz << "kHz, TX:" << spot.freqTX;
            return;
        }
    }

    // Relative offset DOWN reversed: "5 DN", "5 DOWN"
    static QRegularExpression nDnRx(QStringLiteral("\\b(\\d+(?:\\.\\d+)?)\\s*(?:DN|DOWN|DWN)\\b"),
                                    QRegularExpression::CaseInsensitiveOption);
    match = nDnRx.match(spot.comment);
    if ( match.hasMatch() )
    {
        double offsetKHz = match.captured(1).toDouble();
        if ( offsetKHz > 0.0 )
        {
            spot.freqTX = spot.freq - offsetKHz / 1000.0;
            qCDebug(runtime) << "Split" << offsetKHz << "DOWN kHz, TX:" << spot.freqTX;
            return;
        }
    }

    // Bare "UP" without number → 1 kHz default offset
    static QRegularExpression bareUpRx(QStringLiteral("\\bUP\\b"),
                                       QRegularExpression::CaseInsensitiveOption);
    if ( bareUpRx.match(spot.comment).hasMatch() )
    {
        spot.freqTX = spot.freq + 1.0 / 1000.0;
        qCDebug(runtime) << "Split bare UP, TX:" << spot.freqTX;
    }
}

DxWidget::~DxWidget()
{
    FCT_IDENTIFICATION;

    disconnectCluster(false);
    delete ui;
}

void DxWidget::finalizeBeforeAppExit()
{
    FCT_IDENTIFICATION;

    saveWidgetSetting();
}
