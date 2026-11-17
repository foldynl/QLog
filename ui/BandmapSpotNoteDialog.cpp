#include "BandmapSpotNoteDialog.h"
#include "ui_BandmapSpotNoteDialog.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QMenu>
#include <QScreen>
#include <QStyle>
#include <QTextCursor>
#include <QWindow>
#include "data/Data.h"
#include "core/debug.h"
#include "core/LogParam.h"

MODULE_IDENTIFICATION("qlog.ui.bandmapspotnotedialog");

BandmapSpotNoteDialog::BandmapSpotNoteDialog(const DxSpot &spot, QWidget *parent) :
    QDialog(parent, Qt::Tool),
    spotId(spot.localId),
    ui(new Ui::BandmapSpotNoteDialog)
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);
    setAttribute(Qt::WA_DeleteOnClose);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    ui->noteHeader->installEventFilter(this);
    installEventFilter(this);
#else
    ui->noteHeader->unsetCursor();
#endif
    setWindowTitle(tr("Spot Note — %1").arg(spot.callsign));
    ui->callsignLabel->setText(spot.callsign);
    QString unit;
    unsigned char decimals;
    const double frequency = Data::MHz2UserFriendlyFreq(spot.freq, unit, decimals);
    ui->frequencyLabel->setText(QStringLiteral("%1 %2").arg(QString::number(frequency, 'f', decimals), unit));
    ui->noteEdit->setPlainText(spot.localNote);
    ui->clearButton->setEnabled(!spot.localNote.isEmpty());
    ui->noteEdit->setMinimumHeight(ui->noteEdit->fontMetrics().lineSpacing() * 4
                                  + 2 * ui->noteEdit->frameWidth());
    ui->warningLabel->hide();

    QMenu *saveMenu = new QMenu(this);
    const QList<QAction *> actions = {ui->saveLocallyAction, ui->saveMyNotesAction, ui->saveCommentAction};
    const SpotNoteTarget target = spot.localNote.isEmpty() ? LogParam::getBandmapNoteTarget()
                                                         : spot.localNoteTarget;
    ui->saveLocallyAction->setData(static_cast<int>(SpotNoteTarget::LOCAL_ONLY));
    ui->saveMyNotesAction->setData(static_cast<int>(SpotNoteTarget::MY_NOTES));
    ui->saveCommentAction->setData(static_cast<int>(SpotNoteTarget::COMMENT));
    saveMenu->addActions(actions);
    ui->saveButton->setMenu(saveMenu);
    // Changing the target must not activate the save action.
    const QAction *defaultAction = actions.at(static_cast<int>(target));
    ui->saveNoteAction->setText(defaultAction->text());
    ui->saveNoteAction->setToolTip(defaultAction->toolTip());
    ui->saveNoteAction->setData(static_cast<int>(target));
    ui->saveNoteAction->setIcon(style()->standardIcon(QStyle::SP_DialogSaveButton));
    ui->saveButton->setDefaultAction(ui->saveNoteAction);
    connect(saveMenu, &QMenu::triggered, this, [this](QAction *action)
    {
        ui->saveNoteAction->setText(action->text());
        ui->saveNoteAction->setToolTip(action->toolTip());
        ui->saveNoteAction->setData(action->data());
        rememberTarget = true;
    });
}

BandmapSpotNoteDialog::~BandmapSpotNoteDialog()
{
    FCT_IDENTIFICATION;

    delete ui;
}

