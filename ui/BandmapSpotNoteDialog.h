#ifndef QLOG_UI_BANDMAPSPOTNOTEDIALOG_H
#define QLOG_UI_BANDMAPSPOTNOTEDIALOG_H

#include <QDialog>
#include "data/DxSpot.h"

namespace Ui
{
class BandmapSpotNoteDialog;
}

class BandmapSpotNoteDialog : public QDialog
{
    Q_OBJECT

public:
    explicit BandmapSpotNoteDialog(const DxSpot &spot, QWidget *parent = nullptr);
    ~BandmapSpotNoteDialog() override;
    void showAt(const QPoint &anchor);
    void showUnavailableSpot();
    const quint64 spotId;

signals:
    void saveRequested(const QString &note);

#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
protected:
    void mousePressEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
#endif

private slots:
    void clearNote();
    void saveNote();

private:
    Ui::BandmapSpotNoteDialog *ui;
};

#endif // QLOG_UI_BANDMAPSPOTNOTEDIALOG_H
