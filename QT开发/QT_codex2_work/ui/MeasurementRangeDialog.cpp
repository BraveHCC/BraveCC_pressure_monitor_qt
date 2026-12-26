#include "MeasurementRangeDialog.h"

#include <QApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <QtGlobal>

namespace {
const double kMinimumSelectableKPa = 0.0;
const double kMaximumSelectableKPa = 600.0;
const double kMinimumSpanKPa = 0.01;
const double kDefaultMinimumKPa = 0.0;
const double kDefaultMaximumKPa = 600.0;

QString numericButtonStyle()
{
    return QStringLiteral(
        "QPushButton { background:#f8fafc; color:#0f172a; border:2px solid #94a3b8; "
        "border-radius:8px; font:500 26px 'Piboto'; }"
        "QPushButton:pressed { background:#bfdbfe; border-color:#2563eb; }");
}
}

MeasurementRangeDialog::MeasurementRangeDialog(double minimumKPa,
                                               double maximumKPa,
                                               QWidget *parent)
    : QDialog(parent),
      m_minimumSpin(new QDoubleSpinBox(this)),
      m_maximumSpin(new QDoubleSpinBox(this)),
      m_activeSpin(nullptr),
      m_activeFieldLabel(new QLabel(this)),
      m_validationLabel(new QLabel(this))
{
    setObjectName(QStringLiteral("measurementRangeDialog"));
    setWindowTitle(QStringLiteral("\u8BBE\u7F6E\u6D4B\u91CF\u91CF\u7A0B"));
    // Qt::Popup lets the Wayland backend use the requested popup position.
    // A normal top-level QDialog may be re-centered by the compositor.
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setModal(true);
    setFixedSize(900, 560);
    setStyleSheet(QStringLiteral("QDialog#measurementRangeDialog { background:#f8fafc; }"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 16, 24, 18);
    root->setSpacing(8);

    QLabel *title = new QLabel(QStringLiteral("\u8BBE\u7F6E\u6D4B\u91CF\u91CF\u7A0B"), this);
    title->setAlignment(Qt::AlignCenter);
    title->setFixedHeight(38);
    title->setStyleSheet(QStringLiteral(
        "font:bold 27px 'WenQuanYi Zen Hei'; color:#0f172a;"));
    root->addWidget(title);

    QLabel *hint = new QLabel(QStringLiteral(
        "\u8F93\u5165\u8303\u56F4\u4E3A 0\uFF5E600 kPa\uFF0C\u4E14\u91CF\u7A0B\u4E0B\u9650\u5FC5\u987B\u5C0F\u4E8E\u91CF\u7A0B\u4E0A\u9650\u3002\u70B9\u51FB\u8F93\u5165\u6846\u540E\u4F7F\u7528\u4E0B\u65B9\u6570\u5B57\u952E\u76D8\u8F93\u5165\u3002"), this);
    hint->setAlignment(Qt::AlignCenter);
    hint->setFixedHeight(32);
    hint->setStyleSheet(QStringLiteral(
        "font:17px 'WenQuanYi Zen Hei'; color:#475569;"));
    root->addWidget(hint);

    const double safeMinimum = qBound(kMinimumSelectableKPa,
                                      minimumKPa,
                                      kMaximumSelectableKPa - kMinimumSpanKPa);
    const double safeMaximum = qBound(safeMinimum + kMinimumSpanKPa,
                                      maximumKPa,
                                      kMaximumSelectableKPa);

    const QString spinStyle = QStringLiteral(
        "QDoubleSpinBox { background:#ffffff; color:#1e3a5f; border:2px solid #60a5fa; "
        "border-radius:9px; padding:0 10px; font:500 25px 'Piboto'; }"
        "QDoubleSpinBox:focus { border:3px solid #2563eb; background:#eff6ff; }");
    const QString fieldLabelStyle = QStringLiteral(
        "font:bold 20px 'WenQuanYi Zen Hei'; color:#334155;");

    QHBoxLayout *fields = new QHBoxLayout;
    fields->setSpacing(18);
    fields->setContentsMargins(4, 0, 4, 0);

    auto addField = [&](const QString &labelText, QDoubleSpinBox *spin, const QString &objectName) {
        QLabel *label = new QLabel(labelText, this);
        label->setStyleSheet(fieldLabelStyle);
        fields->addWidget(label);

        spin->setObjectName(objectName);
        spin->setDecimals(2);
        spin->setRange(kMinimumSelectableKPa, kMaximumSelectableKPa);
        spin->setSingleStep(0.01);
        spin->setKeyboardTracking(false);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setAlignment(Qt::AlignCenter);
        spin->setFixedSize(210, 62);
        spin->setStyleSheet(spinStyle);
        spin->setAttribute(Qt::WA_InputMethodEnabled, false);
        fields->addWidget(spin);

        QLabel *unit = new QLabel(QStringLiteral("kPa"), this);
        unit->setStyleSheet(QStringLiteral("font:500 22px 'Piboto'; color:#334155;"));
        fields->addWidget(unit);

        if (QLineEdit *editor = editorFor(spin)) {
            editor->setAttribute(Qt::WA_InputMethodEnabled, false);
            editor->installEventFilter(this);
        }
        spin->installEventFilter(this);
    };

    addField(QStringLiteral("\u91CF\u7A0B\u4E0B\u9650"), m_minimumSpin,
             QStringLiteral("measurementRangeMinimumSpin"));
    fields->addSpacing(14);
    addField(QStringLiteral("\u91CF\u7A0B\u4E0A\u9650"), m_maximumSpin,
             QStringLiteral("measurementRangeMaximumSpin"));
    fields->addStretch(1);
    root->addLayout(fields);

    m_minimumSpin->setValue(safeMinimum);
    m_maximumSpin->setValue(safeMaximum);

    m_activeFieldLabel->setObjectName(QStringLiteral("numericKeyboardActiveFieldLabel"));
    m_activeFieldLabel->setAlignment(Qt::AlignCenter);
    m_activeFieldLabel->setFixedHeight(26);
    m_activeFieldLabel->setStyleSheet(QStringLiteral(
        "font:bold 17px 'WenQuanYi Zen Hei'; color:#1d4ed8;"));
    root->addWidget(m_activeFieldLabel);

    QGridLayout *keyboard = new QGridLayout;
    keyboard->setObjectName(QStringLiteral("measurementRangeNumericKeyboard"));
    keyboard->setHorizontalSpacing(10);
    keyboard->setVerticalSpacing(7);
    keyboard->setContentsMargins(55, 0, 55, 0);

    auto addNumericButton = [&](const QString &text, int row, int column, int key) {
        QPushButton *button = new QPushButton(text, this);
        button->setObjectName(QStringLiteral("rangeNumericKey_%1").arg(text));
        button->setFixedHeight(46);
        button->setFocusPolicy(Qt::NoFocus);
        button->setStyleSheet(numericButtonStyle());
        keyboard->addWidget(button, row, column);
        connect(button, &QPushButton::clicked, this, [this, text, key]() {
            sendTextKey(text, key);
        });
    };

    addNumericButton(QStringLiteral("7"), 0, 0, Qt::Key_7);
    addNumericButton(QStringLiteral("8"), 0, 1, Qt::Key_8);
    addNumericButton(QStringLiteral("9"), 0, 2, Qt::Key_9);
    addNumericButton(QStringLiteral("4"), 1, 0, Qt::Key_4);
    addNumericButton(QStringLiteral("5"), 1, 1, Qt::Key_5);
    addNumericButton(QStringLiteral("6"), 1, 2, Qt::Key_6);
    addNumericButton(QStringLiteral("1"), 2, 0, Qt::Key_1);
    addNumericButton(QStringLiteral("2"), 2, 1, Qt::Key_2);
    addNumericButton(QStringLiteral("3"), 2, 2, Qt::Key_3);
    addNumericButton(QStringLiteral("."), 2, 3, Qt::Key_Period);

    QPushButton *zeroKey = new QPushButton(QStringLiteral("0"), this);
    zeroKey->setObjectName(QStringLiteral("rangeNumericKey_0"));
    zeroKey->setFixedHeight(46);
    zeroKey->setFocusPolicy(Qt::NoFocus);
    zeroKey->setStyleSheet(numericButtonStyle());
    keyboard->addWidget(zeroKey, 3, 0, 1, 4);
    connect(zeroKey, &QPushButton::clicked, this, [this]() {
        sendTextKey(QStringLiteral("0"), Qt::Key_0);
    });

    QPushButton *backspaceButton = new QPushButton(QStringLiteral("\u9000\u683C"), this);
    backspaceButton->setObjectName(QStringLiteral("rangeNumericBackspaceButton"));
    backspaceButton->setFixedHeight(46);
    backspaceButton->setFocusPolicy(Qt::NoFocus);
    backspaceButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#e0f2fe; color:#075985; border:2px solid #7dd3fc; "
        "border-radius:8px; font:bold 20px 'WenQuanYi Zen Hei'; }"
        "QPushButton:pressed { background:#bae6fd; }"));
    keyboard->addWidget(backspaceButton, 0, 3);
    connect(backspaceButton, &QPushButton::clicked,
            this, &MeasurementRangeDialog::sendBackspace);

    QPushButton *clearButton = new QPushButton(QStringLiteral("\u6E05\u7A7A"), this);
    clearButton->setObjectName(QStringLiteral("rangeNumericClearButton"));
    clearButton->setFixedHeight(46);
    clearButton->setFocusPolicy(Qt::NoFocus);
    clearButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#fee2e2; color:#991b1b; border:2px solid #fca5a5; "
        "border-radius:8px; font:bold 20px 'WenQuanYi Zen Hei'; }"
        "QPushButton:pressed { background:#fecaca; }"));
    keyboard->addWidget(clearButton, 1, 3);
    connect(clearButton, &QPushButton::clicked,
            this, &MeasurementRangeDialog::clearActiveInput);

    root->addLayout(keyboard, 1);

    m_validationLabel->setObjectName(QStringLiteral("measurementRangeValidationLabel"));
    m_validationLabel->setAlignment(Qt::AlignCenter);
    m_validationLabel->setFixedHeight(24);
    m_validationLabel->setStyleSheet(QStringLiteral(
        "font:bold 16px 'WenQuanYi Zen Hei'; color:#b91c1c;"));
    root->addWidget(m_validationLabel);

    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->setSpacing(18);
    QPushButton *defaultButton = new QPushButton(
        QStringLiteral("\u6062\u590D\u9ED8\u8BA4 0\uFF5E600 kPa"), this);
    defaultButton->setObjectName(QStringLiteral("defaultMeasurementRangeButton"));
    QPushButton *cancelButton = new QPushButton(QStringLiteral("\u53D6\u6D88"), this);
    QPushButton *confirmButton = new QPushButton(QStringLiteral("\u786E\u8BA4"), this);
    confirmButton->setObjectName(QStringLiteral("confirmMeasurementRangeButton"));
    defaultButton->setFixedSize(250, 52);
    cancelButton->setFixedSize(160, 52);
    confirmButton->setFixedSize(180, 52);
    defaultButton->setFocusPolicy(Qt::NoFocus);
    cancelButton->setFocusPolicy(Qt::NoFocus);
    confirmButton->setFocusPolicy(Qt::NoFocus);
    defaultButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#e0f2fe; color:#075985; border:1px solid #7dd3fc; "
        "border-radius:8px; font:bold 18px 'WenQuanYi Zen Hei'; }"
        "QPushButton:pressed { background:#bae6fd; }"));
    cancelButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#e2e8f0; color:#334155; border:0; border-radius:9px; "
        "font:bold 20px 'WenQuanYi Zen Hei'; } QPushButton:pressed { background:#cbd5e1; }"));
    confirmButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#2563eb; color:white; border:0; border-radius:9px; "
        "font:bold 20px 'WenQuanYi Zen Hei'; } QPushButton:pressed { background:#1d4ed8; }"));
    buttons->addWidget(defaultButton);
    buttons->addStretch(1);
    buttons->addWidget(cancelButton);
    buttons->addWidget(confirmButton);
    root->addLayout(buttons);

    connect(defaultButton, &QPushButton::clicked, this, [this]() {
        m_minimumSpin->setValue(kDefaultMinimumKPa);
        m_maximumSpin->setValue(kDefaultMaximumKPa);
        m_validationLabel->clear();
        activateSpin(m_minimumSpin, true);
    });
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(confirmButton, &QPushButton::clicked,
            this, &MeasurementRangeDialog::validateAndAccept);

    QTimer::singleShot(0, this, [this]() { activateSpin(m_minimumSpin, true); });

    // Set the geometry before exec()/show() so Wayland receives the desired
    // popup anchor on the first map request.
    positionAtScreenTop();
}

