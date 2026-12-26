#include "record.h"

#include "audiocapture.h"
#include "state.h"
#include "themes.h"
#include "win32.h"

#include <QAbstractButton>
#include <QCursor>
#include <QEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QTimer>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace {

constexpr int kMinSelection = 8;
constexpr int kHandleSize = 9;
constexpr int kFrameBorder = 2;

// 录制控制条不进入录屏画面（Windows 10 2004+ 支持；不支持时忽略）
void excludeFromCapture(QWidget *widget)
{
    if (!widget) return;
    SetWindowDisplayAffinity(reinterpret_cast<HWND>(widget->winId()),
                             WDA_EXCLUDEFROMCAPTURE);
}

QString formatDuration(qint64 ms)
{
    const qint64 seconds = qMax<qint64>(0, ms) / 1000;
    const qint64 h = seconds / 3600;
    const qint64 m = (seconds % 3600) / 60;
    const qint64 s = seconds % 60;
    if (h > 0) {
        return QStringLiteral("%1:%2:%3").arg(h)
            .arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'));
}

// 控制条上的圆形图标按钮
class BarButton : public QAbstractButton
{
public:
    enum Kind { Pause, Play, Stop, Cancel };

    explicit BarButton(Kind kind, QWidget *parent = nullptr)
        : QAbstractButton(parent), kind_(kind)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(30, 30);
    }

    void setKind(Kind kind)
    {
        if (kind_ == kind) return;
        kind_ = kind;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF circle = QRectF(rect()).adjusted(1, 1, -1, -1);
        if (underMouse()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 34));
            p.drawEllipse(circle);
        }
        const QPointF c = circle.center();
        p.setPen(Qt::NoPen);
        if (kind_ == Stop) {
            p.setBrush(QColor("#FF5A5F"));
            p.drawRoundedRect(QRectF(c.x() - 6, c.y() - 6, 12, 12), 2.4, 2.4);
        } else if (kind_ == Cancel) {
            p.setPen(QPen(QColor(240, 245, 255), 1.9, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(c.x() - 5, c.y() - 5), QPointF(c.x() + 5, c.y() + 5));
            p.drawLine(QPointF(c.x() - 5, c.y() + 5), QPointF(c.x() + 5, c.y() - 5));
        } else if (kind_ == Pause) {
            p.setBrush(QColor(240, 245, 255));
            p.drawRoundedRect(QRectF(c.x() - 5.5, c.y() - 6, 4, 12), 1.4, 1.4);
            p.drawRoundedRect(QRectF(c.x() + 1.5, c.y() - 6, 4, 12), 1.4, 1.4);
        } else {
            p.setBrush(QColor(240, 245, 255));
            QPainterPath triangle;
            triangle.moveTo(c.x() - 4.5, c.y() - 6.5);
            triangle.lineTo(c.x() + 7, c.y());
            triangle.lineTo(c.x() - 4.5, c.y() + 6.5);
            triangle.closeSubpath();
            p.drawPath(triangle);
        }
    }

private:
    Kind kind_;
};

// 录屏选区工具栏上的声音开关（扬声器 / 麦克风）：关掉时图标变暗并划一道斜杠
class AudioToggle : public QAbstractButton
{
public:
    enum Kind { Speaker, Microphone };

    explicit AudioToggle(Kind kind, QWidget *parent = nullptr)
        : QAbstractButton(parent), kind_(kind)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(32, 30);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF body = QRectF(rect()).adjusted(1, 1, -1, -1);
        const bool on = isChecked() && isEnabled();

