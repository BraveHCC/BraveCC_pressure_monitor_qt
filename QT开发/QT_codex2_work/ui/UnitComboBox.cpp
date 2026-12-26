#include "UnitComboBox.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QDesktopWidget>
#include <QFrame>
#include <QGridLayout>
#include <QPushButton>
#include <QStyle>

namespace {
const int kRowsPerColumn = 6;
const int kColumnCount = 3;
const int kCellWidth = 164;
const int kCellHeight = 54;

int popupColumnForIndex(int index)
{
    if (index < kRowsPerColumn)
        return 0;
    if (index < kRowsPerColumn * 2)
        return 1;
    return 2;
}

int popupRowForIndex(int index)
{
    return index % kRowsPerColumn;
}
}

UnitComboBox::UnitComboBox(QWidget *parent)
    : QComboBox(parent)
{
}

void UnitComboBox::showPopup()
{
    if (m_popup) {
        m_popup->raise();
        return;
    }

    QFrame *popup = new QFrame(nullptr, Qt::Popup | Qt::FramelessWindowHint);
    popup->setObjectName(QStringLiteral("unitSelectionPopup"));
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setStyleSheet(QStringLiteral(
        "QFrame#unitSelectionPopup { background:#e2e8f0; border:2px solid #475569; "
        "border-radius:10px; }"));
    m_popup = popup;

    QGridLayout *grid = new QGridLayout(popup);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setHorizontalSpacing(7);
    grid->setVerticalSpacing(7);

    for (int index = 0; index < count(); ++index) {
        const QModelIndex modelIndex = model()->index(index, modelColumn(), rootModelIndex());
        const bool enabled = modelIndex.isValid()
                             && (model()->flags(modelIndex) & Qt::ItemIsEnabled);
        const bool selected = index == currentIndex();
        const int row = popupRowForIndex(index);
        const int column = popupColumnForIndex(index);

        QPushButton *button = new QPushButton(itemText(index), popup);
        button->setObjectName(QStringLiteral("unitOptionButton_%1").arg(index));
        button->setProperty("unitIndex", index);
        button->setProperty("popupRow", row);
        button->setProperty("popupColumn", column);
        button->setFixedSize(kCellWidth, kCellHeight);
        button->setFocusPolicy(Qt::NoFocus);
        button->setEnabled(enabled);
        button->setToolTip(itemData(index, Qt::ToolTipRole).toString());

        if (!enabled) {
            // A fully filled grey tile makes unavailable units unmistakable.
            button->setStyleSheet(QStringLiteral(
                "QPushButton { background:#94a3b8; color:#475569; border:2px solid #64748b; "
                "border-radius:7px; font:500 24px 'Piboto'; }"));
        } else if (selected) {
            button->setStyleSheet(QStringLiteral(
                "QPushButton { background:#2563eb; color:white; border:2px solid #1d4ed8; "
                "border-radius:7px; font:bold 24px 'Piboto'; }"
                "QPushButton:pressed { background:#1d4ed8; }"));
        } else {
            button->setStyleSheet(QStringLiteral(
                "QPushButton { background:#f8fafc; color:#1e3a5f; border:2px solid #94a3b8; "
                "border-radius:7px; font:500 24px 'Piboto'; }"
                "QPushButton:pressed { background:#dbeafe; border-color:#2563eb; }"));
        }

        connect(button, &QPushButton::clicked, this, [this, index]() {
            const QModelIndex modelIndex = model()->index(index, modelColumn(), rootModelIndex());
            if (modelIndex.isValid() && (model()->flags(modelIndex) & Qt::ItemIsEnabled))
                setCurrentIndex(index);
            hidePopup();
        });
        grid->addWidget(button, row, column);
    }

    // Keep all three columns equally wide even though the third column has five entries.
    for (int column = 0; column < kColumnCount; ++column)
        grid->setColumnMinimumWidth(column, kCellWidth);

    popup->adjustSize();
    const QRect screen = QApplication::desktop()->availableGeometry(this);
    const QPoint belowRight = mapToGlobal(QPoint(width(), height()));
    int x = belowRight.x() - popup->width();
    int y = belowRight.y() + 2;
    x = qBound(screen.left(), x, screen.right() - popup->width() + 1);
    if (y + popup->height() > screen.bottom() + 1)
        y = mapToGlobal(QPoint(0, 0)).y() - popup->height() - 2;
    y = qBound(screen.top(), y, screen.bottom() - popup->height() + 1);
    popup->move(x, y);
    popup->show();
    popup->raise();
}

void UnitComboBox::hidePopup()
{
    if (m_popup)
        m_popup->close();
    m_popup.clear();
    QComboBox::hidePopup();
}