void MeasurementRangeDialog::positionAtScreenTop()
{
    QScreen *screen = nullptr;
    QWidget *anchor = parentWidget() ? parentWidget()->window() : nullptr;
    if (anchor && anchor->windowHandle())
        screen = anchor->windowHandle()->screen();
    if (!screen)
        screen = QGuiApplication::primaryScreen();

    const QRect screenRect = screen ? screen->geometry() : QRect(0, 0, 1024, 600);
    const int x = screenRect.left() + qMax(0, (screenRect.width() - width()) / 2);
    setGeometry(x, screenRect.top(), width(), height());
}

void MeasurementRangeDialog::showEvent(QShowEvent *event)
{
    positionAtScreenTop();
    QDialog::showEvent(event);
    QTimer::singleShot(0, this, [this]() { positionAtScreenTop(); });
}

QLineEdit *MeasurementRangeDialog::editorFor(QDoubleSpinBox *spin) const
{
    return spin ? spin->findChild<QLineEdit *>() : nullptr;
}

void MeasurementRangeDialog::activateSpin(QDoubleSpinBox *spin, bool selectAll)
{
    if (!spin)
        return;
    m_activeSpin = spin;
    const bool minimumActive = spin == m_minimumSpin;
    m_activeFieldLabel->setText(minimumActive
        ? QStringLiteral("\u5F53\u524D\u8F93\u5165\uFF1A\u91CF\u7A0B\u4E0B\u9650")
        : QStringLiteral("\u5F53\u524D\u8F93\u5165\uFF1A\u91CF\u7A0B\u4E0A\u9650"));
    spin->setFocus(Qt::MouseFocusReason);
    if (QLineEdit *editor = editorFor(spin)) {
        if (selectAll)
            editor->selectAll();
    }
    m_validationLabel->clear();
}