        if (on) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 34));
            p.drawRoundedRect(body, 8, 8);
        } else if (underMouse() && isEnabled()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 16));
            p.drawRoundedRect(body, 8, 8);
        }

        const QColor ink = isEnabled() ? QColor(255, 255, 255, on ? 235 : 120)
                                       : QColor(255, 255, 255, 55);
        p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.translate((width() - 18) / 2.0, (height() - 18) / 2.0);

        if (kind_ == Speaker) {
            QPainterPath speaker;
            speaker.moveTo(2.6, 6.6);
            speaker.lineTo(5.6, 6.6);
            speaker.lineTo(9.2, 3.4);
            speaker.lineTo(9.2, 14.6);
            speaker.lineTo(5.6, 11.4);
            speaker.lineTo(2.6, 11.4);
            speaker.closeSubpath();
            p.drawPath(speaker);
            p.drawArc(QRectF(9.0, 5.2, 5.0, 7.6), -60 * 16, 120 * 16);
            p.drawArc(QRectF(10.4, 3.2, 6.8, 11.6), -55 * 16, 110 * 16);
        } else {
            p.drawRoundedRect(QRectF(6.6, 2.2, 4.8, 8.2), 2.4, 2.4);
            p.drawArc(QRectF(4.2, 6.2, 9.6, 7.2), 180 * 16, 180 * 16);
            p.drawLine(QPointF(9.0, 12.8), QPointF(9.0, 15.2));
            p.drawLine(QPointF(6.4, 15.2), QPointF(11.6, 15.2));
        }

        if (!on) {
            p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(2.0, 2.0), QPointF(16.0, 16.0));
        }
    }

private:
    Kind kind_;
};

} // namespace

// =====================================================================
//  RecordOverlay — 选择录制区域
// =====================================================================
RecordOverlay::RecordOverlay(StateStore *store, QWidget *parent)
    : QWidget(parent)
{
    store_ = store;
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
    setWindowTitle(tr("录屏"));

    captureScreens();
    setGeometry(virtualGeometry_);
    buildBar();
    updateAutoWindow();
}

void RecordOverlay::captureScreens()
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
    pixelScale_ = qMax(pixelScaleX_, pixelScaleY_);
}

QPointF RecordOverlay::localPointToQtLogical(const QPointF &local) const
{
    if (screenLayouts_.isEmpty())
        return local + QPointF(virtualGeometry_.topLeft());
    const QPointF phys(physicalDesktop_.left() + local.x() * pixelScaleX_,
                       physicalDesktop_.top() + local.y() * pixelScaleY_);
    const QPoint ip = phys.toPoint();
    const ScreenLayout *hit = nullptr;
    for (const ScreenLayout &layout : screenLayouts_) {
        if (layout.physical.contains(ip)) { hit = &layout; break; }
    }
    if (!hit) {
        qreal best = 1e30;
        for (const ScreenLayout &layout : screenLayouts_) {
            const QRect r = layout.physical;
            const QPoint clamped(qBound(r.left(), ip.x(), r.right()),
                                 qBound(r.top(), ip.y(), r.bottom()));
            const qreal d = qAbs(clamped.x() - ip.x()) + qAbs(clamped.y() - ip.y());
            if (d < best) { best = d; hit = &layout; }
        }
    }
    if (!hit) return local + QPointF(virtualGeometry_.topLeft());
    return QPointF(hit->qtLogical.left() + (phys.x() - hit->physical.left()) / hit->ratioX,
                   hit->qtLogical.top() + (phys.y() - hit->physical.top()) / hit->ratioY);
}

