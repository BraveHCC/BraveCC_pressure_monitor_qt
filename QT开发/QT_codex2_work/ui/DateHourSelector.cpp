#include "DateHourSelector.h"

#include "../export/UsbStorageManager.h"

#include <QColor>
#include <QDate>
#include <QHeaderView>
#include <QMap>

DateHourSelector::DateHourSelector(QWidget *parent)
    : QTreeWidget(parent), m_updating(false)
{
    setColumnCount(2);
    setHeaderLabels(QStringList() << QStringLiteral("日期 / 小时") << QStringLiteral("数据状态"));
    header()->setSectionResizeMode(0, QHeaderView::Stretch);
    header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    setRootIsDecorated(true);
    setAlternatingRowColors(true);
    setSelectionMode(QAbstractItemView::NoSelection);
    setUniformRowHeights(true);
    setStyleSheet(QStringLiteral(
        "QTreeWidget { background:#ffffff; border:1px solid #94a3b8; border-radius:6px;"
        " font:15px '文泉驿正黑'; alternate-background-color:#f8fafc; }"
        "QTreeWidget::item { min-height:38px; padding:2px; }"
        "QHeaderView::section { min-height:38px; background:#eaf1fb; border:0;"
        " border-right:1px solid #cbd5e1; font:bold 15px '文泉驿正黑'; }"));
    connect(this, &QTreeWidget::itemChanged, this, &DateHourSelector::handleItemChanged);
}

void DateHourSelector::setRecords(const QVector<PressureExport::AutomaticHourRecord> &records)
{
    m_updating = true;
    clear();
    m_records = records;

    QMap<QDate, QTreeWidgetItem *> days;
    for (int index = 0; index < m_records.size(); ++index) {
        const PressureExport::AutomaticHourRecord &record = m_records.at(index);
        const QDate date = record.hourStart.date();
        QTreeWidgetItem *dayItem = days.value(date, nullptr);
        if (!dayItem) {
            dayItem = new QTreeWidgetItem(this);
            dayItem->setText(0, date.toString(QStringLiteral("yyyy-MM-dd")));
            dayItem->setFlags(dayItem->flags() | Qt::ItemIsUserCheckable);
            dayItem->setCheckState(0, Qt::Unchecked);
            dayItem->setData(0, Qt::UserRole, -1);
            dayItem->setExpanded(days.isEmpty());
            days.insert(date, dayItem);
        }

        QTreeWidgetItem *hourItem = new QTreeWidgetItem(dayItem);
        hourItem->setText(0, QStringLiteral("%1:00–%1:59%2")
                          .arg(record.hourStart.time().hour(), 2, 10, QLatin1Char('0'))
                          .arg(record.active ? QStringLiteral("（正在记录，导出时生成快照）") : QString()));
        if (record.valid) {
            hourItem->setText(1, QStringLiteral("%1点 / %2")
                              .arg(record.sampleCount)
                              .arg(PressureExport::UsbStorageManager::formatBytes(record.sourceFileBytes)));
            hourItem->setFlags(hourItem->flags() | Qt::ItemIsUserCheckable);
            hourItem->setCheckState(0, Qt::Unchecked);
        } else {
            hourItem->setText(1, record.warning.isEmpty() ? QStringLiteral("不可用") : record.warning);
            hourItem->setFlags(hourItem->flags() & ~Qt::ItemIsEnabled);
            hourItem->setForeground(0, QColor(QStringLiteral("#94a3b8")));
            hourItem->setForeground(1, QColor(QStringLiteral("#dc2626")));
        }
        hourItem->setData(0, Qt::UserRole, index);
    }

    for (auto it = days.begin(); it != days.end(); ++it) {
        int validHours = 0;
        for (int i = 0; i < it.value()->childCount(); ++i) {
            const int index = it.value()->child(i)->data(0, Qt::UserRole).toInt();
            if (index >= 0 && index < m_records.size() && m_records.at(index).valid)
                ++validHours;
        }
        it.value()->setText(1, QStringLiteral("%1个小时").arg(validHours));
        if (validHours == 0)
            it.value()->setFlags(it.value()->flags() & ~Qt::ItemIsEnabled);
    }
    m_updating = false;
    emit selectedRecordsChanged();
}

