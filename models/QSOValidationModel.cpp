#include "QSOValidationModel.h"
#include "validationEngine/QSOValidationEngine.h"
#include "rig/macros.h"
#include <QFont>
#include <QSet>
#include <algorithm>

QSOValidationModel::QSOValidationModel(QObject *parent) :
    QAbstractTableModel(parent)
{
}

int QSOValidationModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : rows.size();
}

int QSOValidationModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : COLUMN_COUNT;
}

QString QSOValidationModel::displayValue(const QVariant &value, QSOValidationField::Type type, const LogLocale &locale)
{
    if ( value.isNull() || value.toString().isEmpty() )
        return tr("Empty");

    if ( type == QSOValidationField::DATE_TIME || value.userType() == QMetaType::QDateTime )
    {
        const QDateTime time = QSOValidationEngine::qsoTime(value);
        return time.isValid() ? locale.toString(time, locale.formatDateShortWithYYYY() + " " + locale.formatTimeLongWithoutTZ())
                              : value.toString();
    }

    if ( type == QSOValidationField::FREQUENCY )
        return tr("%1 MHz").arg(QSTRING_FREQ(value.toDouble()));

    if ( type == QSOValidationField::DATE || value.userType() == QMetaType::QDate )
    {
        const QDate date = value.toDate();
        return date.isValid() ? locale.toString(date, locale.formatDateShortWithYYYY()) : value.toString();
    }

    return value.toString();
}

QString QSOValidationModel::displayInvalidText(const QString &value, QString::size_type offset)
{
    // Bound layout work even when every source character is invalid. Full values remain in the draft.
    const int CONTEXT_LENGTH = 16;
    const int PREVIEW_LENGTH = 160;
    QString::size_type start = qMax(QString::size_type(0), qMin(offset, value.size()) - CONTEXT_LENGTH);
    if ( start > 0 && start < value.size() && value.at(start).isLowSurrogate() && value.at(start - 1).isHighSurrogate() )
        --start;
    QString result = start > 0 ? QString("…") : QString();
    QString::size_type index = start;
    const QChar *source = value.constData();
    while ( index < value.size() && result.size() < PREVIEW_LENGTH )
    {
        if ( XmlText::isInvalidCharacter(source, index, value.size()) )
            result += QString("⟦U+%1⟧").arg(QString::number(source[index].unicode(), 16).rightJustified(4, '0').toUpper());
        else
        {
            result += source[index];
            if ( source[index].isHighSurrogate() )
                result += source[++index];
        }
        ++index;
    }
    if ( index < value.size() )
        result += QChar(0x2026);
    return result;
}

QString QSOValidationModel::displayMode(const QSqlRecord &record)
{
    const QString submode = record.value("submode").toString();
    return submode.isEmpty() ? record.value("mode").toString() : submode;
}

QVariant QSOValidationModel::data(const QModelIndex &index, int role) const
{
    if ( !index.isValid() || index.row() >= rows.size() )
        return QVariant();

    const Row &row = rows.at(index.row());
    const QSqlRecord &record = row.item.record;

    if ( role == QSO_ID_ROLE )
        return record.value("id");

    if ( role == DRAFT_ROLE )
        return row.draft;

    if ( role == RULE_ROLE )
        return row.issues.isEmpty() ? QString() : row.issues.first().ruleId;

    if ( role == ISSUE_COUNT_ROLE )
        return row.issues.size();

    if ( role == QLOG_SEVERITY_PRIORITY_ROLE )
    {
        int priority = int(QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION) + 1;

        for ( const QSOValidationIssue &issue : row.issues )
            priority = qMin(priority, int(issue.severity));

        return priority;
    }
    if ( role == Qt::FontRole && row.draft )
    {
        QFont font;
        font.setBold(true);
        return font;
    }

    if ( role == Qt::TextAlignmentRole && index.column() == ISSUES )
        return int(Qt::AlignCenter);

    if ( role == Qt::ToolTipRole || role == Qt::AccessibleDescriptionRole )
    {
        QStringList messages;
        if ( row.draft )
            messages << tr("Unsaved changes");

        for ( const QSOValidationIssue &issue : row.issues )
            messages.append(issue.messages);

        return messages.join('\n');
    }
    if ( role != Qt::DisplayRole )
        return QVariant();

    switch ( index.column() )
    {
    case CALL:
        return record.value("callsign");
    case TIME:
        return displayValue(record.value("start_time"), QSOValidationField::DATE_TIME, locale);
    case BAND_MODE:
        return tr("%1 · %2").arg(record.value("band").toString(), displayMode(record));
    case QLOG_SEVERITY:
    {
        if ( row.issues.isEmpty() )
            return tr("Unsaved");

        QSOValidationRuleInfo::Severity highest = QSOValidationRuleInfo::QLOG_SEVERITY_INFORMATION;

        for ( const QSOValidationIssue &issue : row.issues )
            highest = qMin(highest, issue.severity);

        return QSOValidationEngine::severityName(highest);
    }
    case ISSUES:
        return row.issues.size();
    }
    return QVariant();
}

