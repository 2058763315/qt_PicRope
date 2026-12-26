#include "sidedock.h"

#include <QCursor>
#include <QDateTime>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QScreen>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

#include "state.h"
#include "themes.h"

namespace {

QIcon glyphIcon(const QString &kind)
{
    const QColor ink = UiMode::color("#3C4654", "#C9D2E2");
    QPixmap pm(40, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, 3.4));
    p.setBrush(Qt::NoBrush);
    if (kind == QLatin1String("basket")) {
        QPainterPath body;
        body.moveTo(8, 14);
        body.lineTo(32, 14);
        body.lineTo(28, 31);
        body.lineTo(12, 31);
        body.closeSubpath();
        p.drawPath(body);
        QPainterPath handle;
        handle.moveTo(12, 14);
        handle.quadTo(20, 3, 28, 14);
        p.drawPath(handle);
        p.drawLine(QPointF(15, 19), QPointF(16.5, 26));
        p.drawLine(QPointF(25, 19), QPointF(23.5, 26));
    } else if (kind == QLatin1String("texts")) {
        p.drawRoundedRect(QRectF(11, 8, 21, 24), 3.5, 3.5);
        p.save();
        p.setPen(QPen(ink, 2.4));
        p.drawLine(QPointF(7, 13), QPointF(12, 13));
        p.drawLine(QPointF(7, 20), QPointF(12, 20));
        p.drawLine(QPointF(7, 27), QPointF(12, 27));
        p.drawLine(QPointF(16, 14.5), QPointF(27, 14.5));
        p.drawLine(QPointF(16, 20), QPointF(27, 20));
        p.drawLine(QPointF(16, 25.5), QPointF(23, 25.5));
        p.restore();
    } else if (kind == QLatin1String("recordings")) {
        p.drawRoundedRect(QRectF(7, 10, 26, 20), 4.2, 4.2);
        QPainterPath play;
        play.moveTo(17.2, 15.4);
        play.lineTo(25.4, 20.0);
        play.lineTo(17.2, 24.6);
        play.closeSubpath();
        p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(ink);
        p.drawPath(play);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 3.4));
    } else if (kind == QLatin1String("colors")) {
        p.setPen(QPen(ink, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(8, 11, 16, 20), 3.5, 3.5);
        p.drawRoundedRect(QRectF(14, 8, 18, 22), 3.5, 3.5);
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(23, 19), 3.0, 3.0);
        p.restore();
    } else if (kind == QLatin1String("collage")) {
        // 拼图：2×2 方格
        p.setPen(QPen(ink, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(7, 7, 11, 11), 2.2, 2.2);
        p.drawRoundedRect(QRectF(22, 7, 11, 11), 2.2, 2.2);
        p.drawRoundedRect(QRectF(7, 22, 11, 11), 2.2, 2.2);
        p.drawRoundedRect(QRectF(22, 22, 11, 11), 2.2, 2.2);
    } else if (kind == QLatin1String("screenshot")) {
        p.drawLine(QPointF(7, 13), QPointF(7, 7));
        p.drawLine(QPointF(7, 7), QPointF(13, 7));
        p.drawLine(QPointF(27, 7), QPointF(33, 7));
        p.drawLine(QPointF(33, 7), QPointF(33, 13));
        p.drawLine(QPointF(7, 27), QPointF(7, 33));
        p.drawLine(QPointF(7, 33), QPointF(13, 33));
        p.drawLine(QPointF(27, 33), QPointF(33, 33));
        p.drawLine(QPointF(33, 33), QPointF(33, 27));
        p.drawEllipse(QPointF(20, 20), 4.0, 4.0);
    } else if (kind == QLatin1String("record")) {
        p.drawRoundedRect(QRectF(7, 9, 26, 22), 5.0, 5.0);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(20, 20), 5.2, 5.2);
        p.setPen(QPen(ink, 3.4));
        p.setBrush(Qt::NoBrush);
    } else if (kind == QLatin1String("picker")) {
        p.save();
        p.translate(20, 20);
        p.rotate(45);
        p.setPen(QPen(ink, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(-4.6, -10.5, 9.2, 18.0), 4.4, 4.4);
        p.drawLine(QPointF(0, -15.5), QPointF(0, -10.5));
        p.drawLine(QPointF(-3.2, 7.5), QPointF(-1.4, 15.0));
        p.drawLine(QPointF(3.2, 7.5), QPointF(1.4, 15.0));
        p.setBrush(ink);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0, -15.5), 3.2, 3.2);
        p.restore();
    } else if (kind == QLatin1String("gear")) {
        p.setPen(QPen(ink, 3.0));
        const QPointF c(20, 20);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * 3.14159265358979 / 4.0;
            const qreal dx = std::cos(a);
            const qreal dy = std::sin(a);
            p.drawLine(QPointF(c.x() + 9.5 * dx, c.y() + 9.5 * dy),
                       QPointF(c.x() + 13.2 * dx, c.y() + 13.2 * dy));
        }
        p.drawEllipse(c, 9.5, 9.5);
        p.drawEllipse(c, 3.8, 3.8);
    }
    pm.setDevicePixelRatio(2.0);
    return QIcon(pm);
}

