#include "colorpicker.h"

#include "clipboard.h"
#include "themes.h"
#include "win32.h"

#include <QCloseEvent>
#include <QCursor>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

namespace {
constexpr int kMagnifierCells = 13;
constexpr qreal kMagnifierSize = 184.0;
constexpr int kColorResultWidth = 272;
constexpr int kColorResultHeight = 224;
}

ColorPickerOverlay::ColorPickerOverlay(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);

    trackTimer_ = new QTimer(this);
    trackTimer_->setInterval(16);
    connect(trackTimer_, &QTimer::timeout, this, &ColorPickerOverlay::refreshCursor);
}

void ColorPickerOverlay::captureScreens()
{
    struct ScreenSource {
        QScreen *screen = nullptr;
        QRect qtLogical;
        QRect physical;
        QImage image;
        qreal ratioX = 1.0;
        qreal ratioY = 1.0;
    };

    const QList<QScreen *> screens = QGuiApplication::screens();
    QVector<ScreenSource> sources;
    QRect physUnion;
    bool first = true;
    for (QScreen *screen : screens) {
        if (!screen) continue;
        const QRect qtLogical = screen->geometry();
        const QPixmap pixmap = screen->grabWindow(0);
        const QImage image = pixmap.isNull() ? QImage() : pixmap.toImage();

        QRect physical = Win32::monitorPhysicalRect(screen);
        if (physical.isEmpty() || physical.width() <= 0 || physical.height() <= 0) {
            const qreal fallback = qMax<qreal>(1.0, screen->devicePixelRatio());
            physical = QRect(qtLogical.left(), qtLogical.top(),
                             qRound(qtLogical.width() * fallback),
                             qRound(qtLogical.height() * fallback));
        }
        if (physical.isEmpty()) continue;

        qreal ratioX = qtLogical.width() > 0
            ? qreal(physical.width()) / qtLogical.width()
            : qMax<qreal>(1.0, screen->devicePixelRatio());
        qreal ratioY = qtLogical.height() > 0
            ? qreal(physical.height()) / qtLogical.height()
            : qMax<qreal>(1.0, screen->devicePixelRatio());
        if (ratioX <= 0) ratioX = 1.0;
        if (ratioY <= 0) ratioY = 1.0;

        physUnion = first ? physical : physUnion.united(physical);
        first = false;
        sources.append({ screen, qtLogical, physical, image, ratioX, ratioY });
    }
    if (first) {
        physUnion = QRect(0, 0, 1280, 800);
        sources.append({ QGuiApplication::primaryScreen(), QRect(0, 0, 1280, 800),
                         physUnion, QImage(), 1.0, 1.0 });
    }

    // 按物理像素拼桌面，窗口逻辑坐标按主屏 DPR 归一化，消除不同 DPI 屏幕
    // 在 Qt 逻辑坐标中的空隙 / 重叠。
    qreal anchorScale = 1.0;
    if (QScreen *primary = QGuiApplication::primaryScreen())
        anchorScale = qMax<qreal>(1.0, primary->devicePixelRatio());
    if (anchorScale <= 0.0) anchorScale = 1.0;

    const int normW = qMax(1, qRound(physUnion.width() / anchorScale));
    const int normH = qMax(1, qRound(physUnion.height() / anchorScale));
    virtualGeometry_ = QRect(qRound(physUnion.left() / anchorScale),
                             qRound(physUnion.top() / anchorScale),
                             normW, normH);
    physicalDesktop_ = physUnion;
    screenLayouts_.clear();
    for (const ScreenSource &source : sources) {
        ScreenLayout layout;
        layout.screen = source.screen;
        layout.qtLogical = source.qtLogical;
        layout.physical = source.physical;
        layout.ratioX = source.ratioX;
        layout.ratioY = source.ratioY;
        screenLayouts_.append(layout);
    }

    desktop_ = QImage(physUnion.size(), QImage::Format_ARGB32_Premultiplied);
    desktop_.setDevicePixelRatio(1.0);
    desktop_.fill(Qt::black);
    QPainter painter(&desktop_);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (const ScreenSource &source : sources) {
        if (source.image.isNull()) continue;
        const QRect target = source.physical.translated(-physUnion.topLeft());
        painter.drawImage(target, source.image, QRectF(source.image.rect()));
    }

    pixelScaleX_ = qreal(desktop_.width()) / qMax(1, normW);
    pixelScaleY_ = qreal(desktop_.height()) / qMax(1, normH);
}

