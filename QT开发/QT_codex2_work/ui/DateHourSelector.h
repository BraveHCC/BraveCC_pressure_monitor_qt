#ifndef DATEHOURSELECTOR_H
#define DATEHOURSELECTOR_H

#include "../export/AutomaticExportTypes.h"

#include <QTreeWidget>
#include <QVector>

class DateHourSelector : public QTreeWidget
{
    Q_OBJECT
public:
    explicit DateHourSelector(QWidget *parent = nullptr);

    void setRecords(const QVector<PressureExport::AutomaticHourRecord> &records);
    QVector<PressureExport::AutomaticHourRecord> selectedRecords() const;
    int selectedDayCount() const;
    qint64 selectedSourceBytes() const;

public slots:
    void selectAllValid();
    void clearSelectionChecks();
    void expandAllDays();
    void collapseAllDays();

signals:
    void selectedRecordsChanged();

private slots:
    void handleItemChanged(QTreeWidgetItem *item, int column);

private:
    void updateParentState(QTreeWidgetItem *parent);

private:
    QVector<PressureExport::AutomaticHourRecord> m_records;
    bool m_updating;
};

#endif // DATEHOURSELECTOR_H
