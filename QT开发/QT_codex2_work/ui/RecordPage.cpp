#include "RecordPage.h"
#include "VirtualKeyboard.h"

#include <QAbstractItemView>
#include <QBoxLayout>
#include <QColor>
#include <QEvent>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextEdit>
#include <QTimer>

RecordPage::RecordPage(QWidget *parent)
    : QWidget(parent),
      m_autoStateLabel(nullptr), m_autoUsageLabel(nullptr), m_autoTimeLabel(nullptr), m_autoFileLabel(nullptr),
      m_slotTitleLabel(nullptr), m_slotStateLabel(nullptr), m_slotTimeLabel(nullptr), m_slotCountLabel(nullptr), m_slotReasonLabel(nullptr),
      m_nameEdit(nullptr), m_remarkEdit(nullptr), m_slotTable(nullptr),
      m_startButton(nullptr), m_saveMetadataButton(nullptr), m_stopButton(nullptr), m_replayButton(nullptr), m_exportButton(nullptr), m_deleteButton(nullptr),
      m_autoExportButton(nullptr), m_virtualKeyboard(nullptr)
{
    setObjectName(QStringLiteral("recordPage"));
    setStyleSheet(QStringLiteral(
        "QWidget#recordPage { background:#f8fafc; }"
        "QLabel { color:#334155; font:13px '文泉驿正黑'; }"
        "QLineEdit, QTextEdit { background:#ffffff; border:1px solid #94a3b8; border-radius:5px; padding:5px; font:14px '文泉驿正黑'; }"
        "QTableWidget { background:#ffffff; border:1px solid #cbd5e1; gridline-color:#d7e0ea; font:13px '文泉驿正黑'; selection-background-color:#dbeafe; selection-color:#0f172a; }"
        "QHeaderView::section { background:#eaf1fb; color:#334155; border:0; border-right:1px solid #cbd5e1; padding:4px; font:bold 13px '文泉驿正黑'; }"
        "QPushButton { border-radius:6px; border:1px solid #94a3b8; background:#ffffff; color:#334155; font:bold 14px '文泉驿正黑'; min-height:40px; }"
        "QPushButton:disabled { background:#e5e7eb; color:#94a3b8; }"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 2, 6, 2);
    root->setSpacing(5);

    QLabel *title = new QLabel(QStringLiteral("\u6570\u636E\u8BB0\u5F55"), this);
    title->setStyleSheet(QStringLiteral("font:bold 16px '文泉驿正黑'; color:#0f172a;"));
    root->addWidget(title);

    QWidget *autoCard = new QWidget(this);
    autoCard->setStyleSheet(QStringLiteral("background:#ffffff; border:1px solid #cbd5e1; border-radius:8px;"));
    QVBoxLayout *autoLayout = new QVBoxLayout(autoCard);
    autoLayout->setContentsMargins(10, 6, 10, 6);
    autoLayout->setSpacing(3);
    QLabel *autoTitle = new QLabel(QStringLiteral("\u81EA\u52A8\u56DE\u6EAF\u8BB0\u5F55\uFF1A\u6700\u8FD17\u5929\uFF0C\u6309\u5C0F\u65F6\u5FAA\u73AF\u8986\u76D6"), autoCard);
    autoTitle->setStyleSheet(QStringLiteral("border:0; font:bold 13px '文泉驿正黑'; color:#1e293b;"));
    autoLayout->addWidget(autoTitle);

    QHBoxLayout *autoRow1 = new QHBoxLayout;
    m_autoStateLabel = new QLabel(QStringLiteral("\u72B6\u6001\uFF1A\u672A\u5F00\u59CB"), autoCard);
    m_autoUsageLabel = new QLabel(QStringLiteral("\u5360\u7528\uFF1A0.0 / 512 MiB"), autoCard);
    m_autoStateLabel->setStyleSheet(QStringLiteral("border:0; font:bold 12px '文泉驿正黑'; color:#2563eb;"));
    m_autoUsageLabel->setStyleSheet(QStringLiteral("border:0;"));
    autoRow1->addWidget(m_autoStateLabel, 1);
    autoRow1->addWidget(m_autoUsageLabel, 1);
    m_autoExportButton = new QPushButton(QStringLiteral("导出自动记录"), autoCard);
    m_autoExportButton->setFixedSize(142, 40);
    m_autoExportButton->setStyleSheet(QStringLiteral("background:#dbeafe; color:#1d4ed8; border:1px solid #93c5fd; font:bold 14px '文泉驿正黑';"));
    autoRow1->addWidget(m_autoExportButton, 0);
    autoLayout->addLayout(autoRow1);

    QHBoxLayout *autoRow2 = new QHBoxLayout;
    m_autoTimeLabel = new QLabel(QStringLiteral("\u6700\u65E9\uFF1A--    \u6700\u65B0\uFF1A--    \u6700\u8FD1\u4E2D\u65AD\uFF1A--"), autoCard);
    m_autoFileLabel = new QLabel(QStringLiteral("\u5F53\u524D\u6587\u4EF6\uFF1A--"), autoCard);
    m_autoTimeLabel->setStyleSheet(QStringLiteral("border:0;"));
    m_autoFileLabel->setStyleSheet(QStringLiteral("border:0;"));
    autoRow2->addWidget(m_autoTimeLabel, 2);
    autoRow2->addWidget(m_autoFileLabel, 1);
    autoLayout->addLayout(autoRow2);
    root->addWidget(autoCard, 0);

    QHBoxLayout *lower = new QHBoxLayout;
    lower->setSpacing(6);
    m_slotTable = new QTableWidget(10, 7, this);
    m_slotTable->setHorizontalHeaderLabels(QStringList() << QStringLiteral("\u7EC4\u53F7") << QStringLiteral("\u72B6\u6001") << QStringLiteral("\u5F00\u59CB\u65F6\u95F4") << QStringLiteral("\u65F6\u957F") << QStringLiteral("\u70B9\u6570") << QStringLiteral("\u5927\u5C0F") << QStringLiteral("\u540D\u79F0"));
    m_slotTable->verticalHeader()->setVisible(false);
    m_slotTable->verticalHeader()->setDefaultSectionSize(38);
    m_slotTable->horizontalHeader()->setFixedHeight(38);
    m_slotTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_slotTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_slotTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_slotTable->horizontalHeader()->setStretchLastSection(true);
    m_slotTable->setColumnWidth(0, 42); m_slotTable->setColumnWidth(1, 82); m_slotTable->setColumnWidth(2, 92);
    m_slotTable->setColumnWidth(3, 76); m_slotTable->setColumnWidth(4, 64); m_slotTable->setColumnWidth(5, 66);
    lower->addWidget(m_slotTable, 3);

    QWidget *detail = new QWidget(this);
    detail->setStyleSheet(QStringLiteral("background:#ffffff; border:1px solid #cbd5e1; border-radius:8px;"));
    detail->setFixedWidth(272);
    QVBoxLayout *detailLayout = new QVBoxLayout(detail);
    detailLayout->setContentsMargins(10, 8, 10, 8);
    detailLayout->setSpacing(5);
    m_slotTitleLabel = new QLabel(QStringLiteral("\u9009\u4E2D\u5206\u7EC4\uFF1A--"), detail);
    m_slotTitleLabel->setStyleSheet(QStringLiteral("border:0; font:bold 14px '文泉驿正黑'; color:#0f172a;"));
    detailLayout->addWidget(m_slotTitleLabel);
    m_slotStateLabel = new QLabel(QStringLiteral("\u72B6\u6001\uFF1A--"), detail);
    m_slotTimeLabel = new QLabel(QStringLiteral("\u65F6\u95F4\uFF1A--"), detail);
    m_slotCountLabel = new QLabel(QStringLiteral("\u6570\u636E\uFF1A--"), detail);
    m_slotReasonLabel = new QLabel(QStringLiteral("\u505C\u6B62\u539F\u56E0\uFF1A--"), detail);
    m_slotStateLabel->setStyleSheet(QStringLiteral("border:0;"));
    m_slotTimeLabel->setStyleSheet(QStringLiteral("border:0;"));
    m_slotCountLabel->setStyleSheet(QStringLiteral("border:0;"));
    m_slotReasonLabel->setStyleSheet(QStringLiteral("border:0;"));
    detailLayout->addWidget(m_slotStateLabel); detailLayout->addWidget(m_slotTimeLabel); detailLayout->addWidget(m_slotCountLabel); detailLayout->addWidget(m_slotReasonLabel);
    detailLayout->addWidget(new QLabel(QStringLiteral("\u8BB0\u5F55\u540D\u79F0\uFF1A"), detail));
    m_nameEdit = new QLineEdit(detail); m_nameEdit->setObjectName(QStringLiteral("recordNameEdit")); m_nameEdit->setMaxLength(24); m_nameEdit->setMinimumHeight(36); m_nameEdit->setPlaceholderText(QStringLiteral("\u538B\u529B\u6D4B\u8BD51")); detailLayout->addWidget(m_nameEdit);
    detailLayout->addWidget(new QLabel(QStringLiteral("\u5907\u6CE8\uFF1A"), detail));
    m_remarkEdit = new QTextEdit(detail); m_remarkEdit->setObjectName(QStringLiteral("recordRemarkEdit")); m_remarkEdit->setFixedHeight(68); m_remarkEdit->setPlaceholderText(QStringLiteral("\u5DE5\u51B5\u3001\u6837\u54C1\u7F16\u53F7\u7B49")); detailLayout->addWidget(m_remarkEdit);
    m_virtualKeyboard = new VirtualKeyboard(this);
    m_nameEdit->installEventFilter(this);
    m_remarkEdit->installEventFilter(this);
    // QTextEdit receives pointer events through its internal viewport.
    // Filtering the viewport fixes the touch-screen keyboard not opening for remarks.
    m_remarkEdit->viewport()->installEventFilter(this);

    QGridLayout *buttonGrid = new QGridLayout; buttonGrid->setSpacing(6);
    m_startButton = new QPushButton(QStringLiteral("\u5F00\u59CB\u8BB0\u5F55"), detail); m_stopButton = new QPushButton(QStringLiteral("\u505C\u6B62\u8BB0\u5F55"), detail);
    m_replayButton = new QPushButton(QStringLiteral("\u56DE\u653E"), detail); m_exportButton = new QPushButton(QStringLiteral("\u5BFC\u51FA"), detail);
    m_saveMetadataButton = new QPushButton(QStringLiteral("\u4FDD\u5B58\u4FE1\u606F"), detail);
    m_saveMetadataButton->setObjectName(QStringLiteral("saveRecordMetadataButton"));
    m_deleteButton = new QPushButton(QStringLiteral("\u5220\u9664\u5206\u7EC4"), detail);
    m_startButton->setStyleSheet(QStringLiteral("background:#2563eb; color:white; border:0;"));
    m_stopButton->setStyleSheet(QStringLiteral("background:#fee2e2; color:#991b1b; border:1px solid #fecaca;"));
    m_saveMetadataButton->setStyleSheet(QStringLiteral("background:#e0f2fe; color:#075985; border:1px solid #7dd3fc;"));
    m_deleteButton->setStyleSheet(QStringLiteral("background:#fff7ed; color:#9a3412; border:1px solid #fdba74;"));
    m_startButton->setMinimumSize(112, 44); m_stopButton->setMinimumSize(112, 44);
    m_replayButton->setMinimumSize(112, 44); m_exportButton->setMinimumSize(112, 44);
    m_saveMetadataButton->setMinimumSize(112, 44); m_deleteButton->setMinimumSize(112, 44);
    buttonGrid->addWidget(m_startButton,0,0); buttonGrid->addWidget(m_stopButton,0,1);
    buttonGrid->addWidget(m_replayButton,1,0); buttonGrid->addWidget(m_exportButton,1,1);
    buttonGrid->addWidget(m_saveMetadataButton,2,0); buttonGrid->addWidget(m_deleteButton,2,1);
    detailLayout->addLayout(buttonGrid); detailLayout->addStretch();
    lower->addWidget(detail, 0); root->addLayout(lower, 1);

    connect(m_slotTable, &QTableWidget::itemSelectionChanged, this, &RecordPage::handleSelectionChanged);
    connect(m_startButton, &QPushButton::clicked, this, &RecordPage::handleStartClicked);
    connect(m_saveMetadataButton, &QPushButton::clicked, this, &RecordPage::handleSaveMetadataClicked);
    connect(m_stopButton, &QPushButton::clicked, this, &RecordPage::handleStopClicked);
    connect(m_deleteButton, &QPushButton::clicked, this, &RecordPage::handleDeleteClicked);
    connect(m_replayButton, &QPushButton::clicked, this, &RecordPage::handleReplayClicked);
    connect(m_exportButton, &QPushButton::clicked, this, &RecordPage::handleExportClicked);
    connect(m_autoExportButton, &QPushButton::clicked, this, &RecordPage::automaticExportRequested);
    updateDetailPanel(); updateButtons();
}

bool RecordPage::eventFilter(QObject *watched, QEvent *event)
{
    const bool namePressed = watched == m_nameEdit;
    const bool remarkPressed = watched == m_remarkEdit || watched == m_remarkEdit->viewport();
    if ((namePressed || remarkPressed) && event->type() == QEvent::MouseButtonPress) {
        QWidget *target = namePressed
            ? static_cast<QWidget *>(m_nameEdit)
            : static_cast<QWidget *>(m_remarkEdit);
        const QString title = namePressed
            ? QStringLiteral("\u8BB0\u5F55\u540D\u79F0")
            : QStringLiteral("\u5907\u6CE8");
        QTimer::singleShot(0, this, [this, target, title]() {
            if (m_virtualKeyboard)
                m_virtualKeyboard->openFor(target, title);
        });
    }
    return QWidget::eventFilter(watched, event);
}

void RecordPage::setAutomaticStatus(const PressureRecord::AutomaticStatus &status)
{
    m_autoStateLabel->setText(QStringLiteral("\u72B6\u6001\uFF1A%1").arg(status.stateText));
    m_autoUsageLabel->setText(QStringLiteral("\u5360\u7528\uFF1A%1 / %2 MiB").arg(QString::number(status.usedMiB, 'f', 1)).arg(QString::number(status.quotaMiB, 'f', 0)));
    m_autoTimeLabel->setText(QStringLiteral("\u6700\u65E9\uFF1A%1    \u6700\u65B0\uFF1A%2    \u6700\u8FD1\u4E2D\u65AD\uFF1A%3").arg(status.earliestTime, status.latestTime, status.lastGapTime));
    m_autoFileLabel->setText(QStringLiteral("\u5F53\u524D\u6587\u4EF6\uFF1A%1").arg(status.currentFile));
}

QString RecordPage::stateText(const QString &state) const
{
    if (state == QStringLiteral("EMPTY")) return QStringLiteral("\u7A7A");
    if (state == QStringLiteral("RECORDING")) return QStringLiteral("\u8BB0\u5F55\u4E2D");
    if (state == QStringLiteral("OCCUPIED")) return QStringLiteral("\u5DF2\u8BB0\u5F55");
    if (state == QStringLiteral("FULL")) return QStringLiteral("\u5DF2\u6EE1");
    if (state == QStringLiteral("ABNORMAL_END")) return QStringLiteral("\u5F02\u5E38");
    return state;
}

QString RecordPage::stateStyle(const QString &state) const
{
    if (state == QStringLiteral("EMPTY")) return QStringLiteral("#64748b");
    if (state == QStringLiteral("RECORDING")) return QStringLiteral("#16a34a");
    if (state == QStringLiteral("OCCUPIED")) return QStringLiteral("#2563eb");
    if (state == QStringLiteral("FULL")) return QStringLiteral("#7c3aed");
    if (state == QStringLiteral("ABNORMAL_END")) return QStringLiteral("#ea580c");
    return QStringLiteral("#334155");
}

void RecordPage::setManualSlots(const QVector<PressureRecord::ManualSlotInfo> &slotInfos)
{
    m_slots = slotInfos; m_slotTable->setRowCount(10);
    for (int row=0; row<10; ++row) {
        const PressureRecord::ManualSlotInfo info = row < m_slots.size() ? m_slots.at(row) : PressureRecord::ManualSlotInfo();
        const QStringList values = QStringList() << QString::number(info.slot,10).rightJustified(2,QLatin1Char('0')) << stateText(info.state) << info.startTime << info.duration << QString::number(info.sampleCount) << QStringLiteral("%1M").arg(QString::number(info.fileMiB,'f',1)) << (info.name.isEmpty()?QStringLiteral("--"):info.name);
        for (int col=0; col<values.size(); ++col) { QTableWidgetItem *item = new QTableWidgetItem(values.at(col)); item->setTextAlignment(Qt::AlignCenter); if (col==1) item->setForeground(QColor(stateStyle(info.state))); m_slotTable->setItem(row,col,item); }
    }
    if (m_slotTable->currentRow()<0 && m_slotTable->rowCount()>0) m_slotTable->selectRow(0);
    updateDetailPanel(); updateButtons();
}

int RecordPage::selectedSlot() const { const int row=m_slotTable->currentRow(); return (row<0 || row>=m_slots.size()) ? 0 : m_slots.at(row).slot; }
PressureRecord::ManualSlotInfo RecordPage::currentInfo() const { const int row=m_slotTable->currentRow(); return (row>=0 && row<m_slots.size()) ? m_slots.at(row) : PressureRecord::ManualSlotInfo(); }
bool RecordPage::currentSlotOccupied() const { const QString state=currentInfo().state; return state==QStringLiteral("OCCUPIED") || state==QStringLiteral("FULL") || state==QStringLiteral("ABNORMAL_END"); }
void RecordPage::handleSelectionChanged() { const PressureRecord::ManualSlotInfo info=currentInfo(); if(!info.name.isEmpty()) m_nameEdit->setText(info.name); else m_nameEdit->clear(); m_remarkEdit->setPlainText(info.remark); updateDetailPanel(); updateButtons(); }

void RecordPage::updateDetailPanel()
{
    const PressureRecord::ManualSlotInfo info=currentInfo();
    if(info.slot<=0){ m_slotTitleLabel->setText(QStringLiteral("\u9009\u4E2D\u5206\u7EC4\uFF1A--")); m_slotStateLabel->setText(QStringLiteral("\u72B6\u6001\uFF1A--")); m_slotTimeLabel->setText(QStringLiteral("\u65F6\u95F4\uFF1A--")); m_slotCountLabel->setText(QStringLiteral("\u6570\u636E\uFF1A--")); m_slotReasonLabel->setText(QStringLiteral("\u505C\u6B62\u539F\u56E0\uFF1A--")); return; }
    m_slotTitleLabel->setText(QStringLiteral("\u9009\u4E2D\u5206\u7EC4\uFF1A%1").arg(info.slot,2,10,QLatin1Char('0')));
    m_slotStateLabel->setText(QStringLiteral("\u72B6\u6001\uFF1A%1").arg(stateText(info.state))); m_slotStateLabel->setStyleSheet(QStringLiteral("border:0; font:bold 12px '文泉驿正黑'; color:%1;").arg(stateStyle(info.state)));
    m_slotTimeLabel->setText(QStringLiteral("\u5F00\u59CB\uFF1A%1    \u65F6\u957F\uFF1A%2").arg(info.startTime, info.duration));
    m_slotCountLabel->setText(QStringLiteral("\u6570\u636E\uFF1A%1\u70B9    \u5927\u5C0F\uFF1A%2 MiB").arg(info.sampleCount).arg(QString::number(info.fileMiB,'f',2)));
    m_slotReasonLabel->setText(QStringLiteral("\u505C\u6B62\u539F\u56E0\uFF1A%1").arg(info.stopReason.isEmpty()?QStringLiteral("--"):info.stopReason));
}

void RecordPage::updateButtons()
{
    const PressureRecord::ManualSlotInfo info=currentInfo(); const bool hasSlot=info.slot>0; const bool recording=info.state==QStringLiteral("RECORDING"); const bool hasData=info.state==QStringLiteral("OCCUPIED") || info.state==QStringLiteral("FULL") || info.state==QStringLiteral("ABNORMAL_END");
    m_startButton->setEnabled(hasSlot && !recording); m_saveMetadataButton->setEnabled(hasSlot); m_stopButton->setEnabled(hasSlot && recording); m_replayButton->setEnabled(hasSlot); m_exportButton->setEnabled(hasData); m_deleteButton->setEnabled(hasData);
}

void RecordPage::handleStartClicked()
{
    const PressureRecord::ManualSlotInfo info=currentInfo(); if(info.slot<=0){ QMessageBox::information(this, QStringLiteral("\u9009\u62E9\u5206\u7EC4"), QStringLiteral("\u8BF7\u5148\u9009\u62E9\u4E00\u4E2A\u624B\u52A8\u8BB0\u5F55\u5206\u7EC4\u3002")); return; }
    bool overwrite=false; if(currentSlotOccupied()){ QMessageBox box(this); box.setWindowTitle(QStringLiteral("\u5206\u7EC4\u5DF2\u6709\u6570\u636E")); box.setText(QStringLiteral("\u7B2C%1\u7EC4\u5DF2\u6709\u8BB0\u5F55\u6570\u636E\u3002\u5F00\u59CB\u65B0\u7684\u8BB0\u5F55\u4F1A\u8986\u76D6\u65E7\u6570\u636E\uFF0C\u4E14\u65E0\u6CD5\u64A4\u9500\u3002").arg(info.slot,2,10,QLatin1Char('0'))); QPushButton *overwriteButton=box.addButton(QStringLiteral("\u8986\u76D6\u5E76\u5F00\u59CB"), QMessageBox::AcceptRole); box.addButton(QStringLiteral("\u91CD\u65B0\u9009\u62E9"), QMessageBox::RejectRole); box.addButton(QStringLiteral("\u53D6\u6D88"), QMessageBox::DestructiveRole); box.exec(); if(box.clickedButton()!=overwriteButton) return; overwrite=true; }
    emit startManualRequested(info.slot, m_nameEdit->text().trimmed(), m_remarkEdit->toPlainText().trimmed(), overwrite);
}
void RecordPage::handleSaveMetadataClicked()
{
    const PressureRecord::ManualSlotInfo info = currentInfo();
    if (info.slot <= 0) {
        QMessageBox::information(this, QStringLiteral("选择分组"),
                                 QStringLiteral("请先选择要修改名称和备注的分组。"));
        return;
    }
    emit updateSlotMetadataRequested(info.slot, m_nameEdit->text().trimmed(),
                                     m_remarkEdit->toPlainText().trimmed());
}

void RecordPage::handleStopClicked(){ emit stopManualRequested(); }
void RecordPage::handleDeleteClicked(){ const PressureRecord::ManualSlotInfo info=currentInfo(); if(info.slot<=0) return; const int ret=QMessageBox::warning(this, QStringLiteral("\u5220\u9664\u5206\u7EC4"), QStringLiteral("\u662F\u5426\u5220\u9664\u7B2C%1\u7EC4\u7684\u5168\u90E8\u6570\u636E\uFF1F\u8BE5\u64CD\u4F5C\u4E0D\u4F1A\u5F71\u54CD\u5176\u4ED6\u5206\u7EC4\uFF0C\u4E14\u65E0\u6CD5\u64A4\u9500\u3002").arg(info.slot,2,10,QLatin1Char('0')), QMessageBox::Yes|QMessageBox::No, QMessageBox::No); if(ret==QMessageBox::Yes) emit deleteSlotRequested(info.slot); }
void RecordPage::handleReplayClicked()
{
    const PressureRecord::ManualSlotInfo info = currentInfo();
    if (info.slot <= 0)
        return;
    // Always open the replay window. Empty slots are displayed with a clear
    // no-data message instead of making the button appear unresponsive.
    emit replayRequested(info.slot);
}
void RecordPage::handleExportClicked()
{
    const PressureRecord::ManualSlotInfo info = currentInfo();
    if (info.slot <= 0)
        return;
    emit exportRequested(info.slot);
}