QPointF ColorPickerOverlay::qtLogicalPointToLocal(const QPointF &qt) const
{
    if (screenLayouts_.isEmpty())
        return qt - QPointF(virtualGeometry_.topLeft());
    const ScreenLayout *hit = nullptr;
    for (const ScreenLayout &layout : screenLayouts_) {
        if (QRectF(layout.qtLogical).contains(qt)) { hit = &layout; break; }
    }
    if (!hit) {
        qreal best = 1e30;
        for (const ScreenLayout &layout : screenLayouts_) {
            const QRectF r(layout.qtLogical);
            const QPointF clamped(qBound(r.left(), qt.x(), r.right()),
                                  qBound(r.top(), qt.y(), r.bottom()));
            const qreal d = qAbs(clamped.x() - qt.x()) + qAbs(clamped.y() - qt.y());
            if (d < best) { best = d; hit = &layout; }
        }
    }
    if (!hit) return qt - QPointF(virtualGeometry_.topLeft());
    const qreal px = hit->physical.left() + (qt.x() - hit->qtLogical.left()) * hit->ratioX;
    const qreal py = hit->physical.top() + (qt.y() - hit->qtLogical.top()) * hit->ratioY;
    return QPointF((px - physicalDesktop_.left()) / pixelScaleX_,
                   (py - physicalDesktop_.top()) / pixelScaleY_);
}

void ColorPickerOverlay::start()
{
    finished_ = false;
    captureScreens();
    setGeometry(virtualGeometry_);
    cursorLocal_ = qtLogicalPointToLocal(QCursor::pos());
    hasCursor_ = true;
    show();
    raise();
    activateWindow();
    setFocus();
    grabMouse();
    trackTimer_->start();
    update();
}

void ColorPickerOverlay::refreshCursor()
{
    if (!isVisible() || finished_) return;
    const QPoint local = qtLogicalPointToLocal(QCursor::pos()).toPoint();
    if (!rect().contains(local)) return;
    if (qRound(cursorLocal_.x()) == local.x()
        && qRound(cursorLocal_.y()) == local.y()) return;
    cursorLocal_ = QPointF(local);
    hasCursor_ = true;
    update();
}

QPoint ColorPickerOverlay::pixelAt(const QPointF &localPos) const
{
    if (desktop_.isNull()) return QPoint();
    const int px = qBound(0, qRound(localPos.x() * pixelScaleX_), desktop_.width() - 1);
    const int py = qBound(0, qRound(localPos.y() * pixelScaleY_), desktop_.height() - 1);
    return QPoint(px, py);
}

QColor ColorPickerOverlay::colorAt(const QPointF &localPos) const
{
    const QPoint pixel = pixelAt(localPos);
    return desktop_.isNull() ? QColor() : desktop_.pixelColor(pixel);
}

QRectF ColorPickerOverlay::magnifierPanelRect() const
{
    const qreal panelW = kMagnifierSize + 20.0;
    const qreal panelH = kMagnifierSize + 108.0;
    qreal x = cursorLocal_.x() + 28.0;
    qreal y = cursorLocal_.y() + 28.0;
    const QRectF bounds(rect());
    if (x + panelW > bounds.right() - 12.0)
        x = cursorLocal_.x() - panelW - 28.0;
    if (y + panelH > bounds.bottom() - 12.0)
        y = cursorLocal_.y() - panelH - 28.0;
    x = qBound(bounds.left() + 12.0, x, qMax(bounds.left() + 12.0, bounds.right() - panelW - 12.0));
    y = qBound(bounds.top() + 12.0, y, qMax(bounds.top() + 12.0, bounds.bottom() - panelH - 12.0));
    return QRectF(x, y, panelW, panelH);
}

void ColorPickerOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (desktop_.isNull()) return;

    p.drawImage(QRectF(rect()), desktop_, QRectF(desktop_.rect()));

    const QPointF cursor = hasCursor_ ? cursorLocal_ : QPointF(rect().center());
    const QPoint pixel = pixelAt(cursor);
    const QColor color = desktop_.pixelColor(pixel);
    const QRectF panel = magnifierPanelRect();

    // 面板投影
    for (int i = 8; i >= 1; --i) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(5, 10, 18, 10 + (8 - i) * 3));
        p.drawRoundedRect(panel.adjusted(-i * 0.6, -i * 0.45 + 5, i * 0.6, i * 0.9 + 5),
                          18 + i * 0.5, 18 + i * 0.5);
    }

    const QColor surface = UiMode::isDark() ? QColor("#202A3A") : QColor("#FFFFFF");
    const QColor border = UiMode::isDark() ? QColor("#42516A") : QColor("#D8E2F0");
    const QColor text = UiMode::isDark() ? QColor("#EDF4FF") : QColor("#172337");
    const QColor muted = UiMode::isDark() ? QColor("#9FADBF") : QColor("#6B788A");
    p.setPen(QPen(border, 1));
    p.setBrush(surface);
    p.drawRoundedRect(panel, 18, 18);

    const QRectF mag(panel.left() + (panel.width() - kMagnifierSize) / 2.0,
                     panel.top() + 16, kMagnifierSize, kMagnifierSize);
    QPainterPath magClip;
    magClip.addRoundedRect(mag, 12, 12);
    p.save();
    p.setClipPath(magClip);
    const qreal cell = kMagnifierSize / kMagnifierCells;
    const int radius = kMagnifierCells / 2;
    for (int row = 0; row < kMagnifierCells; ++row) {
        for (int col = 0; col < kMagnifierCells; ++col) {
            const int sx = qBound(0, pixel.x() + col - radius, desktop_.width() - 1);
            const int sy = qBound(0, pixel.y() + row - radius, desktop_.height() - 1);
            p.fillRect(QRectF(mag.left() + col * cell, mag.top() + row * cell, cell + 0.3, cell + 0.3),
                       desktop_.pixelColor(sx, sy));
        }
    }
    p.restore();
    p.setPen(QPen(UiMode::isDark() ? QColor("#4A5A74") : QColor("#C9D5E6"), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(mag, 12, 12);

    // 放大镜中心准星
    const QPointF center = mag.center();
    const QRectF centerCell(center.x() - cell / 2.0, center.y() - cell / 2.0, cell, cell);
    p.setPen(QPen(Accent::base(), 2.2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(centerCell);

    // 当前颜色块与数值
    const QRectF swatch(panel.left() + 16, mag.bottom() + 14, 44, 44);
    p.setPen(QPen(border, 1));
    p.setBrush(color);
    p.drawRoundedRect(swatch, 11, 11);
    QFont valueFont = font();
    valueFont.setPixelSize(16);
    valueFont.setBold(true);
    valueFont.setFamily(QStringLiteral("Consolas"));
    p.setFont(valueFont);
    p.setPen(text);
    const QString hex = color.name(QColor::HexRgb).toUpper();
    p.drawText(QRectF(swatch.right() + 12, swatch.top() + 1, panel.right() - swatch.right() - 24, 22),
               Qt::AlignLeft | Qt::AlignVCenter, hex);
    QFont rgbFont = font();
    rgbFont.setPixelSize(12);
    p.setFont(rgbFont);
    p.setPen(muted);
    p.drawText(QRectF(swatch.right() + 12, swatch.top() + 23, panel.right() - swatch.right() - 24, 18),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("RGB %1, %2, %3").arg(color.red()).arg(color.green()).arg(color.blue()));

    QFont tipFont = font();
    tipFont.setPixelSize(11);
    p.setFont(tipFont);
    p.setPen(muted);
    p.drawText(QRectF(panel.left() + 16, panel.bottom() - 27, panel.width() - 32, 18),
               Qt::AlignCenter, tr("单击复制颜色 · Esc / 右键取消"));

    // 光标处的十字准线
    p.setPen(QPen(QColor(5, 10, 18, 150), 3.0));
    p.drawLine(QPointF(cursor.x() - 12, cursor.y()), QPointF(cursor.x() - 3, cursor.y()));
    p.drawLine(QPointF(cursor.x() + 3, cursor.y()), QPointF(cursor.x() + 12, cursor.y()));
    p.drawLine(QPointF(cursor.x(), cursor.y() - 12), QPointF(cursor.x(), cursor.y() - 3));
    p.drawLine(QPointF(cursor.x(), cursor.y() + 3), QPointF(cursor.x(), cursor.y() + 12));
    p.setPen(QPen(QColor(255, 255, 255, 235), 1.3));
    p.drawLine(QPointF(cursor.x() - 10, cursor.y()), QPointF(cursor.x() - 3, cursor.y()));
    p.drawLine(QPointF(cursor.x() + 3, cursor.y()), QPointF(cursor.x() + 10, cursor.y()));
    p.drawLine(QPointF(cursor.x(), cursor.y() - 10), QPointF(cursor.x(), cursor.y() - 3));
    p.drawLine(QPointF(cursor.x(), cursor.y() + 3), QPointF(cursor.x(), cursor.y() + 10));
}

void ColorPickerOverlay::mouseMoveEvent(QMouseEvent *event)
{
    cursorLocal_ = event->position();
    hasCursor_ = true;
    update();
}

void ColorPickerOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        cancelPick();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        cursorLocal_ = event->position();
        hasCursor_ = true;
        update();
        const QColor picked = colorAt(cursorLocal_);
        if (!picked.isValid()) return;
        finishPick(picked, event->globalPosition().toPoint());
    }
}

void ColorPickerOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        cancelPick();
        return;
    }
    QWidget::keyPressEvent(event);
}

