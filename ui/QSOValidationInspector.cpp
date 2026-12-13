#include "QSOValidationInspector.h"
#include "ui_QSOValidationInspector.h"
#include "ui_QSOValidationFrequencyEditor.h"
#include "ui_QSOValidationTextEditor.h"
#include "ui_QSOValidationPlainTextEditor.h"
#include "ui/component/FreqQSpinBox.h"
#include "ui/component/MultiselectCompleter.h"
#include "ui/component/ModeSubmodeDelegate.h"
#include "ui/component/QSOValidationStyle.h"
#include "validationEngine/QSOValidationEngine.h"
#include "core/debug.h"
#include "data/Callsign.h"
#include "data/Data.h"
#include "data/QSOFieldEnums.h"
#include "models/SqlListModel.h"
#include "rig/macros.h"
#include <QComboBox>
#include <QDateEdit>
#include <QStringListModel>
#include <QDateTimeEdit>
#include <QLineEdit>
#include <QTextEdit>
#include <QPlainTextEdit>
#include <QRegularExpressionValidator>
#include <QIntValidator>
#include <QSignalBlocker>
#include <QScrollBar>
#include <QTimeZone>
#include <QPainter>
#include <QSqlError>
#include <algorithm>

MODULE_IDENTIFICATION("qlog.ui.qsovalidationinspector");

QSOValidationInspector::QSOValidationInspector(const QSqlRecord &contactSchema,
                                               const QHash<QString,QString> &fieldLabels,
                                               QWidget *parent) :
    QWidget(parent),
    ui(new Ui::QSOValidationInspector),
    schema(contactSchema),
    labels(fieldLabels),
    stationExpression(Callsign::callsignRegEx())
{
    FCT_IDENTIFICATION;

    ui->setupUi(this);
    stationExpression.optimize();

    connect(ui->previousIssue, &QToolButton::clicked, this, [this]() { emit navigationRequested(-1); });
    connect(ui->nextIssue, &QToolButton::clicked, this, [this]() { emit navigationRequested(1); });

    ui->duplicatePage->hide();
    ui->repairTextButton->hide();
    ui->stationPage->hide();
    ui->stationCQEdit->setValidator(new QIntValidator(Data::getCQZMin(), Data::getCQZMax(), this));
    ui->stationITUEdit->setValidator(new QIntValidator(Data::getITUZMin(), Data::getITUZMax(), this));
    connect(ui->stationCallsignEdit, &QLineEdit::textEdited, this, [this](const QString &text)
    {
        changeValue("station_callsign", text);
    });
    connect(ui->stationOperatorEdit, &QLineEdit::textEdited, this, [this](const QString &text)
    {
        changeValue("operator", text);
    });
    connect(ui->stationCallsignEdit, &QLineEdit::editingFinished, this, &QSOValidationInspector::suggestStationValues);
    connect(ui->stationOperatorEdit, &QLineEdit::editingFinished, this, &QSOValidationInspector::suggestStationValues);
    connect(ui->stationCQEdit, &QLineEdit::textEdited, this, [this](const QString &text)
    {
        editStationValue("my_cq_zone", text);
    });
    connect(ui->stationITUEdit, &QLineEdit::textEdited, this, [this](const QString &text)
    {
        editStationValue("my_itu_zone", text);
    });
    connect(ui->stationCountryEdit, QOverload<int>::of(&QComboBox::activated), this, [this](int)
    {
        editStationValue("my_dxcc", ui->stationCountryEdit->currentData(Qt::UserRole + 1));
    });

    connect(ui->relatedButton, &QToolButton::clicked, this, [this]()
    {
        emit relatedRequested(ui->relatedCombo->currentData().toLongLong());
    });
    connect(ui->deleteCurrentButton, &QPushButton::clicked, this, [this]()
    {
        toggleDeletion(current.value("id").toLongLong());
    });
    connect(ui->deleteRelatedButton, &QPushButton::clicked, this, [this]()
    {
        toggleDeletion(ui->relatedCombo->currentData().toLongLong());
    });

    clear(tr("Select a QSO to review its findings."));
}

QSOValidationInspector::~QSOValidationInspector()
{
    FCT_IDENTIFICATION;
    delete ui;
}

QString QSOValidationInspector::fieldLabel(const QString &field) const
{
    FCT_IDENTIFICATION;
    return labels.value(field, field.toUpper());
}

QString QSOValidationInspector::qsoSummary(const QSqlRecord &record) const
{
    FCT_IDENTIFICATION;
    return tr("#%1 · %2 · %3 · %4").arg(record.value("id").toString(),
                                       QSOValidationModel::displayValue(record.value("start_time"), QSOValidationField::DATE_TIME, locale),
                                       record.value("band").toString(),
                                       QSOValidationModel::displayMode(record));
}

void QSOValidationInspector::clearEditors()
{
    FCT_IDENTIFICATION;

    // Spin boxes can finish editing while their old page is being removed.
    for ( QWidget *widget : ui->fieldsPage->findChildren<QWidget *>() )
        if ( widget->property("validationEditor").toBool() )
            disconnect(widget, nullptr, this, nullptr);

    for ( int index = ui->fieldsLayout->count() - 1; index >= 0; --index )
    {
        int row, column, rowSpan, columnSpan;
        ui->fieldsLayout->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);
        if ( row == 0 )
            continue;
        QLayoutItem *item = ui->fieldsLayout->takeAt(index);
        delete item->widget();
        delete item;
    }
}

