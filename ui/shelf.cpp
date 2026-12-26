#include "shelf.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QPropertyAnimation>
#include <QApplication>
#include <QWheelEvent>
#include <QStyle>
#include <QDateTime>
#include <QDir>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QIcon>
#include <QImageReader>
#include <QScreen>
#include <cmath>

#include "gallery.h"
#include "state.h"
#include "themes.h"
#include "card.h"
#include "win32.h"

namespace {
constexpr int kShelfH = 236;
constexpr int kPeekMs = 2200;

QIcon glyphIcon(const QString &kind)
{
    const QColor ink = UiMode::color("#3C4654", "#C9D2E2");   // 深色 dock 上图标反白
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
        // 文字笔记：方形笔记本 + 左侧装订 + 三条横线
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
        // 录屏胶卷：圆角屏幕框 + 中间播放三角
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
        // 取色记录：三张错叠的小色卡
        p.setPen(QPen(ink, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(8, 11, 16, 20), 3.5, 3.5);
        p.drawRoundedRect(QRectF(14, 8, 18, 22), 3.5, 3.5);
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(23, 19), 3.0, 3.0);
        p.restore();
    } else if (kind == QLatin1String("screenshot")) {
        // 截图：取景框四角 + 中心圆点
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
        // 录屏：圆角视频框 + 实心录制圆点
        p.drawRoundedRect(QRectF(7, 9, 26, 22), 5.0, 5.0);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(20, 20), 5.2, 5.2);
        p.setPen(QPen(ink, 3.4));
        p.setBrush(Qt::NoBrush);
    } else if (kind == QLatin1String("picker")) {
        // 取色器：倾斜的吸管轮廓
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
        // 设置：圆盘 + 八颗齿 + 中心孔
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
    } else {
        // 收起：绳子向上滑出，图标用尖角向上的折角
        QPainterPath chevron;
        chevron.moveTo(11, 25);
        chevron.lineTo(20, 16);
        chevron.lineTo(29, 25);
        p.drawPath(chevron);
    }
    pm.setDevicePixelRatio(2.0);
    return QIcon(pm);
}
} // namespace

// =====================================================================
//  HoverPreviewWindow — 鼠标指向挂绳图片时显示的大图预览
//  顶层工具窗口且不接收鼠标输入，因此不会打断卡片点击、拖拽或上层应用操作。
// =====================================================================
class HoverPreviewWindow : public QWidget
{
public:
    explicit HoverPreviewWindow(QWidget *owner)
        : QWidget(owner, Qt::ToolTip | Qt::FramelessWindowHint
                         | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput
                         | Qt::WindowDoesNotAcceptFocus)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
    }

    bool showFor(const CaptureItem *item, const QRect &anchor)
    {
        if (!item) return false;
        QScreen *screen = QGuiApplication::screenAt(anchor.center());
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (!screen) return false;

        const qreal dpr = qMax<qreal>(1.0, screen->devicePixelRatio());
        const QSize logicalLimit(560, 360);
        const QSize pixelLimit(qRound(logicalLimit.width() * dpr),
                               qRound(logicalLimit.height() * dpr));

        QImage image;
        QImageReader reader(item->path);
        reader.setAutoTransform(true);
        reader.setQuality(90);
        const QSize source = reader.size();
        if (source.isValid()) {
            QSize scaled = source;
            if (source.width() > pixelLimit.width()
                || source.height() > pixelLimit.height()) {
                scaled = source.scaled(pixelLimit, Qt::KeepAspectRatio);
            }
            if (scaled.isValid()) reader.setScaledSize(scaled);
        }
        if (reader.canRead()) image = reader.read();
        if (image.isNull() && !item->image.thumbnail.isNull())
            image = item->image.thumbnail.toImage();
        if (image.isNull()) return false;

        if (image.width() > pixelLimit.width() || image.height() > pixelLimit.height())
            image = image.scaled(pixelLimit, Qt::KeepAspectRatio, Qt::SmoothTransformation);

        pixmap_ = QPixmap::fromImage(image);
        pixmap_.setDevicePixelRatio(dpr);
        contentSize_ = QSize(qMax(1, qRound(pixmap_.width() / dpr)),
                             qMax(1, qRound(pixmap_.height() / dpr)));
        setFixedSize(contentSize_.width() + kPadding * 2,
                     contentSize_.height() + kPadding * 2);

        const QRect avail = screen->availableGeometry();
        int x = anchor.center().x() - width() / 2;
        const int maxX = qMax(avail.left() + 8, avail.right() - width() - 7);
        x = qBound(avail.left() + 8, x, maxX);
        int y = anchor.bottom() + 12;
        if (y + height() > avail.bottom() - 8)
            y = qMax(avail.top() + 8, avail.bottom() - height() - 8);
        move(x, y);
        show();
        raise();
        return true;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);

        const QRectF content(kPadding, kPadding,
                             contentSize_.width(), contentSize_.height());
        for (int i = 6; i >= 1; --i) {
            QColor shadow(14, 20, 32);
            shadow.setAlpha(5 + (6 - i) * 2);
            p.setPen(Qt::NoPen);
            p.setBrush(shadow);
            p.drawRoundedRect(content.adjusted(-i * 0.35, -i * 0.2 + 2.0,
                                               i * 0.35, i * 0.55 + 2.0),
                              14 + i * 0.5, 14 + i * 0.5);
        }

        p.setPen(QPen(UiMode::color("#D8E0EC", "#465066"), 1));
        p.setBrush(UiMode::color("#F5F7FB", "#252B36"));
        p.drawRoundedRect(content, 12, 12);

        QPainterPath clip;
        clip.addRoundedRect(content, 12, 12);
        p.save();
        p.setClipPath(clip);
        p.drawPixmap(QPointF(kPadding, kPadding), pixmap_);
        p.restore();
    }