QRect RecordOverlay::localRectToQtLogical(const QRect &local) const
{
    if (screenLayouts_.isEmpty())
        return local.translated(virtualGeometry_.topLeft());
    const qreal px0 = physicalDesktop_.left() + local.left() * pixelScaleX_;
    const qreal py0 = physicalDesktop_.top() + local.top() * pixelScaleY_;
    const qreal px1 = physicalDesktop_.left() + (local.left() + local.width()) * pixelScaleX_;
    const qreal py1 = physicalDesktop_.top() + (local.top() + local.height()) * pixelScaleY_;
    const QRectF physRect(px0, py0, px1 - px0, py1 - py0);
    const ScreenLayout *best = nullptr;
    qreal bestArea = -1.0;
    for (const ScreenLayout &layout : screenLayouts_) {
        const QRectF inter = QRectF(layout.physical).intersected(physRect);
        const qreal area = inter.isEmpty() ? -1.0 : inter.width() * inter.height();
        if (area > bestArea) { bestArea = area; best = &layout; }
    }
    if (!best) return local.translated(virtualGeometry_.topLeft());
    const qreal x0 = best->qtLogical.left() + (px0 - best->physical.left()) / best->ratioX;
    const qreal y0 = best->qtLogical.top() + (py0 - best->physical.top()) / best->ratioY;
    const qreal x1 = best->qtLogical.left() + (px1 - best->physical.left()) / best->ratioX;
    const qreal y1 = best->qtLogical.top() + (py1 - best->physical.top()) / best->ratioY;
    return QRect(QPoint(qRound(x0), qRound(y0)),
                 QSize(qMax(1, qRound(x1 - x0)), qMax(1, qRound(y1 - y0))));
}

QRect RecordOverlay::qtLogicalRectToLocal(const QRect &qt) const
{
    if (screenLayouts_.isEmpty())
        return qt.translated(-virtualGeometry_.topLeft());
    const ScreenLayout *best = nullptr;
    qreal bestArea = -1.0;
    for (const ScreenLayout &layout : screenLayouts_) {
        const QRect inter = layout.qtLogical.intersected(qt);
        const qreal area = inter.isEmpty() ? -1.0
                                           : qreal(inter.width()) * inter.height();
        if (area > bestArea) { bestArea = area; best = &layout; }
    }
    if (!best) return qt.translated(-virtualGeometry_.topLeft());
    const qreal px0 = best->physical.left()
        + (qt.left() - best->qtLogical.left()) * best->ratioX;
    const qreal py0 = best->physical.top()
        + (qt.top() - best->qtLogical.top()) * best->ratioY;
    const qreal px1 = best->physical.left()
        + (qt.left() + qt.width() - best->qtLogical.left()) * best->ratioX;
    const qreal py1 = best->physical.top()
        + (qt.top() + qt.height() - best->qtLogical.top()) * best->ratioY;
    const qreal x0 = (px0 - physicalDesktop_.left()) / pixelScaleX_;
    const qreal y0 = (py0 - physicalDesktop_.top()) / pixelScaleY_;
    const qreal x1 = (px1 - physicalDesktop_.left()) / pixelScaleX_;
    const qreal y1 = (py1 - physicalDesktop_.top()) / pixelScaleY_;
    return QRect(QPoint(qRound(x0), qRound(y0)),
                 QSize(qMax(1, qRound(x1 - x0)), qMax(1, qRound(y1 - y0))));
}

