#include <QtTest>
#include <QtMath>
#include <QMap>

#include "ui/component/BandmapLabelLayout.h"

class BandmapLabelLayoutTest : public QObject
{
    Q_OBJECT

private slots:
    void layout_data();
    void layout();
    void minimumMovement();
    void frequencyChanges();
    void bursts();
};

void BandmapLabelLayoutTest::layout_data()
{
    QTest::addColumn<QVector<qreal>>("previous");
    QTest::addColumn<QVector<qreal>>("ideal");
    QTest::addColumn<int>("anchor");
    QTest::addColumn<QVector<qreal>>("expected");

    const qreal fresh = qQNaN();
    // Preserve Bandmap's compact spacing: half the previous label height plus five pixels.
    QTest::newRow("empty") << QVector<qreal>() << QVector<qreal>() << -1 << QVector<qreal>();
    QTest::newRow("initial") << QVector<qreal>{fresh, fresh, fresh}
                           << QVector<qreal>{10, 11, 100} << -1 << QVector<qreal>{10, 25, 100};
    QTest::newRow("unchanged") << QVector<qreal>{10, 40, 100}
                             << QVector<qreal>{10, 11, 12} << -1 << QVector<qreal>{10, 40, 100};
    QTest::newRow("reuse-hole") << QVector<qreal>{10, fresh, 70}
                              << QVector<qreal>{10, 11, 12} << -1 << QVector<qreal>{10, 25, 70};
    QTest::newRow("no-compaction-after-removal") << QVector<qreal>{70, 100}
                                              << QVector<qreal>{10, 11} << -1 << QVector<qreal>{70, 100};
    QTest::newRow("grow-down-on-tie") << QVector<qreal>{100, fresh, 115}
                                    << QVector<qreal>{10, 11, 12} << -1 << QVector<qreal>{100, 115, 130};
    QTest::newRow("use-gap-above") << QVector<qreal>{100, fresh, 115, 130}
                                 << QVector<qreal>{10, 11, 12, 13} << -1 << QVector<qreal>{85, 100, 115, 130};
    QTest::newRow("anchor-lower") << QVector<qreal>{10, fresh, 25}
                                << QVector<qreal>{10, 11, 12} << 2 << QVector<qreal>{-5, 10, 25};
    QTest::newRow("anchor-upper") << QVector<qreal>{100, fresh, 115, 130}
                                << QVector<qreal>{10, 11, 12, 13} << 0 << QVector<qreal>{100, 115, 130, 145};
    QTest::newRow("anchor-both-sides") << QVector<qreal>{10, fresh, 25, fresh, 40}
                                     << QVector<qreal>{10, 11, 12, 13, 14} << 2 << QVector<qreal>{-5, 10, 25, 40, 55};
    QTest::newRow("release-anchor-no-jump") << QVector<qreal>{-5, 10, 25}
                                          << QVector<qreal>{10, 11, 12} << -1 << QVector<qreal>{-5, 10, 25};
    QTest::newRow("new-anchor-ignored") << QVector<qreal>{100, fresh, 115}
                                      << QVector<qreal>{10, 11, 12} << 1 << QVector<qreal>{100, 115, 130};
    QTest::newRow("anchor-crosses-rows") << QVector<qreal>{115, 100}
                                       << QVector<qreal>{100, 101} << 0 << QVector<qreal>{115, 130};
    QTest::newRow("reordered-frequency-anchored") << QVector<qreal>{115, 100}
                                                << QVector<qreal>{100, 101} << 1 << QVector<qreal>{85, 100};
}

void BandmapLabelLayoutTest::layout()
{
    QFETCH(QVector<qreal>, previous);
    QFETCH(QVector<qreal>, ideal);
    QFETCH(int, anchor);
    QFETCH(QVector<qreal>, expected);

    QVector<BandmapLabelLayout::Label> labels;
    for ( int i = 0; i < previous.size(); ++i )
        labels.append({ideal[i], 20, previous[i]});

    BandmapLabelLayout::arrange(labels, anchor);
    for ( int i = 0; i < labels.size(); ++i )
        QCOMPARE(labels[i].y, expected[i]);

    const QVector<BandmapLabelLayout::Label> once = labels;
    BandmapLabelLayout::arrange(labels);
    for ( int i = 0; i < labels.size(); ++i )
        QCOMPARE(labels[i].y, once[i].y);
}

