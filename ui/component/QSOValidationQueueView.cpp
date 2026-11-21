#include "QSOValidationQueueView.h"
#include "QSOValidationStyle.h"
#include "models/QSOValidationModel.h"
#include "validationEngine/QSOValidationEngine.h"
#include "core/debug.h"
#include <QApplication>
#include <QPainter>
#include <QStyledItemDelegate>

MODULE_IDENTIFICATION("qlog.ui.component.qsovalidationqueueview");

class QSOValidationCardDelegate : public QStyledItemDelegate
{
    Q_DECLARE_TR_FUNCTIONS(QSOValidationCardDelegate)

public:
    explicit QSOValidationCardDelegate(QObject *parent) : QStyledItemDelegate(parent)
    {
        FCT_IDENTIFICATION;

        for ( const auto &rule : QSOValidationEngine::rules() )
            titles.insert(rule.id, rule.name);
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        FCT_IDENTIFICATION;
        return QSize(0, option.fontMetrics.height() * 4);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        FCT_IDENTIFICATION;

        const int line = option.fontMetrics.height();
        const int inset = qMax(6, line / 3);
        const QRect card = option.rect.adjusted(2, 3, -3, -5);
        const bool selected = option.state & QStyle::State_Selected;
        const bool draft = index.data(QSOValidationModel::DRAFT_ROLE).toBool();
        const QPalette palette = QApplication::palette();
        const QColor text = palette.color(QPalette::Text);

        QColor border = text;
        border.setAlpha(selected ? 180 : 38);

        if ( selected || option.state & QStyle::State_MouseOver )
            border = palette.color(QPalette::Highlight);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(border, selected ? 1.5 : 1));
        painter->setBrush(palette.color(QPalette::Base));
        painter->drawRoundedRect(card, inset, inset);

        if ( draft )
        {
            QColor tint = DRAFT_COLOR;
            tint.setAlpha(18);
            painter->setPen(Qt::NoPen);
            painter->setBrush(tint);
            painter->drawRoundedRect(card.adjusted(1, 1, -1, -1), inset, inset);
            painter->setBrush(DRAFT_COLOR);
            painter->drawRoundedRect(QRect(card.left() + 2, card.top() + inset, 3, card.height() - 2 * inset), 1, 1);
        }

        if ( selected )
        {
            QColor tint = palette.color(QPalette::Highlight);
            tint.setAlpha(16);
            painter->setPen(Qt::NoPen);
            painter->setBrush(tint);
            painter->drawRoundedRect(card.adjusted(1, 1, -1, -1), inset, inset);
        }

        QRect content = card.adjusted(inset, inset, -inset, -inset);
        const int severity = index.data(QSOValidationModel::QLOG_SEVERITY_PRIORITY_ROLE).toInt();
        const int count = index.data(QSOValidationModel::ISSUE_COUNT_ROLE).toInt();
        const QRect badge(content.right() - line * 2, content.top(), line * 2, line);
        QSOValidationStyle::drawSeverityDot(*painter, QRectF(badge.left(), badge.top(), line, line), severity);
        painter->setPen(text);
        painter->setFont(option.font);
        painter->drawText(badge.adjusted(line, 0, 0, 0), Qt::AlignRight | Qt::AlignVCenter, QString::number(count));

        QFont title = option.font;
        title.setBold(true);

        if ( title.pointSizeF() > 0 )
            title.setPointSizeF(title.pointSizeF() * 1.12);

        painter->setFont(title);
        QRect call = content;
        call.setHeight(line);
        call.setRight(badge.left() - inset);
        painter->drawText(call,
                          Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(title).elidedText(index.data().toString(), Qt::ElideRight, call.width()));
        painter->setFont(option.font);
        QColor muted = text;
        muted.setAlpha(175);
        painter->setPen(muted);
        const QString summary = tr("%1 · %2").arg(index.sibling(index.row(), QSOValidationModel::TIME).data().toString(),
                                                      index.sibling(index.row(), QSOValidationModel::BAND_MODE).data().toString());
        QRect detail = content;
        detail.setTop(content.top() + line);
        detail.setHeight(line);
        painter->drawText(detail,
                          Qt::AlignLeft | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(summary, Qt::ElideRight, detail.width()));
        const QString rule = titles.value(index.data(QSOValidationModel::RULE_ROLE).toString(), tr("Review findings"));
        const QString description = draft ? tr("Unsaved changes")
                                          : count > 1 ? tr("%1 + %2 more").arg(rule).arg(count - 1)
                                                      : rule;
        if ( draft )
        {
            painter->setPen(palette.color(QPalette::Window).lightness() < 128 ? DRAFT_TEXT_ON_DARK_COLOR
                                                                              : DRAFT_TEXT_ON_LIGHT_COLOR);
            QFont pending = option.font;
            pending.setBold(true);
            painter->setFont(pending);
        }
        detail.translate(0, line);
        painter->drawText(detail,
                          Qt::AlignLeft | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(description, Qt::ElideRight, detail.width()));

        if ( option.state & QStyle::State_HasFocus )
        {
            QPen focus(palette.color(QPalette::Highlight));
            focus.setStyle(Qt::DotLine);
            painter->setPen(focus);
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(card.adjusted(3, 3, -3, -3), inset, inset);
        }
        painter->restore();
    }
private:
    static const QColor DRAFT_COLOR;
    static const QColor DRAFT_TEXT_ON_DARK_COLOR;
    static const QColor DRAFT_TEXT_ON_LIGHT_COLOR;
    QHash<QString, QString> titles;
};

const QColor QSOValidationCardDelegate::DRAFT_COLOR("#b37815");
const QColor QSOValidationCardDelegate::DRAFT_TEXT_ON_DARK_COLOR("#ebc372");
const QColor QSOValidationCardDelegate::DRAFT_TEXT_ON_LIGHT_COLOR("#986409");

QSOValidationQueueView::QSOValidationQueueView(QWidget *parent) : QListView(parent)
{
    FCT_IDENTIFICATION;
    setItemDelegate(new QSOValidationCardDelegate(this));
}
