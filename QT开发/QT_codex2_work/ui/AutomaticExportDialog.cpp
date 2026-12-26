#include "AutomaticExportDialog.h"

#include "DateHourSelector.h"
#include "../export/AutomaticRecordExporter.h"
#include "../export/UsbStorageManager.h"
#include "../recording/AutomaticRecordCatalog.h"

#include <QComboBox>
#include <QDateTime>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

AutomaticExportDialog::AutomaticExportDialog(const QString &automaticDirectory,
                                               const QString &activeFilePath,
                                               QWidget *parent)
    : QDialog(parent),
      m_automaticDirectory(automaticDirectory),
      m_activeFilePath(activeFilePath),
      m_selector(new DateHourSelector(this)),
      m_usbCombo(new QComboBox(this)),
      m_selectionLabel(new QLabel(QStringLiteral("已选择：0天，0个小时"), this)),
      m_rangeLabel(new QLabel(QStringLiteral("时间范围：--"), this)),
      m_sampleLabel(new QLabel(QStringLiteral("数据点数：0"), this)),
      m_sizeLabel(new QLabel(QStringLiteral("预计空间：--"), this)),
      m_fileSystemLabel(new QLabel(QStringLiteral("--"), this)),
      m_freeSpaceLabel(new QLabel(QStringLiteral("--"), this)),
      m_statusLabel(new QLabel(QStringLiteral("请选择需要导出的日期和小时"), this)),
      m_standardRadio(new QRadioButton(QStringLiteral("标准导出：CSV + SQLite"), this)),
      m_csvOnlyRadio(new QRadioButton(QStringLiteral("仅导出CSV"), this)),
      m_progressBar(new QProgressBar(this)),
      m_refreshRecordsButton(new QPushButton(QStringLiteral("刷新记录"), this)),
      m_refreshUsbButton(new QPushButton(QStringLiteral("刷新U盘"), this)),
      m_startButton(new QPushButton(QStringLiteral("开始导出"), this)),
      m_safeRemoveButton(new QPushButton(QStringLiteral("安全移除"), this)),
      m_closeButton(new QPushButton(QStringLiteral("关闭"), this)),
      m_refreshTimer(new QTimer(this)),
      m_exportThread(nullptr),
      m_exporting(false)
{
    setWindowTitle(QStringLiteral("自动记录导出"));
    setFixedSize(900, 520);
    setModal(true);
    setStyleSheet(QStringLiteral(
        "QDialog { background:#f1f5f9; color:#0f172a; font:15px '文泉驿正黑'; }"
        "QGroupBox { background:#ffffff; border:1px solid #cbd5e1; border-radius:8px;"
        " margin-top:14px; font:bold 16px '文泉驿正黑'; }"
        "QGroupBox::title { subcontrol-origin:margin; left:12px; padding:0 6px; }"
        "QLabel { border:0; }"
        "QComboBox { min-height:40px; padding:0 8px; background:#ffffff;"
        " border:1px solid #94a3b8; border-radius:5px; font:15px '文泉驿正黑'; }"
        "QPushButton { min-height:42px; border-radius:6px; font:bold 15px '文泉驿正黑';"
        " background:#e2e8f0; border:1px solid #94a3b8; padding:0 10px; }"
        "QPushButton:disabled { color:#94a3b8; background:#e2e8f0; }"
        "QProgressBar { min-height:27px; border:1px solid #94a3b8; border-radius:5px;"
        " text-align:center; background:#ffffff; }"
        "QProgressBar::chunk { background:#2563eb; border-radius:4px; }"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 10, 14, 10);
    root->setSpacing(8);

    QLabel *title = new QLabel(QStringLiteral("自动回溯记录导出到U盘"), this);
    title->setStyleSheet(QStringLiteral("font:bold 21px '文泉驿正黑'; color:#0f172a;"));
    root->addWidget(title);

    QHBoxLayout *content = new QHBoxLayout;
    content->setSpacing(10);

    QGroupBox *timeBox = new QGroupBox(QStringLiteral("二级时间选择：先选日期，再选择小时"), this);
    QVBoxLayout *timeLayout = new QVBoxLayout(timeBox);
    timeLayout->setContentsMargins(10, 18, 10, 9);
    timeLayout->setSpacing(6);
    QHBoxLayout *timeButtons = new QHBoxLayout;
    QPushButton *selectAllButton = new QPushButton(QStringLiteral("全选全部历史"), timeBox);
    QPushButton *clearButton = new QPushButton(QStringLiteral("清除选择"), timeBox);
    selectAllButton->setMinimumHeight(38);
    clearButton->setMinimumHeight(38);
    m_refreshRecordsButton->setMinimumHeight(38);
    timeButtons->addWidget(selectAllButton);
    timeButtons->addWidget(clearButton);
    timeButtons->addWidget(m_refreshRecordsButton);
    timeLayout->addLayout(timeButtons);
    timeLayout->addWidget(m_selector, 1);
    content->addWidget(timeBox, 3);

    QGroupBox *optionsBox = new QGroupBox(QStringLiteral("导出信息与目标U盘"), this);
    QVBoxLayout *options = new QVBoxLayout(optionsBox);
    options->setContentsMargins(12, 19, 12, 10);
    options->setSpacing(7);
    m_selectionLabel->setStyleSheet(QStringLiteral("font:bold 16px '文泉驿正黑'; color:#1d4ed8;"));
    m_rangeLabel->setWordWrap(true);
    m_sampleLabel->setWordWrap(true);
    m_sizeLabel->setWordWrap(true);
    options->addWidget(m_selectionLabel);
    options->addWidget(m_rangeLabel);
    options->addWidget(m_sampleLabel);
    options->addWidget(m_sizeLabel);
    options->addSpacing(4);
    options->addWidget(new QLabel(QStringLiteral("目标U盘："), optionsBox));
    QHBoxLayout *usbSelectRow = new QHBoxLayout;
    usbSelectRow->setSpacing(6);
    usbSelectRow->addWidget(m_usbCombo, 1);
    m_refreshUsbButton->setFixedWidth(96);
    usbSelectRow->addWidget(m_refreshUsbButton);
    options->addLayout(usbSelectRow);
    QHBoxLayout *usbInfo = new QHBoxLayout;
    usbInfo->addWidget(new QLabel(QStringLiteral("格式："), optionsBox));
    usbInfo->addWidget(m_fileSystemLabel);
    usbInfo->addSpacing(8);
    usbInfo->addWidget(new QLabel(QStringLiteral("可用："), optionsBox));
    usbInfo->addWidget(m_freeSpaceLabel, 1);
    options->addLayout(usbInfo);
    m_standardRadio->setChecked(true);
    m_standardRadio->setMinimumHeight(30);
    m_csvOnlyRadio->setMinimumHeight(30);
    QHBoxLayout *formatRow = new QHBoxLayout;
    formatRow->addWidget(m_standardRadio);
    formatRow->addWidget(m_csvOnlyRadio);
    options->addLayout(formatRow);
    options->addStretch();
    content->addWidget(optionsBox, 2);
    root->addLayout(content, 1);

    m_statusLabel->setMinimumHeight(25);
    m_statusLabel->setStyleSheet(QStringLiteral("font:bold 14px '文泉驿正黑'; color:#334155;"));
    root->addWidget(m_statusLabel);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    root->addWidget(m_progressBar);

    QHBoxLayout *bottom = new QHBoxLayout;
    bottom->addStretch();
    m_startButton->setFixedWidth(128);
    m_startButton->setStyleSheet(QStringLiteral("background:#2563eb; color:white; border:0;"));
    m_safeRemoveButton->setFixedWidth(128);
    m_safeRemoveButton->setStyleSheet(QStringLiteral("background:#dcfce7; color:#166534; border:1px solid #86efac;"));
    m_closeButton->setFixedWidth(105);
    bottom->addWidget(m_startButton);
    bottom->addWidget(m_safeRemoveButton);
    bottom->addWidget(m_closeButton);
    root->addLayout(bottom);

    connect(selectAllButton, &QPushButton::clicked, m_selector, &DateHourSelector::selectAllValid);
    connect(clearButton, &QPushButton::clicked, m_selector, &DateHourSelector::clearSelectionChecks);
    connect(m_selector, &DateHourSelector::selectedRecordsChanged,
            this, &AutomaticExportDialog::updateSelectionSummary);
    connect(m_refreshRecordsButton, &QPushButton::clicked, this, &AutomaticExportDialog::refreshRecords);
    connect(m_refreshUsbButton, &QPushButton::clicked, this, &AutomaticExportDialog::refreshVolumes);
    connect(m_usbCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AutomaticExportDialog::updateVolumeDetails);
    connect(m_startButton, &QPushButton::clicked, this, &AutomaticExportDialog::startExport);
    connect(m_safeRemoveButton, &QPushButton::clicked, this, &AutomaticExportDialog::safelyRemove);
    connect(m_closeButton, &QPushButton::clicked, this, &AutomaticExportDialog::reject);
    connect(m_refreshTimer, &QTimer::timeout, this, &AutomaticExportDialog::refreshVolumes);
    m_refreshTimer->setInterval(1500);
    m_refreshTimer->start();

    refreshRecords();
    refreshVolumes();
}

AutomaticExportDialog::~AutomaticExportDialog()
{
    if (m_exportThread && m_exportThread->isRunning()) {
        m_exportThread->requestInterruption();
        m_exportThread->quit();
        m_exportThread->wait();
    }
    if (!m_protectedPaths.isEmpty())
        emit exportProtectionReleased(m_protectedPaths);
}

void AutomaticExportDialog::reject()
{
    if (m_exporting) {
        QMessageBox::information(this, QStringLiteral("正在导出"),
                                 QStringLiteral("正在写入U盘，请等待导出完成后再关闭窗口。"));
        return;
    }
    QDialog::reject();
}

int AutomaticExportDialog::currentVolumeIndex() const
{
    const int index = m_usbCombo->currentData().toInt();
    return index >= 0 && index < m_volumes.size() ? index : -1;
}

void AutomaticExportDialog::refreshRecords()
{
    if (m_exporting)
        return;
    const QVector<PressureExport::AutomaticHourRecord> records =
        PressureRecord::AutomaticRecordCatalog::scan(m_automaticDirectory, m_activeFilePath);
    m_selector->setRecords(records);
    m_statusLabel->setText(records.isEmpty()
        ? QStringLiteral("当前没有可导出的自动记录。开始测量并产生数据后，每小时会生成一个记录文件。")
        : QStringLiteral("已发现%1个小时记录，请按日期和小时选择").arg(records.size()));
}

void AutomaticExportDialog::refreshVolumes()
{
    if (m_exporting)
        return;
    const QString previous = currentVolumeIndex() >= 0
        ? m_volumes.at(currentVolumeIndex()).devicePath : m_lastExportDevice;
    m_volumes = PressureExport::UsbStorageManager::mountedUsbVolumes();
    m_usbCombo->blockSignals(true);
    m_usbCombo->clear();
    int selected = -1;
    for (int i = 0; i < m_volumes.size(); ++i) {
        const PressureExport::UsbVolumeInfo &volume = m_volumes.at(i);
        QString text = QStringLiteral("%1 [%2，可用%3]")
            .arg(volume.label, volume.devicePath,
                 PressureExport::UsbStorageManager::formatBytes(volume.bytesAvailable));
        if (volume.readOnly)
            text += QStringLiteral("（只读）");
        m_usbCombo->addItem(text, i);
        if (!previous.isEmpty() && volume.devicePath == previous)
            selected = i;
    }
    if (m_volumes.isEmpty()) {
        m_usbCombo->addItem(QStringLiteral("未检测到已挂载U盘"), -1);
    } else {
        m_usbCombo->setCurrentIndex(selected >= 0 ? selected : 0);
    }
    m_usbCombo->blockSignals(false);
    updateVolumeDetails();
}

void AutomaticExportDialog::updateSelectionSummary()
{
    QVector<PressureExport::AutomaticHourRecord> selected = m_selector->selectedRecords();
    m_selectionLabel->setText(QStringLiteral("已选择：%1天，%2个小时")
                              .arg(m_selector->selectedDayCount()).arg(selected.size()));
    if (selected.isEmpty()) {
        m_rangeLabel->setText(QStringLiteral("时间范围：--"));
        m_sampleLabel->setText(QStringLiteral("数据点数：0"));
        m_sizeLabel->setText(QStringLiteral("预计空间：--"));
        m_startButton->setEnabled(false);
        return;
    }
    std::sort(selected.begin(), selected.end(), [](const PressureExport::AutomaticHourRecord &a,
                                                    const PressureExport::AutomaticHourRecord &b) {
        return a.hourStart < b.hourStart;
    });
    qint64 samples = 0;
    for (const PressureExport::AutomaticHourRecord &record : selected)
        samples += record.sampleCount;
    const qint64 estimated = m_selector->selectedSourceBytes() * 3 + 20 * 1024 * 1024;
    m_rangeLabel->setText(QStringLiteral("时间范围：%1 至 %2")
        .arg(selected.first().hourStart.toString(QStringLiteral("yyyy-MM-dd HH:00")),
             selected.last().hourStart.toString(QStringLiteral("yyyy-MM-dd HH:59"))));
    m_sampleLabel->setText(QStringLiteral("数据点数：约%1点").arg(samples));
    m_sizeLabel->setText(QStringLiteral("保守预计空间：%1")
        .arg(PressureExport::UsbStorageManager::formatBytes(estimated)));
    m_startButton->setEnabled(currentVolumeIndex() >= 0 && !m_exporting);
}

void AutomaticExportDialog::updateVolumeDetails()
{
    const int index = currentVolumeIndex();
    if (index < 0) {
        m_fileSystemLabel->setText(QStringLiteral("--"));
        m_freeSpaceLabel->setText(QStringLiteral("--"));
    } else {
        const PressureExport::UsbVolumeInfo &volume = m_volumes.at(index);
        m_fileSystemLabel->setText(volume.fileSystem.isEmpty() ? QStringLiteral("未知") : volume.fileSystem);
        m_freeSpaceLabel->setText(PressureExport::UsbStorageManager::formatBytes(volume.bytesAvailable));
    }
    m_safeRemoveButton->setEnabled(index >= 0 && !m_exporting);
    updateSelectionSummary();
}

void AutomaticExportDialog::setExporting(bool exporting)
{
    m_exporting = exporting;
    m_selector->setEnabled(!exporting);
    m_refreshRecordsButton->setEnabled(!exporting);
    m_refreshUsbButton->setEnabled(!exporting);
    m_usbCombo->setEnabled(!exporting);
    m_standardRadio->setEnabled(!exporting);
    m_csvOnlyRadio->setEnabled(!exporting);
    m_startButton->setEnabled(!exporting && !m_selector->selectedRecords().isEmpty()
                              && currentVolumeIndex() >= 0);
    m_safeRemoveButton->setEnabled(!exporting && currentVolumeIndex() >= 0);
    m_closeButton->setEnabled(!exporting);
}

void AutomaticExportDialog::startExport()
{
    const QVector<PressureExport::AutomaticHourRecord> selected = m_selector->selectedRecords();
    const int volumeIndex = currentVolumeIndex();
    if (selected.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("选择时间"),
                                 QStringLiteral("请至少选择一个有数据的小时。"));
        return;
    }
    if (volumeIndex < 0) {
        QMessageBox::information(this, QStringLiteral("未检测到U盘"),
                                 QStringLiteral("请插入U盘，等待系统挂载后点击刷新U盘。"));
        return;
    }
    if (m_volumes.at(volumeIndex).readOnly) {
        QMessageBox::warning(this, QStringLiteral("U盘只读"),
                             QStringLiteral("当前U盘无法写入，请更换U盘或检查文件系统。"));
        return;
    }

    m_protectedPaths.clear();
    for (const PressureExport::AutomaticHourRecord &record : selected)
        m_protectedPaths.append(record.sourceDatabasePath);
    emit exportProtectionRequested(m_protectedPaths);

    PressureExport::AutomaticExportRequest request;
    request.sources = selected;
    request.targetVolume = m_volumes.at(volumeIndex);
    request.includeSqlite = m_standardRadio->isChecked();
    request.exportCutoffTime = QDateTime::currentDateTime();
    m_lastExportDevice = request.targetVolume.devicePath;

    setExporting(true);
    m_progressBar->setValue(0);
    m_statusLabel->setText(QStringLiteral("正在准备自动记录导出..."));
    m_refreshTimer->stop();

    QThread *thread = new QThread(this);
    PressureExport::AutomaticRecordExporter *exporter = new PressureExport::AutomaticRecordExporter;
    exporter->moveToThread(thread);
    m_exportThread = thread;

    connect(thread, &QThread::started, exporter, [exporter, request]() {
        exporter->exportRecords(request);
    });
    connect(exporter, &PressureExport::AutomaticRecordExporter::progressChanged,
            this, [this](int percent, const QString &status) {
        m_progressBar->setValue(percent);
        m_statusLabel->setText(status);
    });
    connect(exporter, &PressureExport::AutomaticRecordExporter::finished,
            this, [this, thread](bool success, const QString &message, const QString &outputPath) {
        Q_UNUSED(outputPath)
        if (!m_protectedPaths.isEmpty()) {
            emit exportProtectionReleased(m_protectedPaths);
            m_protectedPaths.clear();
        }
        setExporting(false);
        m_refreshTimer->start();
        m_statusLabel->setText(message);
        if (success) {
            m_progressBar->setValue(100);
            QMessageBox::information(this, QStringLiteral("导出完成"), message);
        } else {
            QMessageBox::warning(this, QStringLiteral("导出失败"), message);
        }
        thread->quit();
    });
    connect(thread, &QThread::finished, exporter, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, thread]() {
        if (m_exportThread == thread)
            m_exportThread = nullptr;
        thread->deleteLater();
    });
    thread->start();
}

void AutomaticExportDialog::safelyRemove()
{
    const int index = currentVolumeIndex();
    if (index < 0)
        return;
    QString error;
    const PressureExport::UsbVolumeInfo volume = m_volumes.at(index);
    if (!PressureExport::UsbStorageManager::safelyUnmount(volume, &error)) {
        QMessageBox::warning(this, QStringLiteral("安全移除失败"), error);
        return;
    }
    QMessageBox::information(this, QStringLiteral("可以拔出U盘"),
                             QStringLiteral("U盘已经安全卸载，现在可以拔出。"));
    refreshVolumes();
}
