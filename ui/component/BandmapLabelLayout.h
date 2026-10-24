#ifndef QLOG_UI_COMPONENT_BANDMAPLABELLAYOUT_H
#define QLOG_UI_COMPONENT_BANDMAPLABELLAYOUT_H

#include <QVector>

class BandmapLabelLayout
{
public:
    struct Label
    {
        qreal idealY;
        qreal height;
        // Previous center, or NaN for a new label; replaced with the resulting center.
        qreal y;
    };

    // Labels are in frequency order. Previous rows follow that order except
    // for anchorIndex, which pins an existing label. NaN rows get a new placement.
    static void arrange(QVector<Label> &labels, int anchorIndex = -1);

private:
    static void settle(QVector<Label> &labels, const QVector<qreal> &offsets,
                       int begin, int end, qreal minimum, qreal maximum);
};

#endif // QLOG_UI_COMPONENT_BANDMAPLABELLAYOUT_H