void ColorPickerOverlay::finishPick(const QColor &color, const QPoint &globalPos)
{
    finished_ = true;
    if (trackTimer_) trackTimer_->stop();
    releaseMouse();
    hide();
    emit colorPicked(color, globalPos);
    close();
}

void ColorPickerOverlay::cancelPick()
{
    finished_ = true;
    if (trackTimer_) trackTimer_->stop();
    releaseMouse();
    hide();
    emit cancelled();
    close();
}

void ColorPickerOverlay::closeEvent(QCloseEvent *event)
{
    if (!finished_) {
        finished_ = true;
        if (trackTimer_) trackTimer_->stop();
        releaseMouse();
        emit cancelled();
    }
    QWidget::closeEvent(event);
}

// =====================================================================
//  ColorPickerResult — 取色完成后显示在屏幕右下角的可拖动结果卡片
// =====================================================================
ColorPickerResult::ColorPickerResult(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 14, 14, 14);
    outer->setSpacing(0);
    setFixedSize(kColorResultWidth, kColorResultHeight);

    card_ = new QFrame(this);
    card_->setObjectName(QStringLiteral("colorResultCard"));
    card_->setAttribute(Qt::WA_StyledBackground, true);
    card_->installEventFilter(this);
    outer->addWidget(card_);

    auto *shadow = new QGraphicsDropShadowEffect(card_);
    shadow->setBlurRadius(28);
    shadow->setOffset(0, 8);
    shadow->setColor(QColor(8, 18, 34, UiMode::isDark() ? 130 : 54));
    card_->setGraphicsEffect(shadow);

    auto *layout = new QVBoxLayout(card_);
    layout->setContentsMargins(20, 17, 20, 18);
    layout->setSpacing(14);

    auto *head = new QHBoxLayout;
    head->setContentsMargins(0, 0, 0, 0);
    head->setSpacing(8);
    auto *title = new QLabel(tr("取色结果"), card_);
    title->setObjectName(QStringLiteral("colorResultTitle"));
    title->installEventFilter(this);
    head->addWidget(title);
    head->addStretch(1);
    auto *close = new QPushButton(QStringLiteral("×"), card_);
    close->setObjectName(QStringLiteral("colorResultClose"));
    close->setFixedSize(28, 28);
    close->setCursor(Qt::PointingHandCursor);
    close->setToolTip(tr("关闭"));
    connect(close, &QPushButton::clicked, this, &QWidget::close);
    head->addWidget(close);
    layout->addLayout(head);

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(14);
    swatch_ = new QLabel(card_);
    swatch_->setObjectName(QStringLiteral("colorResultSwatch"));
    swatch_->setFixedSize(62, 62);
    swatch_->installEventFilter(this);
    body->addWidget(swatch_);

    auto *values = new QVBoxLayout;
    values->setContentsMargins(0, 0, 0, 0);
    values->setSpacing(3);
    hexValue_ = new QLabel(card_);
    hexValue_->setObjectName(QStringLiteral("colorResultHex"));
    hexValue_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    hexValue_->installEventFilter(this);
    values->addWidget(hexValue_);
    rgbValue_ = new QLabel(card_);
    rgbValue_->setObjectName(QStringLiteral("colorResultRgb"));
    rgbValue_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rgbValue_->installEventFilter(this);
    values->addWidget(rgbValue_);
    body->addLayout(values, 1);
    layout->addLayout(body);

    auto *actions = new QHBoxLayout;
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(12);
    hexCopy_ = new QPushButton(tr("复制 HEX"), card_);
    rgbCopy_ = new QPushButton(tr("复制 RGB"), card_);
    for (QPushButton *button : { hexCopy_, rgbCopy_ }) {
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedSize(96, 37);
        actions->addWidget(button, 0);
    }
    layout->addLayout(actions);
    connect(hexCopy_, &QPushButton::clicked, this, [this]{
        copyValue(hex_, hexCopy_);
    });
    connect(rgbCopy_, &QPushButton::clicked, this, [this]{
        copyValue(rgb_, rgbCopy_);
    });
}

