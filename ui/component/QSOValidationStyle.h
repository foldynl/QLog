#ifndef QLOG_UI_COMPONENT_QSOVALIDATIONSTYLE_H
#define QLOG_UI_COMPONENT_QSOVALIDATIONSTYLE_H

#include <QColor>
#include <QRectF>

class QPainter;

class QSOValidationStyle
{
public:
    static void drawSeverityDot(QPainter &painter, const QRectF &bounds, int severity);

private:
    static const QColor ERROR_COLOR;
    static const QColor WARNING_COLOR;
    static const QColor INFORMATION_COLOR;
};

#endif // QLOG_UI_COMPONENT_QSOVALIDATIONSTYLE_H
