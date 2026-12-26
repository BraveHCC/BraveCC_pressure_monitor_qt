#ifndef USBEXPORTDIALOG_H
#define USBEXPORTDIALOG_H

#include "../export/ExportTypes.h"

#include <QDialog>
#include <QVector>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QThread;
class QTimer;

class UsbExportDialog : public QDialog
{
    Q_OBJECT
public:
    explicit UsbExportDialog(const PressureExport::RecordExportSource &source,
                             QWidget *parent = nullptr);
    ~UsbExportDialog() override;

public slots:
    void reject() override;

private slots:
    void refreshVolumes();
    void updateVolumeDetails();
    void startExport();
    void safelyRemove();

private:
    void setExporting(bool exporting);
    int currentVolumeIndex() const;

private:
    PressureExport::RecordExportSource m_source;
    QVector<PressureExport::UsbVolumeInfo> m_volumes;
    QComboBox *m_usbCombo;
    QLabel *m_fileSystemLabel;
    QLabel *m_freeSpaceLabel;
    QLabel *m_statusLabel;
    QRadioButton *m_standardRadio;
    QRadioButton *m_csvOnlyRadio;
    QProgressBar *m_progressBar;
    QPushButton *m_refreshButton;
    QPushButton *m_startButton;
    QPushButton *m_safeRemoveButton;
    QPushButton *m_closeButton;
    QTimer *m_refreshTimer;
    QThread *m_exportThread;
    QString m_lastExportDevice;
    bool m_exporting;
};

#endif // USBEXPORTDIALOG_H