private:
    static constexpr int kPadding = 10;
    QPixmap pixmap_;
    QSize contentSize_;
};

// =====================================================================
//  ShelfButton — 带数字角标的圆形工具按钮
// =====================================================================
class ShelfButton : public QToolButton
{
public:
    explicit ShelfButton(QWidget *parent = nullptr) : QToolButton(parent)
    {
        setAutoRaise(true);
        setIconSize(QSize(20, 20));
        setFixedSize(38, 38);
        setCursor(Qt::PointingHandCursor);
        applyHoverStyle();
    }

    // hover / 按下底色随明暗主题变化
    void applyHoverStyle()
    {
        setStyleSheet(QStringLiteral(
            "QToolButton{background:transparent;border:none;border-radius:10px;}")
            + (UiMode::isDark()
                ? QStringLiteral("QToolButton:hover{background:rgba(255,255,255,0.10);}"
                                 "QToolButton:pressed{background:rgba(255,255,255,0.18);}")
                : QStringLiteral("QToolButton:hover{background:rgba(28,38,54,0.08);}"
                                 "QToolButton:pressed{background:rgba(28,38,54,0.16);}")));
    }

    void setBadge(int n)
    {
        if (badge_ == n) return;
        badge_ = n;
        update();
    }

protected:
    void paintEvent(QPaintEvent *e) override
    {
        QToolButton::paintEvent(e);
        if (badge_ <= 0) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(11);
        f.setBold(true);
        p.setFont(f);
        const QString text = badge_ > 99 ? QStringLiteral("99+") : QString::number(badge_);
        const qreal w = qMax<qreal>(14, QFontMetricsF(f).horizontalAdvance(text) + 8);
        const QRectF pill(width() - w - 1, 1, w, 14);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(38, 46, 60, 235));
        p.drawRoundedRect(pill, 7, 7);
        p.setPen(QColor(255, 255, 255, 240));
        p.drawText(pill, Qt::AlignCenter, text);
    }

private:
    int badge_ = 0;
};