void ColorPickerResult::applyStyle()
{
    const QString surface = UiMode::pick("#FFFFFF", "#222B3A");
    const QString border = UiMode::pick("#D9E2EF", "#3C4960");
    const QString text = UiMode::pick("#172337", "#EEF4FF");
    const QString muted = UiMode::pick("#69788D", "#9DABC0");
    card_->setStyleSheet(QStringLiteral(
        "QFrame#colorResultCard{background:%1;border:1px solid %2;border-radius:17px;}"
        "QLabel#colorResultTitle{color:%3;font-size:15px;font-weight:750;background:transparent;}"
        "QLabel#colorResultHex{color:%3;font-family:Consolas,'Cascadia Mono',monospace;"
        "font-size:17px;font-weight:750;background:transparent;}"
        "QLabel#colorResultRgb{color:%4;font-size:12.5px;background:transparent;}")
        .arg(surface, border, text, muted));
    swatch_->setStyleSheet(QStringLiteral(
        "QLabel#colorResultSwatch{border:2px solid %1;border-radius:15px;background:%2;}")
        .arg(border, hex_));

    const QString closeStyle = QStringLiteral(
        "QPushButton{background:transparent;border:0;border-radius:14px;color:%1;"
        "font-size:20px;font-weight:500;padding:0;}"
        "QPushButton:hover{background:#E5484D;color:#FFFFFF;}"
        "QPushButton:pressed{background:#D83E44;color:#FFFFFF;}")
        .arg(muted);
    for (QPushButton *button : card_->findChildren<QPushButton *>()) {
        if (button->objectName() == QLatin1String("colorResultClose"))
            button->setStyleSheet(closeStyle);
    }

    const QString primary = QStringLiteral(
        "QPushButton{border-radius:10px;background:%1;border:1px solid %1;"
        "color:#FFFFFF;font-size:13px;font-weight:700;padding:0 6px;}"
        "QPushButton:hover{background:%2;border-color:%2;}"
        "QPushButton:pressed{background:%3;border-color:%3;}")
        .arg(Accent::hex(), Accent::base().darker(110).name(),
             Accent::base().darker(122).name());
    const QString secondary = QStringLiteral(
        "QPushButton{border-radius:10px;background:%1;border:1px solid %2;"
        "color:%3;font-size:13px;font-weight:650;padding:0 6px;}"
        "QPushButton:hover{background:%4;border-color:%5;}"
        "QPushButton:pressed{background:%6;border-color:%5;}")
        .arg(UiMode::pick("#F5F8FC", "#293446"), border, text,
             UiMode::pick("#ECF2FA", "#303C51"), Accent::hex(),
             UiMode::pick("#E8EEF7", "#242F41"));
    if (hexCopy_) hexCopy_->setStyleSheet(primary);
    if (rgbCopy_) rgbCopy_->setStyleSheet(secondary);
}

