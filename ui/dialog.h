#pragma once
// =====================================================================
//  ui/dialog.h — 主题化自定义弹窗
//  统一替换 QMessageBox / 文本输入 / 文件选择，颜色跟随 UiMode 与 Accent。
// =====================================================================

#include <QDialog>
#include <QFlags>
#include <QHash>
#include <QLineEdit>
#include <QString>

class QFrame;
class QLabel;
class QPushButton;
class QVBoxLayout;

class AppDialog : public QDialog
{
public:
    enum Icon {
        NoIcon = 0,
        Information,
        Warning,
        Critical,
        Question
    };

    enum StandardButton {
        NoButton = 0x0000,
        Ok       = 0x0001,
        Yes      = 0x0004,
        No       = 0x0008,
        Cancel   = 0x0010,
        Close    = 0x0020
    };
    Q_DECLARE_FLAGS(StandardButtons, StandardButton)

    AppDialog(Icon icon, const QString &title, const QString &text,
              StandardButtons buttons = Ok, QWidget *parent = nullptr);

    void setDefaultButton(StandardButton button);
    void setInformativeText(const QString &text);
    void setInputWidget(QLineEdit *edit);

    static StandardButton information(QWidget *parent, const QString &title,
                                      const QString &text,
                                      StandardButtons buttons = Ok,
                                      StandardButton defaultButton = NoButton);
    static StandardButton warning(QWidget *parent, const QString &title,
                                  const QString &text,
                                  StandardButtons buttons = Ok,
                                  StandardButton defaultButton = NoButton);
    static StandardButton critical(QWidget *parent, const QString &title,
                                   const QString &text,
                                   StandardButtons buttons = Ok,
                                   StandardButton defaultButton = NoButton);
    static StandardButton question(QWidget *parent, const QString &title,
                                   const QString &text,
                                   StandardButtons buttons = StandardButtons(Yes | No),
                                   StandardButton defaultButton = NoButton);

    static QString getText(QWidget *parent, const QString &title, const QString &label,
                           QLineEdit::EchoMode echo = QLineEdit::Normal,
                           const QString &text = QString(), bool *ok = nullptr);
    static QString getSaveFileName(QWidget *parent, const QString &caption,
                                   const QString &dir = QString(),
                                   const QString &filter = QString());
    static QString getOpenFileName(QWidget *parent, const QString &caption,
                                   const QString &dir = QString(),
                                   const QString &filter = QString());
    static QString getExistingDirectory(QWidget *parent, const QString &caption,
                                        const QString &dir = QString());

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    StandardButton buttonAt(int index) const;
    QString resultButtonText(StandardButton button) const;
    void applyStyle();
    void centerOverParent();
    void finishWithButton(StandardButton button);

    Icon icon_;
    StandardButtons buttons_;
    StandardButton defaultButton_ = NoButton;
    QString title_;
    QString text_;
    QString informative_;

    QFrame *card_ = nullptr;
    QLabel *titleLabel_ = nullptr;
    QLabel *messageLabel_ = nullptr;
    QLabel *infoLabel_ = nullptr;
    QVBoxLayout *contentLayout_ = nullptr;
    QPushButton *defaultButtonWidget_ = nullptr;
    QHash<int, QPushButton *> buttonWidgets_;
    bool positioned_ = false;
    bool dragging_ = false;
    QPoint dragOffset_;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(AppDialog::StandardButtons)

// 兼容现有调用点：包含本头文件后，原有 QMessageBox 用法统一落到自绘弹窗。
#define QMessageBox AppDialog