// =====================================================================
//  ShelfWindow
// =====================================================================
ShelfWindow::ShelfWindow(Gallery *gallery, StateStore *store, QWidget *parent)
    : QWidget(parent), gallery_(gallery), store_(store)
{
    theme_ = LineTheme::byId(store->state.theme);
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);

    // 应用持久化的卡片尺寸 / 不透明度 / 自动收起延迟
    ShotCard::setCardSize(store->state.cardSize);
    // 右侧菜单最多 5 个按钮（4 个可选功能 + 收起；取色器与其他项最多同时显示 4 项）：
    // 上边距 14 + 托板留空 34 + 5×38 + 6×6 间距 + 下边距 18 = 292，留一点余量避免收起按钮被裁切
    shelfH_ = qMax(qMax(kShelfH, ShotCard::cardH + 34), 296);
    setWindowOpacity(store->state.shelfOpacity / 100.0);
    awayMs_ = store->state.hideDelayMs;
    edgeMs_ = store->state.showDelayMs;
    hoverPreview_ = store->state.hoverPreview;

    preview_ = new HoverPreviewWindow(this);
    previewTimer_ = new QTimer(this);
    previewTimer_->setSingleShot(true);
    previewTimer_->setInterval(360);
    connect(previewTimer_, &QTimer::timeout, this, [this]{
        if (!hoverPreview_ || !shown_ || dragActive_ || !previewTarget_
            || previewTarget_ != hoveredCard_ || !cards_.contains(previewTarget_)
            || Win32::asyncKeyDown(0x01)) return;
        ShotCard *card = previewTarget_;
        CaptureItem *item = card ? card->item() : nullptr;
        if (!item) return;
        const QRect anchor(card->mapToGlobal(QPoint(0, 0)), card->size());
        preview_->showFor(item, anchor);
    });

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(24, 14, 12, 18);
    root->setSpacing(6);

    scroll_ = new QScrollArea(this);
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setAttribute(Qt::WA_TranslucentBackground);
    scroll_->viewport()->setAutoFillBackground(false);
    scroll_->setStyleSheet(
        "QScrollArea{background:transparent;border:none;}"
        "QScrollArea > QWidget > QWidget{background:transparent;}");
    scroll_->viewport()->installEventFilter(this);
    scroll_->installEventFilter(this);

    container_ = new QWidget;
    container_->setAttribute(Qt::WA_TranslucentBackground);
    container_->setStyleSheet("background:transparent;");
    container_->installEventFilter(this);
    scroll_->setWidget(container_);
    root->addWidget(scroll_, 1);

    auto *btnCol = new QWidget(this);
    btnCol->setFixedWidth(40);
    auto *col = new QVBoxLayout(btnCol);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(6);
    col->addSpacing(34);            // 托板挂在绳子下方
    basketBtn_ = new ShelfButton(btnCol);
    basketBtn_->setIcon(glyphIcon(QStringLiteral("basket")));
    basketBtn_->setToolTip(tr("图片篮子"));
    textsBtn_ = new ShelfButton(btnCol);
    textsBtn_->setIcon(glyphIcon(QStringLiteral("texts")));
    textsBtn_->setToolTip(tr("文字笔记"));
    recordingsBtn_ = new ShelfButton(btnCol);
    recordingsBtn_->setIcon(glyphIcon(QStringLiteral("recordings")));
    recordingsBtn_->setToolTip(tr("录屏胶卷"));
    colorHistoryBtn_ = new ShelfButton(btnCol);
    colorHistoryBtn_->setIcon(glyphIcon(QStringLiteral("colors")));
    colorHistoryBtn_->setToolTip(tr("取色记录"));
    settingsBtn_ = new ShelfButton(btnCol);
    settingsBtn_->setIcon(glyphIcon(QStringLiteral("gear")));
    settingsBtn_->setToolTip(tr("设置"));
    captureBtn_ = new ShelfButton(btnCol);
    captureBtn_->setIcon(glyphIcon(QStringLiteral("screenshot")));
    captureBtn_->setToolTip(tr("区域截图"));
    recordBtn_ = new ShelfButton(btnCol);
    recordBtn_->setIcon(glyphIcon(QStringLiteral("record")));
    recordBtn_->setToolTip(tr("录屏"));
    pickerBtn_ = new ShelfButton(btnCol);
    pickerBtn_->setIcon(glyphIcon(QStringLiteral("picker")));
    pickerBtn_->setToolTip(tr("取色器"));
    hideBtn_ = new ShelfButton(btnCol);
    hideBtn_->setIcon(glyphIcon(QStringLiteral("hide")));
    hideBtn_->setToolTip(tr("收起绳子"));
    col->addWidget(basketBtn_, 0, Qt::AlignHCenter);
    col->addWidget(textsBtn_, 0, Qt::AlignHCenter);
    col->addWidget(recordingsBtn_, 0, Qt::AlignHCenter);
    col->addWidget(colorHistoryBtn_, 0, Qt::AlignHCenter);
    col->addWidget(settingsBtn_, 0, Qt::AlignHCenter);
    col->addWidget(captureBtn_, 0, Qt::AlignHCenter);
    col->addWidget(recordBtn_, 0, Qt::AlignHCenter);
    col->addWidget(pickerBtn_, 0, Qt::AlignHCenter);
    col->addWidget(hideBtn_, 0, Qt::AlignHCenter);
    col->addStretch(1);
    btnCol->installEventFilter(this);
    btnCol->hide();                 // 快捷图标统一移到屏幕侧边快捷菜单

    connect(basketBtn_, &QToolButton::clicked, this, &ShelfWindow::basketRequested);
    connect(textsBtn_, &QToolButton::clicked, this, &ShelfWindow::textsRequested);
    connect(recordingsBtn_, &QToolButton::clicked, this, &ShelfWindow::recordingsRequested);
    connect(colorHistoryBtn_, &QToolButton::clicked,
            this, &ShelfWindow::colorHistoryRequested);
    connect(settingsBtn_, &QToolButton::clicked, this, &ShelfWindow::settingsRequested);
    connect(captureBtn_, &QToolButton::clicked, this, &ShelfWindow::captureRequested);
    connect(recordBtn_, &QToolButton::clicked, this, &ShelfWindow::recordRequested);
    connect(pickerBtn_, &QToolButton::clicked, this, &ShelfWindow::colorPickerRequested);
    connect(hideBtn_, &QToolButton::clicked, this, &ShelfWindow::slideOut);

    anim_ = new QPropertyAnimation(this, "pos", this);
    anim_->setDuration(260);
    anim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (hideAfterAnim_) hide();
    });

    rebuild();
    updateBadges();
    refreshMenuButtons();
    startEdgeDetector();
}

void ShelfWindow::startEdgeDetector()
{
    edgeTimer_ = new QTimer(this);
    edgeTimer_->setInterval(50);
    connect(edgeTimer_, &QTimer::timeout, this, &ShelfWindow::edgeTick);
    edgeTimer_->start();
}

