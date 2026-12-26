#ifndef AUTOMATICEXPORTDIALOG_H
#define AUTOMATICEXPORTDIALOG_H

#include "../export/AutomaticExportTypes.h"

#include <QDialog>
#include <QStringList>
#include <QVector>

class DateHourSelector;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QThread;
class QTimer;

class AutomaticExportDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AutomaticExportDialog(const QString &automaticDirectory,
                                   const QString &activeFilePath,
                                   QWidget *parent = nullptr);
    ~AutomaticExportDialog() override;

signals:
    void exportProtectionRequested(const QStringList &paths);
    void exportProtectionReleased(const QStringList &paths);

protected:
    void reject() override;

private slots:
    void refreshRecords();
    void refreshVolumes();
    void updateSelectionSummary();
    void updateVolumeDetails();
    void startExport();
    void safelyRemove();

private:
    int currentVolumeIndex() const;
    void setExporting(bool exporting);

private:
    QString m_automaticDirectory;
    QString m_activeFilePath;
    DateHourSelector *m_selector;
    QComboBox *m_usbCombo;
    QLabel *m_selectionLabel;
    QLabel *m_rangeLabel;
    QLabel *m_sampleLabel;
    QLabel *m_sizeLabel;
    QLabel *m_fileSystemLabel;
    QLabel *m_freeSpaceLabel;
    QLabel *m_statusLabel;
    QRadioButton *m_standardRadio;
    QRadioButton *m_csvOnlyRadio;
    QProgressBar *m_progressBar;
    QPushButton *m_refreshRecordsButton;
    QPushButton *m_refreshUsbButton;
    QPushButton *m_startButton;
    QPushButton *m_safeRemoveButton;
    QPushButton *m_closeButton;
    QTimer *m_refreshTimer;
    QThread *m_exportThread;
    QVector<PressureExport::UsbVolumeInfo> m_volumes;
    QStringList m_protectedPaths;
    QString m_lastExportDevice;
    bool m_exporting;
};

#endif // AUTOMATICEXPORTDIALOG_H
