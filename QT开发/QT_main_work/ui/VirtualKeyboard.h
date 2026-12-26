#ifndef VIRTUALKEYBOARD_H
#define VIRTUALKEYBOARD_H

#include <QDialog>
#include <QHash>
#include <QPointer>
#include <QStringList>
#include <QVector>

class QLabel;
class QPushButton;
class QShowEvent;
class QWidget;

class VirtualKeyboard : public QDialog
{
public:
    explicit VirtualKeyboard(QWidget *parent = nullptr);

    void openFor(QWidget *target, const QString &fieldTitle);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void positionAtScreenBottom();
    void updateInputPreview();
    QString currentTargetText() const;
    QPushButton *createKey(const QString &text, int minimumWidth = 54);
    void handleLetter(const QString &letter);
    void insertText(const QString &text);
    void backspace();
    void clearTarget();
    void moveCursor(bool right);
    void toggleShift();
    void toggleLanguage();
    void finishInput();
    void selectCandidate(int index);
    void updateLetterKeys();
    void updatePinyinCandidates();
    void initializePinyinDictionary();
    QStringList candidatesForPinyin(const QString &pinyin) const;

private:
    QPointer<QWidget> m_target;
    QLabel *m_titleLabel;
    QLabel *m_previewLabel;
    QLabel *m_compositionLabel;
    QPushButton *m_shiftButton;
    QPushButton *m_languageButton;
    QVector<QPushButton *> m_letterButtons;
    QVector<QPushButton *> m_candidateButtons;
    QHash<QString, QStringList> m_pinyinDictionary;
    QString m_pinyinBuffer;
    bool m_shift;
    bool m_chineseMode;
};

#endif // VIRTUALKEYBOARD_H