void ShelfWindow::updateBadges()
{
    if (!basketBtn_ || !textsBtn_) return;
    const int pending = qMax(0, gallery_->collected.size() - gallery_->items.size());
    basketBtn_->setBadge(pending);
    basketBtn_->setToolTip(pending > 0
        ? tr("图片篮子 · %1 张待挂").arg(pending)
        : tr("图片篮子"));
    const int texts = store_->state.texts.size();
    textsBtn_->setBadge(texts);
    textsBtn_->setToolTip(texts > 0
        ? tr("文字笔记 · %1 条").arg(texts)
        : tr("文字笔记"));

    // 录屏胶卷：统计录像目录里的 mp4 数量
    if (recordingsBtn_) {
        QString folder = store_->state.recordFolder;
        if (folder.isEmpty()) folder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
        const int recordings = QDir(folder).entryList(
            QStringList() << QStringLiteral("*.mp4"), QDir::Files).size();
        recordingsBtn_->setBadge(recordings);
        recordingsBtn_->setToolTip(recordings > 0
            ? tr("录屏胶卷 · %1 个").arg(recordings)
            : tr("录屏胶卷"));
    }
    if (colorHistoryBtn_) {
        const int colors = store_->state.colorHistory.size();
        colorHistoryBtn_->setBadge(colors);
        colorHistoryBtn_->setToolTip(colors > 0
            ? tr("取色记录 · %1 种颜色").arg(colors)
            : tr("取色记录"));
    }
}

void ShelfWindow::refreshMenuButtons()
{
    if (!store_) return;
    const SavedState &s = store_->state;
    if (basketBtn_) basketBtn_->setVisible(s.ropeShowBasket);
    if (textsBtn_) textsBtn_->setVisible(s.ropeShowTexts);
    if (recordingsBtn_) recordingsBtn_->setVisible(s.ropeShowRecordings);
    if (colorHistoryBtn_) colorHistoryBtn_->setVisible(s.ropeShowColorHistory);
    if (settingsBtn_) settingsBtn_->setVisible(s.ropeShowSettings);
    if (captureBtn_) captureBtn_->setVisible(s.ropeShowCapture);
    if (recordBtn_) recordBtn_->setVisible(s.ropeShowRecord);
    if (pickerBtn_) pickerBtn_->setVisible(s.ropeShowColorPicker);
    update();
}

QRect ShelfWindow::dockRect() const
{
    if (!hideBtn_ || !hideBtn_->parentWidget() || hideBtn_->parentWidget()->isHidden())
        return QRect();
    QWidget *self = const_cast<ShelfWindow *>(this);
    QRect r;
    for (ShelfButton *btn : { basketBtn_, textsBtn_, recordingsBtn_, colorHistoryBtn_, settingsBtn_,
                              captureBtn_, recordBtn_, pickerBtn_, hideBtn_ }) {
        if (!btn || btn->isHidden()) continue;
        const QRect b(btn->mapTo(self, QPoint(0, 0)), btn->size());
        r = r.isNull() ? b : r.united(b);
    }
    return r;
}

QRect ShelfWindow::toolDockRect() const
{
    if (!hideBtn_) return QRect();
    QRect r = dockRect();
    if (r.isNull()) return r;
    r.translate(pos());
    return r;
}

void ShelfWindow::setHoldOpen(bool hold)
{
    holdOpen_ = hold;
    if (hold) awaySince_ = -1;
}

void ShelfWindow::setHangImagesEnabled(bool on)
{
    if (hangImages_ == on) return;
    hangImages_ = on;
    if (!on) {
        clearHoverPreview();
        if (shown_) slideOut();
    }
    rebuild();   // 卡片按开关重建；关掉后连绳线和空状态提示都不画
}

void ShelfWindow::setHoverPreviewEnabled(bool on)
{
    if (hoverPreview_ == on) return;
    hoverPreview_ = on;
    if (!on) {
        clearHoverPreview();
        return;
    }
    if (shown_ && hoveredCard_ && cards_.contains(hoveredCard_)) {
        previewTarget_ = hoveredCard_;
        previewTimer_->start();
    }
}

void ShelfWindow::clearHoverPreview()
{
    if (previewTimer_) previewTimer_->stop();
    previewTarget_ = nullptr;
    if (preview_) preview_->hide();
}

void ShelfWindow::updateHoverPreview(ShotCard *hovered, bool mouseDown)
{
    if (hoveredCard_ != hovered) {
        hoveredCard_ = hovered;
        clearHoverPreview();
    }
    if (mouseDown) {
        clearHoverPreview();
        return;
    }
    if (!shown_ || !hoverPreview_ || !hovered || !cards_.contains(hovered)
        || !hovered->item() || dragActive_)
        return;
    if (previewTarget_ == hovered || previewTimer_->isActive() || preview_->isVisible())
        return;
    previewTarget_ = hovered;
    previewTimer_->start();
}

void ShelfWindow::setEdgePopupEnabled(bool on)
{
    edgePopup_ = on;
    if (!on) edgeSince_ = -1;
}

void ShelfWindow::setCardSize(int level)
{
    ShotCard::setCardSize(level);
    shelfH_ = qMax(qMax(kShelfH, ShotCard::cardH + 34), 296);   // 至少容纳 5 个菜单按钮
    if (isVisible() && !placedGeom_.isEmpty()) {
        // 已展开时同步窗口高度，位置保持上沿不变
        setFixedSize(placedGeom_.width(), shelfH_);
    }
    rebuild();   // 重建卡片并重新排布，尺寸立即生效
}