QList<QSOValidationIssue> QSOValidationModel::groupIssues(const QSOValidationItem &item,
                                                          const QVector<QList<qint64>> &groups)
{
    QList<QSOValidationIssue> issues;
    QHash<QString, int> positions;

    for ( const QSOValidationFinding &finding : item.findings )
    {
        int position = positions.value(finding.ruleId, -1);
        if ( position < 0 )
        {
            position = issues.size();
            positions.insert(finding.ruleId, position);
            QSOValidationIssue issue;
            issue.ruleId = finding.ruleId;
            issue.severity = finding.severity;
            issues.append(issue);
        }
        QSOValidationIssue &issue = issues[position];
        issue.severity = qMin(issue.severity, finding.severity);
        issue.messages.append(finding.message);
        issue.textProblems += finding.textProblems;
        for ( const QString &field : finding.fields )
            if ( !issue.fields.contains(field) )
                issue.fields.append(field);
        if ( finding.group >= 0 && finding.group < groups.size() )
        {
            const QList<qint64> &related = groups.at(finding.group);
            if ( issue.relatedIds.isEmpty() )
                issue.relatedIds = related;
            else if ( issue.relatedIds != related )
                for ( qint64 id : related )
                    if ( !issue.relatedIds.contains(id) )
                        issue.relatedIds.append(id);
        }
    }
    return issues;
}

void QSOValidationModel::rebuildRows()
{
    qsoRows.clear();
    for ( int row = 0; row < rows.size(); ++row )
        qsoRows.insert(rows.at(row).item.record.value("id").toLongLong(), row);
}

void QSOValidationModel::setResults(const QSOValidationResult &results)
{
    int issueCount = 0;
    QVector<Row> updated;
    updated.reserve(results.items.size());
    QHash<qint64, int> updatedRows;
    updatedRows.reserve(results.items.size());
    for ( const QSOValidationItem &item : results.items )
    {
        const qint64 id = item.record.value("id").toLongLong();

        if ( item.findings.isEmpty() || updatedRows.contains(id) )
            continue;

        updatedRows.insert(id, updated.size());
        Row row;
        row.item = item;
        row.issues = groupIssues(item, results.groups);
        issueCount += row.issues.size();
        const int previous = qsoRows.value(id, -1);
        row.draft = previous >= 0 && rows.at(previous).draft;
        updated.append(row);
    }

    for ( const Row &previous : rows )
    {
        const qint64 id = previous.item.record.value("id").toLongLong();
        if ( !previous.draft || updatedRows.contains(id) )
            continue;
        Row row = previous;
        row.item.findings.clear();
        row.issues.clear();
        updatedRows.insert(id, updated.size());
        updated.append(row);
    }
    beginResetModel();
    rows.swap(updated);
    qsoRows.swap(updatedRows);
    totalIssues = issueCount;
    endResetModel();
}

