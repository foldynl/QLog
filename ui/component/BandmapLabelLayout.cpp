#include <QMap>
#include <QtMath>

#include "BandmapLabelLayout.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.ui.component.bandmaplabellayout");

void BandmapLabelLayout::arrange(QVector<Label> &labels, int anchorIndex)
{
    FCT_IDENTIFICATION;

    if ( labels.isEmpty() )
        return;

    const qreal LABEL_GAP = 5.0;
    qreal minimumY = LABEL_GAP;
    qreal previousY = -qInf();
    bool reordered = false;
    QVector<qreal> offsets(labels.size());
    for ( int i = 0; i < labels.size(); ++i )
    {
        if ( i > 0 )
            offsets[i] = offsets[i - 1] + labels[i - 1].height / 2 + LABEL_GAP;
        if ( qIsFinite(labels[i].y) )
        {
            minimumY = qMin(minimumY, labels[i].y);
            reordered = reordered || labels[i].y < previousY;
            previousY = labels[i].y;
        }
    }

    if ( reordered )
    {
        // Reuse rows in frequency order when stations cross. Preserving each
        // station's old row can accumulate downward shifts on repeated crossings.
        QMap<qreal, int> positions;
        for ( int i = 0; i < labels.size(); ++i )
            if ( i != anchorIndex && qIsFinite(labels[i].y) )
                ++positions[labels[i].y];

        auto position = positions.begin();
        for ( int i = 0; i < labels.size(); ++i )
        {
            if ( i == anchorIndex || !qIsFinite(labels[i].y) )
                continue;
            labels[i].y = position.key();
            if ( --position.value() == 0 )
                ++position;
        }
    }

    // Subtracting the required row spacing turns layout into a monotonic sequence.
    if ( anchorIndex >= 0 && anchorIndex < labels.size() && qIsFinite(labels[anchorIndex].y) )
    {
        const qreal anchor = labels[anchorIndex].y - offsets[anchorIndex];
        settle(labels, offsets, 0, anchorIndex, -qInf(), anchor);
        settle(labels, offsets, anchorIndex + 1, labels.size(), anchor, qInf());
        labels[anchorIndex].y = anchor;
    }
    else
        settle(labels, offsets, 0, labels.size(), minimumY, qInf());

    // New labels fit between the settled old labels without displacing them again.
    qreal next = qInf();
    for ( int i = labels.size() - 1; i >= 0; --i )
    {
        if ( qIsFinite(labels[i].y) )
            next = labels[i].y;
        else
            labels[i].y = qMin(labels[i].idealY - offsets[i], next);
    }

    qreal previous = qMin(minimumY, next);
    for ( int i = 0; i < labels.size(); ++i )
    {
        previous = qMax(previous, labels[i].y);
        labels[i].y = previous + offsets[i];
    }
}

void BandmapLabelLayout::settle(QVector<Label> &labels, const QVector<qreal> &offsets,
                               int begin, int end, qreal minimum, qreal maximum)
{
    FCT_IDENTIFICATION;

    // L1 isotonic regression minimizes total movement in O(n log n). Processing
    // from the bottom chooses downward growth when several placements cost the same.
    QMap<qreal, int> positions;
    for ( int i = end - 1; i >= begin; --i )
    {
        if ( !qIsFinite(labels[i].y) )
            continue;

        const qreal value = labels[i].y - offsets[i];
        int &count = positions[value];
        ++count;
        auto first = positions.begin();
        if ( first.key() < value )
        {
            if ( --first.value() == 0 )
                positions.erase(first);
            ++count;
        }
        labels[i].y = positions.firstKey();
    }

    qreal previous = minimum;
    for ( int i = begin; i < end; ++i )
    {
        if ( !qIsFinite(labels[i].y) )
            continue;

        previous = qBound(minimum, qMax(previous, labels[i].y), maximum);
        labels[i].y = previous;
    }
}