void QSOValidationInspector::clear(const QString &message)
{
    FCT_IDENTIFICATION;

    clearEditors();

    current = QSqlRecord();
    issue = QSOValidationIssue();
    comparisonGroup.clear();
    comparisonRecords.clear();
    comparisonUnavailable = false;
    ui->emptyLabel->setText(message);
    const int size = style()->pixelMetric(QStyle::PM_LargeIconSize, nullptr, this);
    ui->emptyIcon->setPixmap(style()->standardIcon(QStyle::SP_FileDialogContentsView).pixmap(size, size));
    ui->pages->setCurrentWidget(ui->emptyPage);
}

void QSOValidationInspector::setIssue(const QSqlRecord &record, const QSOValidationIssue &finding,
                                      const QVariantMap &draftValues, const QStringList &bandChoices, const QStringList &modeChoices,
                                      const QHash<qint64, QSqlRecord> &relatedRecords, bool allowEditing,
                                      const QSet<QString> &manualStationFields)
{
    FCT_IDENTIFICATION;

    clearEditors();

    QSet<qint64> group;

    if ( !finding.relatedIds.isEmpty() )
    {
        group.insert(record.value("id").toLongLong());
        for ( qint64 id : finding.relatedIds )
            group.insert(id);
    }

    // Snapshots are invalidated explicitly; drafts and navigation reuse the group.
    if ( group != comparisonGroup )
    {
        comparisonRecords.clear();
        comparisonUnavailable = false;
    }

    comparisonGroup = group;
    current = record;
    issue = finding;
    values = draftValues;
    stationOverrides = manualStationFields;
    editable = allowEditing;

    ui->pages->setCurrentWidget(ui->issuePage);
    ui->callsignLabel->setText(record.value("callsign").toString());
    ui->qsoLabel->setText(qsoSummary(record));
    QString title = tr("Finding");
    QStringList snapshotFields;

    for ( const auto &rule : QSOValidationEngine::rules() )
        if ( rule.id == issue.ruleId )
        {
            title = rule.name;
            snapshotFields = rule.snapshotColumns;
        }

    ui->titleLabel->setText(title);
    ui->explanationLabel->setText(issue.messages.join("\n"));
    ui->severityLabel->setText(QSOValidationEngine::severityName(issue.severity));

    const int size = style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, this);
    const qreal ratio = devicePixelRatioF();
    QPixmap dot(qRound(size * ratio), qRound(size * ratio));
    dot.setDevicePixelRatio(ratio);
    dot.fill(Qt::transparent);
    QPainter painter(&dot);
    QSOValidationStyle::drawSeverityDot(painter, QRectF(0, 0, size, size), issue.severity);
    painter.end();
    ui->severityIcon->setPixmap(dot);
    const bool stationIssue = issue.ruleId == "missing_station_callsign" && issue.relatedIds.isEmpty();
    ui->fieldsPage->setVisible(issue.relatedIds.isEmpty() && !stationIssue);
    ui->stationPage->setVisible(stationIssue);
    ui->duplicatePage->setVisible(!issue.relatedIds.isEmpty());
    ui->repairTextButton->setVisible(!issue.textProblems.isEmpty());

    if ( !issue.relatedIds.isEmpty() )
    {
        const qint64 previousPeer = ui->relatedCombo->currentData().toLongLong();
        const QSignalBlocker blocker(ui->relatedCombo);
        ui->relatedCombo->clear();

        for ( qint64 id : issue.relatedIds )
        {
            if ( id == current.value("id").toLongLong() )
                continue;

            const QSqlRecord peer = relatedRecords.value(id);
            ui->relatedCombo->addItem(peer.isEmpty() ? tr("QSO #%1").arg(id)
                                                     : tr("%1 · %2").arg(peer.value("callsign").toString(),
                                                                               qsoSummary(peer)),
                                      id);
        }
        const int previousIndex = ui->relatedCombo->findData(previousPeer);

        if ( previousIndex >= 0 )
            ui->relatedCombo->setCurrentIndex(previousIndex);

        showComparison();
    }
    else if ( stationIssue )
    {
        ui->stationHint->setText(tr("Review the station details before saving. You can adjust the suggested values."));
        showStationValues();
    }
    else if ( !issue.textProblems.isEmpty() )
        showTextProblems(bandChoices, modeChoices);
    else if ( issue.ruleId == "invalid_mode_submode" )
        showModeSubmode();
    else
    {
        QHash<QString, QSOValidationField> types;
        for ( const QSOValidationField &field : QSOValidationEngine::editableFields(issue.ruleId, schema) )
            types.insert(field.name(schema), field);

        QStringList reviewFields = issue.fields;
        for ( const QString &field : issue.fields )
        {
            const QSOFieldEnums::Binding *binding = types.value(field).enumeration;
            if ( binding )
                for ( const QString &related : binding->relatedNames(schema) )
                    if ( !reviewFields.contains(related) )
                        reviewFields.append(related);
        }
        // Rule context values are shown for review but stay unchanged unless the finding marks them.
        QSet<QString> contextFields;
        for ( const QString &field : static_cast<const QStringList &>(snapshotFields) )
            if ( !reviewFields.contains(field) )
            {
                reviewFields.append(field);
                contextFields.insert(field);
            }
        int row = 1;
        for ( const QString &field : reviewFields )
        {
            const QSOValidationField metadata = types.value(field);
            const QSOValidationField::Type type = metadata.type;
            QLabel *caption = new QLabel(fieldLabel(field), ui->fieldsPage);
            QLabel *original = new QLabel(QSOValidationModel::displayValue(record.value(field), type, locale), ui->fieldsPage);

            original->setTextFormat(Qt::PlainText);
            original->setWordWrap(true);
            original->setTextInteractionFlags(Qt::TextSelectableByMouse);
            ui->fieldsLayout->addWidget(caption, row, 0, Qt::AlignTop);
            ui->fieldsLayout->addWidget(original, row, 1, Qt::AlignTop);

            if ( types.contains(field) && !contextFields.contains(field) )
            {
                QWidget *editor = createEditor(field, metadata, values.value(field, record.value(field)), bandChoices, modeChoices);
                caption->setBuddy(editor);
                ui->fieldsLayout->addWidget(editor, row, 2, Qt::AlignTop);
            }
            else
            {
                const int column = schema.indexOf(field);
                const bool sotaAltitude = column == LogbookModel::COLUMN_ALTITUDE || column == LogbookModel::COLUMN_MY_ALTITUDE;
                QLabel *reason = new QLabel(sotaAltitude ? tr("Updated when the SOTA reference changes.")
                                                        : tr("Related value · unchanged"), ui->fieldsPage);
                reason->setTextFormat(Qt::PlainText);
                reason->setWordWrap(true);
                ui->fieldsLayout->addWidget(reason, row, 2, Qt::AlignTop);
            }
            ++row;
        }
    }
    ui->cardScroll->verticalScrollBar()->setValue(0);
    setEditable(allowEditing);
}

