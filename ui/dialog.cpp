#include <QCoreApplication>
#include <QCursor>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <QVBoxLayout>
#include <QVector>

#include "dialog.h"
#include "themes.h"
#include "win32.h"

#undef QMessageBox

namespace {

QString buttonStyle(bool primary)
{
    const QString bg = primary ? Accent::hex() : UiMode::pick("#FFFFFF", "#283244");
    const QString hover = primary ? Accent::base().darker(110).name()
                                  : UiMode::pick("#F3F7FC", "#323E53");
    const QString border = primary ? Accent::hex() : UiMode::pick("#D8E1ED", "#3E4B62");
    const QString text = primary ? QStringLiteral("#FFFFFF")
                                 : UiMode::pick("#2A364A", "#DDE7F5");
    return QStringLiteral(
        "QPushButton{min-width:88px;height:36px;padding:0 18px;border-radius:11px;"
        "background:%1;border:1px solid %2;color:%3;font-size:14px;font-weight:650;}"
        "QPushButton:hover{background:%4;border-color:%5;}"
        "QPushButton:pressed{background:%6;}"
        "QPushButton:focus{outline:none;}")
        .arg(bg, border, text, hover,
             primary ? Accent::strongHex() : UiMode::pick("#BFCBE0", "#52627C"),
             primary ? Accent::base().darker(120).name() : UiMode::pick("#E8EEF6", "#222B3A"));
}

// 弹窗左上角图标：自绘圆角底色 + 字形，向内留 1px 避免高 DPI 下抗锯齿边缘被控件边界裁剪
class DialogBadge : public QWidget
{
public:
    explicit DialogBadge(QWidget *parent = nullptr) : QWidget(parent)
    {
        setFixedSize(38, 38);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    void setBadge(const QColor &color, const QString &glyph)
    {
        color_ = color;
        glyph_ = glyph;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        p.setPen(Qt::NoPen);
        p.setBrush(color_);
        p.drawRoundedRect(r, 11.0, 11.0);
        QFont f = font();
        f.setPixelSize(19);
        f.setWeight(QFont::ExtraBold);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(r, Qt::AlignCenter, glyph_);
    }

private:
    QColor color_;
    QString glyph_;
};

} // namespace

AppDialog::AppDialog(Icon icon, const QString &title, const QString &text,
                     StandardButtons buttons, QWidget *parent)
    : QDialog(parent), icon_(icon), buttons_(buttons), title_(title), text_(text)
{
    setWindowTitle(title);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowSystemMenuHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    setMinimumWidth(420);
    setMaximumWidth(520);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(22, 22, 22, 22);
    outer->setSpacing(0);

    card_ = new QFrame(this);
    card_->setObjectName(QStringLiteral("dialogCard"));
    card_->setAttribute(Qt::WA_StyledBackground, true);
    card_->installEventFilter(this);
    outer->addWidget(card_);

    auto *shadow = new QGraphicsDropShadowEffect(card_);
    shadow->setBlurRadius(34);
    shadow->setOffset(0, 10);
    shadow->setColor(QColor(12, 22, 40, UiMode::isDark() ? 120 : 46));
    card_->setGraphicsEffect(shadow);

    auto *cardLayout = new QVBoxLayout(card_);
    cardLayout->setContentsMargins(24, 22, 24, 22);
    cardLayout->setSpacing(14);

    auto *head = new QHBoxLayout;
    head->setContentsMargins(0, 0, 0, 0);
    head->setSpacing(12);

    auto *badge = new DialogBadge(card_);
    QString glyph = QStringLiteral("i");
    QColor badgeColor = Accent::base();
    if (icon_ == Warning) {
        glyph = QStringLiteral("!");
        badgeColor = QColor(UiMode::pick("#D98A24", "#F0AD4E"));
    } else if (icon_ == Critical) {
        glyph = QStringLiteral("×");
        badgeColor = QColor(UiMode::pick("#D94B55", "#F06A73"));
    } else if (icon_ == Question) {
        glyph = QStringLiteral("?");
    }
    badge->setBadge(badgeColor, glyph);
    head->addWidget(badge, 0, Qt::AlignTop);

    titleLabel_ = new QLabel(title_, card_);
    titleLabel_->setObjectName(QStringLiteral("dialogTitle"));
    titleLabel_->installEventFilter(this);
    head->addWidget(titleLabel_, 1, Qt::AlignVCenter);
    cardLayout->addLayout(head);

    messageLabel_ = new QLabel(text_, card_);
    messageLabel_->setObjectName(QStringLiteral("dialogMessage"));
    messageLabel_->setWordWrap(true);
    messageLabel_->setTextFormat(Qt::PlainText);
    messageLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    cardLayout->addWidget(messageLabel_);

    infoLabel_ = new QLabel(card_);
    infoLabel_->setObjectName(QStringLiteral("dialogInfo"));
    infoLabel_->setWordWrap(true);
    infoLabel_->setTextFormat(Qt::PlainText);
    infoLabel_->hide();
    cardLayout->addWidget(infoLabel_);

    contentLayout_ = new QVBoxLayout;
    contentLayout_->setContentsMargins(0, 0, 0, 0);
    contentLayout_->setSpacing(8);
    cardLayout->addLayout(contentLayout_);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->setContentsMargins(0, 4, 0, 0);
    buttonRow->setSpacing(10);
    buttonRow->addStretch(1);

    const QVector<StandardButton> ordered = {
        Ok, Yes, No, Cancel, Close
    };
    for (StandardButton button : ordered) {
        if (!buttons_.testFlag(button) && button != Ok) continue;
        if (button == Ok && buttons_ != Ok) continue;
        auto *push = new QPushButton(resultButtonText(button), card_);
        push->setCursor(Qt::PointingHandCursor);
        push->setAutoDefault(true);
        const bool primary = button == Ok || button == Yes || buttons_ == Close;
        push->setStyleSheet(buttonStyle(primary));
        connect(push, &QPushButton::clicked, this, [this, button]{
            finishWithButton(button);
        });
        buttonRow->addWidget(push);
        buttonWidgets_.insert(static_cast<int>(button), push);
        if (button == defaultButton_) defaultButtonWidget_ = push;
    }
    cardLayout->addLayout(buttonRow);
    applyStyle();
}

void AppDialog::setDefaultButton(StandardButton button)
{
    defaultButton_ = button;
    if (defaultButtonWidget_) defaultButtonWidget_->setDefault(false);
    defaultButtonWidget_ = buttonWidgets_.value(static_cast<int>(button), nullptr);
    if (defaultButtonWidget_) {
        defaultButtonWidget_->setDefault(true);
        defaultButtonWidget_->setFocus();
    }
}

void AppDialog::setInformativeText(const QString &text)
{
    informative_ = text;
    infoLabel_->setText(text);
    infoLabel_->setVisible(!text.trimmed().isEmpty());
}

void AppDialog::setInputWidget(QLineEdit *edit)
{
    if (!edit) return;
    edit->setParent(card_);
    edit->setMinimumHeight(40);
    edit->setStyleSheet(QStringLiteral(
        "QLineEdit{background:%1;border:1px solid %2;border-radius:11px;"
        "padding:7px 11px;color:%3;font-size:14px;}"
        "QLineEdit:focus{border-color:%4;}")
        .arg(UiMode::pick("#FFFFFF", "#18212F"),
             UiMode::pick("#D8E1ED", "#3E4B62"),
             UiMode::pick("#273449", "#E5EDF9"),
             Accent::hex()));
    contentLayout_->addWidget(edit);
}

void AppDialog::applyStyle()
{
    const QString surface = UiMode::pick("#FFFFFF", "#222B3A");
    const QString border = UiMode::pick("#DCE4F0", "#3A475D");
    card_->setStyleSheet(QStringLiteral(
        "QFrame#dialogCard{background:%1;border:1px solid %2;border-radius:18px;}"
        "QLabel#dialogTitle{color:%3;font-size:17px;font-weight:750;background:transparent;}"
        "QLabel#dialogMessage{color:%4;font-size:14px;line-height:1.7;background:transparent;}"
        "QLabel#dialogInfo{color:%5;font-size:12.5px;background:transparent;}")
        .arg(surface, border,
             UiMode::pick("#172337", "#EDF4FF"),
             UiMode::pick("#4D5E74", "#BDCADB"),
             UiMode::pick("#718096", "#8FA0B8")));
}

QString AppDialog::resultButtonText(StandardButton button) const
{
    switch (button) {
    case Yes:
    case Ok:
        return QCoreApplication::translate("AppDialog", "确定");
    case No:
    case Cancel:
        return QCoreApplication::translate("AppDialog", "取消");
    case Close:
        return QCoreApplication::translate("AppDialog", "关闭");
    default:
        return QCoreApplication::translate("AppDialog", "确定");
    }
}

void AppDialog::finishWithButton(StandardButton button)
{
    done(static_cast<int>(button));
}

void AppDialog::centerOverParent()
{
    QWidget *anchor = parentWidget();
    QScreen *screen = anchor ? QGuiApplication::screenAt(anchor->mapToGlobal(anchor->rect().center()))
                             : QGuiApplication::screenAt(QCursor::pos());
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (anchor) {
        const QRect g(anchor->mapToGlobal(QPoint(0, 0)), anchor->size());
        move(g.center() - QPoint(width() / 2, height() / 2));
    } else if (screen) {
        move(screen->availableGeometry().center() - QPoint(width() / 2, height() / 2));
    }
    if (screen) {
        const QRect avail = screen->availableGeometry();
        move(qBound(avail.left() + 8, x(), qMax(avail.left() + 8, avail.right() - width() - 7)),
             qBound(avail.top() + 8, y(), qMax(avail.top() + 8, avail.bottom() - height() - 7)));
    }
}

void AppDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (!positioned_) {
        positioned_ = true;
        adjustSize();
        centerOverParent();
        if (!defaultButtonWidget_) {
            for (QPushButton *button : card_->findChildren<QPushButton *>()) {
                if (button->isDefault()) defaultButtonWidget_ = button;
                else if (!defaultButtonWidget_ && button->isVisible()) {
                    defaultButtonWidget_ = button;
                    button->setDefault(true);
                    button->setFocus();
                }
            }
        }
    }
}