void RecordOverlay::buildBar()
{
    bar_ = new QWidget(this);
    bar_->setObjectName(QStringLiteral("recordPickBar"));
    bar_->setAttribute(Qt::WA_StyledBackground, true);
    bar_->setStyleSheet(QStringLiteral(
        "QWidget#recordPickBar{background:rgba(20,26,38,236);border-radius:12px;}"
        "QLabel{color:#E8EDF7;font-size:13px;}"
        "QPushButton{background:rgba(255,255,255,0.12);border:none;border-radius:8px;"
        "color:#EDF2FB;padding:7px 14px;font-size:13px;}"
        "QPushButton:hover{background:rgba(255,255,255,0.20);}"
        "QPushButton#primary{background:#E5484D;color:#FFFFFF;font-weight:600;}"
        "QPushButton#primary:hover{background:#D93B40;}"
        "QPushButton:disabled{background:rgba(255,255,255,0.06);color:#7C8798;}"));

    auto *layout = new QHBoxLayout(bar_);
    layout->setContentsMargins(14, 8, 10, 8);
    layout->setSpacing(8);

    sizeLabel_ = new QLabel(tr("拖拽选择区域，或直接选择窗口"), bar_);
    layout->addWidget(sizeLabel_);
    layout->addStretch(1);

    // 声音开关：系统声音（扬声器回环）与麦克风，直接在选区工具栏上切换
    auto *speakerToggle = new AudioToggle(AudioToggle::Speaker, bar_);    speakerToggle->setToolTip(tr("系统声音"));
    auto *micToggle = new AudioToggle(AudioToggle::Microphone, bar_);
    const bool hasMic = !inputDevices().isEmpty();
    micToggle->setToolTip(hasMic ? tr("麦克风") : tr("没有检测到麦克风"));
    micToggle->setEnabled(hasMic);
    if (store_) {
        speakerToggle->setChecked(store_->state.recordSystemAudio);
        micToggle->setChecked(hasMic && store_->state.recordMicEnabled);
    }
    layout->addWidget(speakerToggle);
    layout->addWidget(micToggle);
    layout->addSpacing(2);
    connect(speakerToggle, &QAbstractButton::toggled, this, [this](bool on){
        if (!store_) return;
        store_->state.recordSystemAudio = on;
        store_->save();
    });
    connect(micToggle, &QAbstractButton::toggled, this, [this](bool on){
        if (!store_) return;
        store_->state.recordMicEnabled = on;
        store_->save();
    });

    auto *fullButton = new QPushButton(tr("全屏录制"), bar_);
    auto *startButton = new QPushButton(tr("开始录制"), bar_);
    startButton->setObjectName(QStringLiteral("primary"));
    auto *cancelButton = new QPushButton(tr("取消"), bar_);
    for (QAbstractButton *button : { static_cast<QAbstractButton *>(fullButton),
                                     static_cast<QAbstractButton *>(startButton),
                                     static_cast<QAbstractButton *>(cancelButton) })
        button->setFocusPolicy(Qt::NoFocus);
    startButton_ = startButton;

    layout->addWidget(fullButton);
    layout->addWidget(startButton);
    layout->addWidget(cancelButton);

    connect(fullButton, &QPushButton::clicked, this, [this]{
        QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (!screen) return;
        selection_ = qtLogicalRectToLocal(screen->geometry());
        autoWindow_ = false;
        startRecording();
    });
    connect(startButton, &QPushButton::clicked, this, [this]{ startRecording(); });
    connect(cancelButton, &QPushButton::clicked, this, [this]{
        emit cancelled();
        close();
    });

    updateBarState();
    updateBarGeometry();
}

void RecordOverlay::updateBarGeometry()
{
    bar_->adjustSize();
    const QSize hint = bar_->sizeHint();

    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) screen = QGuiApplication::primaryScreen();
    const QRect work = screen ? qtLogicalRectToLocal(screen->availableGeometry())
                              : QRect(QPoint(0, 0), virtualGeometry_.size());

    const int x = work.center().x() - hint.width() / 2;
    const int y = work.bottom() - hint.height() - 30;
    bar_->move(x, y);
    bar_->raise();
}

void RecordOverlay::updateBarState()
{
    if (startButton_) startButton_->setEnabled(hasSelection());
    if (!sizeLabel_) return;
    if (hasSelection()) {
        sizeLabel_->setText(tr("%1 × %2")
            .arg(qRound(selection_.width() * pixelScaleX_))
            .arg(qRound(selection_.height() * pixelScaleY_)));
    } else {
        sizeLabel_->setText(tr("拖拽选择区域，或直接选择窗口"));
    }
}

bool RecordOverlay::hasSelection() const
{
    return selection_.isValid() && selection_.width() >= kMinSelection
        && selection_.height() >= kMinSelection;
}

void RecordOverlay::updateAutoWindow()
{
    const QRect window = Win32::topLevelWindowAt(windowHandle());
    if (window.isEmpty()) {
        if (autoWindow_) {
            selection_ = QRect();
            autoWindow_ = false;
        }
    } else {
        selection_ = qtLogicalRectToLocal(window);
        autoWindow_ = true;
    }
    updateBarState();
    update();
}

int RecordOverlay::handleAt(const QPointF &pos) const
{
    if (!hasSelection() || autoWindow_) return -1;
    for (int i = 0; i < 8; ++i)
        if (QRectF(handleRect(i)).contains(pos)) return i;
    return -1;
}