void QSOValidationInspector::showStationValues()
{
    FCT_IDENTIFICATION;

    SqlListModel *countries = qobject_cast<SqlListModel *>(ui->stationCountryEdit->model());
    if ( !countries || countries->lastError().isValid() )
    {
        if ( countries )
            countries->refresh();
        else
            countries = new SqlListModel("SELECT id, translate_to_locale(name), name FROM dxcc_entities_clublog ORDER BY 2 COLLATE LOCALEAWARE ASC", " ", ui->stationCountryEdit);
        while ( countries->canFetchMore(QModelIndex()) )
            countries->fetchMore(QModelIndex());
        ui->stationCountryEdit->setEnabled(!countries->lastError().isValid());
        if ( countries->lastError().isValid() )
        {
            qCWarning(runtime) << countries->lastError();
            ui->stationHint->setText(tr("The country list could not be loaded."));
        }
        ui->stationCountryEdit->setModel(countries);
        ui->stationCountryEdit->setModelColumn(1);
    }
    const QVariant dxcc = values.value("my_dxcc", current.value("my_dxcc"));
    const int row = dxcc.isNull() ? 0 : ui->stationCountryEdit->findData(dxcc, Qt::UserRole + 1);
    ui->stationCountryEdit->setEditable(row < 0);
    ui->stationCountryEdit->setCurrentIndex(row);
    if ( row < 0 )
    {
        ui->stationCountryEdit->lineEdit()->setReadOnly(true);
        ui->stationCountryEdit->setEditText(tr("Unknown DXCC (%1)").arg(dxcc.toString()));
    }
    const struct StationField
    {
        QString name;
        QLineEdit *editor;
        QLabel *original;
        QLabel *caption;
        QLabel *source;
    } fields[] = {
        {"station_callsign", ui->stationCallsignEdit, ui->stationCallsignOriginal, ui->stationCallsignCaption, nullptr},
        {"operator", ui->stationOperatorEdit, ui->stationOperatorOriginal, ui->stationOperatorCaption, nullptr},
        {"my_dxcc", nullptr, ui->stationCountryOriginal, ui->stationCountryCaption, ui->stationCountrySource},
        {"my_cq_zone", ui->stationCQEdit, ui->stationCQOriginal, ui->stationCQCaption, ui->stationCQSource},
        {"my_itu_zone", ui->stationITUEdit, ui->stationITUOriginal, ui->stationITUCaption, ui->stationITUSource}
    };
    for ( const StationField &field : fields )
    {
        const QString caption = fieldLabel(field.name);
        if ( field.caption->text() != caption )
        {
            field.caption->setText(caption);
            QFont font = field.caption->font();
            font.setBold(true);
            field.caption->setFont(font);
            // Reserve the changed-label width so highlighting cannot shift the editors.
            field.caption->setMinimumWidth(field.caption->sizeHint().width());
        }
        const QVariant before = current.value(field.name);
        const QVariant after = values.value(field.name, before);
        const QVariant original = field.name == "my_dxcc" ? current.value("my_country_intl") : before;
        field.original->setText(QSOValidationModel::displayValue(original, QSOValidationField::TEXT, locale));
        if ( field.name == "my_dxcc" && !before.isNull() )
        {
            const int originalRow = ui->stationCountryEdit->findData(before, Qt::UserRole + 1);
            if ( originalRow >= 0 )
                field.original->setText(ui->stationCountryEdit->itemText(originalRow));
        }
        if ( field.editor && field.editor->text() != after.toString() )
            field.editor->setText(after.toString());
        bool changed = after != before;
        if ( field.name == "my_dxcc" )
            changed |= values.value("my_country_intl", current.value("my_country_intl")) != current.value("my_country_intl")
                       || values.value("my_country", current.value("my_country")) != current.value("my_country");
        if ( field.source )
        {
            const bool manual = stationOverrides.contains(field.name);
            field.source->setVisible(manual || changed);
            field.source->setText(manual ? tr("Manually edited") : tr("Suggested"));
        }
        QFont font = field.caption->font();
        font.setBold(changed);
        field.caption->setFont(font);
    }
}