bool AppDialog::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == card_ || watched == titleLabel_) && event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            dragging_ = true;
            dragOffset_ = Win32::nativeWindowDragOffset(this);
            return true;
        }
    } else if (watched == card_ && event->type() == QEvent::MouseMove && dragging_) {
        Win32::moveWindowToCursor(this, dragOffset_);
        return true;
    } else if ((watched == card_ || watched == titleLabel_)
               && event->type() == QEvent::MouseButtonRelease) {
        dragging_ = false;
    }
    return QDialog::eventFilter(watched, event);
}

AppDialog::StandardButton AppDialog::information(
    QWidget *parent, const QString &title, const QString &text,
    StandardButtons buttons, StandardButton defaultButton)
{
    AppDialog dialog(Information, title, text, buttons, parent);
    if (defaultButton != NoButton) dialog.setDefaultButton(defaultButton);
    return static_cast<StandardButton>(dialog.exec());
}

AppDialog::StandardButton AppDialog::warning(
    QWidget *parent, const QString &title, const QString &text,
    StandardButtons buttons, StandardButton defaultButton)
{
    AppDialog dialog(Warning, title, text, buttons, parent);
    if (defaultButton != NoButton) dialog.setDefaultButton(defaultButton);
    return static_cast<StandardButton>(dialog.exec());
}