void QSOValidationModel::removeResolvedRows(const QSet<qint64> &ids)
{
    int first = rows.size();
    int last = -1;
    int removed = 0;
    int removedIssues = 0;
    for ( qint64 id : ids )
    {
        const int row = qsoRows.value(id, -1);
        if ( row < 0 || rows.at(row).draft )
            continue;

        first = qMin(first, row);
        last = qMax(last, row);
        ++removed;
        removedIssues += rows.at(row).issues.size();
    }
    if ( removed == 0 )
        return;

    if ( last - first + 1 != removed )
    {
        // Compact disjoint removals once; each removal otherwise shifts rows and
        // rebuilds the ID index. Layout changes preserve every persistent index.
        emit layoutAboutToBeChanged();
        const QModelIndexList previous = persistentIndexList();
        QVector<Row> reordered;
        reordered.reserve(rows.size());
        QVector<int> positions(rows.size());
        const auto resolved = [&](int row)
        {
            const Row &entry = rows.at(row);
            return !entry.draft && ids.contains(entry.item.record.value("id").toLongLong());
        };
        for ( int pass = 0; pass < 2; ++pass )
            for ( int row = 0; row < rows.size(); ++row )
                if ( resolved(row) == (pass == 1) )
                {
                    positions[row] = reordered.size();
                    reordered.append(rows.at(row));
                }
        rows.swap(reordered);
        rebuildRows();
        QModelIndexList updated;
        updated.reserve(previous.size());
        for ( const QModelIndex &index : previous )
            updated.append(this->index(positions.at(index.row()), index.column()));
        changePersistentIndexList(previous, updated);
        emit layoutChanged();
        first = rows.size() - removed;
        last = rows.size() - 1;
    }
    beginRemoveRows(QModelIndex(), first, last);
    totalIssues -= removedIssues;
    rows.remove(first, last - first + 1);
    rebuildRows();
    endRemoveRows();
}

void QSOValidationModel::updateResults(const QSOValidationResult &results, const QList<qint64> &ids)
{
    const QSet<qint64> changed(ids.begin(), ids.end());
    QSet<qint64> resolved = changed;
    QHash<qint64, const QSOValidationItem *> replacements;
    for ( const QSOValidationItem &item : results.items )
    {
        const qint64 id = item.record.value("id").toLongLong();
        if ( changed.contains(id) && !item.findings.isEmpty() )
        {
            replacements.insert(id, &item);
            resolved.remove(id);
        }
    }
    removeResolvedRows(resolved);
    QList<Row> added;
    QList<int> changedRows;
    for ( qint64 id : ids )
    {
        const auto replacement = replacements.constFind(id);
        const int position = qsoRows.value(id, -1);
        if ( position < 0 )
        {
            if ( replacement != replacements.constEnd() )
            {
                Row row;
                row.item = *replacement.value();
                row.issues = groupIssues(row.item, results.groups);
                added.append(row);
                replacements.remove(id);
            }
            continue;
        }
        Row &row = rows[position];
        totalIssues -= row.issues.size();
        if ( replacement == replacements.constEnd() )
        {
            row.item.findings.clear();
            row.issues.clear();
        }
        else
        {
            row.item = *replacement.value();
            row.issues = groupIssues(row.item, results.groups);
        }
        totalIssues += row.issues.size();
        changedRows.append(position);
    }
    std::sort(changedRows.begin(), changedRows.end());
    for ( int start = 0; start < changedRows.size(); )
    {
        int end = start;
        while ( end + 1 < changedRows.size() && changedRows.at(end + 1) <= changedRows.at(end) + 1 )
            ++end;
        emit dataChanged(index(changedRows.at(start), 0), index(changedRows.at(end), COLUMN_COUNT - 1));
        start = end + 1;
    }
    if ( added.isEmpty() )
        return;
    const int addedFirst = rows.size();
    beginInsertRows(QModelIndex(), addedFirst, addedFirst + added.size() - 1);
    for ( const Row &row : added )
    {
        qsoRows.insert(row.item.record.value("id").toLongLong(), rows.size());
        rows.append(row);
        totalIssues += row.issues.size();
    }
    endInsertRows();
}