QVector<PressureExport::AutomaticHourRecord> DateHourSelector::selectedRecords() const
{
    QVector<PressureExport::AutomaticHourRecord> result;
    for (int top = 0; top < topLevelItemCount(); ++top) {
        QTreeWidgetItem *day = topLevelItem(top);
        for (int child = 0; child < day->childCount(); ++child) {
            QTreeWidgetItem *hour = day->child(child);
            const int index = hour->data(0, Qt::UserRole).toInt();
            if (hour->checkState(0) == Qt::Checked && index >= 0 && index < m_records.size()
                && m_records.at(index).valid) {
                result.append(m_records.at(index));
            }
        }
    }
    return result;
}

int DateHourSelector::selectedDayCount() const
{
    int count = 0;
    for (int top = 0; top < topLevelItemCount(); ++top) {
        QTreeWidgetItem *day = topLevelItem(top);
        bool selected = false;
        for (int child = 0; child < day->childCount(); ++child) {
            if (day->child(child)->checkState(0) == Qt::Checked) {
                selected = true;
                break;
            }
        }
        if (selected)
            ++count;
    }
    return count;
}

qint64 DateHourSelector::selectedSourceBytes() const
{
    qint64 total = 0;
    const QVector<PressureExport::AutomaticHourRecord> selected = selectedRecords();
    for (const PressureExport::AutomaticHourRecord &record : selected)
        total += record.sourceFileBytes;
    return total;
}

void DateHourSelector::selectAllValid()
{
    m_updating = true;
    for (int top = 0; top < topLevelItemCount(); ++top) {
        QTreeWidgetItem *day = topLevelItem(top);
        for (int child = 0; child < day->childCount(); ++child) {
            QTreeWidgetItem *hour = day->child(child);
            if (hour->flags() & Qt::ItemIsEnabled)
                hour->setCheckState(0, Qt::Checked);
        }
        updateParentState(day);
    }
    m_updating = false;
    emit selectedRecordsChanged();
}

void DateHourSelector::clearSelectionChecks()
{
    m_updating = true;
    for (int top = 0; top < topLevelItemCount(); ++top) {
        QTreeWidgetItem *day = topLevelItem(top);
        for (int child = 0; child < day->childCount(); ++child) {
            QTreeWidgetItem *hour = day->child(child);
            if (hour->flags() & Qt::ItemIsEnabled)
                hour->setCheckState(0, Qt::Unchecked);
        }
        day->setCheckState(0, Qt::Unchecked);
    }
    m_updating = false;
    emit selectedRecordsChanged();
}

void DateHourSelector::expandAllDays()
{
    expandAll();
}

void DateHourSelector::collapseAllDays()
{
    collapseAll();
}

void DateHourSelector::handleItemChanged(QTreeWidgetItem *item, int column)
{
    if (m_updating || column != 0 || !item)
        return;
    m_updating = true;
    if (!item->parent()) {
        const Qt::CheckState state = item->checkState(0) == Qt::Checked ? Qt::Checked : Qt::Unchecked;
        for (int i = 0; i < item->childCount(); ++i) {
            QTreeWidgetItem *child = item->child(i);
            if (child->flags() & Qt::ItemIsEnabled)
                child->setCheckState(0, state);
        }
        updateParentState(item);
    } else {
        updateParentState(item->parent());
    }
    m_updating = false;
    emit selectedRecordsChanged();
}

void DateHourSelector::updateParentState(QTreeWidgetItem *parent)
{
    int checked = 0;
    int available = 0;
    for (int i = 0; i < parent->childCount(); ++i) {
        QTreeWidgetItem *child = parent->child(i);
        if (!(child->flags() & Qt::ItemIsEnabled))
            continue;
        ++available;
        if (child->checkState(0) == Qt::Checked)
            ++checked;
    }
    parent->setCheckState(0, checked == 0 ? Qt::Unchecked
                                         : (checked == available ? Qt::Checked : Qt::PartiallyChecked));
}