void ShelfWindow::setOpacityPercent(int pct)
{
    setWindowOpacity(qBound(20, pct, 100) / 100.0);
}

void ShelfWindow::setHideDelay(int ms)
{
    awayMs_ = ms;
}

void ShelfWindow::setShowDelay(int ms)
{
    edgeMs_ = qMax(0, ms);
}

void ShelfWindow::edgeTick()
{
    if (!hangImages_) {
        if (shown_) slideOut();
        const bool pass = !shown_ || !overInteractive();
        if (pass != passState_) {
            passState_ = pass;
            Win32::setMousePassthrough(windowHandle(), pass);
        }
        return;
    }
    const QPoint cur = Win32::cursorPos();
    const Win32::Display disp = Win32::screenAt(cur);
    const bool down = Win32::asyncKeyDown(0x01);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    const QRect b = disp.bounds;
    const bool nearTop = cur.x() >= b.left() && cur.x() < b.right()
        && cur.y() >= b.top() && cur.y() <= b.top() + 2;

    // 靠近窗口右上角的系统标题按钮时让路，避免挡住关闭按钮
    if ((shown_ || nearTop || avoidingCaption_) && !down
        && Win32::overCaptionButtons(windowHandle())) {
        edgeSince_ = -1;
        prevDown_ = down;
        if (shown_) { avoidingCaption_ = true; slideOut(); }
        return;
    }
    if (avoidingCaption_ && !down && !shown_) {
        avoidingCaption_ = false;
        if (cur.y() >= b.top() && cur.y() < b.top() + 220
            && cur.x() >= b.left() && cur.x() < b.right()
            && !Win32::foregroundFullscreen(windowHandle())) {
            setScreenGeom(b);
            slideIn(0);
        }
    }

    if (!nearTop) suppressEdge_ = false;
    // 在顶部区域按下鼠标（例如点最大化窗口标题栏）时不展开，并立即收起
    if (nearTop && down && !prevDown_ && !overInteractive()) {
        suppressEdge_ = true;
        if (shown_) slideOut();
    }
    prevDown_ = down;

    // 鼠标在屏幕顶边停留片刻 → 展开（可在托盘临时关闭）
    if (edgePopup_ && nearTop && !down && !suppressEdge_
        && !Win32::foregroundFullscreen(windowHandle())) {
        if (edgeSince_ < 0) edgeSince_ = now;
        else if (now - edgeSince_ >= edgeMs_ && (!shown_ || screenGeom_ != b)) {
            setScreenGeom(b);
            slideIn(0);
        }
    } else {
        edgeSince_ = -1;
    }

    if (shown_ && Win32::foregroundFullscreen(windowHandle()) && !overInteractive())
        slideOut();

    // 只在鼠标位于卡片/按钮上时接收点击，其余区域穿透到下层窗口
    const bool over = shown_ && overInteractive();
    const bool pass = !shown_ || !over;
    if (pass != passState_) {
        passState_ = pass;
        Win32::setMousePassthrough(windowHandle(), pass);
    }
    if (!shown_) return;

    const QPoint local = cur - pos();
    // 卡片交叠时只有最上层（最后创建）的那张响应悬停
    ShotCard *hovered = nullptr;
    if (over) {
        for (ShotCard *c : cards_) {
            if (QRect(c->mapTo(this, QPoint(0, 0)), c->size()).contains(local))
                hovered = c;
        }
    }
    for (ShotCard *c : cards_) c->setHovered(c == hovered);
    updateHoverPreview(hovered, down);

    const bool inside = geometry().contains(cur);
    if (inside) pinned_ = false;

    // 立即模式下，顶部呼出后的滑入动画尚未让窗口覆盖光标，此时不能立即收回
    const bool entering = nearTop || (anim_->state() == QAbstractAnimation::Running
                                      && !hideAfterAnim_);
    if (awayMs_ < 0 || (awayMs_ == 0 && entering) || inside || pinned_ || down
        || dragActive_ || holdOpen_ || QApplication::activePopupWidget() || now < peekUntil_) {
        awaySince_ = -1;
    } else if (awayMs_ == 0) {
        slideOut();
    } else if (awaySince_ < 0) {
        awaySince_ = now;
    } else if (now - awaySince_ > awayMs_) {
        slideOut();
    }
}

bool ShelfWindow::overInteractive() const
{
    if (!isVisible() || !hangImages_) return false;
    const QPoint local = Win32::cursorPos() - pos();
    if (!rect().contains(local)) return false;
    for (ShotCard *c : cards_) {
        if (c->isVisible()
            && QRect(c->mapTo(this, QPoint(0, 0)), c->size()).contains(local))
            return true;
    }
    for (QWidget *w : { static_cast<QWidget *>(basketBtn_),
                        static_cast<QWidget *>(textsBtn_),
                        static_cast<QWidget *>(recordingsBtn_),
                        static_cast<QWidget *>(colorHistoryBtn_),
                        static_cast<QWidget *>(settingsBtn_),
                        static_cast<QWidget *>(captureBtn_),
                        static_cast<QWidget *>(recordBtn_),
                        static_cast<QWidget *>(pickerBtn_),
                        static_cast<QWidget *>(hideBtn_) }) {
        if (w && w->isVisible()
            && QRect(w->mapTo(this, QPoint(0, 0)), w->size()).contains(local))
            return true;
    }
    return false;
}