void QSOValidationInspector::editStationValue(const QString &field, const QVariant &value)
{
    FCT_IDENTIFICATION;

    QVariantMap edits{{field, value}};
    if ( field == "my_dxcc" )
        edits = Data::stationCountryFields(value, ui->stationCountryEdit->currentData(Qt::UserRole + 3).toString());
    for ( QVariantMap::const_iterator edit = edits.constBegin(); edit != edits.constEnd(); ++edit )
    {
        stationOverrides.insert(edit.key());
        values.insert(edit.key(), edit.value());
    }
    emit stationValuesChanged(edits, stationOverrides);
    showStationValues();
}

void QSOValidationInspector::suggestStationValues()
{
    FCT_IDENTIFICATION;

    if ( issue.ruleId != "missing_station_callsign" || !editable )
        return;
    const QString before = Data::stationCallsign(current.value("station_callsign").toString(), current.value("operator").toString());
    const QString after = Data::stationCallsign(values.value("station_callsign", current.value("station_callsign")).toString(),
                                               values.value("operator", current.value("operator")).toString());
    QVariantMap proposed = Data::stationFields(DxccEntity());
    bool suggested = false;
    if ( before != after )
    {
        const QRegularExpressionMatch match = stationExpression.match(after);
        DxccEntity entity = !after.isEmpty() && match.capturedLength() == after.size() ? Data::instance()->lookupDxcc(after) : DxccEntity();
        if ( entity.dxcc )
        {
            const int row = ui->stationCountryEdit->findData(entity.dxcc, Qt::UserRole + 1);
            if ( row >= 0 )
            {
                entity.country = ui->stationCountryEdit->itemData(row, Qt::UserRole + 3).toString();
                proposed = Data::stationFields(entity);
                suggested = true;
            }
        }
        ui->stationHint->setText(suggested ? tr("Suggested from %1. Review the country and zones before saving.").arg(after)
                                         : tr("The station details could not be determined. Review the country and zones manually."));
    }
    else
        ui->stationHint->setText(tr("The station callsign is unchanged. Existing station details are kept."));

    QVariantMap edits;
    for ( QVariantMap::const_iterator field = proposed.constBegin(); field != proposed.constEnd(); ++field )
    {
        if ( !stationOverrides.contains(field.key()) )
            values.insert(field.key(), suggested ? field.value() : current.value(field.key()));
        edits.insert(field.key(), values.value(field.key(), current.value(field.key())));
    }
    emit stationValuesChanged(edits, stationOverrides);
    showStationValues();
}

void QSOValidationInspector::showModeSubmode()
{
    FCT_IDENTIFICATION;

    QLabel *caption = new QLabel(tr("%1 / %2").arg(fieldLabel("mode"), fieldLabel("submode")), ui->fieldsPage);
    const QString mode = current.value("mode").toString();
    const QString submode = current.value("submode").toString();
    QLabel *original = new QLabel(tr("%1 / %2").arg(mode.isEmpty() ? tr("Empty") : mode,
                                                   submode.isEmpty() ? tr("Empty") : submode), ui->fieldsPage);
    original->setTextFormat(Qt::PlainText);
    original->setTextInteractionFlags(Qt::TextSelectableByMouse);
    ModeSubmodeEditor *editor = new ModeSubmodeEditor(true, ui->fieldsPage);
    editor->setProperty("validationEditor", true);
    editor->setModeSubmode(values.value("mode", current.value("mode")).toString(),
                           values.value("submode", current.value("submode")).toString());
    caption->setBuddy(editor);
    ui->fieldsLayout->addWidget(caption, 1, 0, Qt::AlignTop);
    ui->fieldsLayout->addWidget(original, 1, 1, Qt::AlignTop);
    ui->fieldsLayout->addWidget(editor, 1, 2, Qt::AlignTop);
    connect(editor, &ModeSubmodeEditor::valuesChanged, this, &QSOValidationInspector::modeSubmodeChanged);
}

