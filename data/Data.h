#ifndef QLOG_DATA_DATA_H
#define QLOG_DATA_DATA_H

#include <QtCore>
#include <QColor>
#include <QSqlQuery>
#include "Dxcc.h"
#include "SOTAEntity.h"
#include "WWFFEntity.h"
#include "POTAEntity.h"
#include "3rdparty/bertoldvdb/zonedetect/library/zonedetect.h"
#include "core/QuadKeyCache.h"
#include "data/DxccConfirmation.h"
#include "data/DxccLogStatusCondition.h"

class QCompleter;

class Data : public QObject
{
    Q_OBJECT
public:

    enum DupeType
    {
        ALL_BANDS = 1,
        EACH_BAND = 2,
        EACH_BAND_MODE = 3,
        NO_CHECK = 4
    };

    enum SeqType
    {
        SINGLE = 1,
        PER_BAND = 2
    };

    const QMap<QString, QString> qslSentEnum = {
        {"Y", tr("Yes")},
        {"N", tr("No")},
        {"R", tr("Requested")},
        {"Q", tr("Queued")},
        {"I", tr("Invalid")}
    };
    const QMap<QString, QString> qslSentViaEnum = {
        {"B", tr("Bureau")},
        {"D", tr("Direct")},
        {"E", tr("Electronic")},
        {" ", tr("Blank")}
    };
    const QMap<QString, QString> qslRcvdEnum = {
        {"Y", tr("Yes")},
        {"N", tr("No")},
        {"R", tr("Requested")},
        {"I", tr("Invalid")}
    };
    const QMap<QString, QString> uploadStatusEnum = {
        {"Y", tr("Yes")},
        {"N", tr("No")},
        {"M", tr("Modified")},
        {" ", tr("Blank")}
    };
    const QMap<QString, QString> antPathEnum = {
        {"G", tr("Grayline")},
        {"O", tr("Other")},
        {"S", tr("Short Path")},
        {"L", tr("Long Path")},
        {" ", tr("Blank")}
    };
    const QMap<QString, QString> boolEnum = {
        {"Y", tr("Yes")},
        {"N", tr("No")},
        {" ", tr("Blank")}
    };
    const QMap<QString, QString> qsoCompleteEnum = {
        {"Y", tr("Yes")},
        {"N", tr("No")},
        {"Nil", tr("Not Heard")},
        {"?", tr("Uncertain")},
        {" ", tr("Blank")}
    };
    const QMap<QString, QString> morseKeyTypeEnum = {
        {"SK", tr("Straight Key")},
        {"SS", tr("Sideswiper")},
        {"BUG", tr("Mechanical semi-automatic keyer or Bug")},
        {"FAB", tr("Mechanical fully-automatic keyer or Bug")},
        {"SP", tr("Single Paddle")},
        {"DP", tr("Dual Paddle")},
        {"CPU", tr("Computer Driven")},
        {" ", tr("Blank")}
        };
    const QMap<QString, QString> downloadStatusEnum = {
        {"Y", tr("Yes")},
        {"N", tr("No")},
        {"I", tr("Invalid")},
        {" ", tr("Blank")}
    };

    const QMap<QString, QString> eqslAgEnum = {
        {"Y", tr("Confirmed (AG)")},
        {"N", tr("Confirmed (no AG)")},
        {"U", tr("Unknown")},
        {" ", tr("Blank")}
    };

    explicit Data(QObject *parent = nullptr);
    ~Data();
    static Data* instance()
    {
        static Data instance;
        return &instance;
    };

    static DxccStatus dxccNewStatusWhenQSOAdded(const DxccStatus &oldStatus,
                                       const qint32 oldDxcc,
                                       const QString &oldBand,
                                       const QString &oldMode,
                                       const qint32 newDxcc,
                                       const QString &newBand,
                                       const QString &newMode,
                                       const QString &newPropMode);
    static qulonglong dupeNewCountWhenQSOAdded(qulonglong oldCounter,
                                               const QString &oldBand,
                                               const QString &oldMode,
                                               const QString &addedBand,
                                               const QString &addedMode);
    static qulonglong dupeNewCountWhenQSODelected(qulonglong oldCounter,
                                                  const QString &oldBand,
                                                  const QString &oldMode,
                                                  const QString &deletedBand,
                                                  const QString &deletedMode);