void ShelfWindow::setScreenGeom(const QRect &geom)
{
    if (geom.isEmpty()) return;
    screenGeom_ = geom;
}

void ShelfWindow::placeOnScreen()
{
    QRect g = screenGeom_;
    if (g.isEmpty()) g = Win32::primaryScreen().bounds;
    setFixedSize(g.width(), shelfH_);
    if (!isVisible()) move(g.x(), g.top() - shelfH_ - 6);
    placedGeom_ = g;
}

void ShelfWindow::animateTo(const QPoint &dest, bool hideAfter)
{
    anim_->stop();
    hideAfterAnim_ = hideAfter;
    if (!isVisible()) {
        move(dest);
        if (hideAfter) hide();
        return;
    }
    anim_->setStartValue(pos());
    anim_->setEndValue(dest);
    anim_->start();
}

void ShelfWindow::slideIn(int peekMs)
{
    if (!hangImages_) return;
    if (peekMs > 0)
        peekUntil_ = QDateTime::currentMSecsSinceEpoch() + peekMs;

    QRect g = screenGeom_;
    if (g.isEmpty()) g = Win32::primaryScreen().bounds;

    if (shown_ && placedGeom_ == g) return;

    if (isVisible() && !placedGeom_.isNull() && placedGeom_ != g)
        hide();   // 换屏时直接重新滑入，避免宽度跳变

    shown_ = true;
    awaySince_ = -1;
    edgeSince_ = -1;
    placeOnScreen();
    if (!isVisible()) {
        move(g.x(), g.top() - shelfH_ - 6);
        show();
    }
    animateTo(QPoint(g.x(), g.top()), false);
    Win32::prepareOverlay(windowHandle());
}

void ShelfWindow::slideOut()
{
    if (!shown_) return;
    clearHoverPreview();
    hoveredCard_ = nullptr;
    shown_ = false;
    pinned_ = false;
    peekUntil_ = -1;
    awaySince_ = -1;
    emit retracted();
    const QRect g = placedGeom_.isEmpty() ? screenGeom_ : placedGeom_;
    animateTo(QPoint(g.x(), g.top() - shelfH_ - 6), true);
}

bool ShelfWindow::toggleShelf()
{
    if (!hangImages_) return false;
    if (shown_) {
        slideOut();
    } else {
        const QPoint c = Win32::cursorPos();
        setScreenGeom(Win32::screenAt(c).bounds);
        hide();                       // 确保换到鼠标所在屏
        placedGeom_ = QRect();
        slideIn(0);
        pinned_ = true;
        peekUntil_ = -1;
    }
    return shown_;
}

void ShelfWindow::forceHidden()
{
    clearHoverPreview();
    hoveredCard_ = nullptr;
    shown_ = false;
    pinned_ = false;
    peekUntil_ = -1;
    hideAfterAnim_ = false;
    anim_->stop();
    hide();
}

void ShelfWindow::rebuild()
{
    clearHoverPreview();
    hoveredCard_ = nullptr;
    for (ShotCard *c : cards_) {
        c->hide();
        c->deleteLater();
    }
    cards_.clear();

    const int count = hangImages_ ? gallery_->items.size() : 0;
    for (int i = 0; i < count; ++i) {
        ShotCard *card = makeCard(gallery_->items[i], i);
        card->setParent(container_);
        cards_.append(card);
    }

    layoutCards();
    updateBadges();
    update();
}

void ShelfWindow::layoutCards()
{
    if (!scroll_ || !container_) return;
    const int n = cards_.size();
    const int avail = qMax(200, scroll_->viewport()->width() - 4);

    // 少量卡片时正常平铺；图片一多或卡片变宽放不下时保持交叠，每张最多推进 150px，
    // 且整排宽度 = (n-1)*推进量 + 一张完整卡宽，必须据此反推才不会超宽
    int advance = ShotCard::cardW + 10;
    if (n > 7 || (n - 1) * advance + ShotCard::cardW > avail)
        advance = qBound(40, (avail - ShotCard::cardW) / qMax(1, n - 1), 150);

    int x = 2;
    for (ShotCard *c : cards_) {
        c->setGeometry(x, 2, ShotCard::cardW, ShotCard::cardH);
        c->show();
        x += advance;
    }
    // 交叠排布后整排都在可视区内，滚动位置归零，避免最左侧卡片被裁掉
    if (auto *bar = scroll_->horizontalScrollBar()) bar->setValue(0);
}