void QSOValidationInspector::showTextProblems(const QStringList &bands, const QStringList &modes)
{
    FCT_IDENTIFICATION;

    QHash<QString, QSOValidationField> types;
    for ( const QSOValidationField &field : QSOValidationEngine::editableFields(QString(), schema) )
        types.insert(field.name(schema), field);

    bool repairable = false;
    int row = 1;
    for ( const QSOValidationTextProblem &problem : issue.textProblems )
    {
        const QString original = current.value(problem.field).toString();
        const QString proposed = values.value(problem.field, current.value(problem.field)).toString();
        const bool clean = !XmlText::hasInvalidCharacters(proposed);
        QLabel *caption = new QLabel(tr("%1 (%2)").arg(fieldLabel(problem.field), problem.field.toUpper()), ui->fieldsPage);
        caption->setTextFormat(Qt::PlainText);
        caption->setWordWrap(true);
        const QString::size_type offset = problem.characters.first().offset;
        QLabel *before = new QLabel(QSOValidationModel::displayInvalidText(original, offset), ui->fieldsPage);
        before->setTextFormat(Qt::PlainText);
        before->setWordWrap(true);
        before->setTextInteractionFlags(Qt::TextSelectableByMouse);
        ui->fieldsLayout->addWidget(caption, row, 0, Qt::AlignTop);
        ui->fieldsLayout->addWidget(before, row, 1, Qt::AlignTop);
        if ( types.contains(problem.field) && values.contains(problem.field) && clean )
        {
            QWidget *editor = createEditor(problem.field, types.value(problem.field), proposed, bands, modes);
            caption->setBuddy(editor);
            ui->fieldsLayout->addWidget(editor, row, 2, Qt::AlignTop);
        }
        else
        {
            QLabel *after = new QLabel(QSOValidationModel::displayInvalidText(proposed, offset), ui->fieldsPage);
            after->setTextFormat(Qt::PlainText);
            after->setWordWrap(true);
            after->setTextInteractionFlags(Qt::TextSelectableByMouse);
            ui->fieldsLayout->addWidget(after, row, 2, Qt::AlignTop);
        }

        if ( types.contains(problem.field) && !clean )
            repairable = true;
        ++row;
        if ( !types.contains(problem.field) )
        {
            QLabel *note = new QLabel(tr("This field is managed by QLog and cannot be changed here."), ui->fieldsPage);
            note->setWordWrap(true);
            ui->fieldsLayout->addWidget(note, row++, 1, 1, 2);
        }
    }
    ui->repairTextButton->setProperty("hasTextRepairs", repairable);
}

void QSOValidationInspector::prepareTextRepair()
{
    FCT_IDENTIFICATION;

    if ( !ui->repairTextButton->isEnabled() || !editable )
        return;
    QSet<QString> writable;
    for ( const QSOValidationField &field : QSOValidationEngine::editableFields(issue.ruleId, schema) )
        writable.insert(field.name(schema));
    QVariantMap repairs;
    for ( const QSOValidationTextProblem &problem : issue.textProblems )
        if ( writable.contains(problem.field) )
        {
            const QString value = values.value(problem.field, current.value(problem.field)).toString();
            const QString clean = XmlText::safeText(value, QChar(' '));
            if ( clean != value )
                repairs.insert(problem.field, clean);
        }
    if ( !repairs.isEmpty() )
        emit textRepairRequested(repairs);
}

void QSOValidationInspector::setIssuePosition(int position, int total)
{
    FCT_IDENTIFICATION;

    ui->issuePosition->setText(total > 0 ? tr("Issue %1 of %2").arg(position + 1).arg(total) : QString());
    ui->previousIssue->setEnabled(position > 0);
    ui->nextIssue->setEnabled(position + 1 < total);
    ui->previousIssue->setVisible(total > 1);
    ui->nextIssue->setVisible(total > 1);
}

void QSOValidationInspector::changeValue(const QString &field, const QVariant &value)
{
    FCT_IDENTIFICATION;

    values.insert(field, value);
    if ( !issue.textProblems.isEmpty() )
    {
        bool repairable = false;
        for ( const QSOValidationTextProblem &problem : issue.textProblems )
            if ( values.contains(problem.field) )
            {
                const QString text = values.value(problem.field).toString();
                if ( XmlText::hasInvalidCharacters(text) )
                {
                    repairable = true;
                    break;
                }
            }
        ui->repairTextButton->setProperty("hasTextRepairs", repairable);
        ui->repairTextButton->setEnabled(editable && !deletions.contains(current.value("id").toLongLong()) && repairable);
    }
    emit valueChanged(field, value);
}