    static QColor statusToColor(const DxccStatus &status, bool isDupe, const QColor &defaultColor);
    static const QString QSO_STATUS_COLOR_DUPE_KEY;
    static const QString QSO_STATUS_COLOR_NEW_ENTITY_KEY;
    static const QString QSO_STATUS_COLOR_NEW_BAND_MODE_KEY;
    static const QString QSO_STATUS_COLOR_NEW_SLOT_KEY;
    static const QString QSO_STATUS_COLOR_WORKED_KEY;
    static const QString QSO_STATUS_COLOR_CONFIRMED_KEY;
    static QColor defaultQsoStatusColor(const QString &key);
    static QColor textColorForBackground(const QColor &background,
                                         const QColor &defaultColor = QColor(),
                                         const QColor &baseColor = QColor());
    static void reloadQsoStatusColors();
    static QString colorToHTMLColor(const QColor&);
    static QString statusToText(const DxccStatus &status);
    static QString satelliteDxccStatusToText(const DxccStatus &status);
    static QString removeAccents(const QString &input);
    static int getITUZMin()
    {
        return 1;
    }
    static int getITUZMax()
    {
        return 90;
    }
    static int getCQZMin()
    {
        return 1;
    }
    static int getCQZMax()
    {
        return 40;
    }
    static QString debugFilename();
    static double MHz2UserFriendlyFreq(double,
                                       QString &unit,
                                       unsigned char &efectiveDecP);
    static const QStringList& getContinentList();

    static qulonglong countDupe(const QString& callsign,
                                const QString &band,
                                const QString &mode);

    static QString safeQueryString(const QUrlQuery &query);
    DxccStatus dxccStatus(int dxcc, const QString &band, const QString &mode);
    bool matchesDxccLogStatus(const DxSpot &spot, const DxccLogStatusCondition &condition);
    DxccConfirmationResult dxccConfirmationStatus(int dxcc,
                                                  const QString &band,
                                                  const QString &mode,
                                                  AlertDxccContext context);
    // Live views follow the propagation mode selected in New Contact.
    // Record-specific calculations must use dxccStatus() or satelliteDxccStatus().
    DxccStatus currentDxccStatus(int dxcc, const QString &band, const QString &mode);
    DxccStatus currentDxccNewStatusWhenQSOAdded(const DxccStatus &oldStatus,
                                                bool oldStatusSatellite,
                                                qint32 oldDxcc,
                                                const QString &oldBand,
                                                const QString &oldMode,
                                                qint32 newDxcc,
                                                const QString &newBand,
                                                const QString &newMode,
                                                const QString &newPropMode);
    static DxccStatus satelliteDxccNewStatusWhenQSOAdded(const DxccStatus &oldStatus,
                                                         qint32 oldDxcc,
                                                         qint32 newDxcc,
                                                         const QString &newPropMode);
    DxccStatus satelliteDxccStatus(int dxcc);
    void setSatelliteDxccContext(bool satellite);
    bool isSatelliteDxccContext() const { return satelliteDxccContext; }
    QStringList contestList();
    QStringList propagationModesList() const { return QStringList{""} + propagationModes.values(); }
    QStringList propagationModesIDList() const { return QStringList{""} + propagationModes.keys(); }
    QString propagationModeTextToID(const QString &propagationText) const { return propagationModes.key(propagationText);}
    QString propagationModeIDToText(const QString &propagationID) const { return propagationModes.value(propagationID);}
    DxccEntity lookupDxcc(const QString &callsign);
    static QString stationCallsign(const QString &station, const QString &operatorCall)
    {
        const QString call = station.trimmed();
        return (call.isEmpty() ? operatorCall.trimmed() : call).toUpper();
    }
    static QVariantMap stationFields(const DxccEntity &entity)
    {
        // A named DXCC 0 entry represents "None"; an empty entity is an unsuccessful lookup.
        const bool known = entity.dxcc || !entity.country.isEmpty();
        QVariantMap fields = stationCountryFields(known ? QVariant(entity.dxcc) : QVariant(), entity.country);
        fields.insert("my_cq_zone", entity.dxcc ? QVariant(entity.cqz) : QVariant());
        fields.insert("my_itu_zone", entity.dxcc ? QVariant(entity.ituz) : QVariant());
        return fields;
    }
    static QVariantMap stationCountryFields(const QVariant &dxcc, const QString &country)
    {
        return {{"my_dxcc", dxcc},
                {"my_country", dxcc.isNull() ? QVariant() : QVariant(removeAccents(country))},
                {"my_country_intl", dxcc.isNull() ? QVariant() : QVariant(country)}};
    }
    DxccEntity lookupDxccID(const int dxccID, const QString &callsign = QString());
    DxccEntity lookupDxccAD1C(const QString &callsign);
    DxccEntity lookupDxccIDAD1C(const int dxccID);
    DxccEntity lookupDxccClublog(const QString &callsign, const QDateTime &date = QDateTime::currentDateTimeUtc());
    DxccEntity lookupDxccIDClublog(const int dxccID);
    SOTAEntity lookupSOTA(const QString &SOTACode);
    POTAEntity lookupPOTA(const QString &POTACode);
    WWFFEntity lookupWWFF(const QString &reference);
    QString dxccFlag(int dxcc) const { return showDxccFlags ? dxccFlagCode(dxcc) : QString(); }
    QString dxccFlagCode(int dxcc) const { return dxccEntityStaticInfo.value(dxcc).value("flag").toString(); }
    bool dxccFlagsVisible() const { return showDxccFlags; }
    void setDxccFlagsVisible(bool visible) { showDxccFlags = visible; }
    const QString dxccName(int dxcc) const {return dxccEntityStaticInfo.value(dxcc).value("name").toString();};
    int dxccITUZ(int dxcc) const {return dxccEntityStaticInfo.value(dxcc).value("ituz").toInt();};
    QPair<QString, QString> legacyMode(const QString &mode);
    QStringList submodesForMode(const QString &mode) const;
    bool isSubmodeForMode(const QString &mode, const QString &submode) const;
    // Use an invocation-local catalog when checking many QSOs on a worker connection.
    static bool isSubmodeForMode(const QString &mode, const QString &submode,
                                 const QHash<QString, QString> &submodeParents)
    {
        if ( submode.isEmpty() )
            return true;
        const QHash<QString, QString>::const_iterator parent = submodeParents.constFind(submode);
        return parent != submodeParents.constEnd() && parent.value() == mode;
    }
    QStringList satModeList() { return satModes.values();}
    QStringList satModesIDList() { return satModes.keys(); }
    QString satModeTextToID(const QString &satModeText) { return satModes.key(satModeText);}
    QString satModeIDToText(const QString &satModeID) { return satModes.value(satModeID);}
    QStringList iotaList() { return iotaRef.values();}
    QStringList iotaIDList() { return iotaRef.keys();}
    QString iotaTextToID(const QString &iotaText) { return iotaRef.key(iotaText);}
    QStringList sotaIDList() { return sotaRefID.keys();}
    QStringList wwffIDList() { return wwffRefID.keys();}
    QStringList potaIDList() { return potaRefID.keys();}
    QString getIANATimeZone(double, double);
    QStringList sigIDList();
    static QCompleter* createCountyCompleter(int dxcc, QObject *parent = nullptr);

signals:
    void satelliteDxccContextChanged();

public slots:
    void invalidateDXCCStatusCache(const QSqlRecord &record);
    void invalidateSetOfDXCCStatusCache(const QSet<uint> &entities);
    void clearDXCCStatusCache();

private:
    DxccConfirmationSources dxccConfirmationSources();
    void loadContests();
    void loadPropagationModes();
    void loadLegacyModes();
    void loadDxccFlags();
    void loadSatModes();
    void loadIOTA();
    void loadSOTA();
    void loadWWFF();
    void loadPOTA();
    void loadTZ();