void BandmapLabelLayoutTest::bursts()
{
    QVector<BandmapLabelLayout::Label> labels;
    for ( int i = 0; i < 10000; ++i )
        labels.append({qreal(i), qreal(16 + i % 7), qQNaN()});
    BandmapLabelLayout::arrange(labels);
    QCOMPARE(labels.first().y, qreal(5));
    for ( int i = 1; i < labels.size(); ++i )
        QCOMPARE(labels[i].y - labels[i - 1].y, labels[i - 1].height / 2 + 5);

    // A dense burst on both sides of a station being read must preserve that station.
    const int anchor = 5000;
    const qreal anchorY = labels[anchor].y;
    QVector<BandmapLabelLayout::Label> burst;
    burst.reserve(labels.size() * 2);
    for ( int i = 0; i < labels.size(); ++i )
    {
        burst.append({qreal(i), 20, qQNaN()});
        burst.append(labels[i]);
    }
    labels.swap(burst);
    const int newAnchor = anchor * 2 + 1;
    BandmapLabelLayout::arrange(labels, newAnchor);
    QCOMPARE(labels[newAnchor].y, anchorY);
    for ( int i = 1; i < labels.size(); ++i )
        QVERIFY(labels[i].y - labels[i - 1].y >= labels[i - 1].height / 2 + 5);
}

void BandmapLabelLayoutTest::frequencyChanges()
{
    for ( bool anchored : {false, true} )
    {
        qreal frequency[] = {100, 101};
        QVector<BandmapLabelLayout::Label> labels{{100, 20, qQNaN()}, {101, 20, qQNaN()}};
        BandmapLabelLayout::arrange(labels);
        QMap<qreal, qreal> rows{{frequency[0], labels[0].y}, {frequency[1], labels[1].y}};
        const qreal anchorY = labels[0].y;
        const qreal minimumY = anchored ? anchorY - 15 : labels[0].y;
        const qreal maximumY = anchored ? labels[1].y : labels[1].y + 15;

        // Two stations repeatedly cross within the same three nearby frequencies.
        // The row positions must remain bounded even after hundreds of refreshes.
        for ( int update = 0; update < 600; ++update )
        {
            frequency[update % 2] = 100 + (update + 2) % 3;
            const int first = frequency[0] < frequency[1] ? 0 : 1;
            labels = {{frequency[first], 20, anchored && first == 0 ? anchorY : rows.value(frequency[first], qQNaN())},
                      {frequency[1 - first], 20, anchored && first == 1 ? anchorY : rows.value(frequency[1 - first], qQNaN())}};
            BandmapLabelLayout::arrange(labels, anchored ? first : -1);
            rows.clear();
            rows.insert(frequency[first], labels[0].y);
            rows.insert(frequency[1 - first], labels[1].y);

            QVERIFY(labels[0].y >= minimumY);
            QVERIFY(labels[1].y <= maximumY);
            QVERIFY(labels[1].y - labels[0].y >= 15);
            if ( anchored )
                QCOMPARE(labels[first].y, anchorY);
        }
    }
}

void BandmapLabelLayoutTest::minimumMovement()
{
    // Compare against every feasible placement on a small integer grid, rather
    // than another implementation of the layout algorithm.
    for ( int sample = 0; sample < 256; ++sample )
    {
        QVector<BandmapLabelLayout::Label> labels;
        int digits = sample;
        for ( int i = 0; i < 4; ++i )
        {
            labels.append({qreal(i), 20, qreal(i * 15 + digits % 4)});
            digits /= 4;
        }

        qreal bestCost = qInf();
        QVector<qreal> expected;
        const int minimum = int(labels.first().y);
        for ( int a = minimum; a < 4; ++a )
        for ( int b = a; b < 4; ++b )
        for ( int c = b; c < 4; ++c )
        for ( int d = c; d < 4; ++d )
        {
            const QVector<qreal> candidate{qreal(a), qreal(b + 15), qreal(c + 30), qreal(d + 45)};
            qreal cost = 0;
            for ( int i = 0; i < labels.size(); ++i )
                cost += qAbs(labels[i].y - candidate[i]);
            if ( cost <= bestCost )
            {
                bestCost = cost;
                expected = candidate;
            }
        }

        BandmapLabelLayout::arrange(labels);
        for ( int i = 0; i < labels.size(); ++i )
            QCOMPARE(labels[i].y, expected[i]);
    }
}

QTEST_GUILESS_MAIN(BandmapLabelLayoutTest)
#include "tst_bandmaplabellayout.moc"