QString buttonStyle()
{
    return QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:10px;}");
}

// 快捷菜单按钮：自行绘制悬停/按下背景，避免窗口滑出到光标下方时收不到进入事件而漏掉悬停态
class SideDockButton : public QToolButton
{
public:
    explicit SideDockButton(QWidget *parent = nullptr) : QToolButton(parent) {}

    void setHovered(bool on)
    {
        if (hovered_ == on) return;
        hovered_ = on;
        update();
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        hovered_ = true;
        update();
        QToolButton::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        hovered_ = false;
        update();
        QToolButton::leaveEvent(event);
    }

    void paintEvent(QPaintEvent *event) override
    {
        if (hovered_ || isDown()) {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(127, 127, 127, isDown() ? 76 : 46));
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        }
        QToolButton::paintEvent(event);
    }

private:
    bool hovered_ = false;
};

} // namespace

SideDock::SideDock(StateStore *store, QWidget *parent)
    : QWidget(parent), store_(store)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(4);

    auto addButton = [&](const QString &glyph, const QString &tip, auto signal) {
        auto *btn = new SideDockButton(this);
        btn->setAutoRaise(true);
        btn->setIconSize(QSize(20, 20));
        btn->setFixedSize(40, 40);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setIcon(glyphIcon(glyph));
        btn->setToolTip(tip);
        btn->setStyleSheet(buttonStyle());
        connect(btn, &QToolButton::clicked, this, signal);
        layout->addWidget(btn, 0, Qt::AlignHCenter);
        buttons_.append(btn);
        return btn;
    };

    addButton(QStringLiteral("basket"), tr("图片篮子"), &SideDock::basketRequested);
    addButton(QStringLiteral("texts"), tr("文字笔记"), &SideDock::textsRequested);
    addButton(QStringLiteral("recordings"), tr("录屏胶卷"), &SideDock::recordingsRequested);
    addButton(QStringLiteral("colors"), tr("取色记录"), &SideDock::colorHistoryRequested);
    addButton(QStringLiteral("collage"), tr("拼图"), &SideDock::collageRequested);
    addButton(QStringLiteral("screenshot"), tr("区域截图"), &SideDock::captureRequested);
    addButton(QStringLiteral("record"), tr("录屏"), &SideDock::recordRequested);
    addButton(QStringLiteral("picker"), tr("取色器"), &SideDock::colorPickerRequested);
    addButton(QStringLiteral("gear"), tr("设置"), &SideDock::settingsRequested);

    adjustSize();
    setFixedSize(56, layout->sizeHint().height());
    refreshMenuButtons();

    anim_ = new QPropertyAnimation(this, "pos", this);
    anim_->setDuration(180);
    anim_->setEasingCurve(QEasingCurve::OutCubic);

    timer_ = new QTimer(this);
    timer_->setInterval(50);
    connect(timer_, &QTimer::timeout, this, &SideDock::tick);
    timer_->start();
}

void SideDock::setHoldOpen(bool hold)
{
    holdOpen_ = hold;
    if (hold) awaySince_ = -1;
}

QRect SideDock::dockRect() const
{
    if (!shown_) return QRect();
    return QRect(mapToGlobal(QPoint(0, 0)), size());
}

void SideDock::forceHidden()
{
    if (anim_) anim_->stop();
    shown_ = false;
    awaySince_ = -1;
    hide();
}

void SideDock::refreshUiMode()
{
    const QStringList glyphs = {
        QStringLiteral("basket"), QStringLiteral("texts"), QStringLiteral("recordings"),
        QStringLiteral("colors"), QStringLiteral("collage"), QStringLiteral("screenshot"),
        QStringLiteral("record"), QStringLiteral("picker"), QStringLiteral("gear")
    };
    for (int i = 0; i < buttons_.size() && i < glyphs.size(); ++i) {
        buttons_.at(i)->setIcon(glyphIcon(glyphs.at(i)));
        buttons_.at(i)->setStyleSheet(buttonStyle());
    }
    update();
}