QRect RecordOverlay::handleRect(int index) const
{
    const QPoint tl = selection_.topLeft();
    const QPoint br = selection_.bottomRight();
    const QPoint center = selection_.center();
    // 0 左上 / 1 上中 / 2 右上 / 3 右中 / 4 右下 / 5 下中 / 6 左下 / 7 左中
    QPoint at = center;
    switch (index) {
    case 0: at = tl; break;
    case 1: at = QPoint(center.x(), tl.y()); break;
    case 2: at = QPoint(br.x(), tl.y()); break;
    case 3: at = QPoint(br.x(), center.y()); break;
    case 4: at = br; break;
    case 5: at = QPoint(center.x(), br.y()); break;
    case 6: at = QPoint(tl.x(), br.y()); break;
    case 7: at = QPoint(tl.x(), center.y()); break;
    default: break;
    }
    return QRect(at - QPoint(kHandleSize / 2, kHandleSize / 2),
                 QSize(kHandleSize, kHandleSize));
}

QPointF RecordOverlay::clampToWindow(const QPointF &pos) const
{
    return QPointF(qBound(0.0, pos.x(), qreal(width() - 1)),
                   qBound(0.0, pos.y(), qreal(height() - 1)));
}

void RecordOverlay::startRecording()
{
    if (!hasSelection()) return;
    const QRect global = localRectToQtLogical(selection_);
    if (global.isEmpty()) return;
    QScreen *screen = QGuiApplication::screenAt(global.center());
    if (!screen) screen = QGuiApplication::primaryScreen();
    emit confirmed(global, screen ? screen->name() : QString());
    close();
}

void RecordOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(rect()), desktop_, QRectF(desktop_.rect()));

    p.fillRect(rect(), QColor(7, 12, 22, 128));
    if (hasSelection()) {
        const QRectF source(selection_.left() * pixelScaleX_, selection_.top() * pixelScaleY_,
                            selection_.width() * pixelScaleX_, selection_.height() * pixelScaleY_);
        p.drawImage(QRectF(selection_), desktop_, source);

        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 0, 0, 145), 3));
        p.drawRect(QRectF(selection_).adjusted(-0.5, -0.5, 0.5, 0.5));
        p.setPen(QPen(Accent::strong(), 1.6));
        p.drawRect(QRectF(selection_).adjusted(0.3, 0.3, -0.3, -0.3));

        if (!autoWindow_) {
            p.setPen(QPen(Accent::strong(), 1.4));
            p.setBrush(Qt::white);
            for (int i = 0; i < 8; ++i)
                p.drawRect(QRectF(handleRect(i)).adjusted(1, 1, -1, -1));
        }

        // 左上角提示：拖动可以移动，Enter / 双击开始录制
        QFont font = p.font();
        font.setPixelSize(12);
        p.setFont(font);
        const QString tip = autoWindow_
            ? tr("点击选中该窗口 · 拖动可自定义区域")
            : tr("拖动移动 · 拖动边角调整 · 双击 / Enter 开始录制");
        const QFontMetricsF metrics(font);
        const QRectF label(0, 0, metrics.horizontalAdvance(tip) + 18, 24);
        qreal x = qBound(4.0, qreal(selection_.left()), qMax(4.0, width() - label.width() - 4));
        qreal y = selection_.top() - label.height() - 7;
        if (y < 4) y = selection_.top() + 7;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(16, 24, 39, 215));
        p.drawRoundedRect(label.translated(x, y), 5, 5);
        p.setPen(Qt::white);
        p.drawText(label.translated(x, y), Qt::AlignCenter, tip);
    } else {
        const QString hint = tr("移动鼠标识别窗口 · 拖拽选择录制区域 · Esc 取消");
        QFont font = p.font();
        font.setPixelSize(15);
        p.setFont(font);
        const QFontMetricsF metrics(font);
        QRectF rect(0, 0, metrics.horizontalAdvance(hint) + 34, 44);
        rect.moveCenter(QPointF(width() / 2.0, qMax(40.0, height() * 0.12)));
        p.setPen(QPen(QColor(255, 255, 255, 45), 1));
        p.setBrush(QColor(16, 24, 39, 215));
        p.drawRoundedRect(rect, 9, 9);
        p.setPen(Qt::white);
        p.drawText(rect, Qt::AlignCenter, hint);
    }
}

void RecordOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        emit cancelled();
        close();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    const QPointF pos = event->position();

    if (autoWindow_) {
        if (QRectF(selection_).contains(pos)) {
            // 点在高亮窗口内：未拖动则选中该窗口，拖动则转为自定义框选
            operation_ = Operation::WindowClick;
            pressPoint_ = pos;
        } else {
            autoWindow_ = false;
            selection_ = QRect(pos.toPoint(), QSize(1, 1));
            operation_ = Operation::Create;
            pressPoint_ = pos;
        }
        update();
        return;
    }

    if (!hasSelection()) {
        selection_ = QRect(pos.toPoint(), QSize(1, 1));
        operation_ = Operation::Create;
        pressPoint_ = pos;
        updateBarState();
        update();
        return;
    }

    pressSelection_ = selection_;
    pressPoint_ = pos;
    const int handle = handleAt(pos);
    if (handle >= 0) {
        operation_ = Operation::Resize;
        activeHandle_ = handle;
        setCursor(handle == 0 || handle == 4 ? Qt::SizeFDiagCursor
                : handle == 2 || handle == 6 ? Qt::SizeBDiagCursor
                : handle == 1 || handle == 5 ? Qt::SizeVerCursor
                                             : Qt::SizeHorCursor);
    } else if (QRectF(selection_).contains(pos)) {
        operation_ = Operation::Move;
        setCursor(Qt::SizeAllCursor);
    } else {
        selection_ = QRect(pos.toPoint(), QSize(1, 1));
        operation_ = Operation::Create;
        pressPoint_ = pos;
    }
    updateBarState();
    update();
}

void RecordOverlay::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = event->position();

    if (operation_ == Operation::Create) {
        selection_ = QRect(pressPoint_.toPoint(), pos.toPoint()).normalized();
        selection_ = selection_.intersected(QRect(0, 0, width(), height()));
        updateBarState();
        update();
        return;
    }
    if (operation_ == Operation::WindowClick) {
        if (QLineF(pressPoint_, pos).length() > 4.0) {
            autoWindow_ = false;
            selection_ = QRect(pressPoint_.toPoint(), pos.toPoint()).normalized();
            operation_ = Operation::Create;
            updateBarState();
            update();
        }
        return;
    }
    if (operation_ == Operation::Move) {
        QRect moved = pressSelection_.translated((pos - pressPoint_).toPoint());
        if (moved.left() < 0) moved.moveLeft(0);
        if (moved.top() < 0) moved.moveTop(0);
        if (moved.right() >= width()) moved.moveRight(width() - 1);
        if (moved.bottom() >= height()) moved.moveBottom(height() - 1);
        selection_ = moved;
        updateBarState();
        update();
        return;
    }
    if (operation_ == Operation::Resize) {
        const QPointF p = clampToWindow(pos);
        QRect r = pressSelection_;
        if (activeHandle_ == 0 || activeHandle_ == 6 || activeHandle_ == 7)
            r.setLeft(qMin(qRound(p.x()), r.right() - kMinSelection));
        if (activeHandle_ == 2 || activeHandle_ == 3 || activeHandle_ == 4)
            r.setRight(qMax(qRound(p.x()), r.left() + kMinSelection));
        if (activeHandle_ == 0 || activeHandle_ == 1 || activeHandle_ == 2)
            r.setTop(qMin(qRound(p.y()), r.bottom() - kMinSelection));
        if (activeHandle_ == 4 || activeHandle_ == 5 || activeHandle_ == 6)
            r.setBottom(qMax(qRound(p.y()), r.top() + kMinSelection));
        selection_ = r.intersected(QRect(0, 0, width(), height()));
        updateBarState();
        update();
        return;
    }

    // 空闲：鼠标移动到新窗口时重新高亮
    if (!autoWindow_ && hasSelection()) {
        const int handle = handleAt(pos);
        if (handle >= 0) {
            setCursor(handle == 0 || handle == 4 ? Qt::SizeFDiagCursor
                    : handle == 2 || handle == 6 ? Qt::SizeBDiagCursor
                    : handle == 1 || handle == 5 ? Qt::SizeVerCursor
                                                 : Qt::SizeHorCursor);
        } else if (QRectF(selection_).contains(pos)) {
            setCursor(Qt::SizeAllCursor);
        } else {
            setCursor(Qt::CrossCursor);
        }
        return;
    }

    const QRect window = Win32::topLevelWindowAt(windowHandle());
    const QRect local = window.isEmpty() ? QRect() : qtLogicalRectToLocal(window);
    if (local != selection_) {
        selection_ = local;
        autoWindow_ = !local.isEmpty();
        updateBarState();
    }
    setCursor(autoWindow_ && !local.isEmpty() ? Qt::PointingHandCursor : Qt::CrossCursor);
    update();
}

void RecordOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    if (operation_ == Operation::WindowClick) {
        // 单击高亮窗口 = 确认该窗口为录制区域
        autoWindow_ = false;
        operation_ = Operation::None;
        updateBarState();
        update();
        return;
    }
    if (operation_ == Operation::Create) {
        if (!hasSelection()) {
            selection_ = QRect();
            updateAutoWindow();
        } else {
            autoWindow_ = false;
        }
    }
    operation_ = Operation::None;
    activeHandle_ = -1;
    setCursor(Qt::CrossCursor);
    updateBarState();
    update();
}

void RecordOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && hasSelection()) startRecording();
}

void RecordOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        emit cancelled();
        close();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        startRecording();
        return;
    }
    QWidget::keyPressEvent(event);
}

void RecordOverlay::leaveEvent(QEvent *)
{
    // 鼠标移出窗口时保持已有选区，不做处理
}

void RecordOverlay::resizeEvent(QResizeEvent *)
{
    updateBarGeometry();
}

// =====================================================================
//  RecordBar — 录制中的悬浮控制条
// =====================================================================
RecordBar::RecordBar(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    resize(196, 46);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(34, 8, 10, 8);
    layout->setSpacing(4);

    timeLabel_ = new QLabel(this);
    timeLabel_->setStyleSheet(QStringLiteral(
        "QLabel{color:#F2F6FF;font-size:14px;font-weight:600;background:transparent;}"));
    timeLabel_->setMinimumWidth(46);
    layout->addWidget(timeLabel_);
    layout->addStretch(1);

    auto *pause = new BarButton(BarButton::Pause, this);
    pause->setToolTip(tr("暂停 / 继续"));
    auto *cancel = new BarButton(BarButton::Cancel, this);
    cancel->setToolTip(tr("取消录制（不保存）"));
    auto *stop = new BarButton(BarButton::Stop, this);
    stop->setToolTip(tr("停止录制"));
    layout->addWidget(pause);
    layout->addWidget(cancel);
    layout->addWidget(stop);
    pauseButton_ = pause;

    connect(pause, &QAbstractButton::clicked, this, [this]{
        setPaused(!paused_);
        emit pausedChanged(paused_);
    });
    connect(cancel, &QAbstractButton::clicked, this, &RecordBar::cancelRequested);
    connect(stop, &QAbstractButton::clicked, this, &RecordBar::stopRequested);

    timer_ = new QTimer(this);
    timer_->setInterval(200);
    connect(timer_, &QTimer::timeout, this, &RecordBar::tick);
    timer_->start();

    adjustSize();
    excludeFromCapture(this);
    updateText();
}