QWidget *QSOValidationInspector::createEditor(const QString &field, const QSOValidationField &metadata,
                                              const QVariant &value, const QStringList &bandChoices, const QStringList &modeChoices)
{
    FCT_IDENTIFICATION;

    QWidget *widget = nullptr;
    const QSOValidationField::Type type = metadata.type;
    if ( type == QSOValidationField::ENUM && metadata.enumeration )
    {
        QComboBox *editor = new QComboBox(this);
        const QSOFieldEnums::Binding &binding = *metadata.enumeration;
        const QMap<QString, QString> choices = QSOFieldEnums::choices(binding.domain, false, true);
        if ( binding.allowEmpty )
            editor->addItem(tr("Empty"), QString());
        for ( QMap<QString, QString>::const_iterator choice = choices.constBegin(); choice != choices.constEnd(); ++choice )
        {
            const QString code = choice.key().trimmed().toUpper();
            if ( !code.isEmpty() )
                editor->addItem(choice.value(), code);
        }
        editor->setToolTip(tr("Choose the correct value from the list."));
        editor->setCurrentIndex(editor->findData(value.toString().trimmed().toUpper()));
        connect(editor, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, field, editor](int index)
        {
            changeValue(field, editor->itemData(index));
        });
        widget = editor;
    }
    else if ( type == QSOValidationField::REFERENCE && metadata.enumeration )
    {
        const QSOFieldEnums::Domain domain = metadata.enumeration->domain;
        if ( !referenceModels.contains(domain) )
        {
            QStringList choices;
            Data *data = Data::instance();
            switch ( domain )
            {
            case QSOFieldEnums::POTA: choices = data->potaIDList(); break;
            case QSOFieldEnums::SOTA: choices = data->sotaIDList(); break;
            case QSOFieldEnums::WWFF: choices = data->wwffIDList(); break;
            case QSOFieldEnums::IOTA: choices = data->iotaIDList(); break;
            default: break;
            }
            referenceModels.insert(domain, new QStringListModel(choices, this));
        }
        QLineEdit *editor = new QLineEdit(value.toString(), this);
        QCompleter *completer = domain == QSOFieldEnums::POTA ? new MultiselectCompleter(QStringList(), editor)
                                                            : new QCompleter(editor);
        completer->setModel(referenceModels.value(domain));
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setModelSorting(QCompleter::CaseSensitivelySortedModel);
        editor->setCompleter(completer);
        connect(editor, &QLineEdit::textEdited, this, [this, field](const QString &text)
        {
            changeValue(field, text);
        });
        widget = editor;
    }
    else if ( type == QSOValidationField::DATE )
    {
        QDateEdit *editor = new QDateEdit(this);
        editor->setDisplayFormat(locale.formatDateShortWithYYYY());
        editor->setCalendarPopup(true);
        editor->setSpecialValueText(tr("Empty"));
        const QDate date = value.toDate();
        editor->setDate(date.isValid() ? date : editor->minimumDate());
        connect(editor, &QDateEdit::dateChanged, this, [this, field, editor](const QDate &date)
        {
            changeValue(field, date == editor->minimumDate() ? QVariant() : QVariant(date));
        });
        widget = editor;
    }
    else if ( type == QSOValidationField::TEXT_REPAIR
         && (field.contains("comment") || field.contains("address") || field.contains("notes")
             || value.toString().contains('\n') || value.toString().contains('\r') || value.toString().size() > 1024) )
    {
        QPlainTextEdit *editor = new QPlainTextEdit(this);
        Ui::QSOValidationPlainTextEditor().setupUi(editor);
        editor->setPlainText(value.toString());
        editor->setFixedHeight(fontMetrics().lineSpacing() * 4);
        connect(editor, &QPlainTextEdit::textChanged, this, [this, field, editor]()
        {
            changeValue(field, editor->toPlainText());
        });
        widget = editor;
    }
    else if ( type == QSOValidationField::DATE_TIME )
    {
        auto editor = new QDateTimeEdit(this);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        editor->setTimeZone(QTimeZone("UTC"));
#else
        editor->setTimeSpec(Qt::UTC);
#endif
        editor->setDisplayFormat(locale.formatDateShortWithYYYY() + " " + locale.formatTimeLongWithoutTZ());
        editor->setCalendarPopup(true);
        editor->setSpecialValueText(tr("Empty"));
        const QDateTime time = QSOValidationEngine::qsoTime(value);
        editor->setDateTime(time.isValid() ? time : editor->minimumDateTime());
        connect(editor, &QDateTimeEdit::dateTimeChanged, this, [this, field, editor](const QDateTime &time)
        {
            changeValue(field, time == editor->minimumDateTime() ? QVariant() : QVariant(time.toUTC()));
        });
        widget = editor;
    }
    else if ( type == QSOValidationField::FREQUENCY )
    {
        // Field review needs numeric input only; band choices are loaded asynchronously.
        auto editor = new FreqQSpinBox(this, false);
        Ui::QSOValidationFrequencyEditor().setupUi(editor);
        editor->setValue(value.toDouble());
        connect(editor, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, field](double number)
        {
            changeValue(field, number);
        });
        widget = editor;
    }
    else if ( type == QSOValidationField::BAND || type == QSOValidationField::MODE )
    {
        QComboBox *editor = new QComboBox(this);
        editor->addItem(tr("Empty"), QString());

        for ( const QString &choice : type == QSOValidationField::BAND ? bandChoices : modeChoices )
            editor->addItem(choice, choice);

        if ( editor->findData(value.toString()) < 0 )
            editor->addItem(value.toString(), value.toString());

        editor->setCurrentIndex(editor->findData(value.toString()));
        connect(editor, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, field, editor](int index)
        {
            changeValue(field, editor->itemData(index));
        });
        widget = editor;
    }
    else if ( field.contains("comment") || field.contains("address") || value.toString().contains('\n') )
    {
        auto editor = new QTextEdit(this);
        Ui::QSOValidationTextEditor().setupUi(editor);
        editor->setPlainText(value.toString());
        editor->setMinimumHeight(fontMetrics().height() * 4);
        connect(editor, &QTextEdit::textChanged, this, [this, field, editor]()
        {
            changeValue(field, editor->toPlainText());
        });
        widget = editor;
    }
    else
    {
        QLineEdit *editor = new QLineEdit(value.toString(), this);

        if ( field == schema.fieldName(LogbookModel::COLUMN_CALL) )
            editor->setValidator(new QRegularExpressionValidator(Callsign::callsignRegEx(), editor));

        if ( metadata.column == LogbookModel::COLUMN_COUNTY )
        {
            // County codes are enumerated per DXCC entity; offer only the QSO's entity, as the QSO editors do.
            const int dxcc = current.value("dxcc").toInt();
            if ( dxcc != 0 )
                editor->setCompleter(Data::createCountyCompleter(dxcc, editor));
        }

        connect(editor, &QLineEdit::textChanged, this, [this, field](const QString &text)
        {
            changeValue(field, text);
        });
        widget = editor;
    }
    widget->setAccessibleName(fieldLabel(field));
    widget->setProperty("validationEditor", true);
    return widget;
}

