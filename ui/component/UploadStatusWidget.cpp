#include <QPainter>
#include <QStyle>
#include <QStyleOptionButton>
#include <QStyleOptionFocusRect>
#include <QTextDocumentFragment>
#include <QEvent>
#include "UploadStatusWidget.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.ui.component.uploadstatuswidget");

UploadStatusWidget::UploadStatusWidget(QWidget *parent) : QAbstractButton(parent)
{
    FCT_IDENTIFICATION;

    setText(tr("Uploads"));
    setAccessibleName(text());
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    hide();
}

void UploadStatusWidget::setSnapshot(const UploadStatusMonitor::Snapshot &snapshot)
{
    FCT_IDENTIFICATION;

    current = snapshot;
    setVisible(!current.services.isEmpty());
    updatePresentation();
}

QColor UploadStatusWidget::statusColor(const UploadStatusMonitor::ServiceStatus &status, const QColor &background) const
{
    FCT_IDENTIFICATION;
    const bool dark = background.lightness() < 128;
    if ( status.state == UploadStatusMonitor::UNAVAILABLE )
        return dark ? QColor("#f87171") : QColor("red");

    if ( status.state == UploadStatusMonitor::UPDATING )
        return dark ? QColor("#b8c2ce") : QColor("#5b6573");

    if ( status.pending )
        return dark ? QColor("#fbbf24") : QColor("orange");

    return dark ? QColor("#4ade80") : QColor("green");
}

void UploadStatusWidget::updatePresentation()
{
    FCT_IDENTIFICATION;

    // The scoped tooltip style in MainWindow.ui uses the same Base/Text roles.
    const QColor background = palette().color(QPalette::Base);
    QString tooltip = QString("<table width=\"%1\" cellspacing=\"0\" cellpadding=\"4\">").arg(fontMetrics().averageCharWidth() * 38);
    tooltip += "<tr><td colspan=\"2\" style=\"padding-bottom:8px\"><big><b>"
               + tr("QSO to upload").toHtmlEscaped() + "</b></big></td></tr>";
    const int separator = current.scopeDescription.indexOf("<br/>");
    const QString summary = separator < 0 ? current.scopeDescription : current.scopeDescription.left(separator);
    const QString details = separator < 0 ? QString() : current.scopeDescription.mid(separator + 5);
    tooltip += "<tr><td colspan=\"2\" style=\"padding-bottom:8px\">" + summary + "</td></tr>";
    QString description = QTextDocumentFragment::fromHtml(current.scopeDescription).toPlainText();
    QStringList reasons;

    for ( const auto &status : current.services )
    {
        const QString name = UploadSelection::serviceName(status.service);
        const QString value = status.state == UploadStatusMonitor::READY ? locale().toString(status.pending)
                                                                         : status.state == UploadStatusMonitor::UPDATING ? tr("Updating")
                                                                                                                         : tr("Unavailable");
        const QString color = statusColor(status, background).name();
        const QString symbol = status.state == UploadStatusMonitor::READY ? QString::fromUtf8("●")
                                                                          : status.state == UploadStatusMonitor::UPDATING ? QString::fromUtf8("○")
                                                                                                                          : QString::fromUtf8("×");
        QString valueHtml = value.toHtmlEscaped();
        if ( status.state == UploadStatusMonitor::READY && status.pending )
            valueHtml = "<big><b>" + valueHtml + "</b></big>";

        if ( status.state != UploadStatusMonitor::READY || status.pending )
            valueHtml = "<font color=\"" + color + "\">" + valueHtml + "</font>";

        tooltip += "<tr><td><font color=\"" + color + "\">" + symbol
                   + "</font>&nbsp;&nbsp;" + name.toHtmlEscaped() + "</td><td align=\"right\">"
                   + valueHtml + "</td></tr>";

        if ( status.state == UploadStatusMonitor::UNAVAILABLE && !status.reason.isEmpty() )
            reasons.append(status.reason);

        description += tr("; %1: %2").arg(name, value);
    }
    reasons.removeDuplicates();
    for ( const QString &reason : reasons )
    {
        tooltip += "<tr><td colspan=\"2\">" + reason.toHtmlEscaped() + "</td></tr>";
        description += "; " + reason;
    }

    if ( !details.isEmpty() )
        tooltip += "<tr><td colspan=\"2\"><hr/></td></tr><tr><td colspan=\"2\">" + details + "</td></tr>";
    tooltip += "</table>";
    setToolTip(tooltip);
    setAccessibleDescription(description);
    updateGeometry();
    update();
}

QSize UploadStatusWidget::sizeHint() const
{
    FCT_IDENTIFICATION;

    const QFontMetrics metrics(font());
    const int count = static_cast<int>(current.services.size());
    const int barsWidth = count * qMax(18, metrics.averageCharWidth() * 3) + qMax(0, count - 1) * 3;
    return QSize(metrics.horizontalAdvance(text()) + barsWidth + 24, metrics.height() + 6);
}

void UploadStatusWidget::paintEvent(QPaintEvent *)
{
    FCT_IDENTIFICATION;

    if ( current.services.isEmpty() )
        return;

    QPainter painter(this);
    QStyleOptionButton option;
    option.initFrom(this);
    option.features = QStyleOptionButton::Flat;
    option.text = text();
    if ( isDown() )
        option.state |= QStyle::State_Sunken;

    style()->drawControl(QStyle::CE_PushButtonBevel, &option, &painter, this);

    const int textWidth = fontMetrics().horizontalAdvance(text());
    option.rect = QStyle::visualRect(layoutDirection(), rect(), QRect(4, 0, textWidth + 8, height()));
    style()->drawControl(QStyle::CE_PushButtonLabel, &option, &painter, this);
    const QColor background = palette().color(QPalette::Window);
    const int count = static_cast<int>(current.services.size());
    const int barsLeft = textWidth + 16;
    const int barsWidth = width() - barsLeft - 8;
    for ( int index = 0; index < count; ++index )
    {
        const auto &status = current.services.at(index);
        const QColor color = statusColor(status, background);
        const int left = barsLeft + index * (barsWidth + 3) / count;
        const int right = barsLeft + (index + 1) * (barsWidth + 3) / count - 3;
        const QRect bar = QStyle::visualRect(layoutDirection(), rect(), QRect(left, (height() - 4) / 2, right - left, 4));
        if ( status.state == UploadStatusMonitor::READY )
            painter.fillRect(bar, color);
        else if ( status.state == UploadStatusMonitor::UPDATING )
        {
            painter.setPen(color);
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(bar.adjusted(0, 0, -1, -1));
        }
        else
        {
            QPen pen(color, 4, Qt::DashLine, Qt::FlatCap);
            pen.setDashPattern({1, 1});
            painter.setPen(pen);
            painter.drawLine(bar.left(), bar.top() + 2, bar.right() + 1, bar.top() + 2);
        }
    }
    if ( hasFocus() )
    {
        QStyleOptionFocusRect focus;
        focus.initFrom(this);
        focus.rect = style()->subElementRect(QStyle::SE_PushButtonFocusRect, &option, this);
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &painter, this);
    }
}

void UploadStatusWidget::changeEvent(QEvent *event)
{
    FCT_IDENTIFICATION;
    QAbstractButton::changeEvent(event);
    if ( event->type() == QEvent::PaletteChange
         || event->type() == QEvent::FontChange
         || event->type() == QEvent::LocaleChange )
        updatePresentation();
}
