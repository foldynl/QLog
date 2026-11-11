#include "QSOFrequencyRule.h"
#include "core/debug.h"
#include "rig/macros.h"

MODULE_IDENTIFICATION("qlog.validationengine.rules.qsofrequencyrule");

QSOValidationRuleInfo QSOFrequencyRule::metadata(const QSqlRecord &)
{
    FCT_IDENTIFICATION;

    QSOValidationRuleInfo info;
    info.requiresBands = true;
    info.id = "frequency_band_consistency";
    info.name = tr("Frequency and band");
    info.description = tr("Check transmit and receive frequencies against their recorded bands. A band without a frequency is allowed.");
    info.columns = QStringList{"freq", "band", "freq_rx", "band_rx"};

    info.addField(LogbookModel::COLUMN_FREQUENCY, QSOValidationField::FREQUENCY);
    info.addField(LogbookModel::COLUMN_BAND, QSOValidationField::BAND);
    info.addField(LogbookModel::COLUMN_FREQ_RX, QSOValidationField::FREQUENCY);
    info.addField(LogbookModel::COLUMN_BAND_RX, QSOValidationField::BAND);
    return info;
}

QSOFrequencyRule::QSOFrequencyRule(const QSOValidationRuleInfo &info)
    : QSOValidationRule(info)
{
    FCT_IDENTIFICATION;
}

void QSOFrequencyRule::check(const QSqlRecord &record, QSOValidationContext &context)
{
    FCT_IDENTIFICATION;

    // Band-only TX contacts and missing RX data are valid; supplied frequencies must fit their band.
    for ( int side = 0; side < 2; ++side )
    {
        const QString freqField = side ? "freq_rx" : "freq";
        const QString bandField = side ? "band_rx" : "band";
        const QString label = side ? tr("RX frequency") : tr("TX frequency");
        const QVariant value = record.value(freqField);
        const QString bandName = record.value(bandField).toString();
        bool numeric = false;
        const double frequency = value.toDouble(&numeric);

        if ( value.isNull() || value.toString().isEmpty() || (numeric && frequency == 0.0) )
        {
            if ( !side && bandName.isEmpty() )
                report(record, context, tr("Enter a TX frequency or band."), {freqField, bandField});

            continue;
        }

        if ( !numeric || !qIsFinite(frequency) || frequency < 0 || frequency > 1e9 )
        {
            report(record, context, tr("The %1 is invalid.").arg(label), {freqField});
            continue;
        }

        const Band *expected = nullptr;
        const QList<Band> &bands = context.bands;
        for ( const Band &band : bands )
        {
            if ( !band.contains(frequency) )
                continue;
            if ( !expected )
                expected = &band;
            // Custom ranges may overlap; a match with the recorded band is conclusive.
            if ( band.name.compare(bandName, Qt::CaseInsensitive) == 0 )
            {
                expected = &band;
                break;
            }
        }

        if ( !expected )
            report(record, context,
                   tr("The %1 %2 MHz is outside the listed bands.").arg(label, QSTRING_FREQ(frequency)),
                   {freqField, bandField});
        else if ( expected->name.compare(bandName, Qt::CaseInsensitive) != 0 )
            report(record, context,
                   tr("The %1 %2 MHz belongs to %3; the recorded band is %4.")
                       .arg(label, QSTRING_FREQ(frequency), expected->name, bandName.isEmpty() ? tr("empty") : bandName),
                   {freqField, bandField});
    }
}