AppDialog::StandardButton AppDialog::critical(
    QWidget *parent, const QString &title, const QString &text,
    StandardButtons buttons, StandardButton defaultButton)
{
    AppDialog dialog(Critical, title, text, buttons, parent);
    if (defaultButton != NoButton) dialog.setDefaultButton(defaultButton);
    return static_cast<StandardButton>(dialog.exec());
}

AppDialog::StandardButton AppDialog::question(
    QWidget *parent, const QString &title, const QString &text,
    StandardButtons buttons, StandardButton defaultButton)
{
    AppDialog dialog(Question, title, text, buttons, parent);
    if (defaultButton != NoButton) dialog.setDefaultButton(defaultButton);
    return static_cast<StandardButton>(dialog.exec());
}

QString AppDialog::getText(QWidget *parent, const QString &title, const QString &label,
                           QLineEdit::EchoMode echo, const QString &text, bool *ok)
{
    AppDialog dialog(Question, title, label, Ok | Cancel, parent);
    auto *edit = new QLineEdit(text, dialog.card_);
    edit->setEchoMode(echo);
    edit->selectAll();
    dialog.setInputWidget(edit);
    dialog.setDefaultButton(Ok);
    connect(edit, &QLineEdit::returnPressed, &dialog, [&dialog]{
        dialog.finishWithButton(Ok);
    });
    const bool accepted = dialog.exec() == static_cast<int>(Ok);
    if (ok) *ok = accepted;
    return accepted ? edit->text() : QString();
}

QString AppDialog::getSaveFileName(QWidget *parent, const QString &caption,
                                   const QString &dir, const QString &filter)
{
    return QFileDialog::getSaveFileName(parent, caption, dir, filter);
}

QString AppDialog::getOpenFileName(QWidget *parent, const QString &caption,
                                   const QString &dir, const QString &filter)
{
    return QFileDialog::getOpenFileName(parent, caption, dir, filter);
}

QString AppDialog::getExistingDirectory(QWidget *parent, const QString &caption,
                                        const QString &dir)
{
    return QFileDialog::getExistingDirectory(parent, caption, dir);
}