void BandmapSpotNoteDialog::showAt(const QPoint &anchor)
{
    FCT_IDENTIFICATION;

    const int SCREEN_MARGIN = 8;
    const int EDITOR_WIDTH_CHARS = 36;
    QScreen *screen = QGuiApplication::primaryScreen();
    for ( QScreen *candidate : QGuiApplication::screens() )
    {
        if ( candidate->geometry().contains(anchor) )
        {
            screen = candidate;
            break;
        }
    }
    const QRect bounds = screen->availableGeometry().adjusted(SCREEN_MARGIN, SCREEN_MARGIN,
                                                               -SCREEN_MARGIN, -SCREEN_MARGIN);
    adjustSize();
    const int preferredWidth = qMin(fontMetrics().averageCharWidth() * EDITOR_WIDTH_CHARS, bounds.width());
    const int preferredHeight = qMax(sizeHint().height(), heightForWidth(preferredWidth))
                                - ui->noteEdit->sizeHint().height() + ui->noteEdit->minimumHeight();
    resize(preferredWidth, qMin(preferredHeight, bounds.height()));
    show();
    const QSize frameSize = frameGeometry().size();
    const QPoint frameOffset = pos() - frameGeometry().topLeft();
    QPoint position = anchor + QPoint(-frameSize.width(), SCREEN_MARGIN);
    if ( position.y() + frameSize.height() > bounds.bottom() )
        position.setY(anchor.y() - frameSize.height() - SCREEN_MARGIN);
    move(QPoint(qBound(bounds.left(), position.x(), qMax(bounds.left(), bounds.right() - frameSize.width() + 1)),
                 qBound(bounds.top(), position.y(), qMax(bounds.top(), bounds.bottom() - frameSize.height() + 1)))
          + frameOffset);
    raise();
    activateWindow();
    focusNoteEnd();
}

void BandmapSpotNoteDialog::focusNoteEnd()
{
    FCT_IDENTIFICATION;

    ui->noteEdit->moveCursor(QTextCursor::End);
    ui->noteEdit->setFocus();
}

void BandmapSpotNoteDialog::showUnavailableSpot()
{
    FCT_IDENTIFICATION;

    ui->warningLabel->show();
    ui->clearButton->setEnabled(false);
    ui->saveButton->setEnabled(false);
    ui->saveNoteAction->setEnabled(false);
    showAt(frameGeometry().topRight());
}

void BandmapSpotNoteDialog::clearNote()
{
    FCT_IDENTIFICATION;

    emit saveRequested(QString(), SpotNoteTarget::LOCAL_ONLY, false);
}

void BandmapSpotNoteDialog::saveNote()
{
    FCT_IDENTIFICATION;

    emit saveRequested(ui->noteEdit->toPlainText(),
                       static_cast<SpotNoteTarget>(ui->saveButton->defaultAction()->data().toInt()), rememberTarget);
}

void BandmapSpotNoteDialog::keyPressEvent(QKeyEvent *event)
{
    FCT_IDENTIFICATION;

    if ( ui->saveButton->hasFocus() && ui->saveButton->isEnabled()
         && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) )
    {
        event->accept();
        ui->saveButton->click();
        return;
    }
    QDialog::keyPressEvent(event);
}

#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
void BandmapSpotNoteDialog::mousePressEvent(QMouseEvent *event)
{
    FCT_IDENTIFICATION;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPoint position = event->position().toPoint();
#else
    const QPoint position = event->pos();
#endif
    if ( event->button() == Qt::LeftButton
         && ui->noteHeader->rect().contains(ui->noteHeader->mapFrom(this, position)) )
    {
        ui->noteHeader->setCursor(Qt::ClosedHandCursor);
        if ( windowHandle()->startSystemMove() )
        {
            event->accept();
            return;
        }
        ui->noteHeader->setCursor(Qt::OpenHandCursor);
    }
    QDialog::mousePressEvent(event);
}

bool BandmapSpotNoteDialog::eventFilter(QObject *object, QEvent *event)
{
    FCT_IDENTIFICATION;

    // A native move can consume the release; also reset when the pointer returns.
    if ( event->type() == QEvent::Enter || event->type() == QEvent::MouseButtonRelease
         || event->type() == QEvent::NonClientAreaMouseButtonRelease
         || (event->type() == QEvent::MouseMove
             && !(static_cast<QMouseEvent *>(event)->buttons() & Qt::LeftButton)) )
        ui->noteHeader->setCursor(Qt::OpenHandCursor);

    return QDialog::eventFilter(object, event);
}
#endif