void QSOValidationModel::setDraft(qint64 id, bool draft)
{
    const int row = qsoRows.value(id, -1);

    if ( row < 0 || rows.at(row).draft == draft )
        return;

    if ( !draft && rows.at(row).item.findings.isEmpty() )
    {
        beginRemoveRows(QModelIndex(), row, row);
        rows.removeAt(row);
        rebuildRows();
        endRemoveRows();
        return;
    }
    rows[row].draft = draft;
    emit dataChanged(index(row, 0), index(row, COLUMN_COUNT - 1));
}

int QSOValidationModel::issueCount() const
{
    return totalIssues;
}

QModelIndex QSOValidationModel::indexForId(qint64 id) const
{
    const int row = qsoRows.value(id, -1);
    return row < 0 ? QModelIndex() : index(row, 0);
}

const QSOValidationItem *QSOValidationModel::item(qint64 id) const
{
    const int row = qsoRows.value(id, -1);
    return row < 0 ? nullptr : &rows.at(row).item;
}

QList<QSOValidationIssue> QSOValidationModel::issues(qint64 id) const
{
    const int row = qsoRows.value(id, -1);
    return row < 0 ? QList<QSOValidationIssue>() : rows.at(row).issues;
}

QSOValidationFilter::QSOValidationFilter(QObject *parent) : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    sort(QSOValidationModel::QLOG_SEVERITY);
}

void QSOValidationFilter::setSeverity(int severity)
{
    if ( this->severity == severity )
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
#endif
    this->severity = severity;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
}

void QSOValidationFilter::setSearch(const QString &search)
{
    const QString trimmed = search.trimmed();
    if ( this->search == trimmed )
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
#endif
    this->search = trimmed;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
}

bool QSOValidationFilter::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    const QModelIndex index = sourceModel()->index(row, QSOValidationModel::CALL, parent);

    if ( !index.data().toString().contains(search, Qt::CaseInsensitive) )
        return false;

    if ( severity < 0 || index.data(QSOValidationModel::DRAFT_ROLE).toBool() )
        return true;

    const auto *model = static_cast<const QSOValidationModel *>(sourceModel());
    const auto issues = model->issues(index.data(QSOValidationModel::QSO_ID_ROLE).toLongLong());

    for ( const QSOValidationIssue &issue : issues )
        if ( issue.severity == severity )
            return true;

    return false;
}

bool QSOValidationFilter::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    if ( left.column() == QSOValidationModel::ISSUES )
    {
        const int leftCount = left.data(QSOValidationModel::ISSUE_COUNT_ROLE).toInt();
        const int rightCount = right.data(QSOValidationModel::ISSUE_COUNT_ROLE).toInt();
        if ( leftCount != rightCount )
            return leftCount < rightCount;
    }
    if ( left.column() == QSOValidationModel::CALL || left.column() == QSOValidationModel::BAND_MODE )
    {
        const int comparison = QString::localeAwareCompare(left.data().toString(), right.data().toString());
        if ( comparison )
            return comparison < 0;
    }

    const int leftPriority = left.data(QSOValidationModel::QLOG_SEVERITY_PRIORITY_ROLE).toInt();
    const int rightPriority = right.data(QSOValidationModel::QLOG_SEVERITY_PRIORITY_ROLE).toInt();

    const bool byTime = left.column() == QSOValidationModel::TIME;
    if ( !byTime && leftPriority != rightPriority )
        return leftPriority < rightPriority;

    const auto *model = static_cast<const QSOValidationModel *>(sourceModel());
    const qint64 leftId = left.data(QSOValidationModel::QSO_ID_ROLE).toLongLong();
    const qint64 rightId = right.data(QSOValidationModel::QSO_ID_ROLE).toLongLong();
    const QDateTime leftTime = QSOValidationEngine::qsoTime(model->item(leftId)->record.value("start_time"));
    const QDateTime rightTime = QSOValidationEngine::qsoTime(model->item(rightId)->record.value("start_time"));

    if ( leftTime != rightTime )
        return byTime ? leftTime < rightTime : leftTime > rightTime;

    if ( leftPriority != rightPriority )
        return leftPriority < rightPriority;

    return leftId < rightId;
}
