#ifndef QLOG_UI_UPLOADSTATUSWIDGET_H
#define QLOG_UI_UPLOADSTATUSWIDGET_H

#include <QAbstractButton>
#include "service/UploadStatusMonitor.h"

class UploadStatusWidget : public QAbstractButton
{
    Q_OBJECT
public:
    explicit UploadStatusWidget(QWidget *parent = nullptr);
    void setSnapshot(const UploadStatusMonitor::Snapshot &snapshot);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    UploadStatusMonitor::Snapshot current;
    void updatePresentation();
    QColor statusColor(const UploadStatusMonitor::ServiceStatus &status, const QColor &background) const;
};

#endif
