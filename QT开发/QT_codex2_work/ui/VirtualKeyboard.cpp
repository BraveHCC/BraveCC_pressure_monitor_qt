#include "VirtualKeyboard.h"

#include <QApplication>
#include <QGuiApplication>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRect>
#include <QScreen>
#include <QShowEvent>
#include <QSizePolicy>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

VirtualKeyboard::VirtualKeyboard(QWidget *parent)
    : QDialog(parent),
      m_titleLabel(nullptr),
      m_previewLabel(nullptr),
      m_compositionLabel(nullptr),
      m_shiftButton(nullptr),
      m_languageButton(nullptr),
      m_shift(false),
      m_chineseMode(true)
{
    setObjectName(QStringLiteral("recordVirtualKeyboard"));
    // Use a popup surface so Wayland honors the requested bottom-docked
    // position instead of centering a normal top-level dialog.
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setModal(true);
    setFixedSize(1000, 390);
    setStyleSheet(QStringLiteral(
        "QDialog { background:#eaf1f8; border:2px solid #64748b; border-radius:10px; }"
        "QLabel { color:#0f172a; font:bold 16px '文泉驿正黑'; }"
        "QPushButton { min-height:46px; background:#ffffff; color:#0f172a; border:1px solid #94a3b8; border-radius:6px; font:bold 18px '文泉驿正黑'; }"
        "QPushButton:pressed { background:#bfdbfe; border-color:#2563eb; }"
        "QPushButton:disabled { background:#e2e8f0; color:#94a3b8; }"));

    initializePinyinDictionary();

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 7, 10, 9);
    root->setSpacing(5);

    QHBoxLayout *titleRow = new QHBoxLayout;
    m_titleLabel = new QLabel(QStringLiteral("\u5C4F\u5E55\u952E\u76D8"), this);
    m_titleLabel->setStyleSheet(QStringLiteral(
        "color:#0f172a; font:bold 18px 'WenQuanYi Zen Hei';"));
    m_previewLabel = new QLabel(this);
    m_previewLabel->setObjectName(QStringLiteral("keyboardInputPreviewLabel"));
    m_previewLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_previewLabel->setMinimumHeight(40);
    m_previewLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_previewLabel->setStyleSheet(QStringLiteral(
        "background:#ffffff; color:#1e3a5f; border:2px solid #60a5fa; "
        "border-radius:6px; padding:0 10px; font:bold 18px 'WenQuanYi Zen Hei';"));
    m_languageButton = createKey(QStringLiteral("\u4E2D\u6587"), 90);
    m_languageButton->setStyleSheet(QStringLiteral(
        "QPushButton { min-height:40px; background:#dbeafe; color:#1d4ed8; border:1px solid #93c5fd; border-radius:6px; font:bold 16px '文泉驿正黑'; }"
        "QPushButton:pressed { background:#bfdbfe; }"));
    QPushButton *finishButton = createKey(QStringLiteral("\u5B8C\u6210"), 104);
    finishButton->setStyleSheet(QStringLiteral(
        "QPushButton { min-height:40px; background:#2563eb; color:white; border:0; border-radius:6px; font:bold 16px '文泉驿正黑'; }"
        "QPushButton:pressed { background:#1d4ed8; }"));
    connect(m_languageButton, &QPushButton::clicked, this, [this]() { toggleLanguage(); });
    connect(finishButton, &QPushButton::clicked, this, [this]() { finishInput(); });
    titleRow->addWidget(m_titleLabel);
    titleRow->addWidget(m_previewLabel, 1);
    titleRow->addWidget(m_languageButton);
    titleRow->addWidget(finishButton);
    root->addLayout(titleRow);

    QHBoxLayout *candidateRow = new QHBoxLayout;
    candidateRow->setSpacing(5);
    m_compositionLabel = new QLabel(QStringLiteral("\u62FC\u97F3\uFF1A"), this);
    m_compositionLabel->setMinimumWidth(150);
    m_compositionLabel->setStyleSheet(QStringLiteral(
        "background:#ffffff; border:1px solid #93c5fd; border-radius:5px; padding:5px 8px; color:#1d4ed8; font:bold 17px '文泉驿正黑';"));
    candidateRow->addWidget(m_compositionLabel);
    for (int index = 0; index < 8; ++index) {
        QPushButton *candidateButton = createKey(QString(), 91);
        candidateButton->setStyleSheet(QStringLiteral(
            "QPushButton { min-height:40px; background:#fffdf5; color:#111827; border:1px solid #fbbf24; border-radius:5px; font:bold 18px '文泉驿正黑'; }"
            "QPushButton:pressed { background:#fef3c7; }"));
        connect(candidateButton, &QPushButton::clicked, this, [this, index]() { selectCandidate(index); });
        m_candidateButtons.append(candidateButton);
        candidateRow->addWidget(candidateButton, 1);
    }
    root->addLayout(candidateRow);

    QHBoxLayout *numberRow = new QHBoxLayout;
    numberRow->setSpacing(4);
    const QStringList numbers = QStringList() << QStringLiteral("1") << QStringLiteral("2")
        << QStringLiteral("3") << QStringLiteral("4") << QStringLiteral("5")
        << QStringLiteral("6") << QStringLiteral("7") << QStringLiteral("8")
        << QStringLiteral("9") << QStringLiteral("0") << QStringLiteral(".")
        << QStringLiteral("-") << QStringLiteral("_");
    for (const QString &key : numbers) {
        QPushButton *button = createKey(key, 49);
        connect(button, &QPushButton::clicked, this, [this, key]() { insertText(key); });
        numberRow->addWidget(button);
    }
    QPushButton *backspaceButton = createKey(QStringLiteral("\u9000\u683C"), 86);
    connect(backspaceButton, &QPushButton::clicked, this, [this]() { backspace(); });
    numberRow->addWidget(backspaceButton);
    root->addLayout(numberRow);

    const QStringList rows = QStringList()
        << QStringLiteral("QWERTYUIOP")
        << QStringLiteral("ASDFGHJKL")
        << QStringLiteral("ZXCVBNM");
    for (const QString &letters : rows) {
        QHBoxLayout *row = new QHBoxLayout;
        row->setSpacing(5);
        row->addStretch();
        for (const QChar &letter : letters) {
            const QString upper(letter);
            QPushButton *button = createKey(upper.toLower(), 58);
            button->setProperty("upperLetter", upper);
            m_letterButtons.append(button);
            connect(button, &QPushButton::clicked, this, [this, button]() {
                handleLetter(button->property("upperLetter").toString());
            });
            row->addWidget(button);
        }
        row->addStretch();
        root->addLayout(row);
    }

    QHBoxLayout *controlRow = new QHBoxLayout;
    controlRow->setSpacing(6);
    m_shiftButton = createKey(QStringLiteral("Shift"), 90);
    QPushButton *spaceButton = createKey(QStringLiteral("\u7A7A\u683C/\u4E0A\u5C4F"), 280);
    QPushButton *leftButton = createKey(QStringLiteral("\u2190"), 68);
    QPushButton *rightButton = createKey(QStringLiteral("\u2192"), 68);
    QPushButton *clearButton = createKey(QStringLiteral("\u6E05\u7A7A"), 90);
    connect(m_shiftButton, &QPushButton::clicked, this, [this]() { toggleShift(); });
    connect(spaceButton, &QPushButton::clicked, this, [this]() {
        if (m_chineseMode && !m_pinyinBuffer.isEmpty())
            selectCandidate(0);
        else
            insertText(QStringLiteral(" "));
    });
    connect(leftButton, &QPushButton::clicked, this, [this]() { moveCursor(false); });
    connect(rightButton, &QPushButton::clicked, this, [this]() { moveCursor(true); });
    connect(clearButton, &QPushButton::clicked, this, [this]() { clearTarget(); });
    controlRow->addStretch();
    controlRow->addWidget(m_shiftButton);
    controlRow->addWidget(spaceButton);
    controlRow->addWidget(leftButton);
    controlRow->addWidget(rightButton);
    controlRow->addWidget(clearButton);
    controlRow->addStretch();
    root->addLayout(controlRow);

    updateLetterKeys();
    updatePinyinCandidates();
}