    QHash<int, QVariantMap> dxccEntityStaticInfo;
    QMap<QString, QString> contests;
    QMap<QString, QString> propagationModes;
    QMap<QString, QPair<QString, QString>> legacyModes;
    QMap<QString, QString> satModes;
    QMap<QString, QString> iotaRef;
    QMap<QString, QString> sotaRefID;
    QMap<QString, QString> wwffRefID;
    QMap<QString, QString> potaRefID;
    bool showDxccFlags;
    ZoneDetect * zd;
    QCache<QString, DxccEntity> dxccLookupCache {1000};
    QSqlQuery queryDXCC;
    QSqlQuery queryDXCCIDAD1C;
    QSqlQuery queryDXCCIDClublog;
    QSqlQuery queryDXCCClublog;
    QSqlQuery querySOTA;
    QSqlQuery queryWWFF;
    QSqlQuery queryPOTA;
    bool isDXCCQueryValid;
    bool isDXCCClublogQueryValid;
    bool isSOTAQueryValid;
    bool isWWFFQueryValid;
    bool isPOTAQueryValid;
    bool isDXCCIDAD1CQueryValid;
    bool isDXCCIDClublogQueryValid;
    QuadKeyCache<DxccStatus> dxccStatusCache {2048};
    DxccConfirmation dxccConfirmation;
    DxccConfirmationSources currentDxccConfirmationSources;
    bool dxccConfirmationSourcesValid = false;
    QCache<QPair<int, int>, DxccStatus> satelliteDxccStatusCache;
    bool satelliteDxccContext = false;

    static const char translitTab[];
    static const int tranlitIndexMap[];

    struct StatusColorRuntime
    {
        StatusColorRuntime();
        void reset();
        void setStatusColor(DxccStatus status, const QColor &color);

        QHash<int, QRgb> colors;
        QRgb dupeColor;
    };

    static StatusColorRuntime &statusColorRuntime();
    static void setRuntimeStatusColor(DxccStatus status, const QColor &color);
    static void setRuntimeBandModeStatusColor(const QColor &color);
    static void setRuntimeDupeColor(const QColor &color);
    static QColor qsoStatusColorFromConfig(const QVariantMap &colors, const QString &key);
    static void applyConfiguredStatusColor(const QVariantMap &colors, const QString &key, DxccStatus status);
    static void applyConfiguredBandModeStatusColor(const QVariantMap &colors);
    static QColor effectiveBackgroundColor(const QColor &background, const QColor &baseColor);
    static int colorBrightness(const QColor &color);
};

#endif // QLOG_DATA_DATA_H