ShotCard *ShelfWindow::makeCard(const Gallery::ItemPtr &item, int index)
{
    auto *card = new ShotCard(gallery_, item, index, this);
    card->setTheme(theme_);
    card->installEventFilter(this);
    CaptureItem *raw = item.data();

    connect(card, &ShotCard::copyRequested, this, [this, raw, card]{
        card->flashCopied();
        emit copyRequested(raw);
    });
    connect(card, &ShotCard::openRequested, this, [this, raw]{ emit openRequested(raw); });
    connect(card, &ShotCard::editRequested, this, [this, raw]{ emit editRequested(raw); });
    connect(card, &ShotCard::trashRequested, this, [this, raw]{ emit trashRequested(raw); });
    connect(card, &ShotCard::saveRequested, this, [this, raw]{ emit saveRequested(raw); });
    connect(card, &ShotCard::locateRequested, this, [this, raw]{ emit locateRequested(raw); });
    connect(card, &ShotCard::dragActive, this, [this](bool active){
        dragActive_ = active;
        if (active) {
            awaySince_ = -1;
            clearHoverPreview();
        }
    });
    connect(card, &ShotCard::batchRequested, this, [this, raw](ShotCard::Batch b){
        int idx = -1;
        for (int i = 0; i < gallery_->items.size(); ++i)
            if (gallery_->items[i].data() == raw) { idx = i; break; }
        if (idx < 0) return;
        QVector<CaptureItem *> targets;
        const int n = gallery_->items.size();
        switch (b) {
        case ShotCard::BatchSelf:   targets.append(raw); break;
        case ShotCard::BatchLeft:   for (int i = 0; i < idx; ++i) targets.append(gallery_->items[i].data()); break;
        case ShotCard::BatchRight:  for (int i = idx + 1; i < n; ++i) targets.append(gallery_->items[i].data()); break;
        case ShotCard::BatchOthers: for (int i = 0; i < n; ++i) if (i != idx) targets.append(gallery_->items[i].data()); break;
        case ShotCard::BatchAll:    for (int i = 0; i < n; ++i) targets.append(gallery_->items[i].data()); break;
        }
        gallery_->removeMany(targets);
    });
    return card;
}

void ShelfWindow::refreshUiMode()
{
    // 工具按钮：图标按新模式重新生成，hover 底色同步
    if (basketBtn_) { basketBtn_->setIcon(glyphIcon(QStringLiteral("basket"))); basketBtn_->applyHoverStyle(); }
    if (textsBtn_) { textsBtn_->setIcon(glyphIcon(QStringLiteral("texts"))); textsBtn_->applyHoverStyle(); }
    if (recordingsBtn_) { recordingsBtn_->setIcon(glyphIcon(QStringLiteral("recordings"))); recordingsBtn_->applyHoverStyle(); }
    if (colorHistoryBtn_) { colorHistoryBtn_->setIcon(glyphIcon(QStringLiteral("colors"))); colorHistoryBtn_->applyHoverStyle(); }
    if (settingsBtn_) { settingsBtn_->setIcon(glyphIcon(QStringLiteral("gear"))); settingsBtn_->applyHoverStyle(); }
    if (captureBtn_) { captureBtn_->setIcon(glyphIcon(QStringLiteral("screenshot"))); captureBtn_->applyHoverStyle(); }
    if (recordBtn_) { recordBtn_->setIcon(glyphIcon(QStringLiteral("record"))); recordBtn_->applyHoverStyle(); }
    if (pickerBtn_) { pickerBtn_->setIcon(glyphIcon(QStringLiteral("picker"))); pickerBtn_->applyHoverStyle(); }
    if (hideBtn_) { hideBtn_->setIcon(glyphIcon(QStringLiteral("hide"))); hideBtn_->applyHoverStyle(); }
    if (preview_) preview_->update();
    update();   // dock / 空状态 / 卡片自绘颜色由 paintEvent 按 UiMode 重绘
}

void ShelfWindow::setTheme(const LineTheme &t)
{
    theme_ = t;
    for (ShotCard *c : cards_) c->setTheme(t);
    update();
}

bool ShelfWindow::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Wheel) {
        // 交叠排列后整排不再超宽，禁用滚轮横向滑动
        e->accept();
        return true;
    }
    // 窗口尺寸变化后，滚动区视口要等这一轮布局结束才有正确宽度，
    // 这里在视口真正改变大小时重排卡片，避免首次启动用旧的窄宽度算出过小的推进量
    if (scroll_ && o == scroll_->viewport() && e->type() == QEvent::Resize) {
        layoutCards();
    }
    return QWidget::eventFilter(o, e);
}

void ShelfWindow::wheelEvent(QWheelEvent *e)
{
    e->ignore();
}

void ShelfWindow::showEvent(QShowEvent *)
{
    Win32::prepareOverlay(windowHandle());
    // 默认让整条绳子穿透到桌面；鼠标压到卡片或按钮时 edgeTick 会立即改为可点击
    Win32::setMousePassthrough(windowHandle(), true);
    passState_ = true;
}

void ShelfWindow::resizeEvent(QResizeEvent *)
{
    layoutCards();
    update();
}