bool MeasurementRangeDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::FocusIn || event->type() == QEvent::MouseButtonPress) {
        if (watched == m_minimumSpin || watched == editorFor(m_minimumSpin))
            activateSpin(m_minimumSpin, event->type() == QEvent::FocusIn);
        else if (watched == m_maximumSpin || watched == editorFor(m_maximumSpin))
            activateSpin(m_maximumSpin, event->type() == QEvent::FocusIn);
    }
    return QDialog::eventFilter(watched, event);
}

void MeasurementRangeDialog::sendTextKey(const QString &text, int key)
{
    if (!m_activeSpin)
        activateSpin(m_minimumSpin, true);
    QLineEdit *editor = editorFor(m_activeSpin);
    if (!editor)
        return;
    if (text == QStringLiteral(".") && editor->text().contains(QLatin1Char('.'))
        && !editor->hasSelectedText())
        return;

    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, text);
    QApplication::sendEvent(editor, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, text);
    QApplication::sendEvent(editor, &release);
    m_validationLabel->clear();
}

void MeasurementRangeDialog::sendBackspace()
{
    if (!m_activeSpin)
        activateSpin(m_minimumSpin, true);
    if (QLineEdit *editor = editorFor(m_activeSpin)) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier);
        QApplication::sendEvent(editor, &press);
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Backspace, Qt::NoModifier);
        QApplication::sendEvent(editor, &release);
    }
}