void QSOValidationInspector::setEditable(bool allowEditing)
{
    FCT_IDENTIFICATION;

    editable = allowEditing;
    ui->stationPage->setEnabled(editable);
    ui->repairTextButton->setEnabled(editable && !deletions.contains(current.value("id").toLongLong())
                                   && ui->repairTextButton->property("hasTextRepairs").toBool());

    for ( QWidget *widget : findChildren<QWidget *>() )
        if ( widget->property("validationEditor").toBool() )
            widget->setEnabled(editable && !deletions.contains(current.value("id").toLongLong()));

    updateDeletionButtons();
}

QList<qint64> QSOValidationInspector::comparisonIds() const
{
    FCT_IDENTIFICATION;

    if ( comparisonUnavailable || comparisonGroup.isEmpty() || comparisonRecords.size() == comparisonGroup.size() )
        return QList<qint64>();

    QList<qint64> ids = comparisonGroup.values();
    std::sort(ids.begin(), ids.end());
    return ids;
}

void QSOValidationInspector::setComparisonRecords(const QHash<qint64, QSqlRecord> &records)
{
    FCT_IDENTIFICATION;

    if ( comparisonGroup.isEmpty() || records.size() != comparisonGroup.size() )
        return;

    for ( qint64 id : comparisonGroup )
    {
        if ( !records.contains(id) || records.value(id).value("id").toLongLong() != id )
            return;

        const QSqlRecord &record = records[id];
        for ( int column = 0; column < schema.count(); ++column )
            if ( record.indexOf(schema.fieldName(column)) < 0 )
                return;
    }
    comparisonRecords = records;
    comparisonUnavailable = false;
    showComparison();
}

void QSOValidationInspector::comparisonFailed()
{
    FCT_IDENTIFICATION;

    if ( comparisonGroup.isEmpty() )
        return;

    comparisonUnavailable = true;
    showComparison();
}

QSqlRecord QSOValidationInspector::comparisonRecord(qint64 id) const
{
    FCT_IDENTIFICATION;

    QSqlRecord record = comparisonRecords.value(id);
    const int flag = record.indexOf("has_qsl_cards");
    // Draft snapshots are compared against the persisted QSO fields.
    if ( flag >= 0 )
        record.remove(flag);
    return record;
}

void QSOValidationInspector::invalidateComparison()
{
    FCT_IDENTIFICATION;

    if ( comparisonGroup.isEmpty() )
        return;

    comparisonRecords.clear();
    comparisonUnavailable = false;
    showComparison();
}

void QSOValidationInspector::invalidateComparison(const QList<qint64> &ids)
{
    FCT_IDENTIFICATION;

    for ( qint64 id : ids )
        if ( comparisonGroup.contains(id) )
        {
            invalidateComparison();
            return;
        }
}

QString QSOValidationInspector::comparisonValue(const QVariant &value, const QString &field) const
{
    FCT_IDENTIFICATION;

    if ( value.isNull() )
        return tr("Not set");

    if ( value.toString().isEmpty() )
        return tr("Empty");

    if ( field == "start_time" || field == "end_time" || value.userType() == QMetaType::QDateTime )
    {
        const QDateTime time = QSOValidationEngine::qsoTime(value);
        if ( time.isValid() )
        {
            QString timeFormat = locale.formatTimeLongWithoutTZ();
            timeFormat.replace(QRegularExpression("(s+)"), "\\1.zzz");
            return tr("%1 UTC").arg(locale.toString(time, locale.formatDateShortWithYYYY() + " " + timeFormat));
        }
    }

    if ( field == "freq" || field == "freq_rx" )
    {
        bool numeric = false;
        const double frequency = value.toDouble(&numeric);
        return numeric ? tr("%1 MHz").arg(QSTRING_FREQ(frequency)) : value.toString();
    }

    if ( value.userType() == QMetaType::Double || value.userType() == QMetaType::Float )
        return QString::number(value.toDouble(), 'g', 17);

    if ( value.userType() == QMetaType::QDate )
        return locale.toString(value.toDate(), locale.formatDateShortWithYYYY());

    if ( value.userType() == QMetaType::QByteArray )
        return QString::fromLatin1(value.toByteArray().toHex(' '));

    return value.toString();
}

bool QSOValidationInspector::comparisonEqual(const QVariant &first, const QVariant &second, const QString &field)
{
    FCT_IDENTIFICATION;

    if ( first.isNull() || second.isNull() )
        return first.isNull() == second.isNull();

    if ( field == "start_time" || field == "end_time"
         || first.userType() == QMetaType::QDateTime || second.userType() == QMetaType::QDateTime )
    {
        const QDateTime firstTime = QSOValidationEngine::qsoTime(first);
        const QDateTime secondTime = QSOValidationEngine::qsoTime(second);
        if ( firstTime.isValid() && secondTime.isValid() )
            return firstTime == secondTime;
    }
    return first == second;
}

