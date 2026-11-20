#include "QSOValidationStyle.h"
#include "validationEngine/QSOValidationTypes.h"
#include "core/debug.h"
#include <QPainter>

MODULE_IDENTIFICATION("qlog.ui.component.qsovalidationstyle");

const QColor QSOValidationStyle::ERROR_COLOR("#d34343");
const QColor QSOValidationStyle::WARNING_COLOR("#d68a16");
const QColor QSOValidationStyle::INFORMATION_COLOR("#3578cf");

void QSOValidationStyle::drawSeverityDot(QPainter &painter, const QRectF &bounds, int severity)
{
    FCT_IDENTIFICATION;

    const QColor &color = severity == QSOValidationRuleInfo::QLOG_SEVERITY_ERROR ? ERROR_COLOR
                                                                            : severity == QSOValidationRuleInfo::QLOG_SEVERITY_WARNING ? WARNING_COLOR
                                                                                                                                  : INFORMATION_COLOR;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(bounds.adjusted(bounds.width() / 4, bounds.height() / 4,
                                        -bounds.width() / 4, -bounds.height() / 4));
    painter.restore();
}