void MeasurementRangeDialog::clearActiveInput()
{
    if (!m_activeSpin)
        activateSpin(m_minimumSpin, true);
    if (QLineEdit *editor = editorFor(m_activeSpin)) {
        editor->selectAll();
        editor->del();
    }
    m_validationLabel->clear();
}

void MeasurementRangeDialog::validateAndAccept()
{
    QLineEdit *minimumEditor = editorFor(m_minimumSpin);
    QLineEdit *maximumEditor = editorFor(m_maximumSpin);
    if (!minimumEditor || !maximumEditor
        || minimumEditor->text().trimmed().isEmpty()
        || maximumEditor->text().trimmed().isEmpty()) {
        m_validationLabel->setText(QStringLiteral("\u8BF7\u5B8C\u6574\u8F93\u5165\u91CF\u7A0B\u4E0A\u4E0B\u9650\u3002"));
        return;
    }

    m_minimumSpin->interpretText();
    m_maximumSpin->interpretText();
    const double minimum = m_minimumSpin->value();
    const double maximum = m_maximumSpin->value();
    if (minimum < kMinimumSelectableKPa || maximum > kMaximumSelectableKPa
        || maximum - minimum < kMinimumSpanKPa - 1e-9) {
        m_validationLabel->setText(QStringLiteral(
            "\u91CF\u7A0B\u5FC5\u987B\u6EE1\u8DB3 0 \u2264 \u4E0B\u9650 < \u4E0A\u9650 \u2264 600 kPa\u3002"));
        return;
    }
    accept();
}

double MeasurementRangeDialog::minimumKPa() const
{
    return m_minimumSpin->value();
}

double MeasurementRangeDialog::maximumKPa() const
{
    return m_maximumSpin->value();
}