void QSOValidationInspector::showComparison()
{
    FCT_IDENTIFICATION;

    const int firstFieldRow = 3;
    for ( int index = ui->comparisonLayout->count() - 1; index >= 0; --index )
    {
        int row, column, rowSpan, columnSpan;
        ui->comparisonLayout->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);

        if ( row < firstFieldRow )
            continue;

        QLayoutItem *item = ui->comparisonLayout->takeAt(index);
        delete item->widget();
        delete item;
    }
    const qint64 currentId = current.value("id").toLongLong();
    const qint64 peerId = ui->relatedCombo->currentData().toLongLong();
    const QSqlRecord ours = comparisonRecords.value(currentId);
    const QSqlRecord peer = comparisonRecords.value(peerId);
    const bool ready = !ours.isEmpty() && !peer.isEmpty();
    const bool currentHasCard = ours.value("has_qsl_cards").toBool();
    const bool peerHasCard = peer.value("has_qsl_cards").toBool();
    const bool showCards = ready && (currentHasCard || peerHasCard);
    ui->qslCardLabel->setVisible(showCards);
    ui->currentQslCardLabel->setVisible(showCards);
    ui->relatedQslCardLabel->setVisible(showCards);
    if ( showCards )
    {
        const QString stored = QStringLiteral("<b>&bull; %1</b>").arg(tr("Stored").toHtmlEscaped());
        const QString notStored = tr("Not stored").toHtmlEscaped();
        ui->currentQslCardLabel->setText(currentHasCard ? stored : notStored);
        ui->relatedQslCardLabel->setText(peerHasCard ? stored : notStored);
    }
    ui->comparisonTitle->setVisible(ready);
    ui->comparisonStatus->setVisible(!ready);
    if ( !ready )
        ui->comparisonStatus->setText(comparisonUnavailable ? tr("QSO details could not be loaded. Run the check again to retry.")
                                                            : tr("Loading QSO details…"));
    if ( ready )
    {
        QStringList differences;
        for ( int column = 0; column < schema.count(); ++column )
        {
            const QString field = schema.fieldName(column);
            if ( field == "id" )
                continue;

            if ( !comparisonEqual(values.value(field, ours.value(field)), peer.value(field), field) )
                differences.append(field);
        }
        const int differenceCount = differences.size() + (currentHasCard != peerHasCard);
        // Matching keys retain enough context when the records have no differences.
        const QStringList fields = differenceCount == 0 ? QStringList({"callsign", "start_time", "band", "mode", "submode", "station_callsign"})
                                                        : differences;
        ui->comparisonTitle->setText(differenceCount == 0 ? tr("No differences")
                                                          : tr("Differences: %1").arg(differenceCount));
        int row = firstFieldRow;
        for ( const QString &field : fields )
        {
            if ( ours.indexOf(field) < 0 )
                continue;

            auto caption = new QLabel(fieldLabel(field), ui->comparisonContainer);
            caption->setTextFormat(Qt::PlainText);
            caption->setWordWrap(true);
            caption->setContentsMargins(0, 5, 0, 5);
            ui->comparisonLayout->addWidget(caption, row, 0, Qt::AlignTop);

            for ( int side = 1; side <= 2; ++side )
            {
                const QVariant value = side == 1 ? values.value(field, ours.value(field)) : peer.value(field);
                auto label = new QLabel(comparisonValue(value, field), ui->comparisonContainer);
                label->setTextFormat(Qt::PlainText);
                label->setWordWrap(true);
                label->setTextInteractionFlags(Qt::TextSelectableByMouse);

                if ( !differences.isEmpty() )
                {
                    label->setProperty("validationDifference", true);
                    // Keep finer stored precision accessible alongside the standard frequency format.
                    label->setToolTip(field == "freq" || field == "freq_rx"
                        ? tr("These values differ.<br>Stored value: %1").arg(value.toString().toHtmlEscaped())
                        : tr("These values differ."));
                }
                ui->comparisonLayout->addWidget(label, row, side, Qt::AlignTop);
            }
            ++row;
        }
    }
    updateDeletionButtons();
}

void QSOValidationInspector::setDeletionMarks(const QSet<qint64> &ids)
{
    FCT_IDENTIFICATION;

    deletions = ids;
    setEditable(editable);
}

void QSOValidationInspector::updateDeletionButtons()
{
    FCT_IDENTIFICATION;

    const qint64 currentId = current.value("id").toLongLong();
    const qint64 peerId = ui->relatedCombo->currentData().toLongLong();
    const bool ready = comparisonRecords.size() == comparisonGroup.size() && !comparisonGroup.isEmpty();
    ui->deleteCurrentButton->setText(deletions.contains(currentId) ? tr("Undo deletion") : tr("Mark for deletion"));
    ui->deleteRelatedButton->setText(deletions.contains(peerId) ? tr("Undo deletion") : tr("Mark for deletion"));
    int retained = 0;

    for ( qint64 id : comparisonGroup )
        retained += !deletions.contains(id);

    ui->deleteCurrentButton->setEnabled(editable && ready && currentId > 0 && peerId > 0 && (deletions.contains(currentId) || retained > 1));
    ui->deleteRelatedButton->setEnabled(editable && ready && peerId > 0 && (deletions.contains(peerId) || retained > 1));
    ui->relatedButton->setEnabled(peerId > 0);
}

void QSOValidationInspector::toggleDeletion(qint64 id)
{
    FCT_IDENTIFICATION;

    if ( !editable || comparisonRecords.size() != comparisonGroup.size() || !comparisonGroup.contains(id) )
        return;

    const bool remove = !deletions.contains(id);
    qint64 keeper = current.value("id").toLongLong();

    if ( keeper == id || deletions.contains(keeper) )
    {
        keeper = 0;
        for ( qint64 candidate : comparisonGroup )
            if ( candidate != id && !deletions.contains(candidate) )
            {
                keeper = candidate;
                break;
            }
    }
    if ( !remove || keeper > 0 )
        emit deletionRequested(id, keeper, remove);
}
