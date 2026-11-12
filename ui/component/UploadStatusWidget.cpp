#include <QPainter>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QTextDocumentFragment>
#include <QEvent>
#include "UploadStatusWidget.h"
#include "core/debug.h"

MODULE_IDENTIFICATION("qlog.ui.component.uploadstatuswidget");

static constexpr int MIN_INDICATOR_DIAMETER = 8;
static constexpr int INDICATOR_SPACING = 4;
static constexpr int SIDE_PADDING = 8;
static constexpr int VERTICAL_PADDING = 3;
static constexpr int LABEL_INSET = 4;
static constexpr int TEXT_INDICATOR_SPACING = 8;
static constexpr qreal SYMBOL_INSET = 1;
static constexpr qreal OUTLINE_WIDTH = 1.5;
static constexpr qreal CROSS_WIDTH = 2;

UploadStatusWidget::UploadStatusWidget(QWidget *parent) : QToolButton(parent)
{
    FCT_IDENTIFICATION;

    setText(tr("Uploads"));
    setToolButtonStyle(Qt::ToolButtonTextOnly);
    setAutoRaise(true);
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

QColor UploadStatusWidget::statusColor(const UploadStatusMonitor::ServiceStatus &status) const
{
    FCT_IDENTIFICATION;

    if ( status.state == UploadStatusMonitor::UNAVAILABLE )
        return QColor("red");

    if ( status.state == UploadStatusMonitor::UPDATING )
        return QColor("gray");

    if ( status.pending )
        return QColor("orange");

    return QColor("green");
}

void UploadStatusWidget::updatePresentation()
{
    FCT_IDENTIFICATION;

    QString tooltip = "<table cellspacing=\"0\" cellpadding=\"2\">";
    tooltip += "<tr><td colspan=\"2\" style=\"padding-bottom:8px\"><big><b>"
               + tr("QSO to upload").toHtmlEscaped() + "</b></big></td></tr>";
    const int separator = current.scopeDescription.indexOf("<br/>");
    const QString summary = separator < 0 ? current.scopeDescription : current.scopeDescription.left(separator);
    const QString details = separator < 0 ? QString() : current.scopeDescription.mid(separator + 5);
    tooltip += "<tr><td colspan=\"2\" style=\"padding-bottom:8px\">" + summary + "</td></tr>";
    tooltip += "<tr><td colspan=\"2\"><table cellspacing=\"0\" cellpadding=\"2\">";
    QString description = QTextDocumentFragment::fromHtml(current.scopeDescription).toPlainText();
    QStringList reasons;

    for ( const auto &status : current.services )
    {
        const QString name = UploadSelection::serviceName(status.service);
        const QString value = status.state == UploadStatusMonitor::READY ? locale().toString(status.pending)
                                                                         : status.state == UploadStatusMonitor::UPDATING ? tr("Updating")
                                                                                                                         : tr("Unavailable");
        const QString color = statusColor(status).name();
        const QString symbol = status.state == UploadStatusMonitor::READY ? QString::fromUtf8("●")
                                                                          : status.state == UploadStatusMonitor::UPDATING ? QString::fromUtf8("○")
                                                                                                                          : QString::fromUtf8("×");
        QString valueHtml = value.toHtmlEscaped();
        if ( status.state == UploadStatusMonitor::READY && status.pending )
            valueHtml = "<b>" + valueHtml + "</b>";

        if ( status.state != UploadStatusMonitor::READY || status.pending )
            valueHtml = "<font color=\"" + color + "\">" + valueHtml + "</font>";

        tooltip += "<tr><td><font color=\"" + color + "\">" + symbol
                   + "</font>&nbsp;&nbsp;" + name.toHtmlEscaped() + "</td><td align=\"right\" style=\"padding-left:12px\">"
                   + valueHtml + "</td></tr>";

        if ( status.state == UploadStatusMonitor::UNAVAILABLE && !status.reason.isEmpty() )
            reasons.append(status.reason);

        description += tr("; %1: %2").arg(name, value);
    }
    tooltip += "</table></td></tr>";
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
    const int diameter = qMax(MIN_INDICATOR_DIAMETER, metrics.height() / 2);
    const int indicatorsWidth = count * diameter + qMax(0, count - 1) * INDICATOR_SPACING;
    const int menuIndicatorWidth = style()->pixelMetric(QStyle::PM_MenuButtonIndicator, nullptr, this);
    return QSize(metrics.horizontalAdvance(text()) + indicatorsWidth + 2 * SIDE_PADDING + TEXT_INDICATOR_SPACING + menuIndicatorWidth,
                 metrics.height() + 2 * VERTICAL_PADDING);
}

void UploadStatusWidget::paintEvent(QPaintEvent *)
{
    FCT_IDENTIFICATION;

    if ( current.services.isEmpty() )
        return;

    QPainter painter(this);
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.state &= ~(QStyle::State_MouseOver | QStyle::State_Raised);
    option.text.clear();
    style()->drawComplexControl(QStyle::CC_ToolButton, &option, &painter, this);

    // Keep the native dropdown indicator centered like the other status bar buttons.
    const int menuIndicatorWidth = style()->pixelMetric(QStyle::PM_MenuButtonIndicator, nullptr, this);
    const int arrowSize = qMax(1, menuIndicatorWidth / 2);
    QRect arrowRect(0, 0, arrowSize, arrowSize);
    arrowRect.moveCenter(QRect(width() - menuIndicatorWidth, 0, menuIndicatorWidth, height()).center());
    QStyleOptionToolButton arrowOption(option);
    arrowOption.rect = QStyle::visualRect(layoutDirection(), rect(), arrowRect);
    style()->drawPrimitive(QStyle::PE_IndicatorArrowDown, &arrowOption, &painter, this);

    const int textWidth = fontMetrics().horizontalAdvance(text());
    QStyleOptionToolButton labelOption(option);
    labelOption.text = text();
    labelOption.rect = QStyle::visualRect(layoutDirection(), rect(), QRect(LABEL_INSET, 0, textWidth + 2 * LABEL_INSET, height()));
    style()->drawControl(QStyle::CE_ToolButtonLabel, &labelOption, &painter, this);
    const int count = static_cast<int>(current.services.size());
    const int indicatorsLeft = textWidth + SIDE_PADDING + TEXT_INDICATOR_SPACING;
    const int diameter = qMax(MIN_INDICATOR_DIAMETER, fontMetrics().height() / 2);
    painter.setRenderHint(QPainter::Antialiasing);
    for ( int index = 0; index < count; ++index )
    {
        const auto &status = current.services.at(index);
        const QColor color = statusColor(status);
        const int left = indicatorsLeft + index * (diameter + INDICATOR_SPACING);
        const QRectF indicator = QStyle::visualRect(layoutDirection(), rect(),
                                                   QRect(left, (height() - diameter) / 2, diameter, diameter));
        if ( status.state == UploadStatusMonitor::READY )
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawEllipse(indicator);
        }
        else if ( status.state == UploadStatusMonitor::UPDATING )
        {
            painter.setPen(QPen(color, OUTLINE_WIDTH));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(indicator.adjusted(SYMBOL_INSET, SYMBOL_INSET, -SYMBOL_INSET, -SYMBOL_INSET));
        }
        else
        {
            painter.setPen(QPen(color, CROSS_WIDTH, Qt::SolidLine, Qt::RoundCap));
            const QRectF cross = indicator.adjusted(SYMBOL_INSET, SYMBOL_INSET, -SYMBOL_INSET, -SYMBOL_INSET);
            painter.drawLine(cross.topLeft(), cross.bottomRight());
            painter.drawLine(cross.topRight(), cross.bottomLeft());
        }
    }
}

void UploadStatusWidget::changeEvent(QEvent *event)
{
    FCT_IDENTIFICATION;

    QToolButton::changeEvent(event);
    if ( event->type() == QEvent::PaletteChange
         || event->type() == QEvent::FontChange
         || event->type() == QEvent::LocaleChange )
        updatePresentation();
}