QPushButton *VirtualKeyboard::createKey(const QString &text, int minimumWidth)
{
    QPushButton *button = new QPushButton(text, this);
    button->setMinimumWidth(minimumWidth);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

void VirtualKeyboard::openFor(QWidget *target, const QString &fieldTitle)
{
    if (!target)
        return;

    m_target = target;
    m_titleLabel->setText(QStringLiteral("\u8F93\u5165\uFF1A") + fieldTitle);
    updateInputPreview();
    m_shift = false;
    m_chineseMode = true;
    m_pinyinBuffer.clear();
    updateLetterKeys();
    updatePinyinCandidates();

    positionAtScreenBottom();

    exec();
    m_pinyinBuffer.clear();
    m_target.clear();
}

QString VirtualKeyboard::currentTargetText() const
{
    if (!m_target)
        return QString();
    if (QLineEdit *edit = qobject_cast<QLineEdit *>(m_target.data()))
        return edit->text();
    if (QTextEdit *edit = qobject_cast<QTextEdit *>(m_target.data()))
        return edit->toPlainText();
    return QString();
}

void VirtualKeyboard::updateInputPreview()
{
    if (!m_previewLabel)
        return;

    QString text = currentTargetText();
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    text.replace(QLatin1Char('\r'), QLatin1Char(' '));
    const QString fullText = text.isEmpty()
        ? QStringLiteral("\uFF08\u5C1A\u672A\u8F93\u5165\uFF09") : text;
    const int previewWidth = qMax(240, m_previewLabel->width() - 22);
    const QString visibleText = QFontMetrics(m_previewLabel->font()).elidedText(
        fullText, Qt::ElideLeft, previewWidth);
    m_previewLabel->setText(visibleText);
    m_previewLabel->setToolTip(fullText);
    m_previewLabel->setProperty("fullInputText", fullText);
}

void VirtualKeyboard::positionAtScreenBottom()
{
    QScreen *screen = nullptr;
    QWidget *anchor = parentWidget() ? parentWidget()->window() : nullptr;
    if (anchor && anchor->windowHandle())
        screen = anchor->windowHandle()->screen();
    if (!screen)
        screen = QGuiApplication::primaryScreen();

    const QRect screenRect = screen ? screen->geometry() : QRect(0, 0, 1024, 600);
    const int x = screenRect.left() + qMax(0, (screenRect.width() - width()) / 2);
    const int y = qMax(screenRect.top(), screenRect.bottom() - height() + 1);
    setGeometry(x, y, width(), height());
}

void VirtualKeyboard::showEvent(QShowEvent *event)
{
    positionAtScreenBottom();
    QDialog::showEvent(event);
    QTimer::singleShot(0, this, [this]() {
        positionAtScreenBottom();
        updateInputPreview();
    });
}

void VirtualKeyboard::handleLetter(const QString &letter)
{
    if (m_chineseMode) {
        m_pinyinBuffer.append(letter.toLower());
        updatePinyinCandidates();
        return;
    }
    insertText(m_shift ? letter.toUpper() : letter.toLower());
}

void VirtualKeyboard::insertText(const QString &text)
{
    if (!m_target)
        return;
    if (QLineEdit *edit = qobject_cast<QLineEdit *>(m_target.data())) {
        edit->insert(text);
    } else if (QTextEdit *edit = qobject_cast<QTextEdit *>(m_target.data())) {
        edit->insertPlainText(text);
    }
    updateInputPreview();
}

void VirtualKeyboard::backspace()
{
    if (!m_pinyinBuffer.isEmpty()) {
        m_pinyinBuffer.chop(1);
        updatePinyinCandidates();
        return;
    }
    if (!m_target)
        return;
    if (QLineEdit *edit = qobject_cast<QLineEdit *>(m_target.data())) {
        edit->backspace();
    } else if (QTextEdit *edit = qobject_cast<QTextEdit *>(m_target.data())) {
        QTextCursor cursor = edit->textCursor();
        if (!cursor.hasSelection())
            cursor.deletePreviousChar();
        else
            cursor.removeSelectedText();
        edit->setTextCursor(cursor);
    }
    updateInputPreview();
}

void VirtualKeyboard::clearTarget()
{
    m_pinyinBuffer.clear();
    updatePinyinCandidates();
    if (!m_target)
        return;
    if (QLineEdit *edit = qobject_cast<QLineEdit *>(m_target.data()))
        edit->clear();
    else if (QTextEdit *edit = qobject_cast<QTextEdit *>(m_target.data()))
        edit->clear();
    updateInputPreview();
}

void VirtualKeyboard::moveCursor(bool right)
{
    if (!m_target)
        return;
    if (QLineEdit *edit = qobject_cast<QLineEdit *>(m_target.data())) {
        const int delta = right ? 1 : -1;
        edit->setCursorPosition(qBound(0, edit->cursorPosition() + delta, edit->text().size()));
    } else if (QTextEdit *edit = qobject_cast<QTextEdit *>(m_target.data())) {
        QTextCursor cursor = edit->textCursor();
        cursor.movePosition(right ? QTextCursor::Right : QTextCursor::Left);
        edit->setTextCursor(cursor);
    }
}

void VirtualKeyboard::toggleShift()
{
    if (m_chineseMode)
        return;
    m_shift = !m_shift;
    updateLetterKeys();
}

void VirtualKeyboard::toggleLanguage()
{
    if (m_chineseMode && !m_pinyinBuffer.isEmpty()) {
        const QStringList candidates = candidatesForPinyin(m_pinyinBuffer);
        insertText(candidates.isEmpty() ? m_pinyinBuffer : candidates.first());
        m_pinyinBuffer.clear();
    }
    m_chineseMode = !m_chineseMode;
    m_shift = false;
    updateLetterKeys();
    updatePinyinCandidates();
}

void VirtualKeyboard::finishInput()
{
    if (!m_pinyinBuffer.isEmpty()) {
        const QStringList candidates = candidatesForPinyin(m_pinyinBuffer);
        insertText(candidates.isEmpty() ? m_pinyinBuffer : candidates.first());
        m_pinyinBuffer.clear();
    }
    accept();
}

void VirtualKeyboard::selectCandidate(int index)
{
    if (m_pinyinBuffer.isEmpty())
        return;
    const QStringList candidates = candidatesForPinyin(m_pinyinBuffer);
    if (index >= 0 && index < candidates.size())
        insertText(candidates.at(index));
    else if (index == 0)
        insertText(m_pinyinBuffer);
    m_pinyinBuffer.clear();
    updatePinyinCandidates();
}

void VirtualKeyboard::updateLetterKeys()
{
    if (m_languageButton)
        m_languageButton->setText(m_chineseMode ? QStringLiteral("\u4E2D\u6587") : QStringLiteral("\u82F1\u6587"));
    if (m_shiftButton)
        m_shiftButton->setEnabled(!m_chineseMode);
    for (QPushButton *button : m_letterButtons) {
        const QString upper = button->property("upperLetter").toString();
        button->setText((!m_chineseMode && m_shift) ? upper : upper.toLower());
    }
}

void VirtualKeyboard::updatePinyinCandidates()
{
    if (!m_compositionLabel)
        return;

    if (!m_chineseMode) {
        m_compositionLabel->setText(QStringLiteral("\u82F1\u6587\u8F93\u5165"));
    } else if (m_pinyinBuffer.isEmpty()) {
        m_compositionLabel->setText(QStringLiteral("\u62FC\u97F3\uFF1A"));
    } else {
        m_compositionLabel->setText(QStringLiteral("\u62FC\u97F3\uFF1A") + m_pinyinBuffer);
    }

    const QStringList candidates = m_chineseMode ? candidatesForPinyin(m_pinyinBuffer) : QStringList();
    for (int index = 0; index < m_candidateButtons.size(); ++index) {
        QPushButton *button = m_candidateButtons.at(index);
        if (index < candidates.size()) {
            button->setText(QString::number(index + 1) + QStringLiteral(" ") + candidates.at(index));
            button->setEnabled(true);
            button->show();
        } else {
            button->setText(QString());
            button->setEnabled(false);
            button->show();
        }
    }
}

QStringList VirtualKeyboard::candidatesForPinyin(const QString &pinyin) const
{
    return m_pinyinDictionary.value(pinyin.trimmed().toLower());
}

void VirtualKeyboard::initializePinyinDictionary()
{
    const auto addChars = [this](const char *pinyin, const QString &characters) {
        QStringList candidates;
        for (const QChar &character : characters)
            candidates.append(QString(character));
        m_pinyinDictionary.insert(QString::fromLatin1(pinyin), candidates);
    };
    const auto addWords = [this](const char *pinyin, const QStringList &words) {
        m_pinyinDictionary.insert(QString::fromLatin1(pinyin), words);
    };

    addChars("a", QStringLiteral("啊阿呵腌")); addChars("ai", QStringLiteral("爱矮挨碍哀艾"));
    addChars("an", QStringLiteral("安按案岸暗俺")); addChars("ang", QStringLiteral("昂肮")); addChars("ao", QStringLiteral("奥熬傲澳凹"));
    addChars("ba", QStringLiteral("把八吧巴拔坝爸")); addChars("bai", QStringLiteral("白百摆败拜")); addChars("ban", QStringLiteral("班半板办版搬伴"));
    addChars("bang", QStringLiteral("帮棒邦磅绑")); addChars("bao", QStringLiteral("保报包宝爆饱薄")); addChars("bei", QStringLiteral("被北备背杯倍贝"));
    addChars("ben", QStringLiteral("本奔笨")); addChars("beng", QStringLiteral("崩泵蹦")); addChars("bi", QStringLiteral("比必笔闭避壁币毕"));
    addChars("bian", QStringLiteral("变边便编遍扁")); addChars("biao", QStringLiteral("表标彪")); addChars("bie", QStringLiteral("别憋"));
    addChars("bin", QStringLiteral("宾滨彬")); addChars("bing", QStringLiteral("并病冰兵饼")); addChars("bo", QStringLiteral("波播博薄玻"));
    addChars("bu", QStringLiteral("不部步布补捕")); addChars("ca", QStringLiteral("擦")); addChars("cai", QStringLiteral("才采材菜财彩"));
    addChars("can", QStringLiteral("参残餐蚕")); addChars("cang", QStringLiteral("藏仓舱")); addChars("cao", QStringLiteral("草操槽"));
    addChars("ce", QStringLiteral("测侧策册")); addChars("ceng", QStringLiteral("层曾")); addChars("cha", QStringLiteral("查差插茶叉"));
    addChars("chai", QStringLiteral("拆柴差")); addChars("chan", QStringLiteral("产缠颤铲")); addChars("chang", QStringLiteral("长常场厂唱畅"));
    addChars("chao", QStringLiteral("超朝潮炒")); addChars("che", QStringLiteral("车撤彻")); addChars("chen", QStringLiteral("陈沉尘晨称"));
    addChars("cheng", QStringLiteral("成程称城承乘")); addChars("chi", QStringLiteral("吃持尺迟齿池")); addChars("chong", QStringLiteral("重充冲虫崇"));
    addChars("chou", QStringLiteral("抽愁丑筹")); addChars("chu", QStringLiteral("出处初除储触")); addChars("chuan", QStringLiteral("传穿船串"));
    addChars("chuang", QStringLiteral("创床窗")); addChars("chui", QStringLiteral("吹垂锤")); addChars("chun", QStringLiteral("春纯唇"));
    addChars("ci", QStringLiteral("此次词刺磁")); addChars("cong", QStringLiteral("从丛聪")); addChars("cu", QStringLiteral("粗促醋"));
    addChars("cuo", QStringLiteral("错措搓")); addChars("da", QStringLiteral("大达打答搭")); addChars("dai", QStringLiteral("带代待戴袋"));
    addChars("dan", QStringLiteral("但单担弹淡胆")); addChars("dang", QStringLiteral("当档党挡")); addChars("dao", QStringLiteral("到道导倒刀"));
    addChars("de", QStringLiteral("的得德")); addChars("deng", QStringLiteral("等灯登邓")); addChars("di", QStringLiteral("地点低第底递"));
    addChars("dian", QStringLiteral("点电店典垫")); addChars("diao", QStringLiteral("调掉吊雕")); addChars("die", QStringLiteral("跌叠蝶"));
    addChars("ding", QStringLiteral("定顶订钉丁")); addChars("dong", QStringLiteral("动东懂冬洞")); addChars("du", QStringLiteral("度读独堵毒"));
    addChars("duan", QStringLiteral("端段短断")); addChars("dui", QStringLiteral("对队堆兑")); addChars("duo", QStringLiteral("多夺朵躲"));
    addChars("fa", QStringLiteral("发法罚乏")); addChars("fan", QStringLiteral("反范返翻凡饭")); addChars("fang", QStringLiteral("方放防房访"));
    addChars("fei", QStringLiteral("非费飞废肥")); addChars("fen", QStringLiteral("分份粉奋")); addChars("feng", QStringLiteral("风封峰丰缝"));
    addChars("fu", QStringLiteral("复负附服福副符幅")); addChars("gai", QStringLiteral("改该盖概")); addChars("gan", QStringLiteral("干感敢赶杆"));
    addChars("gang", QStringLiteral("刚钢港岗缸")); addChars("gao", QStringLiteral("高告稿搞")); addChars("ge", QStringLiteral("个各格隔歌割"));
    addChars("gen", QStringLiteral("根跟")); addChars("geng", QStringLiteral("更耕")); addChars("gong", QStringLiteral("工公功供共"));
    addChars("gou", QStringLiteral("够构沟购钩")); addChars("gu", QStringLiteral("故固古股鼓")); addChars("guan", QStringLiteral("关管观罐贯"));
    addChars("guang", QStringLiteral("光广逛")); addChars("gui", QStringLiteral("规归贵轨柜")); addChars("guo", QStringLiteral("国过果锅"));
    addChars("hai", QStringLiteral("还海害孩")); addChars("han", QStringLiteral("含汉寒汗焊")); addChars("hang", QStringLiteral("行航杭"));
    addChars("hao", QStringLiteral("好号毫浩")); addChars("he", QStringLiteral("和合核河盒")); addChars("hen", QStringLiteral("很狠痕"));
    addChars("heng", QStringLiteral("横恒衡")); addChars("hong", QStringLiteral("红宏洪")); addChars("hou", QStringLiteral("后候厚"));
    addChars("hu", QStringLiteral("护户湖互忽")); addChars("hua", QStringLiteral("化花划华画")); addChars("huan", QStringLiteral("换环缓患"));
    addChars("huang", QStringLiteral("黄晃慌")); addChars("hui", QStringLiteral("会回灰汇挥")); addChars("ji", QStringLiteral("机记计级极基及集"));
    addChars("jia", QStringLiteral("加家架甲价夹")); addChars("jian", QStringLiteral("件间建检减键见")); addChars("jiang", QStringLiteral("将降讲江奖"));
    addChars("jiao", QStringLiteral("较角交校教焦")); addChars("jie", QStringLiteral("接节界结解介")); addChars("jin", QStringLiteral("进近今紧金"));
    addChars("jing", QStringLiteral("经精警静境径")); addChars("jiu", QStringLiteral("就九旧久")); addChars("ju", QStringLiteral("据具局距举"));
    addChars("kai", QStringLiteral("开凯")); addChars("kan", QStringLiteral("看刊砍")); addChars("kang", QStringLiteral("抗康"));
    addChars("kao", QStringLiteral("考靠")); addChars("ke", QStringLiteral("可科刻客克")); addChars("kong", QStringLiteral("空控孔"));
    addChars("kou", QStringLiteral("口扣")); addChars("ku", QStringLiteral("库苦酷")); addChars("kuai", QStringLiteral("快块"));
    addChars("kuang", QStringLiteral("况矿框")); addChars("la", QStringLiteral("拉啦辣")); addChars("lai", QStringLiteral("来赖"));
    addChars("lan", QStringLiteral("蓝栏览烂")); addChars("lang", QStringLiteral("浪郎")); addChars("lao", QStringLiteral("老牢劳"));
    addChars("le", QStringLiteral("了乐")); addChars("lei", QStringLiteral("类累雷泪")); addChars("leng", QStringLiteral("冷"));
    addChars("li", QStringLiteral("力里理立利例离")); addChars("lian", QStringLiteral("连联练脸")); addChars("liang", QStringLiteral("量两良亮"));
    addChars("liao", QStringLiteral("料了聊")); addChars("lie", QStringLiteral("列裂")); addChars("lin", QStringLiteral("临林邻"));
    addChars("ling", QStringLiteral("零领另灵令")); addChars("liu", QStringLiteral("流六留")); addChars("long", QStringLiteral("龙笼隆"));
    addChars("lu", QStringLiteral("路录陆炉")); addChars("luan", QStringLiteral("乱卵")); addChars("ma", QStringLiteral("吗码马嘛"));
    addChars("mai", QStringLiteral("买卖脉")); addChars("man", QStringLiteral("满慢漫")); addChars("mang", QStringLiteral("忙盲"));
    addChars("mao", QStringLiteral("毛冒帽")); addChars("mei", QStringLiteral("没每美煤")); addChars("men", QStringLiteral("门们"));
    addChars("mi", QStringLiteral("米密秘")); addChars("mian", QStringLiteral("面免棉")); addChars("miao", QStringLiteral("秒苗描"));
    addChars("ming", QStringLiteral("名明命")); addChars("mo", QStringLiteral("模末磨默")); addChars("mu", QStringLiteral("目母木亩"));
    addChars("na", QStringLiteral("那拿哪纳")); addChars("nai", QStringLiteral("耐乃")); addChars("nan", QStringLiteral("难南"));
    addChars("nei", QStringLiteral("内")); addChars("neng", QStringLiteral("能")); addChars("ni", QStringLiteral("你泥拟"));
    addChars("nian", QStringLiteral("年念粘")); addChars("ning", QStringLiteral("宁凝")); addChars("niu", QStringLiteral("牛扭"));
    addChars("nong", QStringLiteral("农浓")); addChars("nu", QStringLiteral("怒努")); addChars("pai", QStringLiteral("排派牌"));
    addChars("pan", QStringLiteral("盘判盼")); addChars("pang", QStringLiteral("旁胖")); addChars("pao", QStringLiteral("跑炮泡"));
    addChars("pei", QStringLiteral("配陪培")); addChars("pen", QStringLiteral("喷盆")); addChars("pi", QStringLiteral("批皮匹披"));
    addChars("pian", QStringLiteral("片偏篇")); addChars("pin", QStringLiteral("品频拼")); addChars("ping", QStringLiteral("平评屏瓶"));
    addChars("po", QStringLiteral("破坡波")); addChars("pu", QStringLiteral("普铺谱")); addChars("qi", QStringLiteral("起其气期器七齐"));
    addChars("qian", QStringLiteral("前千钱浅签")); addChars("qiang", QStringLiteral("强墙枪")); addChars("qiao", QStringLiteral("桥巧敲"));
    addChars("qing", QStringLiteral("清情轻请青")); addChars("qu", QStringLiteral("去取区曲")); addChars("quan", QStringLiteral("全圈权"));
    addChars("ran", QStringLiteral("然染燃")); addChars("rang", QStringLiteral("让壤")); addChars("re", QStringLiteral("热"));
    addChars("ren", QStringLiteral("人认任")); addChars("ri", QStringLiteral("日")); addChars("rong", QStringLiteral("容融荣"));
    addChars("ru", QStringLiteral("如入")); addChars("ruan", QStringLiteral("软")); addChars("san", QStringLiteral("三散"));
    addChars("se", QStringLiteral("色")); addChars("sha", QStringLiteral("沙杀")); addChars("shang", QStringLiteral("上商伤"));
    addChars("shao", QStringLiteral("少烧稍")); addChars("she", QStringLiteral("设社射")); addChars("shen", QStringLiteral("深身审伸"));
    addChars("sheng", QStringLiteral("生升声省剩")); addChars("shi", QStringLiteral("是时试使事式十实")); addChars("shou", QStringLiteral("手受收首"));
    addChars("shu", QStringLiteral("数输书树属")); addChars("shuang", QStringLiteral("双")); addChars("shui", QStringLiteral("水谁"));
    addChars("shun", QStringLiteral("顺")); addChars("shuo", QStringLiteral("说")); addChars("si", QStringLiteral("四思丝司"));
    addChars("song", QStringLiteral("送松")); addChars("su", QStringLiteral("速素塑")); addChars("suan", QStringLiteral("算酸"));
    addChars("sui", QStringLiteral("随岁碎")); addChars("suo", QStringLiteral("所锁缩")); addChars("ta", QStringLiteral("他它塔踏"));
    addChars("tai", QStringLiteral("台太态抬")); addChars("tan", QStringLiteral("弹谈探碳")); addChars("tang", QStringLiteral("堂糖躺"));
    addChars("tao", QStringLiteral("套讨逃")); addChars("te", QStringLiteral("特")); addChars("ti", QStringLiteral("体提题替"));
    addChars("tian", QStringLiteral("天填田")); addChars("tiao", QStringLiteral("调条跳")); addChars("tie", QStringLiteral("铁贴"));
    addChars("ting", QStringLiteral("停听挺庭")); addChars("tong", QStringLiteral("同通筒统")); addChars("tou", QStringLiteral("头投透"));
    addChars("tu", QStringLiteral("图突土途")); addChars("wai", QStringLiteral("外歪")); addChars("wan", QStringLiteral("完万晚弯"));
    addChars("wang", QStringLiteral("网往望王")); addChars("wei", QStringLiteral("为位未维围")); addChars("wen", QStringLiteral("问文温稳"));
    addChars("wo", QStringLiteral("我握窝")); addChars("wu", QStringLiteral("无物五误务")); addChars("xi", QStringLiteral("系西细吸洗"));
    addChars("xia", QStringLiteral("下夏峡")); addChars("xian", QStringLiteral("现线限先显")); addChars("xiang", QStringLiteral("向相项想象"));
    addChars("xiao", QStringLiteral("小效校消笑")); addChars("xie", QStringLiteral("些写协斜")); addChars("xin", QStringLiteral("新信心"));
    addChars("xing", QStringLiteral("行型性形星")); addChars("xiu", QStringLiteral("修秀")); addChars("xu", QStringLiteral("需序续许"));
    addChars("ya", QStringLiteral("压亚呀牙")); addChars("yan", QStringLiteral("验研眼严烟")); addChars("yang", QStringLiteral("样养阳洋"));
    addChars("yao", QStringLiteral("要摇药")); addChars("ye", QStringLiteral("也业夜")); addChars("yi", QStringLiteral("一以已意异仪"));
    addChars("yin", QStringLiteral("因音引印")); addChars("ying", QStringLiteral("应影英硬")); addChars("yong", QStringLiteral("用永拥"));
    addChars("you", QStringLiteral("有又由右")); addChars("yu", QStringLiteral("与于余预")); addChars("yuan", QStringLiteral("原源元远"));
    addChars("yue", QStringLiteral("月越约")); addChars("zai", QStringLiteral("在再载")); addChars("zan", QStringLiteral("暂赞"));
    addChars("zao", QStringLiteral("早造噪")); addChars("ze", QStringLiteral("则责")); addChars("zeng", QStringLiteral("增曾"));
    addChars("zhan", QStringLiteral("站占展粘")); addChars("zhang", QStringLiteral("长张涨章")); addChars("zhao", QStringLiteral("找照赵"));
    addChars("zhe", QStringLiteral("这者折")); addChars("zhen", QStringLiteral("真振针震")); addChars("zheng", QStringLiteral("正整证争"));
    addChars("zhi", QStringLiteral("值只知制直置")); addChars("zhong", QStringLiteral("中种重终")); addChars("zhou", QStringLiteral("周轴州"));
    addChars("zhu", QStringLiteral("主住注柱")); addChars("zhuang", QStringLiteral("装状庄")); addChars("zhun", QStringLiteral("准"));
    addChars("zi", QStringLiteral("字自子资")); addChars("zong", QStringLiteral("总宗纵")); addChars("zu", QStringLiteral("组足租"));
    addChars("zui", QStringLiteral("最嘴")); addChars("zuo", QStringLiteral("做作左座"));

    addWords("yali", QStringList() << QStringLiteral("压力"));
    addWords("yaliceshi", QStringList() << QStringLiteral("压力测试"));
    addWords("ceshi", QStringList() << QStringLiteral("测试") << QStringLiteral("侧试"));
    addWords("gongkuang", QStringList() << QStringLiteral("工况"));
    addWords("yangpin", QStringList() << QStringLiteral("样品"));
    addWords("bianhao", QStringList() << QStringLiteral("编号"));
    addWords("jilu", QStringList() << QStringLiteral("记录"));
    addWords("shuju", QStringList() << QStringLiteral("数据"));
    addWords("chuanganqi", QStringList() << QStringLiteral("传感器"));
    addWords("biansongqi", QStringList() << QStringLiteral("变送器"));
    addWords("liangcheng", QStringList() << QStringLiteral("量程"));
    addWords("manliangcheng", QStringList() << QStringLiteral("满量程"));
    addWords("qingling", QStringList() << QStringLiteral("清零"));
    addWords("pianyi", QStringList() << QStringLiteral("偏移"));
    addWords("guozai", QStringList() << QStringLiteral("过载"));
    addWords("zhengchang", QStringList() << QStringLiteral("正常"));
    addWords("yichang", QStringList() << QStringLiteral("异常"));
    addWords("kaishi", QStringList() << QStringLiteral("开始"));
    addWords("jieshu", QStringList() << QStringLiteral("结束"));
    addWords("tingzhi", QStringList() << QStringLiteral("停止"));
    addWords("shiyan", QStringList() << QStringLiteral("试验") << QStringLiteral("实验"));
    addWords("wendu", QStringList() << QStringLiteral("温度"));
    addWords("shidu", QStringList() << QStringLiteral("湿度"));
    addWords("baojing", QStringList() << QStringLiteral("报警"));
    addWords("guzhang", QStringList() << QStringLiteral("故障"));
    addWords("shebei", QStringList() << QStringLiteral("设备"));
    addWords("xinhao", QStringList() << QStringLiteral("信号"));
    addWords("chuan kou", QStringList() << QStringLiteral("串口"));
    addWords("chuankou", QStringList() << QStringLiteral("串口"));
}