#include "UsbExportDialog.h"

#include "../export/RecordExporter.h"
#include "../export/UsbStorageManager.h"

#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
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

namespace {

QString stateText(const QString &state)
{
    if (state == QStringLiteral("OCCUPIED"))
        return QStringLiteral("已记录");
    if (state == QStringLiteral("FULL"))
        return QStringLiteral("已满");
    if (state == QStringLiteral("ABNORMAL_END"))
        return QStringLiteral("异常结束");
    return state;
}

QString displayIsoTime(const QString &iso)
{
    const QDateTime time = QDateTime::fromString(iso, Qt::ISODate);
    return time.isValid() ? time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QStringLiteral("--");
}

} // namespace

UsbExportDialog::UsbExportDialog(const PressureExport::RecordExportSource &source,
                                 QWidget *parent)
    : QDialog(parent),
      m_source(source),
      m_usbCombo(new QComboBox(this)),
      m_fileSystemLabel(new QLabel(QStringLiteral("--"), this)),
      m_freeSpaceLabel(new QLabel(QStringLiteral("--"), this)),
      m_statusLabel(new QLabel(QStringLiteral("正在检测U盘..."), this)),
      m_standardRadio(new QRadioButton(QStringLiteral("标准导出：CSV + SQLite"), this)),
      m_csvOnlyRadio(new QRadioButton(QStringLiteral("仅导出CSV"), this)),
      m_progressBar(new QProgressBar(this)),
      m_refreshButton(new QPushButton(QStringLiteral("刷新U盘"), this)),
      m_startButton(new QPushButton(QStringLiteral("开始导出"), this)),
      m_safeRemoveButton(new QPushButton(QStringLiteral("安全移除"), this)),
      m_closeButton(new QPushButton(QStringLiteral("关闭"), this)),
      m_refreshTimer(new QTimer(this)),
      m_exportThread(nullptr),
      m_exporting(false)
{
    setWindowTitle(QStringLiteral("U盘导出"));
    setFixedSize(800, 480);
    setModal(true);
    setStyleSheet(QStringLiteral(
        "QDialog { background:#f1f5f9; color:#0f172a; font:15px '文泉驿正黑'; }"
        "QGroupBox { background:#ffffff; border:1px solid #cbd5e1; border-radius:8px; margin-top:14px; font:bold 16px '文泉驿正黑'; }"
        "QGroupBox::title { subcontrol-origin:margin; left:12px; padding:0 6px; }"
        "QLabel { border:0; }"
        "QComboBox { min-height:40px; padding:0 10px; background:white; border:1px solid #94a3b8; border-radius:5px; font:15px '文泉驿正黑'; }"
        "QComboBox QAbstractItemView { min-height:42px; font:16px '文泉驿正黑'; }"
        "QPushButton { min-height:44px; border-radius:6px; font:bold 15px '文泉驿正黑'; background:#e2e8f0; border:1px solid #94a3b8; }"
        "QPushButton:disabled { color:#94a3b8; background:#e2e8f0; }"
        "QProgressBar { min-height:28px; border:1px solid #94a3b8; border-radius:5px; text-align:center; background:#ffffff; }"
        "QProgressBar::chunk { background:#2563eb; border-radius:4px; }"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(10);

    QLabel *title = new QLabel(QStringLiteral("手动记录导出到U盘"), this);
    title->setStyleSheet(QStringLiteral("font:bold 22px '文泉驿正黑'; color:#0f172a;"));
    root->addWidget(title);

    QHBoxLayout *cards = new QHBoxLayout;
    cards->setSpacing(12);

    QGroupBox *recordBox = new QGroupBox(QStringLiteral("记录信息"), this);
    QFormLayout *recordForm = new QFormLayout(recordBox);
    recordForm->setContentsMargins(14, 20, 14, 12);
    recordForm->setVerticalSpacing(7);
    recordForm->addRow(QStringLiteral("分组："), new QLabel(QStringLiteral("第%1组（%2）")
        .arg(source.slot, 2, 10, QLatin1Char('0')).arg(stateText(source.state)), recordBox));
    recordForm->addRow(QStringLiteral("名称："), new QLabel(source.name.isEmpty() ? QStringLiteral("--") : source.name, recordBox));
    recordForm->addRow(QStringLiteral("记录时间："), new QLabel(QStringLiteral("%1 至 %2")
        .arg(displayIsoTime(source.startTimeIso), displayIsoTime(source.endTimeIso)), recordBox));
    recordForm->addRow(QStringLiteral("数据点数："), new QLabel(QStringLiteral("%1 点").arg(source.sampleCount), recordBox));
    recordForm->addRow(QStringLiteral("数据库："), new QLabel(PressureExport::UsbStorageManager::formatBytes(source.sourceFileBytes), recordBox));
    cards->addWidget(recordBox, 1);

    QGroupBox *targetBox = new QGroupBox(QStringLiteral("目标U盘与导出方式"), this);
    QVBoxLayout *targetLayout = new QVBoxLayout(targetBox);
    targetLayout->setContentsMargins(14, 20, 14, 12);
    targetLayout->setSpacing(7);
    QHBoxLayout *usbRow = new QHBoxLayout;
    usbRow->addWidget(m_usbCombo, 1);
    m_refreshButton->setFixedWidth(108);
    usbRow->addWidget(m_refreshButton);
    targetLayout->addLayout(usbRow);
    QHBoxLayout *volumeInfo = new QHBoxLayout;
    volumeInfo->addWidget(new QLabel(QStringLiteral("文件系统："), targetBox));
    volumeInfo->addWidget(m_fileSystemLabel);
    volumeInfo->addSpacing(16);
    volumeInfo->addWidget(new QLabel(QStringLiteral("可用空间："), targetBox));
    volumeInfo->addWidget(m_freeSpaceLabel);
    volumeInfo->addStretch();
    targetLayout->addLayout(volumeInfo);
    m_standardRadio->setChecked(true);
    m_standardRadio->setMinimumHeight(30);
    m_csvOnlyRadio->setMinimumHeight(30);
    targetLayout->addWidget(m_standardRadio);
    targetLayout->addWidget(m_csvOnlyRadio);
    cards->addWidget(targetBox, 1);
    root->addLayout(cards, 1);

    m_statusLabel->setMinimumHeight(28);
    m_statusLabel->setStyleSheet(QStringLiteral("font:bold 15px '文泉驿正黑'; color:#334155;"));
    root->addWidget(m_statusLabel);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    root->addWidget(m_progressBar);

    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    buttons->addStretch();
    m_startButton->setFixedWidth(130);
    m_startButton->setStyleSheet(QStringLiteral("background:#2563eb; color:white; border:0;"));
    m_safeRemoveButton->setFixedWidth(130);
    m_safeRemoveButton->setStyleSheet(QStringLiteral("background:#dcfce7; color:#166534; border:1px solid #86efac;"));
    m_closeButton->setFixedWidth(110);
    buttons->addWidget(m_startButton);
    buttons->addWidget(m_safeRemoveButton);
    buttons->addWidget(m_closeButton);
    root->addLayout(buttons);

    connect(m_refreshButton, &QPushButton::clicked, this, &UsbExportDialog::refreshVolumes);
    connect(m_usbCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &UsbExportDialog::updateVolumeDetails);
    connect(m_startButton, &QPushButton::clicked, this, &UsbExportDialog::startExport);
    connect(m_safeRemoveButton, &QPushButton::clicked, this, &UsbExportDialog::safelyRemove);
    connect(m_closeButton, &QPushButton::clicked, this, &UsbExportDialog::reject);
    connect(m_refreshTimer, &QTimer::timeout, this, &UsbExportDialog::refreshVolumes);
    m_refreshTimer->setInterval(1000);
    m_refreshTimer->start();

    refreshVolumes();
}

UsbExportDialog::~UsbExportDialog()
{
    if (m_exportThread && m_exportThread->isRunning()) {
        m_exportThread->quit();
        m_exportThread->wait();
    }
}

void UsbExportDialog::reject()
{
    if (m_exporting) {
        QMessageBox::information(this, QStringLiteral("正在导出"),
                                 QStringLiteral("正在写入U盘，请等待导出完成后再关闭窗口。"));
        return;
    }
    QDialog::reject();
}

int UsbExportDialog::currentVolumeIndex() const
{
    const int index = m_usbCombo->currentData().toInt();
    return (index >= 0 && index < m_volumes.size()) ? index : -1;
}

void UsbExportDialog::refreshVolumes()
{
    if (m_exporting)
        return;

    const QString previousDevice = currentVolumeIndex() >= 0
        ? m_volumes.at(currentVolumeIndex()).devicePath
        : QString();
    m_volumes = PressureExport::UsbStorageManager::mountedUsbVolumes();

    m_usbCombo->blockSignals(true);
    m_usbCombo->clear();
    int selected = -1;
    for (int i = 0; i < m_volumes.size(); ++i) {
        const PressureExport::UsbVolumeInfo &volume = m_volumes.at(i);
        QString text = QStringLiteral("%1  [%2，可用%3]")
                           .arg(volume.label,
                                volume.devicePath,
                                PressureExport::UsbStorageManager::formatBytes(volume.bytesAvailable));
        if (volume.readOnly)
            text += QStringLiteral("（只读）");
        m_usbCombo->addItem(text, i);
        if ((!previousDevice.isEmpty() && volume.devicePath == previousDevice)
            || (previousDevice.isEmpty() && !m_lastExportDevice.isEmpty()
                && volume.devicePath == m_lastExportDevice)) {
            selected = i;
        }
    }
    if (m_volumes.isEmpty()) {
        m_usbCombo->addItem(QStringLiteral("未检测到已挂载U盘"), -1);
        m_usbCombo->setCurrentIndex(0);
    } else {
        if (selected < 0)
            selected = 0;
        m_usbCombo->setCurrentIndex(selected);
    }
    m_usbCombo->blockSignals(false);
    updateVolumeDetails();
}

void UsbExportDialog::updateVolumeDetails()
{
    const int index = currentVolumeIndex();
    if (index < 0) {
        m_fileSystemLabel->setText(QStringLiteral("--"));
        m_freeSpaceLabel->setText(QStringLiteral("--"));
        m_statusLabel->setText(QStringLiteral("未检测到已挂载U盘，请插入U盘后点击“刷新U盘”。"));
        m_startButton->setEnabled(false);
        m_safeRemoveButton->setEnabled(false);
        return;
    }

    const PressureExport::UsbVolumeInfo &volume = m_volumes.at(index);
    m_fileSystemLabel->setText(volume.fileSystem.isEmpty() ? QStringLiteral("未知") : volume.fileSystem);
    m_freeSpaceLabel->setText(PressureExport::UsbStorageManager::formatBytes(volume.bytesAvailable));
    if (volume.readOnly)
        m_statusLabel->setText(QStringLiteral("该U盘为只读状态，不能写入导出文件。"));
    else
        m_statusLabel->setText(QStringLiteral("准备就绪。导出只会写入 PressureMonitorExport 文件夹。"));
    m_startButton->setEnabled(!volume.readOnly && !m_exporting);
    m_safeRemoveButton->setEnabled(!m_exporting
                                   && !m_lastExportDevice.isEmpty()
                                   && volume.devicePath == m_lastExportDevice);
}

void UsbExportDialog::setExporting(bool exporting)
{
    m_exporting = exporting;
    m_usbCombo->setEnabled(!exporting);
    m_refreshButton->setEnabled(!exporting);
    m_standardRadio->setEnabled(!exporting);
    m_csvOnlyRadio->setEnabled(!exporting);
    m_closeButton->setEnabled(!exporting);
    if (exporting) {
        m_startButton->setEnabled(false);
        m_safeRemoveButton->setEnabled(false);
    } else {
        updateVolumeDetails();
    }
}

void UsbExportDialog::startExport()
{
    const int index = currentVolumeIndex();
    if (index < 0 || m_exporting)
        return;

    const PressureExport::UsbVolumeInfo volume = m_volumes.at(index);
    if (volume.readOnly) {
        QMessageBox::warning(this, QStringLiteral("无法导出"), QStringLiteral("所选U盘为只读状态。"));
        return;
    }

    PressureExport::RecordExportRequest request;
    request.source = m_source;
    request.targetVolume = volume;
    request.includeSqlite = m_standardRadio->isChecked();

    setExporting(true);
    m_progressBar->setValue(0);
    m_statusLabel->setText(QStringLiteral("准备导出，请勿拔出U盘..."));

    QThread *thread = new QThread(this);
    PressureExport::RecordExporter *exporter = new PressureExport::RecordExporter;
    exporter->moveToThread(thread);
    m_exportThread = thread;

    connect(thread, &QThread::started, exporter, [exporter, request]() {
        exporter->exportRecord(request);
    });
    connect(exporter, &PressureExport::RecordExporter::progressChanged,
            this, [this](int percent, const QString &status) {
                m_progressBar->setValue(percent);
                m_statusLabel->setText(status);
            });
    connect(exporter, &PressureExport::RecordExporter::finished,
            this, [this, volume](bool success, const QString &message, const QString &outputPath) {
                setExporting(false);
                if (success) {
                    m_progressBar->setValue(100);
                    m_lastExportDevice = volume.devicePath;
                    m_statusLabel->setText(QStringLiteral("导出完成：%1").arg(outputPath));
                    m_safeRemoveButton->setEnabled(true);
                    QMessageBox::information(this, QStringLiteral("导出成功"),
                                             QStringLiteral("%1\n\n导出目录：\n%2\n\n请点击“安全移除”后再拔出U盘。")
                                                 .arg(message, outputPath));
                } else {
                    m_statusLabel->setText(QStringLiteral("导出失败：%1").arg(message));
                    QMessageBox::warning(this, QStringLiteral("导出失败"), message);
                }
            });
    connect(exporter, &PressureExport::RecordExporter::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, exporter, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, thread]() {
        if (m_exportThread == thread)
            m_exportThread = nullptr;
        thread->deleteLater();
    });
    thread->start();
}

void UsbExportDialog::safelyRemove()
{
    const int index = currentVolumeIndex();
    if (index < 0 || m_exporting)
        return;

    const PressureExport::UsbVolumeInfo volume = m_volumes.at(index);
    m_statusLabel->setText(QStringLiteral("正在同步并卸载U盘..."));
    m_safeRemoveButton->setEnabled(false);
    QString error;
    if (!PressureExport::UsbStorageManager::safelyUnmount(volume, &error)) {
        m_statusLabel->setText(error);
        m_safeRemoveButton->setEnabled(true);
        QMessageBox::warning(this, QStringLiteral("安全移除失败"), error);
        return;
    }

    m_lastExportDevice.clear();
    m_statusLabel->setText(QStringLiteral("U盘已安全移除，现在可以拔出。"));
    QMessageBox::information(this, QStringLiteral("可以拔出U盘"),
                             QStringLiteral("U盘已经卸载，可以安全拔出。"));
    refreshVolumes();
}