void SideDock::refreshMenuButtons()
{
    if (!store_ || buttons_.size() < 9) return;
    const SavedState &s = store_->state;
    const bool visible[9] = {
        s.ropeShowBasket, s.ropeShowTexts, s.ropeShowRecordings,
        s.ropeShowColorHistory, s.ropeShowCollage, s.ropeShowCapture,
        s.ropeShowRecord, s.ropeShowColorPicker, s.ropeShowSettings
    };
    int count = 0;
    for (int i = 0; i < 9; ++i) {
        buttons_.at(i)->setVisible(visible[i]);
        if (visible[i]) ++count;
    }
    const int height = count > 0 ? 16 + count * 40 + (count - 1) * 4 : 16;
    setFixedSize(56, height);
    if (count == 0 && shown_) forceHidden();
    update();
}

void SideDock::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF body = QRectF(rect()).adjusted(1, 1, -1, -1);
    p.setPen(QPen(QColor(UiMode::pick("#D8DEE8", "#3B4658")), 1));
    p.setBrush(UiMode::isDark() ? QColor(30, 36, 46, 240)
                                : QColor(252, 253, 255, 246));
    p.drawRoundedRect(body, 12, 12);
}

void SideDock::tick()
{
    if (!store_) return;
    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect avail = screen->availableGeometry();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // 每帧按真实光标位置同步悬停态：窗口滑出 / 移动经过静止光标下方时也能正确高亮
    const bool dockVisible = shown_ && isVisible();
    for (QToolButton *btn : buttons_) {
        if (!btn) continue;
        auto *dockBtn = static_cast<SideDockButton *>(btn);
        const bool hover = dockVisible && btn->isVisible()
            && QRect(btn->mapToGlobal(QPoint(0, 0)), btn->size()).contains(cursor);
        dockBtn->setHovered(hover);
    }

    const int sideMode = store_->state.sideDockSide;
    if (sideMode == 3) {
        edgeSince_ = -1;
        if (shown_) forceHidden();
        return;
    }
    const bool allowLeft = sideMode == 0 || sideMode == 2;
    const bool allowRight = sideMode == 1 || sideMode == 2;
    const bool nearLeft = allowLeft && cursor.x() <= avail.left() + 2;
    const bool nearRight = allowRight && cursor.x() >= avail.right() - 2;
    bool hasVisible = false;
    for (QToolButton *btn : buttons_)
        if (btn && !btn->isHidden()) { hasVisible = true; break; }

    if (nearLeft || nearRight) {
        awaySince_ = -1;
        const bool wantLeft = nearLeft;
        if (edgeSince_ < 0 || edgeLeft_ != wantLeft) {
            edgeSince_ = now;
            edgeLeft_ = wantLeft;
        }
        const int showDelay = qMax(0, store_->state.sideDockShowDelayMs);
        if (!hasVisible) return;
        if (shown_ && leftSide_ == wantLeft) return;
        if (now - edgeSince_ >= showDelay) showOnSide(wantLeft);
        return;
    }
    edgeSince_ = -1;

    if (!shown_) return;
    if (holdOpen_) { awaySince_ = -1; return; }
    if (geometry().contains(cursor)) { awaySince_ = -1; return; }
    const int hideDelay = store_->state.sideDockHideDelayMs;
    if (hideDelay < 0) return;
    if (hideDelay == 0) { hideDock(); return; }
    if (awaySince_ < 0) awaySince_ = now;
    if (now - awaySince_ >= hideDelay) hideDock();
}

void SideDock::showOnSide(bool left)
{
    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect avail = screen->availableGeometry();
    screenGeom_ = avail;
    leftSide_ = left;
    shown_ = true;
    const int y = avail.top() + (avail.height() - height()) / 2;
    const int targetX = left ? avail.left() : avail.right() - width() + 1;
    const int startX = left ? avail.left() - width() : avail.right() + 1;
    anim_->stop();
    move(startX, y);
    show();
    raise();
    anim_->disconnect();
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (!shown_) hide();
    });
    anim_->setStartValue(QPoint(startX, y));
    anim_->setEndValue(QPoint(targetX, y));
    anim_->start();
}

void SideDock::hideDock()
{
    if (!shown_) return;
    shown_ = false;
    awaySince_ = -1;
    const int targetX = leftSide_ ? screenGeom_.left() - width() : screenGeom_.right() + 1;
    anim_->stop();
    anim_->disconnect();
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (!shown_) hide();
    });
    anim_->setStartValue(pos());
    anim_->setEndValue(QPoint(targetX, y()));
    anim_->start();
}