void ColorPickerResult::copyValue(const QString &value, QPushButton *button)
{
    Clip::writeText(value);
    emit valueCopied(value);
    if (!button) return;
    const QString original = button == hexCopy_ ? tr("复制 HEX") : tr("复制 RGB");
    button->setText(tr("已复制"));
    QTimer::singleShot(900, this, [button, original]{
        if (button) button->setText(original);
    });
}

void ColorPickerResult::positionAtCorner(const QPoint &globalAnchor)
{
    QScreen *screen = QGuiApplication::screenAt(globalAnchor);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect available = screen->availableGeometry();
    resize(kColorResultWidth, kColorResultHeight);
    move(available.right() - width() - 18, available.bottom() - height() - 18);
}

void ColorPickerResult::showColor(const QColor &color, const QPoint &globalAnchor)
{
    lastColor_ = color;
    lastAnchor_ = globalAnchor;
    hex_ = color.name(QColor::HexRgb).toUpper();
    rgb_ = QStringLiteral("rgb(%1, %2, %3)")
        .arg(color.red()).arg(color.green()).arg(color.blue());
    hexValue_->setText(hex_);
    rgbValue_->setText(rgb_);
    applyStyle();
    resize(kColorResultWidth, kColorResultHeight);
    positionAtCorner(globalAnchor);
    show();
    raise();
    card_->update();
    swatch_->update();
    update();
    repaint();
    QTimer::singleShot(0, this, [this]{
        if (!isVisible()) return;
        card_->update();
        swatch_->update();
        update();
        raise();
    });
}

void ColorPickerResult::reopen()
{
    if (!hasColor()) return;
    resize(kColorResultWidth, kColorResultHeight);
    show();
    raise();
    card_->update();
    swatch_->update();
    update();
}

bool ColorPickerResult::hasColor() const
{
    return lastColor_.isValid();
}

bool ColorPickerResult::eventFilter(QObject *watched, QEvent *event)
{
    const bool dragSurface = watched == card_ || watched == swatch_
        || (watched == hexValue_) || (watched == rgbValue_)
        || (qobject_cast<QLabel *>(watched)
            && static_cast<QLabel *>(watched)->objectName() == QLatin1String("colorResultTitle"));
    if (dragSurface && event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            dragging_ = true;
            dragOffset_ = Win32::nativeWindowDragOffset(this);
            return true;
        }
    } else if (dragSurface && event->type() == QEvent::MouseMove && dragging_) {
        Win32::moveWindowToCursor(this, dragOffset_);
        return true;
    } else if (dragSurface && event->type() == QEvent::MouseButtonRelease) {
        dragging_ = false;
    }
    return QWidget::eventFilter(watched, event);
}

void ColorPickerResult::closeEvent(QCloseEvent *event)
{
    emit closed();
    QWidget::closeEvent(event);
}