void ShelfWindow::paintEvent(QPaintEvent *)
{
    if (!hangImages_) return;   // 关闭挂图时连绳子本身也不绘制
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // 绳子：透明底，不遮挡桌面；轻微下垂更像真的挂绳
    const qreal ropeY = 30;
    const qreal x1 = 26;
    const qreal x2 = width() - 24;
    const qreal w = qMax<qreal>(2.4, theme_.ropeWidth);
    const qreal sag = qMin<qreal>(10.0, qMax<qreal>(3.0, (x2 - x1) * 0.008));

    QPainterPath rope;
    rope.moveTo(x1, ropeY);
    rope.quadTo((x1 + x2) / 2.0, ropeY + sag * 2.0, x2, ropeY);

    // 落影、绳身、顶部高光
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(16, 24, 38, 34), w + 1.8, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(rope.translated(0, 2.2));
    p.setPen(QPen(theme_.ropeColor, w, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(rope);
    p.setPen(QPen(theme_.ropeHighlight, qMax<qreal>(1.0, w / 2.4), Qt::SolidLine, Qt::RoundCap));
    p.drawPath(rope.translated(0, -0.9));

    // 左端的小钉（右端由工具托板的吊绳收尾）
    p.setPen(Qt::NoPen);
    p.setBrush(theme_.ropeColor.darker(125));
    p.drawEllipse(QPointF(x1, ropeY), 3.2, 3.2);
    p.setBrush(QColor(255, 255, 255, 110));
    p.drawEllipse(QPointF(x1 - 0.7, ropeY - 0.9), 1.2, 1.2);

    // 右侧工具托板：用一根短绳吊在绳子下方
    if (hideBtn_) {
        QRect dock = dockRect();
        if (!dock.isNull()) {
            dock.adjust(-6, -8, 6, 8);

            const qreal cx = dock.center().x();
        p.setPen(QPen(theme_.ropeColor, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx, ropeY + 1.0), QPointF(cx, dock.top() + 2));
        p.setPen(Qt::NoPen);
        p.setBrush(theme_.ropeColor.darker(125));
        p.drawEllipse(QPointF(cx, ropeY + 1.0), 2.8, 2.8);

        for (int i = 7; i >= 1; --i) {
            QColor c(18, 26, 42);
            c.setAlpha((8 - i) + 2);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawRoundedRect(QRectF(dock).adjusted(-i * 0.6, -i * 0.4 + 2, i * 0.6, i * 0.7 + 2),
                              14 + i, 14 + i);
        }
        QLinearGradient dockFill(QPointF(dock.left(), dock.top()), QPointF(dock.left(), dock.bottom()));
        if (UiMode::isDark()) {
            dockFill.setColorAt(0.0, QColor(32, 36, 44, 248));
            dockFill.setColorAt(1.0, QColor(38, 43, 54, 240));
        } else {
            dockFill.setColorAt(0.0, QColor(255, 255, 255, 248));
            dockFill.setColorAt(1.0, QColor(246, 249, 253, 240));
        }
        p.setBrush(dockFill);
        p.setPen(QPen(UiMode::color("#E3E8F0", "#3A414F"), 1));
        p.drawRoundedRect(QRectF(dock), 14, 14);
        p.setBrush(QColor(255, 255, 255, UiMode::isDark() ? 40 : 130));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(dock.left() + 8, dock.top() + 2.5, dock.width() - 16, 2), 1, 1);
        }
    }

    // 空状态提示卡片（关闭挂图时不显示）
    if (cards_.isEmpty() && hangImages_) {
        const QRect area = scroll_->geometry();

        QFont titleFont = font();
        titleFont.setPixelSize(17);
        titleFont.setBold(true);
        QFont descFont = font();
        descFont.setPixelSize(14);

        const QString desc = tr("截图或复制图片后，会自动挂到这里");

        // 文案长度随语言变化很大（英文明显更长）：按实际文字宽度决定卡片宽度，
        // 避免居中对齐时被裁掉两端；最宽 372，可用宽度不足时再收缩。
        const int need = QFontMetrics(descFont).horizontalAdvance(desc);
        const qreal cw = qMin<qreal>(qMax<qreal>(372, need + 56),
                                     qMax<qreal>(220, area.width() - 40));
        const QRectF hint(area.left() + (area.width() - cw) / 2.0, 58, cw, 76);

        for (int i = 6; i >= 1; --i) {
            QColor c(18, 26, 42);
            c.setAlpha((7 - i) + 2);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawRoundedRect(hint.adjusted(-i * 0.7, -i * 0.4 + 3, i * 0.7, i * 0.9 + 3),
                              16 + i * 0.6, 16 + i * 0.6);
        }
        p.setBrush(UiMode::isDark() ? QColor(38, 43, 54, 246) : QColor(255, 255, 255, 246));
        p.setPen(QPen(UiMode::color("#DFE5EE", "#3A414F"), 1));
        p.drawRoundedRect(hint, 16, 16);

        p.setFont(titleFont);
        p.setPen(UiMode::color("#2B3240", "#E8ECF4"));
        p.drawText(QRectF(hint.left(), hint.top() + 15, hint.width(), 20),
                   Qt::AlignHCenter | Qt::AlignVCenter, tr("当前没有图片"));

        p.setFont(descFont);
        p.setPen(UiMode::color("#6E7886", "#9AA5B8"));
        p.drawText(QRectF(hint.left(), hint.top() + 40, hint.width(), 18),
                   Qt::AlignHCenter | Qt::AlignVCenter, desc);
    }
}