void RecordBar::startClock()
{
    clock_.start();
    pausedTotal_ = 0;
    pauseStart_ = -1;
    paused_ = false;
    static_cast<BarButton *>(pauseButton_)->setKind(BarButton::Pause);
    updateText();
    update();
}

qint64 RecordBar::elapsedMs() const
{
    if (!clock_.isValid()) return 0;
    const qint64 now = clock_.elapsed();
    qint64 value = now - pausedTotal_;
    if (paused_ && pauseStart_ >= 0) value -= now - pauseStart_;
    return qMax<qint64>(0, value);
}

void RecordBar::setPaused(bool paused)
{
    if (paused_ == paused) return;
    if (paused) {
        pauseStart_ = clock_.elapsed();
    } else if (pauseStart_ >= 0) {
        pausedTotal_ += clock_.elapsed() - pauseStart_;
        pauseStart_ = -1;
    }
    paused_ = paused;
    static_cast<BarButton *>(pauseButton_)->setKind(paused ? BarButton::Play
                                                           : BarButton::Pause);
    updateText();
    update();
}

void RecordBar::tick()
{
    updateText();
}

void RecordBar::updateText()
{
    if (timeLabel_) timeLabel_->setText(formatDuration(elapsedMs()));
}

void RecordBar::placeFor(const QRect &region)
{
    QScreen *screen = QGuiApplication::screenAt(region.center());
    if (!screen) screen = QGuiApplication::primaryScreen();
    const QRect work = screen ? screen->availableGeometry() : region;

    const int gap = 14;
    int x = region.center().x() - width() / 2;
    int y = region.bottom() - height() - gap;
    if (y < region.top() + gap) y = region.top() + gap;
    x = qBound(work.left() + 6, x, qMax(work.left() + 6, work.right() - width() - 6));
    y = qBound(work.top() + 6, y, qMax(work.top() + 6, work.bottom() - height() - 6));
    move(x, y);
}

void RecordBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF body = QRectF(rect()).adjusted(2, 2, -2, -3);

    for (int i = 3; i >= 1; --i) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 22));
        p.drawRoundedRect(body.adjusted(-i * 0.5, i * 0.4, i * 0.5, i * 0.6 + 1),
                          12 + i, 12 + i);
    }
    p.setPen(QPen(QColor(255, 255, 255, 30), 1));
    p.setBrush(QColor(18, 24, 36, 234));
    p.drawRoundedRect(body, 12, 12);

    p.setPen(Qt::NoPen);
    p.setBrush(paused_ ? QColor("#8E98A8") : QColor("#FF5A5F"));
    p.drawEllipse(QPointF(18, height() / 2.0), 5, 5);
}

void RecordBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        dragging_ = true;
        dragOffset_ = Win32::nativeWindowDragOffset(this);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void RecordBar::mouseMoveEvent(QMouseEvent *event)
{
    if (dragging_) {
        Win32::moveWindowToCursor(this, dragOffset_);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void RecordBar::mouseReleaseEvent(QMouseEvent *event)
{
    dragging_ = false;
    QWidget::mouseReleaseEvent(event);
}

void RecordBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    event->accept();   // 双击不触发任何窗口行为
}

// =====================================================================
//  RecordFrame — 录制区域边框（画在选区外侧，不会被录进画面）
// =====================================================================
RecordFrame::RecordFrame(const QRect &globalRegion, QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint
                   | Qt::WindowStaysOnTopHint
                   | Qt::WindowTransparentForInput);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setGeometry(globalRegion.adjusted(-kFrameBorder, -kFrameBorder,
                                      kFrameBorder, kFrameBorder));
    excludeFromCapture(this);
}

void RecordFrame::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    // 与截图选区框一致：跟随主题色（强调色）
    QPen pen(Accent::strong());
    pen.setWidth(kFrameBorder);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(rect()).adjusted(kFrameBorder / 2.0, kFrameBorder / 2.0,
                                       -kFrameBorder / 2.0, -kFrameBorder / 2.0));
}
