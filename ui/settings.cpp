#include "settings.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QRegularExpression>
#include <QEvent>
#include <QFile>
#include <QFrame>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSet>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QIntValidator>
#include <QStyle>
#include <QStyleFactory>
#include <QStackedWidget>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QWheelEvent>

#include "state.h"
#include "audiocapture.h"
#include "themes.h"
#include "translate.h"
#include "updater.h"
#include "dialog.h"

namespace {

// 左右滑动开关：用户点击时平滑滑动；初始化、托盘同步和上下级联动直接对齐目标，
// 避免程序状态已变但滑块还停留在旧位置。
class ToggleSwitch : public QCheckBox
{
public:
    explicit ToggleSwitch(QWidget *parent = nullptr) : QCheckBox(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        progress_ = isChecked() ? 1.0 : 0.0;
        target_ = progress_;
        anim_ = new QVariantAnimation(this);
        anim_->setDuration(260);
        anim_->setEasingCurve(QEasingCurve::InOutCubic);
        connect(anim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v){
            progress_ = v.toReal();
            update();
        });
    }

    // 开关 + 可选文字：设置页的开关不带文字，保留扩展能力供后续复用
    QSize sizeHint() const override
    {
        const int tw = text().isEmpty() ? 0 : 8 + fontMetrics().horizontalAdvance(text());
        return QSize(42 + tw, qMax(24, fontMetrics().height() + 2));
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void checkStateSet() override
    {
        QCheckBox::checkStateSet();
        const qreal target = isChecked() ? 1.0 : 0.0;
        if (userToggling_ && isVisible()) animateTo(target);
        else snapTo(target);
    }

    void nextCheckState() override
    {
        userToggling_ = true;
        QCheckBox::nextCheckState();
        userToggling_ = false;
    }

    bool hitButton(const QPoint &pos) const override
    {
        // 自绘轨道占整个控件，点击区域也覆盖整个控件，避免只有左半部分能切换。
        return isEnabled() && rect().contains(pos);
    }

    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave)
            update();
        return QCheckBox::event(e);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        if (!isEnabled()) p.setOpacity(0.46);
        const qreal actualTarget = isChecked() ? 1.0 : 0.0;
        const bool wrongAnimation = anim_->state() == QAbstractAnimation::Running
                                    && qAbs(target_ - actualTarget) >= 0.0001;
        if (wrongAnimation) anim_->stop();
        if ((wrongAnimation || anim_->state() != QAbstractAnimation::Running)
            && qAbs(progress_ - actualTarget) >= 0.0001) {
            progress_ = actualTarget;
            target_ = actualTarget;
        }
        const qreal progress = qBound<qreal>(0.0, progress_, 1.0);
        const QRectF track(1.0, (24.0 - 20.0) / 2.0, 40.0, 20.0);

        QColor offColor = UiMode::color("#C9D3E1", "#485264");
        if (underMouse() && isEnabled())
            offColor = UiMode::color("#B7C3D5", "#596579");
        // 轨道和滑块始终共用同一个连续进度，不再出现轨道瞬间变色、滑块反向追赶的错位。
        const QColor trackColor = mixColor(offColor, Accent::base(), progress);
        p.setPen(Qt::NoPen);
        p.setBrush(trackColor);
        p.drawRoundedRect(track, 10.0, 10.0);

        const qreal knobX = track.left() + 2.0 + progress * 20.0;
        const QRectF knob(knobX, track.top() + 2.0, 16.0, 16.0);
        p.setBrush(QColor(18, 28, 45, 30));
        p.drawEllipse(knob.translated(0, 1.0));
        p.setBrush(QColor("#FFFFFF"));
        p.setPen(QPen(QColor(30, 42, 62, qRound(38.0 - progress * 18.0)), 0.8));
        p.drawEllipse(knob);

        if (!text().isEmpty()) {
            p.setPen(UiMode::color("#33405A", "#C9D2E2"));
            p.drawText(QRectF(50, 0, width() - 50, height()),
                       Qt::AlignLeft | Qt::AlignVCenter, text());
        }
    }

private:
    void snapTo(qreal target)
    {
        anim_->stop();
        progress_ = target;
        target_ = target;
        update();
    }

    void animateTo(qreal target)
    {
        if (anim_->state() == QAbstractAnimation::Running
            && qAbs(target_ - target) < 0.0001)
            return;
        const qreal start = qBound<qreal>(0.0, progress_, 1.0);
        anim_->stop();
        target_ = target;
        if (qAbs(start - target) < 0.0001) {
            progress_ = target;
            update();
            return;
        }
        anim_->setStartValue(start);
        anim_->setEndValue(target);
        anim_->start();
    }

    static QColor mixColor(const QColor &from, const QColor &to, qreal t)
    {
        return QColor::fromRgbF(
            from.redF()   + (to.redF()   - from.redF())   * t,
            from.greenF() + (to.greenF() - from.greenF()) * t,
            from.blueF()  + (to.blueF()  - from.blueF())  * t,
            from.alphaF() + (to.alphaF() - from.alphaF()) * t);
    }

    QVariantAnimation *anim_ = nullptr;
    qreal progress_ = 0.0;
    qreal target_ = 0.0;
    bool userToggling_ = false;
};

// 快捷键清空按钮：自绘内缩的圆角边框，避免 QToolButton 平台样式把顶部描边裁掉。
class ShortcutClearButton : public QAbstractButton
{
public:
    explicit ShortcutClearButton(QWidget *parent = nullptr)
        : QAbstractButton(parent)
    {
        setFixedSize(30, 30);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave
            || e->type() == QEvent::EnabledChange)
            update();
        return QAbstractButton::event(e);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hot = underMouse() && isEnabled();
        const QRectF box = QRectF(rect()).adjusted(1.2, 1.2, -1.2, -1.2);
        const QColor border = hot
            ? QColor("#E5484D")
            : UiMode::color("#DCE2EC", "#434B5C");
        const QColor fill = isDown()
            ? UiMode::color("#FFE7E8", "#4A2B32")
            : (hot ? UiMode::color("#FFF3F3", "#3A2A31")
                   : UiMode::color("#FFFFFF", "#2C323F"));
        const QColor ink = hot
            ? QColor("#E5484D")
            : UiMode::color("#6B7788", "#9AA5B8");
        p.setPen(QPen(border, 1.2));
        p.setBrush(fill);
        p.drawRoundedRect(box, 8.0, 8.0);

        p.setPen(QPen(ink, 2.0, Qt::SolidLine, Qt::RoundCap));
        const QPointF c = box.center();
        p.drawLine(QPointF(c.x() - 4.2, c.y() - 4.2), QPointF(c.x() + 4.2, c.y() + 4.2));
        p.drawLine(QPointF(c.x() + 4.2, c.y() - 4.2), QPointF(c.x() - 4.2, c.y() + 4.2));
    }
};

// 设置页内容区按钮：自绘内缩圆角描边 + 主题色悬停 / 按下高亮。
// 不使用样式表边框，避免 125%~200%（尤其 150%）缩放下顶部 1px 描边跨在
// 半个设备像素上被控件边界裁掉，看起来顶部缺一截。
class SettingsButton : public QPushButton
{
public:
    explicit SettingsButton(const QString &text, QWidget *parent = nullptr)
        : QPushButton(text, parent)
    {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        setMouseTracking(true);
        setFixedHeight(32);
        QFont f = font();
        f.setPixelSize(14);
        setFont(f);
    }

    QSize sizeHint() const override
    {
        const QFontMetrics fm(font());
        return QSize(fm.horizontalAdvance(text()) + 30, 32);
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        hovered_ = true;
        update();
        QPushButton::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        hovered_ = false;
        update();
        QPushButton::leaveEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const bool inside = rect().contains(event->position().toPoint());
        if (hovered_ != inside) {
            hovered_ = inside;
            update();
        }
        QPushButton::mouseMoveEvent(event);
    }

    bool event(QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
            if (!hovered_) { hovered_ = true; update(); }
            break;
        case QEvent::HoverLeave:
            if (hovered_) { hovered_ = false; update(); }
            break;
        case QEvent::EnabledChange:
            update();
            break;
        default:
            break;
        }
        return QPushButton::event(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool enabled = isEnabled();
        const bool hovered = enabled && (hovered_ || underMouse());
        const bool down = isDown();
        const bool on = isCheckable() && isChecked();
        QColor bg = UiMode::color("#FFFFFF", "#2C323F");
        QColor border = UiMode::color("#DCE2EC", "#434B5C");
        QColor ink = UiMode::color("#33405A", "#C9D2E2");
        if (!enabled) {
            bg = UiMode::color("#F2F5FA", "#262B36");
            border = UiMode::color("#E4E9F2", "#3A414F");
            ink = UiMode::color("#AEB7C4", "#6C7688");
        } else if (on || down || hovered) {
            bg = Accent::soft();
            border = Accent::strong();
            ink = Accent::softText();
        }
        // 四周内缩 1px 绘制，保证顶部描边完整落在控件内部
        const QRectF box = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        p.setPen(QPen(border, 1.0));
        p.setBrush(bg);
        p.drawRoundedRect(box, 8.0, 8.0);
        p.setPen(ink);
        p.drawText(box.adjusted(8.0, 0.0, -8.0, 0.0),
                   Qt::AlignCenter | Qt::TextSingleLine, text());
    }

private:
    bool hovered_ = false;
};

// 设置页滑块不接收滚轮改值：忽略后事件继续向父级传播，由滚动区处理页面滚动
class NoWheelSlider : public QSlider
{
public:
    using QSlider::QSlider;

protected:
    void wheelEvent(QWheelEvent *event) override { event->ignore(); }
};

// 设置页滚动条：常驻占位（保证各分区内容宽度一致）；
// 内容不足以滚动时整条不绘制，只铺一层与页面相同的底色，避免短页面多出一条竖线。
class PageScrollBar : public QScrollBar
{
public:
    explicit PageScrollBar(const QColor &background, QWidget *parent = nullptr)
        : QScrollBar(Qt::Vertical, parent), background_(background)
    {
        setCursor(Qt::ArrowCursor);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (maximum() > minimum()) {
            QScrollBar::paintEvent(event);
            return;
        }
        QPainter p(this);
        p.fillRect(rect(), background_);
    }

private:
    QColor background_;
};

// 主题色预设色点：圆形色块，选中时外圈描边 + 中心白点
class AccentDot : public QAbstractButton
{
public:
    explicit AccentDot(const QColor &color, QWidget *parent = nullptr)
        : QAbstractButton(parent), color_(color)
    {
        setCheckable(true);
        setFixedSize(24, 24);
        setCursor(Qt::PointingHandCursor);
        setToolTip(color.name());
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r(4, 4, width() - 8, height() - 8);
        if (isChecked()) {
            p.setPen(QPen(color_, 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(r.adjusted(-1.5, -1.5, 1.5, 1.5));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(color_);
        p.drawEllipse(r);
        if (isChecked()) {
            p.setBrush(Qt::white);
            const QPointF c = r.center();
            p.drawEllipse(QRectF(c.x() - 2.5, c.y() - 2.5, 5, 5));
        }
    }

private:
    QColor color_;
};

// 外观缩略图：按真实挂绳的样子画——一根轻微下垂的绳子，挂着三张带木夹的图片卡
QPixmap themePreview(const LineTheme &t, const QSize &size)
{
    const qreal dpr = 2.0;
    QPixmap pm(size * dpr);
    pm.setDevicePixelRatio(dpr);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    // 缩略图按 172×90 的设计尺寸绘制，再整体缩放到目标大小，
    // 这样小卡片里绳子、木夹和三张图片的相对位置不会错乱。
    const qreal dw = 172.0;
    const qreal dh = 90.0;
    p.scale(size.width() / dw, size.height() / dh);

    const qreal w = dw;
    const qreal h = dh;
    const QRectF r(0, 0, w, h);

    // 背景：像桌面一样的暖灰
    QLinearGradient bg(r.topLeft(), r.bottomRight());
    bg.setColorAt(0, QColor("#F4F3EF"));
    bg.setColorAt(1, QColor("#E8E6E0"));
    p.setPen(QPen(QColor("#DFDDD6"), 1));
    p.setBrush(bg);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);

    // 绳子：与挂绳窗口一致的轻微下垂
    const qreal ropeY = 23;
    const qreal x1 = 10;
    const qreal x2 = w - 10;
    const qreal rw = qMax<qreal>(2.0, t.ropeWidth * 0.8);
    const qreal sag = qMin<qreal>(5.0, (x2 - x1) * 0.05);

    QPainterPath rope;
    rope.moveTo(x1, ropeY);
    rope.quadTo((x1 + x2) / 2.0, ropeY + sag * 2.0, x2, ropeY);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(16, 24, 38, 30), rw + 1.4, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(rope.translated(0, 1.6));
    p.setPen(QPen(t.ropeColor, rw, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(rope);
    p.setPen(QPen(t.ropeHighlight, qMax<qreal>(0.8, rw / 2.6), Qt::SolidLine, Qt::RoundCap));
    p.drawPath(rope.translated(0, -0.6));

    // 左端小钉
    p.setPen(Qt::NoPen);
    p.setBrush(t.ropeColor.darker(125));
    p.drawEllipse(QPointF(x1, ropeY), 2.2, 2.2);
    p.setBrush(QColor(255, 255, 255, 110));
    p.drawEllipse(QPointF(x1 - 0.6, ropeY - 0.7), 0.9, 0.9);

    // 三张悬挂的卡片：照片用不同的柔和色调区分
    struct Spec { qreal cx; qreal baseY; qreal tilt; QColor top; QColor bottom; };
    const Spec specs[3] = {
        { 46,  28.0, -3.0, QColor("#BBD8F3"), QColor("#E9F3FC") },
        { 86,  29.5,  1.6, QColor("#F4D2B6"), QColor("#FCEFE3") },
        { 126, 27.5,  3.0, QColor("#C9E0C4"), QColor("#EDF7E9") },
    };

    for (int i = 0; i < 3; ++i) {
        const Spec &s = specs[i];
        p.save();
        p.translate(s.cx, s.baseY);
        p.rotate(s.tilt);

        const QRectF card(-20, 0, 40, 52);

        // 投影
        for (int k = 4; k >= 1; --k) {
            QColor c(20, 28, 44);
            c.setAlpha(5 + (4 - k) * 2);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawRoundedRect(card.adjusted(-k * 0.5, -k * 0.3 + 2.4, k * 0.5, k * 0.7 + 2.4),
                              4 + k * 0.5, 4 + k * 0.5);
        }

        // 卡片主体
        p.setPen(QPen(QColor("#E2E7EF"), 0.9));
        p.setBrush(QColor(253, 253, 255));
        p.drawRoundedRect(card, 4, 4);

        // 照片区
        const QRectF img = card.adjusted(3.2, 9.5, -3.2, -3.2);
        QLinearGradient ph(img.topLeft(), img.bottomRight());
        ph.setColorAt(0, s.top);
        ph.setColorAt(1, s.bottom);
        p.setPen(Qt::NoPen);
        p.setBrush(ph);
        p.drawRoundedRect(img, 2.6, 2.6);

        // 照片里的示意元素（窗口圆点 + 两条文字线）
        p.setBrush(QColor(255, 255, 255, 150));
        p.drawEllipse(QPointF(img.left() + 4.0, img.top() + 4.0), 1.1, 1.1);
        p.setPen(QPen(QColor(255, 255, 255, 135), 1.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(img.left() + 3.2, img.top() + 10.0),
                   QPointF(img.right() - 9.0, img.top() + 10.0));
        p.drawLine(QPointF(img.left() + 3.2, img.top() + 15.0),
                   QPointF(img.right() - 14.0, img.top() + 15.0));

        // 木夹：夹头 + 两片夹脚，夹在绳子与卡片之间
        const QColor clip = t.clipColors.isEmpty()
            ? t.ropeColor : t.clipColors.at(i % t.clipColors.size());

        QLinearGradient head(QPointF(-8, -3), QPointF(-8, 8));
        head.setColorAt(0.0, clip.lighter(126));
        head.setColorAt(0.55, clip.lighter(104));
        head.setColorAt(1.0, clip.darker(108));
        p.setPen(QPen(clip.darker(128), 0.9));
        p.setBrush(head);
        p.drawRoundedRect(QRectF(-8, -3, 16, 11), 4, 4);

        // 金属弹簧圈高光
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 120));
        p.drawRoundedRect(QRectF(-5, -1.6, 6, 1.5), 0.75, 0.75);

        // 两片夹脚
        p.setPen(QPen(clip.darker(125), 0.8));
        QLinearGradient leg(QPointF(-6, 8), QPointF(-6, 16));
        leg.setColorAt(0.0, clip.lighter(112));
        leg.setColorAt(1.0, clip.darker(110));
        p.setBrush(leg);
        p.drawRoundedRect(QRectF(-6.2, 7.5, 5.0, 7.5), 1.8, 1.8);
        p.drawRoundedRect(QRectF(1.2, 7.5, 5.0, 7.5), 1.8, 1.8);

        p.restore();
    }

    return pm;
}

// 分节标题：18px 加粗（QSS 与 QFont 双保险，避免字体样式不生效）
QLabel *makeSectionTitle(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("section"));
    QFont f = label->font();
    f.setPixelSize(18);
    f.setBold(true);
    label->setFont(f);
    return label;
}

// 两个侧边菜单位置是否占用同一侧：关闭(3) 不占位置；左右(2) 占两侧
bool sidePositionsOverlap(int a, int b)
{
    if (a == 3 || b == 3) return false;
    if (a == 2 || b == 2) return true;
    return a == b;
}

// 分段选择器同步：按 segData 选中匹配项，无精确匹配时选数值最接近的一档
void syncSegmented(QButtonGroup *group, const QVariant &value)
{
    if (!group) return;
    int bestId = 0;
    int bestDiff = -1;
    const QList<QAbstractButton *> btns = group->buttons();
    for (QAbstractButton *b : btns) {
        const QVariant v = b->property("segData");
        if (v == value) { b->setChecked(true); return; }
        const int d = qAbs(v.toInt() - value.toInt());
        if (bestDiff < 0 || d < bestDiff) { bestDiff = d; bestId = group->id(b); }
    }
    if (auto *b = group->button(bestId)) b->setChecked(true);
}

// 左侧导航从创建到主题色刷新都使用同一份局部 QSS：圆角描边按钮、文字居中
QString navButtonStyle()
{
    return QStringLiteral(
        "QPushButton#navBtn{background:%1;border:1px solid %2;border-radius:9px;"
        "padding:7px 15px;text-align:center;color:%3;}"
        "QPushButton#navBtn:hover{background:%4;border-color:%5;}"
        "QPushButton#navBtn:checked{background:%6;border-color:%7;color:%8;}")
        .arg(UiMode::pick("#FFFFFF", "#2C323F"))
        .arg(UiMode::pick("#DCE2EC", "#434B5C"))
        .arg(UiMode::pick("#33405A", "#C9D2E2"))
        .arg(Accent::softHex())
        .arg(UiMode::pick("#C9D3E2", "#4B5568"))
        .arg(Accent::softHex())
        .arg(Accent::strongHex())
        .arg(Accent::softTextHex());
}

// 分段选择器：灰底圆角容器 + 互斥按钮，替代下拉框；选项值存于按钮 segData 属性
QButtonGroup *makeSegmented(QHBoxLayout *row, QWidget *parent,
                            const QVector<QPair<QString, QVariant>> &items,
                            const QVariant &current)
{
    auto *wrap = new QFrame(parent);
    wrap->setObjectName(QStringLiteral("seg"));
    wrap->setStyleSheet(QStringLiteral("QFrame#seg{background:")
        + UiMode::pick("#EDF1F7", "#2A303C") + ";border-radius:9px;}"
        + "QFrame#seg QPushButton{background:transparent;border:none;border-radius:6px;"
        + "padding:5px 12px;color:" + UiMode::pick("#3A475C", "#C9D2E2") + ";font-size:14px;}"
        + "QFrame#seg QPushButton:hover{background:" + Accent::softHex()
        + ";color:" + Accent::softTextHex() + ";}"
        // 选中态不加粗：加粗会让文字超出按常规字重算出的按钮宽度，被按钮边界裁掉
        + "QFrame#seg QPushButton:checked{background:" + UiMode::pick("#FFFFFF", "#3C465A")
        + ";color:" + Accent::softTextHex() + ";}");
    wrap->setProperty("segBase", wrap->styleSheet());
    auto *lay = new QHBoxLayout(wrap);
    lay->setContentsMargins(3, 3, 3, 3);
    lay->setSpacing(2);

    auto *group = new QButtonGroup(wrap);
    group->setExclusive(true);
    for (int i = 0; i < items.size(); ++i) {
        auto *btn = new QPushButton(items.at(i).first, wrap);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setProperty("segData", items.at(i).second);
        group->addButton(btn, i);
        lay->addWidget(btn);
    }
    syncSegmented(group, current);
    row->addWidget(wrap);
    return group;
}

// 主题卡片：自绘预览 + 名称。选中用浅底 + 亮蓝描边，名称加粗加深，始终清晰
class ThemeCard : public QAbstractButton
{
public:
    ThemeCard(const QString &id, const QString &name,
              const QPixmap &preview, QWidget *parent)
        : QAbstractButton(parent), id_(id), name_(name), preview_(preview)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        setMinimumWidth(140);
        setFixedHeight(116);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);   // 三列等宽收缩，避免撑宽外观页
        setAccessibleName(name);
    }

    QString themeId() const { return id_; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        QColor border = UiMode::color("#E3E8F0", "#3A414F");
        if (isChecked()) border = Accent::base().lighter(135);
        else if (underMouse()) border = UiMode::color("#C8D6EC", "#4B5568");

        p.setPen(QPen(border, isChecked() ? 2.0 : 1.0));
        p.setBrush(isChecked() ? Accent::soft() : UiMode::color("#FFFFFF", "#2C323F"));
        p.drawRoundedRect(r, 12, 12);

        const QSize iconSize(130, 68);
        const int ix = (width() - iconSize.width()) / 2;
        const int iy = 8;
        p.drawPixmap(QRect(ix, iy, iconSize.width(), iconSize.height()), preview_);

        QFont f = font();
        f.setPixelSize(14);
        f.setBold(isChecked());
        p.setFont(f);
        p.setPen(isChecked() ? Accent::softText() : UiMode::color("#3A4557", "#C9D2E2"));
        p.drawText(QRect(6, iy + iconSize.height() + 4, width() - 12, 20),
                   Qt::AlignHCenter | Qt::AlignVCenter, name_);
    }

private:
    QString id_;
    QString name_;
    QPixmap preview_;
};

// 开机自启：读写与安装包完全相同的 HKCU Run 项，
// 这样安装向导里勾选的自启能在这里反映并可关闭，绿色版也能直接开启。
const QLatin1String kRunKey(
    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
const QLatin1String kRunValue("PicRope");
// 各设置页面内容区的统一顶部留白
constexpr int kContentTop = 15;

bool autoStartEnabled()
{
    QSettings reg(kRunKey, QSettings::NativeFormat);
    return !reg.value(kRunValue).toString().trimmed().isEmpty();
}

void setAutoStartEnabled(bool on)
{
    QSettings reg(kRunKey, QSettings::NativeFormat);
    if (on) {
        // Windows 的 Run 项要求给含空格的路径加引号
        const QString exe = QDir::toNativeSeparators(
            QCoreApplication::applicationFilePath());
        reg.setValue(kRunValue, QStringLiteral("\"%1\"").arg(exe));
    } else {
        reg.remove(kRunValue);
    }
    reg.sync();
}

} // namespace

SettingsDialog::SettingsDialog(StateStore *store, QWidget *parent)
    : PanelWindow(tr("设置"), parent), store_(store)
{
    setFixedSize(720, 740);   // 与加入本次新功能前的设置窗口尺寸一致
    configureHeader(40, 18, 28);            // 标题行高 40，与顶部底色高度一致
    setHeaderTint(UiMode::color("#ECECEE", "#262B33"), 40);   // 标题栏底色：到标题行下方、内容区开始处为止
    // 标题栏与内容区之间不留间隙，留白全部由内容区上边距提供
    if (auto *v = qobject_cast<QVBoxLayout *>(layout()))
        v->setSpacing(0);
    using UiMode::pick;
    setStyleSheet(styleSheet()
        + "QLabel#section{font-size:18px;font-weight:700;color:" + pick("#1B2330", "#E8ECF4") + ";}"
        + "QLabel#rowLabel{font-size:16px;color:" + pick("#33405A", "#C9D2E2") + ";}"
        + "QLabel#percent{font-size:14px;color:" + pick("#4A5668", "#9AA5B8") + ";}"
        + "QLabel#status{font-size:14px;color:#2C8A57;}"
        + "QComboBox{background:" + pick("#FFFFFF", "#2C323F")
        + ";border:1px solid " + pick("#DCE2EC", "#434B5C")
        + ";border-radius:8px;padding:4px 10px;color:" + pick("#33405A", "#C9D2E2") + ";min-width:110px;}"
        + "QComboBox:hover{border-color:" + pick("#C9D3E2", "#4B5568") + ";}"
        + "QComboBox QAbstractItemView{background:" + pick("#FFFFFF", "#2C323F")
        + ";border:1px solid " + pick("#DCE2EC", "#434B5C")
        + ";selection-background-color:" + Accent::softHex()
        + ";selection-color:" + Accent::softTextHex() + ";outline:none;}"
        + "QKeySequenceEdit QLineEdit{background:" + pick("#FFFFFF", "#2C323F")
        + ";border:1px solid " + pick("#DCE2EC", "#434B5C")
        + ";border-radius:8px;padding:4px 12px;color:" + pick("#33405A", "#C9D2E2") + ";}"
        + "QSpinBox{background:" + pick("#FFFFFF", "#2C323F")
        + ";border:1px solid " + pick("#DCE2EC", "#434B5C")
        + ";border-radius:8px;padding:4px 10px;color:" + pick("#33405A", "#C9D2E2") + ";}"
        + "QProgressBar{background:" + pick("#EEF2F8", "#2A303C")
        + ";border:1px solid " + pick("#E1E7F0", "#3A414F") + ";border-radius:6px;}"
        + "QProgressBar::chunk{background:" + Accent::hex() + ";border-radius:5px;}"
        + "QScrollArea{background:" + pick("#FDFEFF", "#20242C") + ";border:none;}"
        + "QScrollArea > QWidget > QWidget{background:" + pick("#FDFEFF", "#20242C") + ";}"
        + "QWidget#settingsBody{background:" + pick("#FDFEFF", "#20242C") + ";}"
        + "QScrollBar:vertical{background:transparent;width:8px;margin:2px 0;}"
        + "QScrollBar::handle:vertical{background:" + pick("#D2DAE8", "#434B5C") + ";border-radius:4px;min-height:30px;}"
        + "QScrollBar::handle:vertical:hover{background:" + pick("#BFC9DA", "#556178") + ";}"
        + "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"
        + "QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:transparent;}");

    // 左右两栏：左侧分区导航，右侧一次只显示一个独立设置页面
    auto *split = new QWidget(this);
    auto *splitLayout = new QHBoxLayout(split);
    splitLayout->setContentsMargins(0, 0, 0, 0);
    splitLayout->setSpacing(14);

    pages_ = new QStackedWidget(split);
    auto addPage = [this](void (SettingsDialog::*build)(QVBoxLayout *)){
        auto *scroll = new QScrollArea(pages_);
        scroll->setObjectName(QStringLiteral("settingsScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // 始终保留竖直滚动条：否则有滚动条的页面（功能页内容最多）会比其它页窄一条滚动条，
        // 切换分区时内容框右边缘会跳动。没有可滚动内容时由 PageScrollBar 整条不绘制。
        scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        scroll->setVerticalScrollBar(
            new PageScrollBar(UiMode::color("#FDFEFF", "#20242C"), scroll));
        scroll->viewport()->setAutoFillBackground(false);
        // 设置窗口本身是透明窗口：滚动区、内容容器都必须画白底，否则会透出桌面
        scroll->setAutoFillBackground(true);
        QPalette scrollPal = scroll->palette();
        scrollPal.setColor(QPalette::Window, UiMode::color("#FDFEFF", "#20242C"));
        scroll->setPalette(scrollPal);

        auto *body = new QWidget(scroll);
        body->setObjectName(QStringLiteral("settingsBody"));
        // 只对容器自身设背景，避免级联把下拉弹层也刷成透明
        body->setAutoFillBackground(true);
        QPalette bodyPal = body->palette();
        bodyPal.setColor(QPalette::Window, UiMode::color("#FDFEFF", "#20242C"));
        body->setPalette(bodyPal);
        auto *root = new QVBoxLayout(body);
        root->setContentsMargins(0, kContentTop, 18, 0);
        root->setSpacing(12);
        (this->*build)(root);
        root->addStretch(1);
        scroll->setWidget(body);
        pages_->addWidget(scroll);
    };
    addPage(&SettingsDialog::buildFeatures);
    addPage(&SettingsDialog::buildRecord);
    addPage(&SettingsDialog::buildTextTools);
    addPage(&SettingsDialog::buildShortcuts);
    addPage(&SettingsDialog::buildAppearance);
    addPage(&SettingsDialog::buildData);
    addPage(&SettingsDialog::buildOther);
    addPage(&SettingsDialog::buildAbout);

    splitLayout->addWidget(buildNav(), 0);
    splitLayout->addWidget(pages_, 1);
    contentLayout()->addWidget(split, 1);

    updater_ = new UpdateChecker(this);

    connect(updater_, &UpdateChecker::upToDate, this, [this]{
        resetUpdateUi();
        status_->setText(tr("当前已是最新版"));
        status_->setVisible(true);
        // 仅作短暂提示，3 秒后自动消失；若期间又开始检查/下载则不清空新状态
        QTimer::singleShot(3000, status_, [this]{
            if (status_->text() == tr("当前已是最新版"))
                status_->setVisible(false);
        });
    });
    connect(updater_, &UpdateChecker::failed, this, [this](const QString &msg){
        resetUpdateUi();
        QMessageBox::warning(this, tr("检查更新"), msg);
    });
    connect(updater_, &UpdateChecker::updateAvailable, this,
            [this](const QString &v, const QUrl &setupUrl, const QUrl &pageUrl){
        if (setupUrl.isEmpty()) {
            resetUpdateUi();
            QMessageBox::information(
                this, tr("发现新版本"),
                tr("发现新版本 %1，但该版本没有可自动安装的安装包，"
                   "请前往发布页下载。").arg(v));
            if (!pageUrl.isEmpty()) QDesktopServices::openUrl(pageUrl);
            return;
        }
        beginDownload(setupUrl);
    });
    connect(updater_, &UpdateChecker::downloadProgress, this, [this](int percent){
        if (!downloading_) return;
        progress_->setValue(percent);
        percent_->setText(tr("%1%").arg(percent));
    });
    connect(updater_, &UpdateChecker::downloadFinished,
            this, &SettingsDialog::launchInstaller);

    // 统一应用主题色悬停样式（数据页等按钮在构建时已应用，这里补齐其它页按钮）
    refreshAccentStyles();
}

int SettingsDialog::scrollValue() const
{
    auto *scroll = pages_ ? qobject_cast<QScrollArea *>(pages_->currentWidget()) : nullptr;
    return scroll ? scroll->verticalScrollBar()->value() : 0;
}

void SettingsDialog::setScrollValue(int v)
{
    auto *scroll = pages_ ? qobject_cast<QScrollArea *>(pages_->currentWidget()) : nullptr;
    if (scroll) scroll->verticalScrollBar()->setValue(v);
}

int SettingsDialog::currentPage() const
{
    return pages_ ? pages_->currentIndex() : 0;
}

void SettingsDialog::setCurrentPage(int index)
{
    if (!pages_ || index < 0 || index >= pages_->count()) return;
    pages_->setCurrentIndex(index);
    if (navGroup_) {
        if (auto *button = navGroup_->button(index)) button->setChecked(true);
    }
}

void SettingsDialog::showCentered()
{
    syncFromState();   // 设置界面复用，打开前同步托盘那边可能已改过的开关
    // 多屏下以鼠标所在屏幕居中，而不是固定主屏
    QScreen *s = QGuiApplication::screenAt(QCursor::pos());
    if (!s) s = QGuiApplication::primaryScreen();
    auto centerOnScreen = [this, s]{
        const QRect wa = s ? s->availableGeometry() : QRect(0, 0, 1280, 800);
        move(wa.center() - QPoint(width() / 2, height() / 2));
    };

    show();
    // 首次原生显示可能覆盖此前的位置；显示后及事件循环末尾均重新居中
    centerOnScreen();
    QTimer::singleShot(0, this, centerOnScreen);
    raise();
    activateWindow();
}

void SettingsDialog::syncFromState()
{
    if (startCheck_) {
        // 自启状态以注册表为准，可能被安装包或系统工具改动过
        const QSignalBlocker block(startCheck_);
        startCheck_->setChecked(autoStartEnabled());
    }
    if (!edgeCheck_) return;
    const QSignalBlocker block(edgeCheck_);   // 仅同步显示，不触发保存与信号
    edgeCheck_->setChecked(store_->state.edgePopup);

    if (shelfCheck_) {
        const QSignalBlocker b(shelfCheck_);
        shelfCheck_->setChecked(store_->state.shelfEnabled);
    }
    updateShelfDependentRows();

    // 托盘侧可能改过的开关与下拉，这里一并同步（不触发回写）
    auto syncCheck = [](QCheckBox *box, bool on){
        if (!box) return;
        const QSignalBlocker b(box);
        box->setChecked(on);
    };
    syncCheck(clipCheck_, store_->state.collectClipboard);
    syncCheck(textCheck_, store_->state.collectTextClipboard);
    syncCheck(hangCheck_, store_->state.autoHang);
    syncCheck(hoverCheck_, store_->state.hoverPreview);
    syncCheck(ropeBasketCheck_, store_->state.ropeShowBasket);
    syncCheck(ropeTextsCheck_, store_->state.ropeShowTexts);
    syncCheck(ropeRecordingsCheck_, store_->state.ropeShowRecordings);
    syncCheck(ropeColorHistoryCheck_, store_->state.ropeShowColorHistory);
    syncCheck(ropeCollageCheck_, store_->state.ropeShowCollage);
    syncCheck(ropeSettingsCheck_, store_->state.ropeShowSettings);
    syncCheck(ropeCaptureCheck_, store_->state.ropeShowCapture);
    syncCheck(ropeRecordCheck_, store_->state.ropeShowRecord);
    syncCheck(ropeColorPickerCheck_, store_->state.ropeShowColorPicker);
    updateRopeMenuGroupState();

    syncSegmented(sizeGroup_, store_->state.cardSize);
    syncSegmented(opacityGroup_, store_->state.shelfOpacity);
    syncSegmented(delayGroup_, store_->state.hideDelayMs);
    syncSegmented(showDelayGroup_, store_->state.showDelayMs);
    syncSegmented(sideDockSideGroup_, store_->state.sideDockSide);
    syncSegmented(launchDockSideGroup_, store_->state.launchDockSide);
    syncSegmented(launchDockShowDelayGroup_, store_->state.launchDockShowDelayMs);
    syncSegmented(launchDockHideDelayGroup_, store_->state.launchDockHideDelayMs);
    syncSegmented(launchDockIconSizeGroup_, store_->state.launchDockIconSize);
    syncSegmented(sideDockShowDelayGroup_, store_->state.sideDockShowDelayMs);
    syncSegmented(sideDockHideDelayGroup_, store_->state.sideDockHideDelayMs);
    syncSegmented(renderGroup_, store_->state.textRendering);

    if (hotkeyEdit_) {
        const QSignalBlocker b(hotkeyEdit_);
        hotkeyEdit_->setKeySequence(QKeySequence(store_->state.toggleHotkey));
    }
    if (captureHotkeyEdit_) {
        const QSignalBlocker b(captureHotkeyEdit_);
        captureHotkeyEdit_->setKeySequence(QKeySequence(store_->state.captureHotkey));
    }
    if (recordHotkeyEdit_) {
        const QSignalBlocker b(recordHotkeyEdit_);
        recordHotkeyEdit_->setKeySequence(QKeySequence(store_->state.recordHotkey));
    }
    if (pickerHotkeyEdit_) {
        const QSignalBlocker b(pickerHotkeyEdit_);
        pickerHotkeyEdit_->setKeySequence(QKeySequence(store_->state.pickerHotkey));
    }
    applyHotkeyPlaceholder(hotkeyEdit_);
    applyHotkeyPlaceholder(captureHotkeyEdit_);
    applyHotkeyPlaceholder(recordHotkeyEdit_);
    applyHotkeyPlaceholder(pickerHotkeyEdit_);

    if (cleanCheck_) {
        const QSignalBlocker b(cleanCheck_);
        cleanCheck_->setChecked(store_->state.autoClean);
        if (limitBox_) limitBox_->setVisible(store_->state.autoClean);
    }
    if (imageLimitEdit_) imageLimitEdit_->setText(QString::number(store_->state.imageLimit));
    if (textLimitEdit_) textLimitEdit_->setText(QString::number(store_->state.textLimit));
    if (recordLimitEdit_) recordLimitEdit_->setText(QString::number(store_->state.recordLimit));
    if (colorLimitEdit_) colorLimitEdit_->setText(QString::number(store_->state.colorHistoryLimit));

    syncSegmented(ocrLangGroup_, store_->state.ocrLanguage);
    syncSegmented(translateGroup_, store_->state.translateProvider);
    updateTranslateFieldsEnabled();
    if (translateAppIdEdit_) {
        const QSignalBlocker b(translateAppIdEdit_);
        translateAppIdEdit_->setText(store_->state.translateAppId);
    }
    if (translateKeyEdit_) {
        const QSignalBlocker b(translateKeyEdit_);
        translateKeyEdit_->setText(store_->state.translateKey);
    }
    if (translateDeeplKeyEdit_) {
        const QSignalBlocker b(translateDeeplKeyEdit_);
        translateDeeplKeyEdit_->setText(store_->state.translateDeeplKey);
    }
}

QWidget *SettingsDialog::buildNav()
{
    auto *nav = new QWidget(this);
    nav->setObjectName(QStringLiteral("settingsNav"));
    nav->setFixedWidth(128);
    auto *lay = new QVBoxLayout(nav);
    // 顶部留白、行距与按钮高度都取 4 的倍数：125%~200% 缩放下按钮顶部落在整像素，
    // 否则 1px 描边会跨在半个设备像素上，上边框有一半被窗口边缘裁掉、看起来比其它三边细
    lay->setContentsMargins(0, 16, 0, 0);
    lay->setSpacing(4);

    navGroup_ = new QButtonGroup(this);
    navGroup_->setExclusive(true);

    const QStringList items = {tr("功能"), tr("录屏"), tr("文字工具"), tr("快捷键"), tr("外观"),
                               tr("数据"), tr("其他"), tr("关于")};
    for (int i = 0; i < items.size(); ++i) {
        auto *btn = new QPushButton(items.at(i), nav);
        btn->setObjectName(QStringLiteral("navBtn"));
        btn->setStyleSheet(navButtonStyle());
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        // 高度向上取整到 4 的倍数，保证每行顶部都落在整像素上，描边四边等粗
        btn->ensurePolished();
        btn->setFixedHeight(((btn->sizeHint().height() + 3) / 4) * 4);
        navGroup_->addButton(btn, i);
        lay->addWidget(btn);
    }
    lay->addStretch(1);
    connect(navGroup_, &QButtonGroup::idClicked,
            this, &SettingsDialog::setCurrentPage);
    setCurrentPage(0);
    return nav;
}

QVBoxLayout *SettingsDialog::addSectionCard(QVBoxLayout *root)
{
    // 每个设置分区一个浅色圆角框，内部行距统一，避免各分区疏密不一
    auto *card = new QWidget(this);
    card->setObjectName(QStringLiteral("sectionCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    card->setStyleSheet(QStringLiteral("QWidget#sectionCard{background:")
        + UiMode::pick("#F4F7FB", "#262B36")
        + ";border:1px solid " + UiMode::pick("#D8E0EB", "#3A414F") + ";border-radius:10px;}");
    auto *lay = new QVBoxLayout(card);
    lay->setContentsMargins(16, 12, 16, 12);
    lay->setSpacing(10);
    root->addWidget(card);
    return lay;
}

void SettingsDialog::buildFeatures(QVBoxLayout *root)
{
    QVector<QWidget *> rows;
    QVBoxLayout *card = nullptr;
    auto beginCategory = [this, root, &card](const QString &titleText){
        root->addWidget(makeSectionTitle(titleText, this));
        card = addSectionCard(root);
    };
    auto addRow = [this, &card, &rows](QHBoxLayout *row){
        auto *container = new QWidget(this);
        container->setLayout(row);
        card->addWidget(container);
        rows.append(container);
        return container;
    };
    auto addSwitchRow = [this, addRow](const QString &text, bool on) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(text, this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *box = new ToggleSwitch(this);
        box->setChecked(on);
        row->addWidget(box);
        addRow(row);
        return box;
    };

    QHBoxLayout *searchRow = nullptr;

    // ================= 通用 =================
    beginCategory(tr("通用"));
    {
        // 开机自启：状态以注册表 Run 项为准，作为功能页第一项。
        auto *startRow = new QHBoxLayout;
        startRow->setContentsMargins(0, 0, 0, 0);
        auto *startLabel = new QLabel(tr("开机时自动启动图绳"), this);
        startLabel->setObjectName(QStringLiteral("rowLabel"));
        startRow->addWidget(startLabel);
        startRow->addStretch(1);
        auto *startCheck = new ToggleSwitch(this);
        startCheck_ = startCheck;
        startCheck->setChecked(autoStartEnabled());
        startRow->addWidget(startCheck);
        connect(startCheck, &QCheckBox::toggled, this, [](bool on){
            setAutoStartEnabled(on);
        });
        addRow(startRow);

        // 界面语言：默认跟随系统；切换后提示重启生效
        auto *langRow = new QHBoxLayout;
        langRow->setContentsMargins(0, 0, 0, 0);
        auto *langLabel = new QLabel(tr("界面语言"), this);
        langLabel->setObjectName(QStringLiteral("rowLabel"));
        langRow->addWidget(langLabel);
        langRow->addStretch(1);

        auto *langGroup = makeSegmented(langRow, this,
            {{tr("跟随系统"), QStringLiteral("system")},
             {tr("简体中文"), QStringLiteral("zh_CN")},
             {QStringLiteral("English"), QStringLiteral("en")}},
            store_->state.language);
        connect(langGroup, &QButtonGroup::idClicked, this,
                [this, langGroup, prevLang = store_->state.language](int id) mutable {
            const QString lang = langGroup->button(id)->property("segData").toString();
            if (store_->state.language == lang) { prevLang = lang; return; }

            QMessageBox box(QMessageBox::Question, tr("界面语言"),
                            tr("界面语言将在重启后生效，是否立即重启图绳？"),
                            QMessageBox::Yes | QMessageBox::No);
            box.setDefaultButton(QMessageBox::Yes);
            if (box.exec() != QMessageBox::Yes) {
                // 选择 No 视为取消：不保存，并把选中块恢复为切换前的一项
                syncSegmented(langGroup, prevLang);
                return;
            }

            prevLang = lang;
            store_->state.language = lang;
            store_->save();

            QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                    QStringList());
            QCoreApplication::quit();
        });
        addRow(langRow);

        // 文字渲染：平滑（默认，无 hinting + 灰度抗锯齿）/ 清晰（全 hinting，笔画对齐像素）
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("文字渲染"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            lab->setToolTip(tr("文字发虚时选「清晰」，笔画对齐像素；「平滑」保留原始笔画，立即生效"));
            row->addWidget(lab);
            row->addStretch(1);
            renderGroup_ = makeSegmented(row, this,
                {{tr("平滑"), 2}, {tr("清晰"), 1}}, store_->state.textRendering);
            addRow(row);
            connect(renderGroup_, &QButtonGroup::idClicked, this, [this](int id){
                const int mode = renderGroup_->button(id)->property("segData").toInt();
                if (store_->state.textRendering == mode) return;
                store_->state.textRendering = mode;
                store_->save();
                emit textRenderingChanged();
            });
        }

        // 图片篮子与文字笔记共用：清空搜索后回到顶部，或保留原选中项并滚动到该位置
        searchRow = new QHBoxLayout;
        searchRow->setContentsMargins(0, 0, 0, 0);
        auto *searchLabel = new QLabel(tr("搜索清空后"), this);
        searchLabel->setObjectName(QStringLiteral("rowLabel"));
        searchLabel->setToolTip(tr("同时应用于图片篮子和文字笔记"));
        searchRow->addWidget(searchLabel);
        searchRow->addStretch(1);
        auto *searchGroup = makeSegmented(searchRow, this,
            {{tr("回到顶部"), false}, {tr("保持选中"), true}},
            store_->state.searchClearKeepSelection);
        addRow(searchRow);
        connect(searchGroup, &QButtonGroup::idClicked, this, [this, searchGroup](int id){
            const bool keep = searchGroup->button(id)->property("segData").toBool();
            if (store_->state.searchClearKeepSelection == keep) return;
            store_->state.searchClearKeepSelection = keep;
            store_->save();
        });
    }

    // ================= 挂绳 =================
    beginCategory(tr("挂绳"));
    {
        // 挂绳悬挂图片：关闭后挂绳不再挂图片（也不显示空状态提示），并关闭新图片自动上绳。
        // 新图片自动上绳是它的二级设置，视觉上缩进并随总开关禁用。
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("挂绳悬挂图片"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addSpacing(10);
            auto *hint = new QLabel(tr("仅影响挂图"), this);
            hint->setStyleSheet(QStringLiteral("QLabel{font-size:12px;color:%1;}")
                .arg(UiMode::pick(QStringLiteral("#6B7788"), QStringLiteral("#9AA5B8"))));
            row->addWidget(hint);
            row->addStretch(1);
            shelfCheck_ = new ToggleSwitch(this);
            shelfCheck_->setChecked(store_->state.shelfEnabled);
            row->addWidget(shelfCheck_);
            addRow(row);

            auto *shelfDetail = new QWidget(this);
            auto *shelfDetailLayout = new QVBoxLayout(shelfDetail);
            shelfDetailLayout->setContentsMargins(16, 0, 0, 0);
            shelfDetailLayout->setSpacing(10);
            auto *hangRowWidget = new QWidget(this);
            auto *hangRow = new QHBoxLayout(hangRowWidget);
            hangRow->setContentsMargins(0, 0, 0, 0);
            auto *hangLabel = new QLabel(tr("新图片自动上绳"), this);
            hangLabel->setObjectName(QStringLiteral("rowLabel"));
            hangLabel->setToolTip(tr("关闭后新图片先收进图片篮子，需要时再挂上绳子"));
            hangRow->addWidget(hangLabel);
            hangRow->addStretch(1);
            hangCheck_ = new ToggleSwitch(this);
            hangCheck_->setChecked(store_->state.autoHang);
            hangRow->addWidget(hangCheck_);
            shelfDetailLayout->addWidget(hangRowWidget);
            rows.append(hangRowWidget);

            auto *hoverRowWidget = new QWidget(this);
            auto *hoverRow = new QHBoxLayout(hoverRowWidget);
            hoverRow->setContentsMargins(0, 0, 0, 0);
            auto *hoverLabel = new QLabel(tr("鼠标指向图片时预览"), this);
            hoverLabel->setObjectName(QStringLiteral("rowLabel"));
            hoverLabel->setToolTip(tr("鼠标在挂绳图片上停留片刻后显示大图预览"));
            hoverRow->addWidget(hoverLabel);
            hoverRow->addStretch(1);
            hoverCheck_ = new ToggleSwitch(this);
            hoverCheck_->setChecked(store_->state.hoverPreview);
            hoverRow->addWidget(hoverCheck_);
            shelfDetailLayout->addWidget(hoverRowWidget);
            rows.append(hoverRowWidget);

            card->addWidget(shelfDetail);

            connect(shelfCheck_, &QCheckBox::toggled, this, [this](bool on){
                store_->state.shelfEnabled = on;
                if (!on) {
                    // 关闭挂绳时，界面上的自动上绳与预览开关同步取消勾选
                    if (hangCheck_) {
                        const QSignalBlocker block(hangCheck_);
                        hangCheck_->setChecked(false);
                    }
                    if (hoverCheck_) {
                        const QSignalBlocker block(hoverCheck_);
                        hoverCheck_->setChecked(false);
                    }
                }
                updateShelfDependentRows();
                emit shelfEnabledChanged(on);
            });
            connect(hangCheck_, &QCheckBox::toggled, this, [this](bool on){
                emit autoHangChanged(on);
            });
            connect(hoverCheck_, &QCheckBox::toggled, this, [this](bool on){
                store_->state.hoverPreview = on;
                store_->save();
                emit hoverPreviewChanged(on);
            });
        }

        // 鼠标移到屏幕顶部自动弹出挂绳：与托盘菜单共用同一份状态，改动会持久化
        auto *edgeRow = new QHBoxLayout;
        edgeRow->setContentsMargins(0, 0, 0, 0);
        auto *edgeLabel = new QLabel(
            tr("鼠标移到屏幕顶部自动弹出挂绳"), this);
        edgeLabel->setObjectName(QStringLiteral("rowLabel"));
        edgeRow->addWidget(edgeLabel);
        edgeRow->addStretch(1);

        auto *edgeCheck = new ToggleSwitch(this);
        edgeCheck_ = edgeCheck;
        edgeCheck->setChecked(store_->state.edgePopup);
        edgeRow->addWidget(edgeCheck);
        connect(edgeCheck, &QCheckBox::toggled, this, [this](bool on){
            store_->state.edgePopup = on;
            store_->save();
            emit edgePopupChanged(on);
        });
        addRow(edgeRow);

        // 鼠标碰顶边后的显示延迟：停留多久才展开挂绳，改动立即生效并持久化
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("挂绳显示延迟"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            showDelayGroup_ = makeSegmented(row, this,
                {{tr("立即"), 0}, {QStringLiteral("0.2s"), 200},
                 {QStringLiteral("0.3s"), 300}, {QStringLiteral("0.5s"), 500},
                 {QStringLiteral("0.8s"), 800}},
                store_->state.showDelayMs);
            addRow(row);
            connect(showDelayGroup_, &QButtonGroup::idClicked, this, [this](int id){
                emit showDelayChanged(showDelayGroup_->button(id)->property("segData").toInt());
            });
        }

        // 鼠标离开挂绳后的自动收起延迟，改动立即生效并持久化
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("挂绳收起延迟"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            delayGroup_ = makeSegmented(row, this,
                {{tr("立即"), 0}, {QStringLiteral("0.3s"), 300},
                 {QStringLiteral("0.8s"), 800}, {QStringLiteral("1.2s"), 1200},
                 {QStringLiteral("1.5s"), 1500}, {tr("从不"), -1}},
                store_->state.hideDelayMs);
            addRow(row);
            connect(delayGroup_, &QButtonGroup::idClicked, this, [this](int id){
                emit hideDelayChanged(delayGroup_->button(id)->property("segData").toInt());
            });
        }
    }

    // ================= 快捷菜单 =================
    beginCategory(tr("快捷菜单"));
    {
        // 快捷菜单：默认全选，可按需关闭某项；顺序与侧边菜单一致，设置放最后
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("快捷菜单"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);

            ropeMenuGroup_ = makeSegmented(row, this,
                {{tr("默认显示"), 0}, {tr("自定义"), 1}, {tr("全部隐藏"), 2}}, -1);
            addRow(row);

            // 细项作为二级设置收进来，左侧缩进与麦克风设备列表一致
            auto *ropeDetail = new QWidget(this);
            auto *ropeLayout = new QVBoxLayout(ropeDetail);
            ropeLayout->setContentsMargins(16, 0, 0, 0);
            ropeLayout->setSpacing(10);

            auto addSubRow = [this, ropeLayout, &rows](const QString &text, bool on) -> QCheckBox * {
                auto *subRow = new QWidget(this);
                auto *line = new QHBoxLayout(subRow);
                line->setContentsMargins(0, 0, 0, 0);
                auto *subLab = new QLabel(text, this);
                subLab->setObjectName(QStringLiteral("rowLabel"));
                line->addWidget(subLab);
                line->addStretch(1);
                auto *box = new ToggleSwitch(this);
                box->setChecked(on);
                line->addWidget(box);
                ropeLayout->addWidget(subRow);
                rows.append(subRow);
                return box;
            };

            ropeBasketCheck_ = addSubRow(tr("图片篮子"), store_->state.ropeShowBasket);
            ropeTextsCheck_ = addSubRow(tr("文字笔记"), store_->state.ropeShowTexts);
            ropeRecordingsCheck_ = addSubRow(tr("录屏胶卷"), store_->state.ropeShowRecordings);
            ropeColorHistoryCheck_ = addSubRow(tr("取色记录"), store_->state.ropeShowColorHistory);
            ropeCollageCheck_ = addSubRow(tr("拼图"), store_->state.ropeShowCollage);
            ropeCaptureCheck_ = addSubRow(tr("区域截图"), store_->state.ropeShowCapture);
            ropeRecordCheck_ = addSubRow(tr("录屏"), store_->state.ropeShowRecord);
            ropeColorPickerCheck_ = addSubRow(tr("取色器"), store_->state.ropeShowColorPicker);
            ropeSettingsCheck_ = addSubRow(tr("设置"), store_->state.ropeShowSettings);

            auto menuBoxes = [this]{
                return QVector<QCheckBox *>{ ropeBasketCheck_, ropeTextsCheck_,
                                             ropeRecordingsCheck_, ropeColorHistoryCheck_,
                                             ropeCollageCheck_, ropeCaptureCheck_, ropeRecordCheck_,
                                             ropeColorPickerCheck_, ropeSettingsCheck_ };
            };
            auto bindSub = [this, menuBoxes](QCheckBox *box, bool SavedState::*field) {
                connect(box, &QCheckBox::clicked, this, [this, field, menuBoxes](bool v){
                    store_->state.*field = v;
                    store_->save();
                    bool allOn = true;
                    bool allOff = true;
                    for (QCheckBox *item : menuBoxes()) {
                        if (!item) continue;
                        allOn = allOn && item->isChecked();
                        allOff = allOff && !item->isChecked();
                    }
                    ropeMenuCustomSelected_ = !allOn && !allOff;
                    emit ropeMenuChanged();
                    updateRopeMenuGroupState();
                });
            };
            bindSub(ropeBasketCheck_, &SavedState::ropeShowBasket);
            bindSub(ropeTextsCheck_, &SavedState::ropeShowTexts);
            bindSub(ropeRecordingsCheck_, &SavedState::ropeShowRecordings);
            bindSub(ropeColorHistoryCheck_, &SavedState::ropeShowColorHistory);
            bindSub(ropeCollageCheck_, &SavedState::ropeShowCollage);
            bindSub(ropeCaptureCheck_, &SavedState::ropeShowCapture);
            bindSub(ropeRecordCheck_, &SavedState::ropeShowRecord);
            bindSub(ropeColorPickerCheck_, &SavedState::ropeShowColorPicker);
            bindSub(ropeSettingsCheck_, &SavedState::ropeShowSettings);

            connect(ropeMenuGroup_, &QButtonGroup::idClicked, this,
                    [this, menuBoxes](int id){
                const QVector<QCheckBox *> boxes = menuBoxes();
                bool SavedState::*fields[] = { &SavedState::ropeShowBasket, &SavedState::ropeShowTexts,
                                               &SavedState::ropeShowRecordings,
                                               &SavedState::ropeShowColorHistory,
                                               &SavedState::ropeShowCollage,
                                               &SavedState::ropeShowCapture,
                                               &SavedState::ropeShowRecord,
                                               &SavedState::ropeShowColorPicker,
                                               &SavedState::ropeShowSettings };
                bool values[9] = { false, false, false, false, false, false, false, false, false };
                if (id == 0) {
                    for (int i = 0; i < 9; ++i) values[i] = true;
                    ropeMenuCustomSelected_ = false;
                } else if (id == 1) {
                    // 自定义保留当前细项组合，只切换一级状态并允许继续调整。
                    ropeMenuCustomSelected_ = true;
                    updateRopeMenuGroupState();
                    return;
                } else {
                    ropeMenuCustomSelected_ = false;
                }
                for (int i = 0; i < 9; ++i) {
                    if (!boxes[i]) continue;
                    const QSignalBlocker block(boxes[i]);
                    boxes[i]->setChecked(values[i]);
                    store_->state.*fields[i] = values[i];
                }
                store_->save();
                emit ropeMenuChanged();
                updateRopeMenuGroupState();
            });

            card->addWidget(ropeDetail);
            updateRopeMenuGroupState();
        }

        // 快捷菜单位置：屏幕左侧 / 屏幕右侧 / 屏幕左右 / 关闭
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("快捷菜单位置"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            sideDockSideGroup_ = makeSegmented(row, this,
                {{tr("屏幕左侧"), 0}, {tr("屏幕右侧"), 1},
                 {tr("屏幕左右"), 2}, {tr("关闭"), 3}},
                store_->state.sideDockSide);
            addRow(row);
            connect(sideDockSideGroup_, &QButtonGroup::idClicked, this, [this](int id){
                const int newSide = sideDockSideGroup_->button(id)->property("segData").toInt();
                const int oldSide = store_->state.sideDockSide;
                if (newSide == oldSide) return;
                if (sidePositionsOverlap(newSide, store_->state.launchDockSide)) {
                    QMessageBox box(QMessageBox::Warning, tr("位置冲突"),
                        tr("所选位置与启动菜单冲突，继续设置将关闭启动菜单。是否继续？"),
                        QMessageBox::Yes | QMessageBox::No);
                    box.setDefaultButton(QMessageBox::No);
                    if (box.exec() != QMessageBox::Yes) {
                        syncSegmented(sideDockSideGroup_, oldSide);
                        return;
                    }
                    store_->state.launchDockSide = 3;
                    store_->save();
                    syncSegmented(launchDockSideGroup_, 3);
                    emit launchDockSideChanged(3);
                }
                store_->state.sideDockSide = newSide;
                store_->save();
                emit sideDockSideChanged(newSide);
            });
        }

        // 快捷菜单显示延迟
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("快捷菜单显示延迟"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            sideDockShowDelayGroup_ = makeSegmented(row, this,
                {{tr("立即"), 0}, {QStringLiteral("0.2s"), 200},
                 {QStringLiteral("0.3s"), 300}, {QStringLiteral("0.5s"), 500},
                 {QStringLiteral("0.8s"), 800}},
                store_->state.sideDockShowDelayMs);
            addRow(row);
            connect(sideDockShowDelayGroup_, &QButtonGroup::idClicked, this, [this](int id){
                emit sideDockShowDelayChanged(
                    sideDockShowDelayGroup_->button(id)->property("segData").toInt());
            });
        }

        // 快捷菜单收起延迟
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("快捷菜单收起延迟"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            sideDockHideDelayGroup_ = makeSegmented(row, this,
                {{tr("立即"), 0}, {QStringLiteral("0.3s"), 300},
                 {QStringLiteral("0.8s"), 800}, {QStringLiteral("1.2s"), 1200},
                 {QStringLiteral("1.5s"), 1500}, {tr("从不"), -1}},
                store_->state.sideDockHideDelayMs);
            addRow(row);
            connect(sideDockHideDelayGroup_, &QButtonGroup::idClicked, this, [this](int id){
                emit sideDockHideDelayChanged(
                    sideDockHideDelayGroup_->button(id)->property("segData").toInt());
            });
        }
    }

    // ================= 启动菜单 =================
    beginCategory(tr("启动菜单"));
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("启动菜单位置"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        launchDockSideGroup_ = makeSegmented(row, this,
            {{tr("屏幕左侧"), 0}, {tr("屏幕右侧"), 1},
             {tr("屏幕左右"), 2}, {tr("关闭"), 3}},
            store_->state.launchDockSide);
        addRow(row);
        connect(launchDockSideGroup_, &QButtonGroup::idClicked, this, [this](int id){
            const int newSide = launchDockSideGroup_->button(id)->property("segData").toInt();
            const int oldSide = store_->state.launchDockSide;
            if (newSide == oldSide) return;
            if (sidePositionsOverlap(newSide, store_->state.sideDockSide)) {
                QMessageBox box(QMessageBox::Warning, tr("位置冲突"),
                    tr("所选位置与快捷菜单冲突，继续设置将关闭快捷菜单。是否继续？"),
                    QMessageBox::Yes | QMessageBox::No);
                box.setDefaultButton(QMessageBox::No);
                if (box.exec() != QMessageBox::Yes) {
                    syncSegmented(launchDockSideGroup_, oldSide);
                    return;
                }
                store_->state.sideDockSide = 3;
                store_->save();
                syncSegmented(sideDockSideGroup_, 3);
                emit sideDockSideChanged(3);
            }
            store_->state.launchDockSide = newSide;
            store_->save();
            emit launchDockSideChanged(newSide);
        });

        // 启动菜单显示延迟
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("启动菜单显示延迟"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            launchDockShowDelayGroup_ = makeSegmented(row, this,
                {{tr("立即"), 0}, {QStringLiteral("0.2s"), 200},
                 {QStringLiteral("0.3s"), 300}, {QStringLiteral("0.5s"), 500},
                 {QStringLiteral("0.8s"), 800}},
                store_->state.launchDockShowDelayMs);
            addRow(row);
            connect(launchDockShowDelayGroup_, &QButtonGroup::idClicked, this, [this](int id){
                emit launchDockShowDelayChanged(
                    launchDockShowDelayGroup_->button(id)->property("segData").toInt());
            });
        }

        // 启动菜单收起延迟
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("启动菜单收起延迟"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            launchDockHideDelayGroup_ = makeSegmented(row, this,
                {{tr("立即"), 0}, {QStringLiteral("0.3s"), 300},
                 {QStringLiteral("0.8s"), 800}, {QStringLiteral("1.2s"), 1200},
                 {QStringLiteral("1.5s"), 1500}, {tr("从不"), -1}},
                store_->state.launchDockHideDelayMs);
            addRow(row);
            connect(launchDockHideDelayGroup_, &QButtonGroup::idClicked, this, [this](int id){
                emit launchDockHideDelayChanged(
                    launchDockHideDelayGroup_->button(id)->property("segData").toInt());
            });
        }

        // 启动菜单图标大小：小 / 中（默认）/ 大 / 超大
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("图标大小"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            launchDockIconSizeGroup_ = makeSegmented(row, this,
                {{tr("小"), 0}, {tr("中"), 1}, {tr("大"), 2}, {tr("超大"), 3}},
                store_->state.launchDockIconSize);
            addRow(row);
            connect(launchDockIconSizeGroup_, &QButtonGroup::idClicked, this, [this](int id){
                emit launchDockIconSizeChanged(
                    launchDockIconSizeGroup_->button(id)->property("segData").toInt());
            });
        }

        // 一键移除启动菜单中的全部快捷方式
        {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(tr("移除全部快捷方式"), this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);
            auto *removeBtn = new SettingsButton(tr("一键移除"), this);
            removeBtn->setCursor(Qt::PointingHandCursor);
            removeBtn->setMinimumHeight(30);
            row->addWidget(removeBtn);
            addRow(row);
            connect(removeBtn, &QPushButton::clicked, this, [this]{
                const QFileInfoList files = QDir(store_->shortcuts).entryInfoList(QDir::Files);
                if (files.isEmpty()) {
                    QMessageBox::information(this, tr("一键移除"),
                                             tr("启动菜单中还没有快捷方式。"));
                    return;
                }
                if (QMessageBox::question(this, tr("一键移除"),
                        tr("将移除启动菜单中的全部快捷方式，是否继续？"),
                        QMessageBox::Yes | QMessageBox::No,
                        QMessageBox::No) != QMessageBox::Yes) return;
                int failed = 0;
                for (const QFileInfo &fi : files) {
                    if (!QFile::remove(fi.absoluteFilePath())) ++failed;
                }
                emit launchShortcutsChanged();
                if (failed > 0) {
                    QMessageBox::warning(this, tr("一键移除"),
                        tr("有 %1 个快捷方式无法移除。").arg(failed));
                }
            });
        }
    }

    // ================= 剪贴板 =================
    beginCategory(tr("剪贴板"));
    {
        clipCheck_ = addSwitchRow(tr("剪贴板收集 · 图片"), store_->state.collectClipboard);
        connect(clipCheck_, &QCheckBox::toggled, this, [this](bool on){
            emit collectClipboardChanged(on);
        });

        textCheck_ = addSwitchRow(tr("剪贴板收集 · 文字"), store_->state.collectTextClipboard);
        connect(textCheck_, &QCheckBox::toggled, this, [this](bool on){
            emit collectTextClipboardChanged(on);
        });
    }

    // ================= 自动清理 =================
    beginCategory(tr("自动清理"));
    {
        // 自动清理：勾选后在下方展开图片与文字的数量上限，默认各 200
        auto *cleanRow = new QHBoxLayout;
        cleanRow->setContentsMargins(0, 0, 0, 0);
        auto *cleanLabel = new QLabel(tr("自动清理"), this);
        cleanLabel->setObjectName(QStringLiteral("rowLabel"));
        cleanRow->addWidget(cleanLabel);
        cleanRow->addStretch(1);

        auto *cleanCheck = new ToggleSwitch(this);
        cleanCheck_ = cleanCheck;
        cleanCheck->setChecked(store_->state.autoClean);
        cleanRow->addWidget(cleanCheck);
        addRow(cleanRow);

        auto *limitBox = new QWidget(this);
        limitBox_ = limitBox;
        auto *limitLayout = new QVBoxLayout(limitBox);
        limitLayout->setContentsMargins(16, 0, 0, 0);
        limitLayout->setSpacing(10);

        auto makeLimitRow = [this, limitLayout, &rows](const QString &text, int value, int kind) -> QLineEdit * {
            auto *row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            auto *lab = new QLabel(text, this);
            lab->setObjectName(QStringLiteral("rowLabel"));
            row->addWidget(lab);
            row->addStretch(1);

            // 左右加减按钮 + 中间可手动输入的数值框
            auto *step = new QFrame(this);
            step->setObjectName(QStringLiteral("limitStep"));
            step->setStyleSheet(QStringLiteral(
                "QFrame#limitStep{background:%1;border-radius:9px;}"
                "QFrame#limitStep QPushButton{background:transparent;border:none;border-radius:6px;"
                "color:%2;font-size:16px;font-weight:600;padding:0;}"
                "QFrame#limitStep QPushButton:hover{background:%3;color:%4;}"
                "QFrame#limitStep QLineEdit{background:transparent;border:none;color:%5;font-size:13px;"
                "selection-background-color:%4;selection-color:%6;}")
                .arg(UiMode::pick("#EDF1F7", "#2A303C"),
                     UiMode::pick("#3A475C", "#C9D2E2"),
                     UiMode::pick("#FFFFFF", "#3C465A"),
                     Accent::softTextHex(),
                     UiMode::pick("#33405A", "#DDE3EE"),
                     UiMode::pick("#FFFFFF", "#2A303C")));
            step->setFixedHeight(34);
            auto *stepLay = new QHBoxLayout(step);
            stepLay->setContentsMargins(3, 3, 3, 3);
            stepLay->setSpacing(2);

            auto *edit = new QLineEdit(QString::number(value), step);
            edit->setValidator(new QIntValidator(1, 99999, edit));
            edit->setFixedSize(64, 28);
            edit->setAlignment(Qt::AlignCenter);
            edit->setFrame(false);
            edit->installEventFilter(this);

            auto *minus = new QPushButton(QStringLiteral("−"), step);
            auto *plus = new QPushButton(QStringLiteral("+"), step);
            minus->setFixedSize(32, 28);
            plus->setFixedSize(32, 28);
            minus->setCursor(Qt::PointingHandCursor);
            plus->setCursor(Qt::PointingHandCursor);
            minus->setFocusPolicy(Qt::NoFocus);
            plus->setFocusPolicy(Qt::NoFocus);
            stepLay->addWidget(minus);
            stepLay->addWidget(edit);
            stepLay->addWidget(plus);
            row->addWidget(step);

            connect(minus, &QPushButton::clicked, this, [this, edit, kind]{
                bool ok = false;
                int v = edit->text().trimmed().toInt(&ok);
                if (!ok) v = 1;
                v = qMax(1, v - 1);
                edit->setText(QString::number(v));
                applyLimitChange(kind);
            });
            connect(plus, &QPushButton::clicked, this, [this, edit, kind]{
                bool ok = false;
                int v = edit->text().trimmed().toInt(&ok);
                if (!ok) v = 1;
                v = qMin(99999, v + 1);
                edit->setText(QString::number(v));
                applyLimitChange(kind);
            });

            auto *container = new QWidget(this);
            container->setLayout(row);
            limitLayout->addWidget(container);
            rows.append(container);
            return edit;
        };
        imageLimitEdit_ = makeLimitRow(tr("图片篮子上限"), store_->state.imageLimit, 0);
        textLimitEdit_ = makeLimitRow(tr("文字笔记上限"), store_->state.textLimit, 1);
        recordLimitEdit_ = makeLimitRow(tr("录屏胶卷上限"), store_->state.recordLimit, 2);
        colorLimitEdit_ = makeLimitRow(tr("取色记录上限"), store_->state.colorHistoryLimit, 3);
        limitBox->setVisible(store_->state.autoClean);
        card->addWidget(limitBox);

        connect(cleanCheck, &QCheckBox::toggled, this, [this](bool on){
            store_->state.autoClean = on;
            store_->save();
            if (limitBox_) limitBox_->setVisible(on);
            refreshStorageDetail();   // 自动清理勾选状态决定明细里是否显示上限
        });
        connect(imageLimitEdit_, &QLineEdit::editingFinished, this, [this]{ applyLimitChange(0); });
        connect(textLimitEdit_, &QLineEdit::editingFinished, this, [this]{ applyLimitChange(1); });
        connect(recordLimitEdit_, &QLineEdit::editingFinished, this, [this]{ applyLimitChange(2); });
        connect(colorLimitEdit_, &QLineEdit::editingFinished, this, [this]{ applyLimitChange(3); });
    }

    // 以平铺选择的自然高度为准，与外观页一致；勾选框和二级设置也使用相同行高
    standardRowHeight_ = searchRow->sizeHint().height();
    for (QWidget *row : rows) row->setFixedHeight(standardRowHeight_);
}

void SettingsDialog::updateRopeMenuGroupState()
{
    if (!ropeMenuGroup_) return;
    const QVector<QCheckBox *> boxes = {
        ropeBasketCheck_, ropeTextsCheck_, ropeRecordingsCheck_, ropeColorHistoryCheck_,
        ropeCollageCheck_, ropeCaptureCheck_, ropeRecordCheck_, ropeColorPickerCheck_,
        ropeSettingsCheck_
    };
    bool allOn = true;
    bool allOff = true;
    for (QCheckBox *box : boxes) {
        const bool on = box && box->isChecked();
        allOn = allOn && on;
        allOff = allOff && !on;
    }
    const bool isCustom = ropeMenuCustomSelected_ || (!allOn && !allOff);
    const int mode = isCustom ? 1 : (allOn ? 0 : 2);
    syncSegmented(ropeMenuGroup_, mode);
}

void SettingsDialog::buildRecord(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("录屏"), this);
    root->addWidget(title);

    auto addRow = [this, &root](QHBoxLayout *row){
        auto *container = new QWidget(this);
        container->setLayout(row);
        container->setFixedHeight(standardRowHeight_);
        root->addWidget(container);
        return container;
    };

    root = addSectionCard(root);
    const QString muted = QStringLiteral("color:%1;font-size:12px;")
        .arg(UiMode::pick(QStringLiteral("#6B7788"), QStringLiteral("#9AA5B8")));

    // 帧率上限：越低越省性能，画面变化不大时 30 已足够
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("帧率"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        lab->setToolTip(tr("只录制画面变化的帧；帧率越低占用越小，卡顿时优先降低帧率"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *group = makeSegmented(row, this,
            {{QStringLiteral("15"), 15}, {QStringLiteral("24"), 24},
             {QStringLiteral("30"), 30}, {QStringLiteral("60"), 60}},
            store_->state.recordFps);
        addRow(row);
        connect(group, &QButtonGroup::idClicked, this, [this, group](int id){
            const int fps = group->button(id)->property("segData").toInt();
            if (store_->state.recordFps == fps) return;
            store_->state.recordFps = fps;
            store_->save();
        });
    }

    // 画质：决定码率，标准 / 高清 / 超清
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("画质"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        lab->setToolTip(tr("画质越高码率越大，文件也越大；录制代码演示选「高清」即可"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *group = makeSegmented(row, this,
            {{tr("标准"), 0}, {tr("高清"), 1}, {tr("超清"), 2}},
            store_->state.recordQuality);
        addRow(row);
        connect(group, &QButtonGroup::idClicked, this, [this, group](int id){
            const int quality = group->button(id)->property("segData").toInt();
            if (store_->state.recordQuality == quality) return;
            store_->state.recordQuality = quality;
            store_->save();
        });
    }

    // 鼠标指针：桌面复制不包含光标，这里由软件自己叠上去
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("录制鼠标指针"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *box = new ToggleSwitch(this);
        box->setChecked(store_->state.recordCursor);
        row->addWidget(box);
        addRow(row);
        connect(box, &QCheckBox::toggled, this, [this](bool on){
            store_->state.recordCursor = on;
            store_->save();
        });
    }

    // 系统声音：采集默认扬声器的回环；麦克风：与系统声音混合成一条音轨
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("系统声音"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        lab->setToolTip(tr("录制电脑正在播放的声音（扬声器回环），不需要额外驱动"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *box = new ToggleSwitch(this);
        box->setChecked(store_->state.recordSystemAudio);
        row->addWidget(box);
        addRow(row);
        connect(box, &QCheckBox::toggled, this, [this](bool on){
            store_->state.recordSystemAudio = on;
            store_->save();
        });
    }
    // 麦克风：右侧「检测设备」，设备列表作为二级设置（单选）
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("麦克风"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        lab->setToolTip(tr("选择要录制的麦克风；与系统声音混合后写入同一条音轨"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *detect = new SettingsButton(tr("检测设备"), this);
        detect->setCursor(Qt::PointingHandCursor);
        row->addWidget(detect);
        addRow(row);

        micDeviceBox_ = new QWidget(this);
        micDeviceLayout_ = new QVBoxLayout(micDeviceBox_);
        micDeviceLayout_->setContentsMargins(16, 0, 0, 0);
        micDeviceLayout_->setSpacing(10);
        root->addWidget(micDeviceBox_);

        connect(detect, &QPushButton::clicked, this, &SettingsDialog::rebuildMicDevices);
        rebuildMicDevices();   // 打开设置时自动检测一次
    }

    // 保存位置：主行只放标题与「更改」，路径作为二级设置单独一行（往里收）
    {
        auto folderPath = [this]{
            QString dir = store_->state.recordFolder;
            if (dir.isEmpty()) dir = QDir(store_->root).filePath(QStringLiteral("Recordings"));
            return QDir::toNativeSeparators(dir);
        };

        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("保存位置"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *browseButton = new SettingsButton(tr("更改"), this);
        row->addWidget(browseButton);
        addRow(row);

        auto *detailBox = new QWidget(this);
        auto *detailLayout = new QHBoxLayout(detailBox);
        detailLayout->setContentsMargins(16, 0, 0, 0);
        detailLayout->setSpacing(10);

        recordPathLabel_ = new QLabel(this);
        recordPathLabel_->setStyleSheet(muted);
        // 水平方向忽略 sizeHint：路径再长也不会把整行撑出去，由 resize 时做中间省略
        recordPathLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        recordPathLabel_->installEventFilter(this);
        recordPathFull_ = folderPath();
        recordPathLabel_->setText(recordPathFull_);
        recordPathLabel_->setToolTip(recordPathFull_);

        auto *openButton = new SettingsButton(tr("打开"), this);
        detailLayout->addWidget(recordPathLabel_, 1);
        detailLayout->addWidget(openButton);
        root->addWidget(detailBox);

        connect(openButton, &QPushButton::clicked, this, [folderPath]{
            const QString dir = folderPath();
            QDir().mkpath(dir);
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        });
        connect(browseButton, &QPushButton::clicked, this, [this, folderPath]{
            const QString dir = AppDialog::getExistingDirectory(
                this, tr("选择录像保存目录"), folderPath());
            if (dir.isEmpty()) return;
            store_->state.recordFolder = QDir::fromNativeSeparators(dir);
            store_->save();
            recordPathFull_ = folderPath();
            refreshRecordPathLabel();
        });
    }

    auto *hint = new QLabel(
        tr("录制时再按一次快捷键即可停止；控制条只显示在屏幕上，不会被录进画面。"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("QLabel{color:%1;font-size:12px;}")
        .arg(UiMode::pick(QStringLiteral("#7D8797"), QStringLiteral("#8B95A8"))));
    root->addWidget(hint);
}

void SettingsDialog::refreshRecordPathLabel()
{
    if (!recordPathLabel_) return;
    const int width = qMax(90, recordPathLabel_->width());
    const QString elided = recordPathLabel_->fontMetrics().elidedText(
        recordPathFull_, Qt::ElideMiddle, width);
    if (elided != recordPathLabel_->text()) recordPathLabel_->setText(elided);
    recordPathLabel_->setToolTip(recordPathFull_);
}

// 枚举麦克风并以二级设置列出：只有一个设备时选中它，没有时不选，多个时选系统默认
void SettingsDialog::rebuildMicDevices()
{
    if (!micDeviceLayout_) return;

    while (QLayoutItem *item = micDeviceLayout_->takeAt(0)) {
        if (QWidget *widget = item->widget()) widget->deleteLater();
        delete item;
    }
    if (micDeviceGroup_) {
        micDeviceGroup_->deleteLater();
        micDeviceGroup_ = nullptr;
    }

    const QString muted = QStringLiteral("QLabel{font-size:12px;color:%1;}")
        .arg(UiMode::pick(QStringLiteral("#6B7788"), QStringLiteral("#9AA5B8")));

    const QList<AudioDeviceInfo> devices = inputDevices();
    if (devices.isEmpty()) {
        auto *empty = new QLabel(tr("没有检测到麦克风"), this);
        empty->setStyleSheet(muted);
        micDeviceLayout_->addWidget(empty);
        if (!store_->state.recordMicDeviceId.isEmpty()) {
            store_->state.recordMicDeviceId.clear();
            store_->save();
        }
        return;
    }

    QString selected = store_->state.recordMicDeviceId;
    bool exists = false;
    for (const AudioDeviceInfo &device : devices)
        if (device.id == selected) { exists = true; break; }
    if (!exists) {
        if (devices.size() == 1) {
            selected = devices.first().id;
        } else {
            selected.clear();
            for (const AudioDeviceInfo &device : devices)
                if (device.isDefault) { selected = device.id; break; }
            if (selected.isEmpty()) selected = devices.first().id;
        }
    }
    if (selected != store_->state.recordMicDeviceId) {
        store_->state.recordMicDeviceId = selected;
        store_->save();
    }

    micDeviceGroup_ = new QButtonGroup(this);
    micDeviceGroup_->setExclusive(true);
    for (const AudioDeviceInfo &device : devices) {
        // 与自动清理等开关行一致：左侧文字、右侧勾选框、行高与字号统一
        auto *row = new QWidget(this);
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);

        auto *lab = new QLabel(this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        lab->ensurePolished();
        const QString label = device.isDefault
            ? tr("%1（默认）").arg(device.name) : device.name;
        lab->setText(lab->fontMetrics().elidedText(label, Qt::ElideRight, 380));
        lab->setToolTip(device.name + QLatin1Char('\n') + device.id);
        layout->addWidget(lab);
        layout->addStretch(1);

        auto *box = new ToggleSwitch(this);
        box->setChecked(device.id == selected);
        layout->addWidget(box);
        row->setFixedHeight(standardRowHeight_ > 0 ? standardRowHeight_ : 38);

        micDeviceGroup_->addButton(box);
        micDeviceLayout_->addWidget(row);

        const QString id = device.id;
        connect(box, &QCheckBox::toggled, this, [this, id](bool on){
            if (!on || store_->state.recordMicDeviceId == id) return;
            store_->state.recordMicDeviceId = id;
            store_->save();
        });
    }
}

void SettingsDialog::updateShelfDependentRows()
{
    // 关闭挂图时，依赖挂绳图片的二级项与悬停预览不可操作；挂绳本身与顶部弹出照常。
    if (hangCheck_) hangCheck_->setEnabled(store_->state.shelfEnabled);
    if (hoverCheck_) hoverCheck_->setEnabled(store_->state.shelfEnabled);
}

void SettingsDialog::applyLimitChange(int kind)
{
    if (limitPrompting_) return;   // 弹窗获得焦点会再次触发 editingFinished，避免重复弹窗
    QLineEdit *edit = kind == 0 ? imageLimitEdit_
                    : kind == 1 ? textLimitEdit_ : recordLimitEdit_;
    if (kind == 3) edit = colorLimitEdit_;
    if (!edit) return;
    int &limit = kind == 0 ? store_->state.imageLimit
               : kind == 1 ? store_->state.textLimit
               : kind == 2 ? store_->state.recordLimit
                           : store_->state.colorHistoryLimit;

    bool ok = false;
    const int value = edit->text().trimmed().toInt(&ok);
    if (!ok || value < 1 || value > 99999) {
        edit->setText(QString::number(limit));   // 非法输入恢复原值
        return;
    }
    if (limit == value) {
        edit->setText(QString::number(limit));
        return;
    }

    int current = 0;
    if (kind == 0) {
        current = store_->state.collection.size();
    } else if (kind == 1) {
        current = store_->state.texts.size();
    } else if (kind == 2) {
        QString folder = store_->state.recordFolder;
        if (folder.isEmpty()) folder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
        current = QDir(folder).entryList(QStringList() << QStringLiteral("*.mp4"),
                                         QDir::Files).size();
    } else {
        current = store_->state.colorHistory.size();
    }
    if (current > value) {
        // 当前数量已超过新上限：先确认，选「否」则取消本次修改
        const QString text = kind == 0
            ? tr("当前已存储 %1 张图片，超过新的上限 %2。是否确定修改？")
                  .arg(current).arg(value)
            : kind == 1
            ? tr("当前已存储 %1 条文字，超过新的上限 %2。是否确定修改？")
                  .arg(current).arg(value)
            : kind == 2
            ? tr("当前已存储 %1 个录屏，超过新的上限 %2。是否确定修改？")
                  .arg(current).arg(value)
            : tr("当前已记录 %1 种颜色，超过新的上限 %2。是否确定修改？")
                  .arg(current).arg(value);
        QMessageBox box(QMessageBox::Question, tr("自动清理"), text,
                        QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::No);
        limitPrompting_ = true;
        const int ret = box.exec();
        limitPrompting_ = false;
        if (ret != QMessageBox::Yes) {
            edit->setText(QString::number(limit));   // 取消修改，恢复原上限
            return;
        }
    }

    limit = value;
    edit->setText(QString::number(limit));
    store_->save();
    if (kind == 2 || kind == 3) emit cleanupRequested();
}

bool SettingsDialog::eventFilter(QObject *watched, QEvent *event)
{
    // 上限输入框：回车提交后失焦，不再停留在编辑状态
    if ((watched == imageLimitEdit_ || watched == textLimitEdit_
         || watched == recordLimitEdit_ || watched == colorLimitEdit_)
        && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            auto *edit = qobject_cast<QLineEdit *>(watched);
            QTimer::singleShot(0, edit, [edit]{ if (edit) edit->clearFocus(); });
        }
    }
    // 存储空间标题行：点击展开 / 收起明细；未扫描时点击先扫描
    if (watched == storageHeader_ && event->type() == QEvent::MouseButtonRelease
        && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        if (!storageScanned_) {
            startStorageScan();
        } else {
            storageExpanded_ = !storageExpanded_;
            if (storageExpanded_) refreshStorageDetail();
            if (storageDetail_) storageDetail_->setVisible(storageExpanded_);
        }
        return true;
    }
    QKeySequenceEdit *hotkeyEdit = nullptr;
    if (watched == hotkeyEdit_) hotkeyEdit = hotkeyEdit_;
    else if (watched == captureHotkeyEdit_) hotkeyEdit = captureHotkeyEdit_;
    else if (watched == recordHotkeyEdit_) hotkeyEdit = recordHotkeyEdit_;
    else if (watched == pickerHotkeyEdit_) hotkeyEdit = pickerHotkeyEdit_;

    if (hotkeyEdit && event->type() == QEvent::FocusIn) {
        // 点击聚焦后清空，仅清空当前编辑器并居中提示等待用户按下新键
        const QSignalBlocker blocker(hotkeyEdit);
        hotkeyEdit->clear();
        applyHotkeyPlaceholder(hotkeyEdit);
    } else if (hotkeyEdit && event->type() == QEvent::FocusOut) {
        QTimer::singleShot(0, hotkeyEdit, [this, hotkeyEdit]{
            applyHotkeyPlaceholder(hotkeyEdit);
        });
    } else if (watched == recordPathLabel_ && event->type() == QEvent::Resize) {
        refreshRecordPathLabel();
    } else if ((watched == hotkeyLine_ || watched == captureHotkeyLine_
                || watched == recordHotkeyLine_ || watched == pickerHotkeyLine_)
               && event->type() == QEvent::Resize) {
        auto *line = static_cast<QLineEdit *>(watched);
        QLabel *hint = watched == hotkeyLine_ ? hotkeyHint_
            : watched == captureHotkeyLine_ ? captureHotkeyHint_
            : watched == recordHotkeyLine_ ? recordHotkeyHint_ : pickerHotkeyHint_;
        if (hint) hint->setGeometry(line->rect());
    } else if (hotkeyEdit
               && (event->type() == QEvent::KeyPress
                   || event->type() == QEvent::KeyRelease)) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        Qt::KeyboardModifier modifier = Qt::NoModifier;
        switch (keyEvent->key()) {
        case Qt::Key_Control: modifier = Qt::ControlModifier; break;
        case Qt::Key_Alt:     modifier = Qt::AltModifier; break;
        case Qt::Key_Shift:   modifier = Qt::ShiftModifier; break;
        case Qt::Key_Meta:    modifier = Qt::MetaModifier; break;
        default: break;
        }

        if (modifier != Qt::NoModifier) {
            // QKeySequenceEdit 默认不显示单独的修饰键，先让原逻辑处理，再补充实时预览。
            Qt::KeyboardModifiers modifiers = keyEvent->modifiers();
            if (event->type() == QEvent::KeyPress)
                modifiers |= modifier;
            else
                modifiers &= ~modifier;
            QTimer::singleShot(0, hotkeyEdit, [this, hotkeyEdit, modifiers]{
                QLineEdit *line = hotkeyEdit == captureHotkeyEdit_ ? captureHotkeyLine_
                    : hotkeyEdit == recordHotkeyEdit_ ? recordHotkeyLine_
                    : hotkeyEdit == pickerHotkeyEdit_ ? pickerHotkeyLine_ : hotkeyLine_;
                if (!line || !hotkeyEdit->hasFocus()
                    || !hotkeyEdit->keySequence().isEmpty()) return;
                QStringList keys;
                if (modifiers & Qt::ControlModifier) keys << QStringLiteral("Ctrl");
                if (modifiers & Qt::AltModifier)     keys << QStringLiteral("Alt");
                if (modifiers & Qt::ShiftModifier)   keys << QStringLiteral("Shift");
                if (modifiers & Qt::MetaModifier)    keys << QStringLiteral("Win");
                line->setText(keys.join(QStringLiteral("+")));
                applyHotkeyPlaceholder(hotkeyEdit);
            });
        } else if (event->type() == QEvent::KeyPress
                   && keyEvent->key() != Qt::Key_unknown) {
            // 等当前 QKeySequenceEdit 收下主键后立即退出编辑，后续按键不再被录入。
            QTimer::singleShot(0, hotkeyEdit, [hotkeyEdit]{ hotkeyEdit->clearFocus(); });
        }
    }
    return PanelWindow::eventFilter(watched, event);
}

void SettingsDialog::applyHotkeyPlaceholder(QKeySequenceEdit *edit)
{
    if (!edit) return;
    QLineEdit **lineSlot = nullptr;
    QLabel **hintSlot = nullptr;
    if (edit == hotkeyEdit_) { lineSlot = &hotkeyLine_; hintSlot = &hotkeyHint_; }
    else if (edit == captureHotkeyEdit_) { lineSlot = &captureHotkeyLine_; hintSlot = &captureHotkeyHint_; }
    else if (edit == recordHotkeyEdit_) { lineSlot = &recordHotkeyLine_; hintSlot = &recordHotkeyHint_; }
    else if (edit == pickerHotkeyEdit_) { lineSlot = &pickerHotkeyLine_; hintSlot = &pickerHotkeyHint_; }
    if (!lineSlot || !hintSlot) return;

    QLineEdit *&line = *lineSlot;
    QLabel *&hint = *hintSlot;

    if (!line) {
        line = edit->findChild<QLineEdit *>();
        if (line) line->installEventFilter(this);
    }
    if (!line) return;

    if (!hint) {
        // Qt 在聚焦且居中对齐时不绘制 QLineEdit 占位提示，因此用透明子标签绘制。
        hint = new QLabel(line);
        hint->setAlignment(Qt::AlignCenter);
        hint->setFocusPolicy(Qt::NoFocus);
        hint->setAttribute(Qt::WA_TransparentForMouseEvents);
        hint->setStyleSheet(QStringLiteral("QLabel{background:transparent;color:")
            + UiMode::pick("#98A2B3", "#7E8AA0") + ";}");
    }
    line->setPlaceholderText(QString());
    line->setAlignment(Qt::AlignCenter);
    hint->setFont(line->font());
    hint->setGeometry(line->rect());
    const bool empty = edit->keySequence().isEmpty();
    const bool focused = edit->hasFocus();
    const bool showHint = empty && (!focused || line->text().isEmpty());
    if (showHint) {
        hint->setText(focused ? tr("请按下快捷键…") : tr("无"));
        hint->setVisible(true);
        hint->raise();
    } else {
        hint->setVisible(false);
    }
}

void SettingsDialog::buildTextTools(QVBoxLayout *root)
{
    // ---- 文字识别 ----
    auto *title = makeSectionTitle(tr("文字工具"), this);
    root->addWidget(title);
    root = addSectionCard(root);

    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("识别语言"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        lab->setToolTip(tr("截图里的文字以中文为主时选「中文」，纯英文时选「英文」"));
        row->addWidget(lab);
        row->addStretch(1);
        ocrLangGroup_ = makeSegmented(row, this,
            {{tr("自动"), 0}, {tr("中文"), 1}, {tr("英文"), 2}},
            store_->state.ocrLanguage);
        root->addLayout(row);
        connect(ocrLangGroup_, &QButtonGroup::idClicked, this, [this](int id){
            const int mode = ocrLangGroup_->button(id)->property("segData").toInt();
            if (store_->state.ocrLanguage == mode) return;
            store_->state.ocrLanguage = mode;
            store_->save();
        });
    }

    // 翻译服务：内置百度翻译，另可切换到 DeepL API
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("翻译服务"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        translateGroup_ = makeSegmented(row, this,
            {{tr("百度翻译"), QStringLiteral("baidu")},
             {QStringLiteral("DeepL"), QStringLiteral("deepl")}},
            store_->state.translateProvider);
        root->addLayout(row);
        connect(translateGroup_, &QButtonGroup::idClicked, this, [this](int id){
            const QString provider =
                translateGroup_->button(id)->property("segData").toString();
            if (store_->state.translateProvider == provider) return;
            store_->state.translateProvider = provider;
            store_->save();
            updateTranslateFieldsEnabled();
        });
    }

    // 每个翻译服务显示各自需要的二级凭证字段，整体往里收
    auto *detailBox = new QWidget(this);
    auto *detailLayout = new QVBoxLayout(detailBox);
    detailLayout->setContentsMargins(16, 0, 0, 0);
    detailLayout->setSpacing(10);

    auto makeFieldRow = [this](QVBoxLayout *layout, const QString &name, const QString &value,
                               const QString &placeholder) -> QLineEdit * {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(name, this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *edit = new QLineEdit(value, this);
        edit->setEchoMode(QLineEdit::Password);   // 默认以圆点形式显示，不直接露出账号与密钥
        edit->setPlaceholderText(placeholder);
        edit->setMinimumWidth(260);
        row->addWidget(edit);
        layout->addLayout(row);
        return edit;
    };

    auto *baiduBox = new QWidget(detailBox);
    auto *baiduLayout = new QVBoxLayout(baiduBox);
    baiduLayout->setContentsMargins(0, 0, 0, 0);
    baiduLayout->setSpacing(10);
    translateBaiduBox_ = baiduBox;
    translateAppIdEdit_ = makeFieldRow(baiduLayout, tr("appid"), store_->state.translateAppId,
                                       tr("百度翻译开放平台的 APP ID"));
    translateKeyEdit_ = makeFieldRow(baiduLayout, tr("密钥"), store_->state.translateKey,
                                     tr("百度翻译的密钥"));
    detailLayout->addWidget(baiduBox);

    auto *deeplBox = new QWidget(detailBox);
    auto *deeplLayout = new QVBoxLayout(deeplBox);
    deeplLayout->setContentsMargins(0, 0, 0, 0);
    deeplLayout->setSpacing(10);
    translateDeeplBox_ = deeplBox;
    translateDeeplKeyEdit_ = makeFieldRow(deeplLayout, tr("API Key"),
        store_->state.translateDeeplKey, tr("DeepL API Key"));
    translateDeeplKeyEdit_->setToolTip(
        tr("在 DeepL API 账户中获取；Free 密钥以 :fx 结尾，Pro 密钥可直接使用"));
    detailLayout->addWidget(deeplBox);

    // 用当前选中服务及其凭证直接发一次短翻译，把服务端结论原样显示出来
    auto *testRow = new QHBoxLayout;
    testRow->setContentsMargins(0, 0, 0, 0);
    testRow->addStretch(1);
    auto *testBtn = new SettingsButton(tr("测试翻译"), this);
    testBtn->setCursor(Qt::PointingHandCursor);
    testBtn->setMinimumHeight(30);
    testRow->addWidget(testBtn);
    detailLayout->addLayout(testRow);

    auto *hint = new QLabel(tr("程序内置的是百度翻译接口，默认账号仅用于「百度翻译」；"
                               "切换到 DeepL 需填写自己的 API Key。替换百度翻译的 appid 与密钥后"
                               "无法恢复默认（除非重装软件）。"),
                            this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("QLabel{font-size:12px;color:%1;}")
        .arg(UiMode::pick(QStringLiteral("#6B7788"), QStringLiteral("#9AA5B8"))));

    root->addWidget(detailBox);
    // 小字说明与一级设置左对齐，不跟随二级设置的缩进
    root->addWidget(hint);

    updateTranslateFieldsEnabled();

    // 输入即写入内存状态，失焦时落盘，避免每次按键都写文件
    if (translateAppIdEdit_) {
        connect(translateAppIdEdit_, &QLineEdit::textChanged, this, [this](const QString &text){
            store_->state.translateAppId = text.trimmed();
        });
        connect(translateAppIdEdit_, &QLineEdit::editingFinished, this, [this]{
            store_->save();
        });
    }
    if (translateKeyEdit_) {
        connect(translateKeyEdit_, &QLineEdit::textChanged, this, [this](const QString &text){
            store_->state.translateKey = text.trimmed();
        });
        connect(translateKeyEdit_, &QLineEdit::editingFinished, this, [this]{
            store_->save();
        });
    }
    if (translateDeeplKeyEdit_) {
        connect(translateDeeplKeyEdit_, &QLineEdit::textChanged, this, [this](const QString &text){
            store_->state.translateDeeplKey = text.trimmed();
        });
        connect(translateDeeplKeyEdit_, &QLineEdit::editingFinished, this, [this]{
            store_->save();
        });
    }

    connect(testBtn, &QPushButton::clicked, this, [this, testBtn]{
        // 以输入框当前内容为准（可能还没失焦落盘）
        if (translateAppIdEdit_) store_->state.translateAppId = translateAppIdEdit_->text().trimmed();
        if (translateKeyEdit_) store_->state.translateKey = translateKeyEdit_->text().trimmed();
        if (translateDeeplKeyEdit_)
            store_->state.translateDeeplKey = translateDeeplKeyEdit_->text().trimmed();
        store_->save();

        auto *tester = new Translator(store_, this);
        testBtn->setEnabled(false);
        testBtn->setText(tr("测试中…"));
        auto restore = [testBtn]{
            testBtn->setEnabled(true);
            testBtn->setText(tr("测试翻译"));
        };
        connect(tester, &Translator::finished, this, [this, tester, restore](const QString &){
            restore();
            QMessageBox::information(this, tr("翻译测试"), tr("连接正常，翻译可用。"));
            tester->deleteLater();
        });
        connect(tester, &Translator::failed, this, [this, tester, restore](const QString &message){
            restore();
            QMessageBox::warning(this, tr("翻译测试"), message);
            tester->deleteLater();
        });
        tester->translate(QStringLiteral("hello"), QStringLiteral("zh"));
    });
}

void SettingsDialog::updateTranslateFieldsEnabled()
{
    const bool baidu = store_->state.translateProvider == QLatin1String("baidu");
    if (translateBaiduBox_) translateBaiduBox_->setVisible(baidu);
    if (translateDeeplBox_) translateDeeplBox_->setVisible(!baidu);
}

void SettingsDialog::buildShortcuts(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("快捷键"), this);
    root->addWidget(title);
    root = addSectionCard(root);

    auto addRow = [this, root](const QString &name, QWidget *value) {
        auto *r = new QHBoxLayout;
        r->setContentsMargins(0, 0, 0, 0);
        auto *n = new QLabel(name, this);
        n->setObjectName(QStringLiteral("rowLabel"));
        r->addWidget(n);
        r->addStretch(1);
        r->addWidget(value);
        auto *container = new QWidget(this);
        container->setLayout(r);
        container->setFixedHeight(standardRowHeight_);
        root->addWidget(container);
    };

    // 六条快捷键行与其它设置页等高；按键框本身也保持统一尺寸
    const QString boxStyle = QStringLiteral("QLabel{background:")
        + UiMode::pick("#F4F7FC", "#2A303C")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F")
        + ";border-radius:8px;padding:4px 12px;color:" + UiMode::pick("#6B7486", "#8B95A8") + ";}";

    // 不可修改的快捷键：只读按键框 + 锁标，鼠标悬停给出说明提示
    auto keyBox = [this, &boxStyle](const QString &keys, const QString &tip) -> QWidget * {
        auto *wrap = new QWidget(this);
        auto *h = new QHBoxLayout(wrap);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(6);
        auto *lab = new QLabel(keys, wrap);
        lab->setAlignment(Qt::AlignCenter);
        lab->setFixedSize(170, standardRowHeight_);   // 与两个可编辑热键框同宽同高
        lab->setStyleSheet(boxStyle);
        auto *lock = new QLabel(QStringLiteral("\U0001F512"), wrap);
        lock->setAlignment(Qt::AlignCenter);
        lock->setFixedWidth(30);   // 与可编辑行的清空按钮同宽
        lock->setStyleSheet(QStringLiteral("color:#9AA4B2;"));
        h->addWidget(lab);
        h->addWidget(lock);
        wrap->setToolTip(tip);
        lab->setToolTip(tip);
        lock->setToolTip(tip);
        return wrap;
    };

    // 可修改热键：四个编辑器共用创建、清空与提交逻辑
    // which：0 显示/收起挂绳、1 区域截图、2 录屏、3 取色器
    auto makeHotkeyBox = [this](const QString &sequence, int which) -> QWidget * {
        auto *edit = new QKeySequenceEdit(this);
        if (which == 1) captureHotkeyEdit_ = edit;
        else if (which == 2) recordHotkeyEdit_ = edit;
        else if (which == 3) pickerHotkeyEdit_ = edit;
        else hotkeyEdit_ = edit;
        edit->setMaximumSequenceLength(1);
        edit->setClearButtonEnabled(false);
        edit->setFixedSize(170, standardRowHeight_);
        edit->setCursor(Qt::PointingHandCursor);
        edit->setKeySequence(QKeySequence(sequence));
        applyHotkeyPlaceholder(edit);
        edit->installEventFilter(this);

        // 与只读行同构：按键框 + 清空按钮（与锁标同宽），保证各按键框左右对齐
        auto *editWrap = new QWidget(this);
        auto *eh = new QHBoxLayout(editWrap);
        eh->setContentsMargins(0, 0, 0, 0);
        eh->setSpacing(6);
        eh->addWidget(edit);
        auto *clearBtn = new ShortcutClearButton(editWrap);
        clearBtn->setToolTip(tr("清空快捷键"));
        clearBtn->setAccessibleName(tr("清空快捷键"));
        eh->addWidget(clearBtn);

        auto currentField = [this, which]() -> QString & {
            if (which == 1) return store_->state.captureHotkey;
            if (which == 2) return store_->state.recordHotkey;
            if (which == 3) return store_->state.pickerHotkey;
            return store_->state.toggleHotkey;
        };

        connect(edit, &QKeySequenceEdit::editingFinished, this, [this, edit, which, currentField]{
            edit->clearFocus();   // 完整组合键或取消录入后均退出编辑，避免继续捕获按键
            const QKeySequence seq = edit->keySequence();
            QString &saved = currentField();
            auto restore = [this, edit, currentField]{
                const QSignalBlocker b(edit);
                edit->setKeySequence(QKeySequence(currentField()));
                applyHotkeyPlaceholder(edit);
            };
            if (seq.isEmpty()) { restore(); return; }   // 清空视为取消，保持原热键可用
            if (!(seq[0].keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier
                                                | Qt::ShiftModifier | Qt::MetaModifier))) {
                QMessageBox::warning(this, tr("快捷键"),
                                     tr("全局热键需要包含 Ctrl、Alt、Shift 或 Win 修饰键。"));
                restore();
                return;
            }
            const QString text = seq.toString(QKeySequence::PortableText);
            if (text == saved) { applyHotkeyPlaceholder(edit); return; }
            saved = text;
            store_->save();
            if (which == 1) emit captureHotkeyChanged(text);
            else if (which == 2) emit recordHotkeyChanged(text);
            else if (which == 3) emit pickerHotkeyChanged(text);
            else emit toggleHotkeyChanged(text);
            applyHotkeyPlaceholder(edit);
        });
        connect(clearBtn, &QAbstractButton::clicked, this, [this, edit, which, currentField]{
            QString &saved = currentField();
            if (saved.isEmpty()) return;
            saved.clear();
            store_->save();
            {
                const QSignalBlocker b(edit);
                edit->setKeySequence(QKeySequence());
            }
            edit->clearFocus();
            applyHotkeyPlaceholder(edit);
            if (which == 1) emit captureHotkeyChanged(QString());
            else if (which == 2) emit recordHotkeyChanged(QString());
            else if (which == 3) emit pickerHotkeyChanged(QString());
            else emit toggleHotkeyChanged(QString());
        });
        return editWrap;
    };

    addRow(tr("显示 / 收起挂绳"), makeHotkeyBox(store_->state.toggleHotkey, 0));
    addRow(tr("区域截图"), makeHotkeyBox(store_->state.captureHotkey, 1));
    addRow(tr("录屏"), makeHotkeyBox(store_->state.recordHotkey, 2));
    addRow(tr("取色器"), makeHotkeyBox(store_->state.pickerHotkey, 3));

    // 区域截图工具的内置快捷键：只展示，不可修改
    const QString shotTip = tr("截图工具内置快捷键，无法在此修改。");
    addRow(tr("截图 · 工具切换"),
        keyBox(QStringLiteral("V R E A L D F M T"),
               tr("截图工具内置快捷键：选择 / 矩形 / 椭圆 / 箭头 / 虚线箭头 / 直线 / 画笔 / 马赛克 / 文字，无法在此修改。")));
    addRow(tr("截图 · 撤销"), keyBox(QStringLiteral("Ctrl+Z"), shotTip));
    addRow(tr("截图 · 恢复"), keyBox(QStringLiteral("Ctrl+Y / Ctrl+Shift+Z"), shotTip));
    addRow(tr("截图 · 另存为"), keyBox(QStringLiteral("Ctrl+S"), shotTip));
    addRow(tr("截图 · 完成"), keyBox(QStringLiteral("Enter / 双击"), shotTip));
    addRow(tr("截图 · 取消"), keyBox(QStringLiteral("Esc / 右键"), shotTip));
    addRow(tr("截图 · 正方形选区"), keyBox(QStringLiteral("Shift"), shotTip));

    // 不可修改：保留图片查看器的三行内置只读快捷键
    addRow(tr("图片查看器 · 切换图片"), keyBox(QStringLiteral("← / →"),
        tr("图片查看器内置快捷键，无法在此修改。")));
    addRow(tr("图片查看器 · 缩放复位"), keyBox(QStringLiteral("0"),
        tr("图片查看器内置快捷键，无法在此修改。")));
    addRow(tr("图片查看器 · 关闭"), keyBox(QStringLiteral("Esc"),
        tr("图片查看器内置快捷键，无法在此修改。")));
}

void SettingsDialog::applyAccentColor(const QColor &color)
{
    if (!color.isValid()) return;
    const bool changed = Accent::base() != color;
    Accent::set(color);

    int h = 0, s = 0, v = 0;
    color.getHsv(&h, &s, &v);
    {
        const QSignalBlocker blockH(accentH_);
        const QSignalBlocker blockS(accentS_);
        const QSignalBlocker blockV(accentV_);
        accentH_->setValue(qMax(0, h));
        accentS_->setValue(qRound(s * 100.0 / 255.0));
        accentV_->setValue(qRound(v * 100.0 / 255.0));
    }
    updateAccentPreview();
    refreshAccentStyles();

    if (changed) {
        store_->state.accentColor = color.name();
        store_->save();
        emit accentChanged();
    }
}

void SettingsDialog::updateAccentFromSliders()
{
    const int h = accentH_->value();
    const int s = qRound(accentS_->value() * 255 / 100.0);
    const int v = qRound(accentV_->value() * 255 / 100.0);
    applyAccentColor(QColor::fromHsv(h, s, v));
}

void SettingsDialog::updateAccentPreview()
{
    const int hh = accentH_->value();
    const int ss = qRound(accentS_->value() * 255 / 100.0);
    const int vv = qRound(accentV_->value() * 255 / 100.0);
    const QColor current = Accent::base();

    accentVals_[0]->setText(QStringLiteral("%1°").arg(hh));
    accentVals_[1]->setText(QStringLiteral("%1%").arg(accentS_->value()));
    accentVals_[2]->setText(QStringLiteral("%1%").arg(accentV_->value()));
    accentSwatch_->setStyleSheet(QStringLiteral(
        "background:%1;border:1px solid %2;border-radius:6px;")
        .arg(current.name(), UiMode::pick("#D5DCE8", "#4B5568")));
    accentSwatch_->setToolTip(current.name().toUpper());

    auto grad = [](const QVector<QPair<qreal, QColor>> &stops) {
        QString out = QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:0");
        for (const auto &p : stops)
            out += QStringLiteral(", stop:%1 %2").arg(p.first).arg(p.second.name());
        return out + QLatin1Char(')');
    };
    auto style = [&](const QString &gradient) {
        return QStringLiteral(
            "QSlider::groove:horizontal{height:8px;border-radius:4px;background:%1;}"
            "QSlider::handle:horizontal{width:16px;height:16px;margin:-5px 0;border-radius:8px;"
            "background:#FFFFFF;border:2px solid %2;}").arg(gradient, current.name());
    };

    QVector<QPair<qreal, QColor>> hueStops;
    for (int i = 0; i <= 6; ++i)
        hueStops.append({i / 6.0, QColor::fromHsv(qMin(359, i * 60), 255, 255)});
    accentH_->setStyleSheet(style(grad(hueStops)));
    accentS_->setStyleSheet(style(grad({
        {0.0, QColor::fromHsv(hh, 0, vv)}, {1.0, QColor::fromHsv(hh, 255, vv)}})));
    accentV_->setStyleSheet(style(grad({
        {0.0, QColor(Qt::black)}, {1.0, QColor::fromHsv(hh, ss, 255)}})));
}

void SettingsDialog::refreshAccentStyles()
{
    // 不再重设 SettingsDialog 或 qApp 的样式表，避免 Qt 重新解析整页 QSS 时改变字体和控件外观
    const QString navStyle = navButtonStyle();
    for (QAbstractButton *btn : navGroup_->buttons()) btn->setStyleSheet(navStyle);

    const QString segAccent = QStringLiteral(
        "QFrame#seg QPushButton:hover{background:%1;color:%2;}"
        "QFrame#seg QPushButton:checked{background:%3;color:%2;}")
        .arg(Accent::softHex(), Accent::softTextHex(),
             UiMode::pick("#FFFFFF", "#3C465A"));
    for (QFrame *seg : findChildren<QFrame *>(QStringLiteral("seg")))
        seg->setStyleSheet(seg->property("segBase").toString() + segAccent);

    // 内容区按钮为自绘控件，主题色变化后统一重绘即可
    for (QPushButton *button : findChildren<QPushButton *>()) {
        if (button) button->update();
    }

    for (QSpinBox *spin : findChildren<QSpinBox *>()) {
        QPalette pal = spin->palette();
        pal.setColor(QPalette::Highlight, Accent::base());
        pal.setColor(QPalette::HighlightedText, QColor(Qt::white));
        spin->setPalette(pal);
    }

    const QString progressStyle = QStringLiteral(
        "QProgressBar{background:%1;border:1px solid %2;border-radius:6px;}"
        "QProgressBar::chunk{background:%3;border-radius:5px;}")
        .arg(UiMode::pick("#EEF2F8", "#2A303C"),
             UiMode::pick("#E1E7F0", "#3A414F"), Accent::hex());
    progress_->setStyleSheet(progressStyle);
    exportProgress_->setStyleSheet(progressStyle);

    const QString hotkeyStyle = QStringLiteral(
        "QLineEdit{background:%1;border:1px solid %2;border-radius:8px;padding:4px 12px;color:%3;"
        "selection-background-color:%4;selection-color:%5;}"
        "QLineEdit:focus{border-color:%6;}")
        .arg(UiMode::pick("#FFFFFF", "#2C323F"))
        .arg(UiMode::pick("#DCE2EC", "#434B5C"))
        .arg(UiMode::pick("#33405A", "#C9D2E2"))
        .arg(Accent::softHex())
        .arg(Accent::softTextHex())
        .arg(Accent::strongHex());
    // 四个热键输入框同时刷新主题色，避免截图 / 录屏 / 取色器热键沿用旧样式
    for (QLineEdit *line : {hotkeyLine_, captureHotkeyLine_, recordHotkeyLine_, pickerHotkeyLine_})
        if (line) line->setStyleSheet(hotkeyStyle);

    for (QAbstractButton *dot : accentDots_) {
        dot->setChecked(QColor(dot->property("dotColor").toString()) == Accent::base());
        dot->update();
    }
    // 勾选框、主题卡等自绘控件在 paintEvent 中读取 Accent，统一安排重绘
    for (QWidget *w : findChildren<QWidget *>()) w->update();
    update();
}

void SettingsDialog::buildAppearance(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("外观"), this);
    root->addWidget(title);
    root = addSectionCard(root);

    // 界面主题：跟随系统 / 浅色 / 深色，切换后立即应用，无需重启
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("主题"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *group = makeSegmented(row, this,
            {{tr("跟随系统"), 0}, {tr("浅色"), 1}, {tr("深色"), 2}},
            store_->state.appearanceMode);
        root->addLayout(row);
        connect(group, &QButtonGroup::idClicked, this, [this, group](int id){
            const int mode = group->button(id)->property("segData").toInt();
            if (store_->state.appearanceMode == mode) return;
            store_->state.appearanceMode = mode;
            store_->save();
            emit appearanceModeChanged(mode);   // 由 AppController 立即刷新全部界面
        });
    }

    // 主题色：预设色点 + 自定义（右侧色块显示当前颜色，默认 #2F6BFF）
    // 自定义展开为行内 色相 / 饱和度 / 亮度 滑块，与自动清理子项一致，不弹窗
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(tr("主题色"), this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        lab->setToolTip(tr("应用于按钮、选中项、左侧导航与托盘开启状态"));
        row->addWidget(lab);
        row->addStretch(1);

        static const char *presets[] = {"#2F6BFF", "#7C5CFF", "#1FA8A0", "#2FA36B", "#E8853D", "#E5484D"};
        for (const char *hex : presets) {
            auto *dot = new AccentDot(QColor(QString::fromLatin1(hex)), this);
            dot->setProperty("dotColor", QVariant(QString::fromLatin1(hex)));
            dot->setChecked(Accent::base() == QColor(QString::fromLatin1(hex)));
            connect(dot, &AccentDot::clicked, this,
                    [this, hex]{ applyAccentColor(QColor(QString::fromLatin1(hex))); });
            accentDots_.append(dot);
            row->addWidget(dot);
        }
        row->addSpacing(8);

        accentCustomBtn_ = new SettingsButton(tr("自定义"), this);
        accentCustomBtn_->setCursor(Qt::PointingHandCursor);
        row->addWidget(accentCustomBtn_);
        row->addSpacing(8);

        accentSwatch_ = new QFrame(this);
        accentSwatch_->setFixedSize(38, 26);
        row->addWidget(accentSwatch_);
        root->addLayout(row);

        // 行内调节面板：默认收起
        accentPanel_ = new QWidget(this);
        auto *pl = new QVBoxLayout(accentPanel_);
        pl->setContentsMargins(0, 4, 0, 4);
        pl->setSpacing(10);
        QSlider *sliders[3];
        const QString names[3] = {tr("色相"), tr("饱和度"), tr("亮度")};
        const int maxes[3] = {359, 100, 100};
        for (int i = 0; i < 3; ++i) {
            auto *r = new QHBoxLayout;
            r->setContentsMargins(0, 0, 0, 0);
            auto *l = new QLabel(names[i], accentPanel_);
            l->setObjectName(QStringLiteral("rowLabel"));
            // 三行统一按较长英文标签预留，所有语言下滑块都保持相同的缩短长度
            l->setFixedWidth(96);
            r->addWidget(l);
            auto *sl = new NoWheelSlider(Qt::Horizontal, accentPanel_);
            sl->setRange(0, maxes[i]);
            sl->setMinimumHeight(36);   // 与普通设置行一致，避免三条滑块上下挤在一起
            r->addWidget(sl, 1);
            auto *val = new QLabel(accentPanel_);
            val->setObjectName(QStringLiteral("percent"));
            val->setFixedWidth(48);
            val->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            r->addWidget(val);
            pl->addLayout(r);
            sliders[i] = sl;
            accentVals_[i] = val;
        }
        accentH_ = sliders[0];
        accentS_ = sliders[1];
        accentV_ = sliders[2];

        int h = 0, s = 0, v = 0;
        Accent::base().getHsv(&h, &s, &v);
        accentH_->setValue(qMax(0, h));
        accentS_->setValue(qRound(s * 100.0 / 255.0));
        accentV_->setValue(qRound(v * 100.0 / 255.0));
        for (auto *sl : sliders)
            connect(sl, &QSlider::valueChanged, this, &SettingsDialog::updateAccentFromSliders);

        accentPanel_->setVisible(false);
        root->addWidget(accentPanel_);
        connect(accentCustomBtn_, &QPushButton::clicked, this, [this]{
            const bool show = !accentPanel_->isVisible();
            accentPanel_->setVisible(show);
            accentCustomBtn_->setText(show ? tr("收起") : tr("自定义"));
        });
        updateAccentPreview();      // 初始化色块 / 数值 / 渐变，不改主题色
    }

    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(10);
    for (int column = 0; column < 3; ++column) grid->setColumnStretch(column, 1);

    themeGroup_ = new QButtonGroup(this);
    themeGroup_->setExclusive(true);

    const QVector<LineTheme> themes = LineTheme::all();
    for (int i = 0; i < themes.size(); ++i) {
        const LineTheme &t = themes.at(i);
        auto *card = new ThemeCard(t.id, t.name, themePreview(t, QSize(130, 68)), this);
        card->setToolTip(t.description);
        if (t.id == store_->state.theme) card->setChecked(true);
        themeGroup_->addButton(card, i);
        grid->addWidget(card, i / 3, i % 3);   // 左右两栏后一行放三个外观
    }
    root->addLayout(grid);

    connect(themeGroup_, &QButtonGroup::idClicked, this, [this](int id){
        auto *card = static_cast<ThemeCard *>(themeGroup_->button(id));
        if (!card) return;
        const QString themeId = card->themeId();
        if (themeId.isEmpty() || store_->state.theme == themeId) return;
        store_->state.theme = themeId;
        store_->save();
        emit themeSelected(themeId);
    });

    // 卡片尺寸 / 挂绳不透明度：分段平铺，改动立即生效并持久化
    auto addIntSeg = [this, root](const QString &text, QButtonGroup **member,
                                  const QVector<QPair<QString, int>> &items,
                                  int current, void (SettingsDialog::*sig)(int)){
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(text, this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        QVector<QPair<QString, QVariant>> opts;
        opts.reserve(items.size());
        for (const auto &it : items) opts.append({it.first, it.second});
        auto *group = makeSegmented(row, this, opts, current);
        root->addLayout(row);
        *member = group;
        connect(group, &QButtonGroup::idClicked, this,
                [this, group, sig](int id){
                    emit (this->*sig)(group->button(id)->property("segData").toInt());
                });
    };
    addIntSeg(tr("卡片尺寸"), &sizeGroup_,
              {{tr("小"), 0}, {tr("中"), 1}, {tr("大"), 2}},
              store_->state.cardSize, &SettingsDialog::cardSizeChanged);
    addIntSeg(tr("挂绳不透明度"), &opacityGroup_,
              {{QStringLiteral("20%"), 20}, {QStringLiteral("40%"), 40},
               {QStringLiteral("60%"), 60}, {QStringLiteral("80%"), 80},
               {QStringLiteral("100%"), 100}},
              store_->state.shelfOpacity, &SettingsDialog::shelfOpacityChanged);
}

QString SettingsDialog::formatBytes(qint64 bytes) const
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    const double kb = double(bytes) / 1024.0;
    if (kb < 1024.0)
        return QStringLiteral("%1 KB").arg(QString::number(kb, 'f', 1));
    const double mb = kb / 1024.0;
    if (mb < 1024.0)
        return QStringLiteral("%1 MB").arg(QString::number(mb, 'f', 1));
    return QStringLiteral("%1 GB").arg(QString::number(mb / 1024.0, 'f', 2));
}

// 存储空间：异步统计 data 目录（图片单独统计），结果在行内与展开明细中显示
void SettingsDialog::startStorageScan()
{
    if (storageProc_) return;
    storageSummary_->setStyleSheet(QStringLiteral("color:#8A94A6;"));
    storageSummary_->setText(tr("扫描中…"));
    storageSummary_->setToolTip(QString());
    storageBtn_->setEnabled(false);
    storageBtn_->setText(tr("扫描中…"));

    QString recDir = store_->state.recordFolder;
    if (recDir.isEmpty()) recDir = QDir(store_->root).filePath(QStringLiteral("Recordings"));
    QString recArg = QDir::toNativeSeparators(recDir);
    recArg.replace(QLatin1Char('\''), QStringLiteral("''"));
    const QString ps = QStringLiteral(
        "$root = '%1';"
        "$recDir = '%2';"
        "$sep = [IO.Path]::DirectorySeparatorChar;"
        "$img = Get-ChildItem -LiteralPath (Join-Path $root 'Captures') -Recurse -File "
        "-ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum;"
        "$rec = Get-ChildItem -LiteralPath $recDir -Filter *.mp4 -File "
        "-ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum;"
        "$all = Get-ChildItem -LiteralPath $root -Recurse -File "
        "-ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum;"
        "$textFile = Join-Path $root 'texts.json';"
        "$textBytes = 0;"
        "if (Test-Path -LiteralPath $textFile) "
        "{ $textBytes = [int64](Get-Item -LiteralPath $textFile).Length };"
        "$total = [int64]$all.Sum;"
        "$rootPrefix = $root.TrimEnd($sep) + $sep;"
        "if (-not $recDir.StartsWith($rootPrefix, [StringComparison]::OrdinalIgnoreCase)) "
        "{ $total += [int64]$rec.Sum }"
        "'{0}|{1}|{2}|{3}|{4}' -f [int64]$img.Sum, $total, [int64]$rec.Sum, "
        "[int]$rec.Count, $textBytes")
        .arg(QDir::toNativeSeparators(store_->root), recArg);

    storageProc_ = new QProcess(this);
    connect(storageProc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus st){
        QProcess *proc = storageProc_;
        storageProc_ = nullptr;
        const QString out = QString::fromLocal8Bit(proc->readAllStandardOutput()).trimmed();
        const QString err = QString::fromLocal8Bit(proc->readAllStandardError()).trimmed();
        proc->deleteLater();

        storageBtn_->setEnabled(true);
        storageBtn_->setText(tr("重新扫描"));

        const QStringList parts = out.split(QLatin1Char('|'), Qt::SkipEmptyParts);
        const bool ok = (st == QProcess::NormalExit && code == 0 && parts.size() == 5);
        if (!ok) {
            storageSummary_->setStyleSheet(QStringLiteral("color:#C0392B;"));
            storageSummary_->setText(tr("扫描失败"));
            storageSummary_->setToolTip(err);
            return;
        }

        storageImgBytes_ = parts.at(0).toLongLong();
        storageTotalBytes_ = parts.at(1).toLongLong();
        storageRecBytes_ = parts.at(2).toLongLong();
        storageRecCount_ = parts.at(3).toInt();
        storageTxtBytes_ = parts.at(4).toLongLong();
        storageScanned_ = true;

        refreshStorageDetail();
        storageSummary_->setStyleSheet(QString());
        storageSummary_->setText(tr("总计 %1").arg(formatBytes(storageTotalBytes_)));
        storageSummary_->setToolTip(QString());

        storageExpanded_ = true;
        storageDetail_->setVisible(true);
    });
    storageProc_->start(QStringLiteral("powershell"),
                        {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), ps});
}

void SettingsDialog::refreshStorageDetail()
{
    if (!storageScanned_ || !storageImg_) return;
    const bool showLimit = cleanCheck_ && cleanCheck_->isChecked();

    QString img = tr("%1 张 · %2")
                      .arg(store_->state.collection.size())
                      .arg(formatBytes(storageImgBytes_));
    if (showLimit)
        img += tr("（上限 %1 张）").arg(store_->state.imageLimit);
    storageImg_->setText(img);

    QString txt = tr("%1 条 · %2")
                      .arg(store_->state.texts.size())
                      .arg(formatBytes(storageTxtBytes_));
    if (showLimit)
        txt += tr("（上限 %1 条）").arg(store_->state.textLimit);
    storageTxt_->setText(txt);

    QString rec = tr("%1 个 · %2").arg(storageRecCount_).arg(formatBytes(storageRecBytes_));
    if (showLimit)
        rec += tr("（上限 %1 个）").arg(store_->state.recordLimit);
    if (storageRec_) storageRec_->setText(rec);

    storageOther_->setText(formatBytes(qMax<qint64>(
        0, storageTotalBytes_ - storageImgBytes_ - storageRecBytes_ - storageTxtBytes_)));
    storageTotal_->setText(formatBytes(storageTotalBytes_));
}

void SettingsDialog::buildData(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("数据"), this);
    root->addWidget(title);
    root = addSectionCard(root);

    // 存储空间（第一条）：点击标题行展开明细，右侧按钮扫描
    auto *storageBox = new QWidget(this);
    auto *storageCol = new QVBoxLayout(storageBox);
    storageCol->setContentsMargins(0, 0, 0, 0);
    storageCol->setSpacing(8);

    storageHeader_ = new QWidget(storageBox);
    storageHeader_->setCursor(Qt::PointingHandCursor);
    storageHeader_->installEventFilter(this);   // 点击整行展开 / 收起明细
    auto *storageRow = new QHBoxLayout(storageHeader_);
    storageRow->setContentsMargins(0, 0, 0, 0);
    storageRow->setSpacing(8);
    auto *storageLab = new QLabel(tr("存储空间"), storageHeader_);
    storageLab->setObjectName(QStringLiteral("rowLabel"));
    storageRow->addWidget(storageLab);
    storageRow->addStretch(1);
    storageSummary_ = new QLabel(tr("未扫描"), storageHeader_);
    storageSummary_->setStyleSheet(QStringLiteral("color:#8A94A6;font-size:14px;"));
    storageRow->addWidget(storageSummary_);
    storageBtn_ = new SettingsButton(tr("扫描"), storageHeader_);
    storageBtn_->setCursor(Qt::PointingHandCursor);
    storageBtn_->setMinimumHeight(30);
    // 文本会在「扫描 / 扫描中… / 重新扫描」之间切换，按最长的文本预留宽度避免被截断
    storageBtn_->setMinimumWidth(
        storageBtn_->fontMetrics().horizontalAdvance(tr("重新扫描")) + 32);
    storageBtn_->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    storageRow->addWidget(storageBtn_);
    storageCol->addWidget(storageHeader_);

    storageDetail_ = new QWidget(storageBox);
    auto *detailGrid = new QGridLayout(storageDetail_);
    detailGrid->setContentsMargins(0, 0, 0, 0);
    detailGrid->setHorizontalSpacing(16);
    detailGrid->setVerticalSpacing(6);
    const QStringList names = {tr("图片篮子"), tr("文字笔记"), tr("录屏胶卷"), tr("配置与其它"), tr("总计")};
    QLabel **targets[] = {&storageImg_, &storageTxt_, &storageRec_, &storageOther_, &storageTotal_};
    for (int i = 0; i < names.size(); ++i) {
        auto *name = new QLabel(names.at(i), storageDetail_);
        name->setStyleSheet(QStringLiteral("color:") + UiMode::pick("#7A8699", "#8B95A8") + ";font-size:14px;");
        auto *value = new QLabel(QStringLiteral("—"), storageDetail_);
        value->setStyleSheet(QStringLiteral("color:") + UiMode::pick("#33405A", "#C9D2E2") + ";font-size:14px;");
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        detailGrid->addWidget(name, i, 0);
        detailGrid->addWidget(value, i, 1);
        *targets[i] = value;
    }
    storageDetail_->setVisible(false);
    storageCol->addWidget(storageDetail_);
    root->addWidget(storageBox);

    connect(storageBtn_, &QPushButton::clicked, this, [this]{ startStorageScan(); });

    // 每行：左侧描述 + 右侧按钮（导出行另外带状态、进度与百分比）
    auto makeRow = [this](const QString &desc) {
        auto *r = new QHBoxLayout;
        r->setContentsMargins(0, 0, 0, 0);
        r->setSpacing(8);
        auto *lab = new QLabel(desc, this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        r->addWidget(lab);
        return r;
    };

    // 导出：描述 + 状态 + 弹簧 + 进度 + 百分比 + 按钮
    auto *exportRow = makeRow(tr("导出数据备份"));
    exportRow_ = exportRow;
    exportStatus_ = new QLabel(this);
    exportStatus_->setObjectName(QStringLiteral("status"));
    exportStatus_->setVisible(false);
    exportRow->addWidget(exportStatus_);
    exportRow->addStretch(1);
    exportSpacerIndex_ = exportRow->count() - 1;

    exportProgress_ = new QProgressBar(this);
    exportProgress_->setRange(0, 100);
    exportProgress_->setValue(0);
    exportProgress_->setTextVisible(false);
    exportProgress_->setFixedHeight(12);
    exportProgress_->setMinimumWidth(120);
    exportProgress_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    exportProgress_->setVisible(false);
    exportRow->addWidget(exportProgress_);

    exportPercent_ = new QLabel(tr("0%"), this);
    exportPercent_->setObjectName(QStringLiteral("percent"));
    exportPercent_->setFixedWidth(40);
    exportPercent_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    exportPercent_->setVisible(false);
    exportRow->addWidget(exportPercent_);

    exportBtn_ = new SettingsButton(tr("导出"), this);
    exportBtn_->setCursor(Qt::PointingHandCursor);
    exportBtn_->setMinimumHeight(30);   // 最小 30，实际高度随字号自适应，避免文字被裁剪
    exportRow->addWidget(exportBtn_);
    root->addLayout(exportRow);

    // 导入
    auto *importRow = makeRow(tr("导入数据备份"));
    importStatus_ = new QLabel(this);
    importStatus_->setObjectName(QStringLiteral("status"));
    importStatus_->setVisible(false);
    importRow->addWidget(importStatus_);
    importRow->addStretch(1);
    importBtn_ = new SettingsButton(tr("导入"), this);
    importBtn_->setCursor(Qt::PointingHandCursor);
    importBtn_->setMinimumHeight(30);
    importRow->addWidget(importBtn_);
    root->addLayout(importRow);

    // 打开数据目录
    auto *openRow = makeRow(tr("打开数据目录"));
    openRow->addStretch(1);
    auto *openBtn = new SettingsButton(tr("打开"), this);
    openBtn->setCursor(Qt::PointingHandCursor);
    openBtn->setMinimumHeight(30);
    openRow->addWidget(openBtn);
    root->addLayout(openRow);

    // 数据维护：仅清理 Captures 中未被任何图片记录引用的文件
    auto *orphanRow = makeRow(tr("清除无关图片"));
    orphanRow->addStretch(1);
    auto *orphanBtn = new SettingsButton(tr("清理"), this);
    orphanBtn->setCursor(Qt::PointingHandCursor);
    orphanBtn->setMinimumHeight(30);
    orphanRow->addWidget(orphanBtn);
    root->addLayout(orphanRow);

    auto *orphanVideoRow = makeRow(tr("清除无关视频"));
    orphanVideoRow->addStretch(1);
    auto *orphanVideoBtn = new SettingsButton(tr("清理"), this);
    orphanVideoBtn->setCursor(Qt::PointingHandCursor);
    orphanVideoBtn->setMinimumHeight(30);
    orphanVideoRow->addWidget(orphanVideoBtn);
    root->addLayout(orphanVideoRow);

    auto *clearImagesRow = makeRow(tr("清空图片篮子"));
    clearImagesRow->addStretch(1);
    auto *clearImagesBtn = new SettingsButton(tr("清空"), this);
    clearImagesBtn->setCursor(Qt::PointingHandCursor);
    clearImagesBtn->setMinimumHeight(30);
    clearImagesRow->addWidget(clearImagesBtn);
    root->addLayout(clearImagesRow);

    auto *clearTextsRow = makeRow(tr("清空文字笔记"));
    clearTextsRow->addStretch(1);
    auto *clearTextsBtn = new SettingsButton(tr("清空"), this);
    clearTextsBtn->setCursor(Qt::PointingHandCursor);
    clearTextsBtn->setMinimumHeight(30);
    clearTextsRow->addWidget(clearTextsBtn);
    root->addLayout(clearTextsRow);

    auto *clearRecordingsRow = makeRow(tr("清空录屏胶卷"));
    clearRecordingsRow->addStretch(1);
    auto *clearRecordingsBtn = new SettingsButton(tr("清空"), this);
    clearRecordingsBtn->setCursor(Qt::PointingHandCursor);
    clearRecordingsBtn->setMinimumHeight(30);
    clearRecordingsRow->addWidget(clearRecordingsBtn);
    root->addLayout(clearRecordingsRow);

    auto *clearColorRow = makeRow(tr("清空取色记录"));
    clearColorRow->addStretch(1);
    auto *clearColorBtn = new SettingsButton(tr("清空"), this);
    clearColorBtn->setCursor(Qt::PointingHandCursor);
    clearColorBtn->setMinimumHeight(30);
    clearColorRow->addWidget(clearColorBtn);
    root->addLayout(clearColorRow);

    // 右侧操作按钮：中文下统一按 4 个汉字的宽度（含左右内边距）；
    // 英文文案更长时按实际文案宽度扩展，保证任何语言下不被截断且左右边缘对齐。
    // 悬停 / 按下使用明显的主题色反馈（公共 QPushButton:hover 在浅色卡片上几乎看不出变化）。
    const QVector<QPushButton *> actionButtons = {
        storageBtn_, exportBtn_, importBtn_, openBtn,
        orphanBtn, orphanVideoBtn, clearImagesBtn, clearTextsBtn, clearRecordingsBtn,
        clearColorBtn
    };
    for (QPushButton *button : actionButtons) {
        button->setFixedHeight(32);
        button->ensurePolished();
    }
    storageBtn_->ensurePolished();
    int actionWidth = storageBtn_->fontMetrics().horizontalAdvance(QStringLiteral("四个汉字")) + 36;
    for (QPushButton *button : actionButtons) {
        button->ensurePolished();
        actionWidth = qMax(actionWidth, button->sizeHint().width());
    }
    for (QPushButton *button : actionButtons) button->setFixedWidth(actionWidth);

    auto refreshStorageAfterChange = [this]{
        storageScanned_ = false;
        if (storageExpanded_) startStorageScan();
    };

    connect(orphanBtn, &QPushButton::clicked, this, [this, refreshStorageAfterChange]{
        auto normalized = [](const QString &path){
            return QDir::cleanPath(QFileInfo(path).absoluteFilePath()).toLower();
        };
        QSet<QString> referenced;
        for (const QString &path : store_->state.collection) referenced.insert(normalized(path));
        for (const QString &path : store_->state.images) referenced.insert(normalized(path));

        QStringList orphans;
        qint64 totalBytes = 0;
        const QStringList filters = {QStringLiteral("*.png"), QStringLiteral("*.jpg"),
                                     QStringLiteral("*.jpeg"), QStringLiteral("*.bmp"),
                                     QStringLiteral("*.gif"), QStringLiteral("*.webp")};
        QDirIterator it(store_->inbox, filters, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            if (referenced.contains(normalized(path))) continue;
            orphans.append(path);
            totalBytes += it.fileInfo().size();
        }
        if (orphans.isEmpty()) {
            QMessageBox::information(this, tr("清除无关图片"), tr("没有需要清理的无关图片。"));
            return;
        }
        const QString message = tr("发现 %1 张未被软件记录引用的图片，共 %2。"
                                   "这些图片将移入回收站，是否继续？")
            .arg(orphans.size()).arg(formatBytes(totalBytes));
        if (QMessageBox::question(this, tr("清除无关图片"), message,
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes) return;

        int removed = 0;
        for (const QString &path : orphans)
            if (QFile::moveToTrash(path)) ++removed;
        const int failed = orphans.size() - removed;
        const QString result = failed > 0
            ? tr("已清理 %1 张无关图片，%2 张未能移入回收站。").arg(removed).arg(failed)
            : tr("已清理 %1 张无关图片。").arg(removed);
        QMessageBox::information(this, tr("清除无关图片"), result);
        refreshStorageAfterChange();
    });

    connect(clearImagesBtn, &QPushButton::clicked, this, [this, refreshStorageAfterChange]{
        if (store_->state.collection.isEmpty() && store_->state.images.isEmpty()) {
            QMessageBox::information(this, tr("清空图片篮子"), tr("图片篮子已经是空的。"));
            return;
        }
        const QString message = tr("将清空挂绳和图片篮子中的全部图片。软件数据目录内的图片会移入回收站，"
                                   "外部原图不会删除。是否继续？");
        if (QMessageBox::question(this, tr("清空图片篮子"), message,
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes) return;
        emit clearImagesRequested();
        refreshStorageAfterChange();
    });

    connect(clearTextsBtn, &QPushButton::clicked, this, [this, refreshStorageAfterChange]{
        if (store_->state.texts.isEmpty()) {
            QMessageBox::information(this, tr("清空文字笔记"), tr("文字笔记已经是空的。"));
            return;
        }
        if (QMessageBox::question(this, tr("清空文字笔记"),
                                  tr("将永久删除全部文字笔记，此操作无法撤销。是否继续？"),
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes) return;
        emit clearTextsRequested();
        refreshStorageAfterChange();
    });

    // 清除无关视频：只保留软件自己录制的文件（录屏_yyyyMMdd_HHmmss.mp4 / Record_…），
    // 其余放进录像目录的视频视为外部文件，移入回收站
    connect(orphanVideoBtn, &QPushButton::clicked, this, [this, refreshStorageAfterChange]{
        QString folder = store_->state.recordFolder;
        if (folder.isEmpty()) folder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
        QDir dir(folder);
        static const QRegularExpression own(
            QStringLiteral("^(?:录屏_|Record_)\\d{8}_\\d{6}(?: \\(\\d+\\))?\\.mp4$"),
            QRegularExpression::CaseInsensitiveOption);
        const QStringList filters = {
            QStringLiteral("*.mp4"), QStringLiteral("*.mov"), QStringLiteral("*.avi"),
            QStringLiteral("*.mkv"), QStringLiteral("*.wmv"), QStringLiteral("*.flv"),
            QStringLiteral("*.webm"), QStringLiteral("*.m4v") };
        QStringList orphans;
        qint64 totalBytes = 0;
        const QFileInfoList entries = dir.entryInfoList(filters, QDir::Files);
        for (const QFileInfo &fi : entries) {
            if (own.match(fi.fileName()).hasMatch()) continue;
            orphans.append(fi.absoluteFilePath());
            totalBytes += fi.size();
        }
        if (orphans.isEmpty()) {
            QMessageBox::information(this, tr("清除无关视频"), tr("没有需要清理的无关视频。"));
            return;
        }
        const QString message = tr("发现 %1 个不受软件控制的视频，共 %2。"
                                   "这些视频将移入回收站，是否继续？")
            .arg(orphans.size()).arg(formatBytes(totalBytes));
        if (QMessageBox::question(this, tr("清除无关视频"), message,
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes) return;

        int removed = 0;
        for (const QString &path : orphans) {
            if (QFile::moveToTrash(path)) ++removed;
            store_->state.recordingFavorites.removeAll(path);
        }
        store_->save();
        const int failed = orphans.size() - removed;
        const QString result = failed > 0
            ? tr("已清理 %1 个无关视频，%2 个未能移入回收站。").arg(removed).arg(failed)
            : tr("已清理 %1 个无关视频。").arg(removed);
        QMessageBox::information(this, tr("清除无关视频"), result);
        emit recordingsChanged();
        refreshStorageAfterChange();
    });

    // 清空录屏胶卷：把录像目录中的全部 mp4 移入回收站，并清掉收藏记录
    connect(clearRecordingsBtn, &QPushButton::clicked, this, [this, refreshStorageAfterChange]{
        QString folder = store_->state.recordFolder;
        if (folder.isEmpty()) folder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
        QDir dir(folder);
        const QFileInfoList files = dir.entryInfoList(
            QStringList() << QStringLiteral("*.mp4"), QDir::Files);
        if (files.isEmpty() && store_->state.recordingFavorites.isEmpty()) {
            QMessageBox::information(this, tr("清空录屏胶卷"), tr("录屏胶卷已经是空的。"));
            return;
        }
        if (QMessageBox::question(this, tr("清空录屏胶卷"),
                                  tr("将清空录屏胶卷中的全部录屏，文件会移入回收站。是否继续？"),
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes) return;
        for (const QFileInfo &fi : files)
            QFile::moveToTrash(fi.absoluteFilePath());
        store_->state.recordingFavorites.clear();
        store_->save();
        emit recordingsChanged();
        refreshStorageAfterChange();
    });

    connect(clearColorBtn, &QPushButton::clicked, this, [this, refreshStorageAfterChange]{
        if (store_->state.colorHistory.isEmpty()) {
            QMessageBox::information(this, tr("清空取色记录"),
                                     tr("取色记录已经是空的。"));
            return;
        }
        if (QMessageBox::question(
                this, tr("清空取色记录"),
                tr("将永久删除全部取色记录，此操作无法撤销。是否继续？"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        emit clearColorHistoryRequested();
        refreshStorageAfterChange();
    });

    connect(openBtn, &QPushButton::clicked, this, [this]{
        QDesktopServices::openUrl(QUrl::fromLocalFile(store_->root));
    });

    // 导出备份：异步调用系统 PowerShell 压缩 data/，按 zip 增长估算进度
    connect(exportBtn_, &QPushButton::clicked, this, [this]{
        if (exportProc_) return;
        const QString defName = QStringLiteral("PicRope-backup-%1.zip")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        const QString dest = AppDialog::getSaveFileName(
            this, tr("导出数据备份"), defName, tr("Zip 压缩包 (*.zip)"));
        if (dest.isEmpty()) return;

        // 估算数据目录总字节数，作为进度分母
        qint64 total = 0;
        QDirIterator it(store_->root, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            total += it.fileInfo().size();
        }
        exportTotal_ = qMax<qint64>(total, 1);
        exportPath_ = dest;

        exportStatus_->setVisible(false);
        exportBtn_->setEnabled(false);
        exportBtn_->setText(tr("导出中…"));
        exportRow_->setStretch(exportSpacerIndex_, 0);
        exportRow_->setStretch(exportRow_->indexOf(exportProgress_), 1);
        exportProgress_->setValue(0);
        exportPercent_->setText(tr("0%"));
        exportProgress_->setVisible(true);
        exportPercent_->setVisible(true);

        exportTimer_ = new QTimer(this);
        exportTimer_->setInterval(200);
        connect(exportTimer_, &QTimer::timeout, this, [this]{
            const qint64 written = QFileInfo(exportPath_).size();
            const qint64 pct = qBound<qint64>(qint64(0), written * 100 / exportTotal_, qint64(99));
            exportProgress_->setValue(int(pct));
            exportPercent_->setText(QStringLiteral("%1%").arg(pct));
        });
        exportTimer_->start();

        exportProc_ = new QProcess(this);
        connect(exportProc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int code, QProcess::ExitStatus st){
            exportTimer_->stop();
            exportTimer_->deleteLater();
            exportTimer_ = nullptr;
            QProcess *proc = exportProc_;
            exportProc_ = nullptr;
            const QString err = QString::fromLocal8Bit(proc->readAllStandardError());
            proc->deleteLater();

            exportBtn_->setEnabled(true);
            exportBtn_->setText(tr("导出"));
            exportRow_->setStretch(exportSpacerIndex_, 1);
            exportRow_->setStretch(exportRow_->indexOf(exportProgress_), 0);
            exportProgress_->setVisible(false);
            exportPercent_->setVisible(false);

            // 完成后只在行内短暂显示状态（成功 / 失败均 3 秒后自动消失），不弹窗
            const bool ok = (st == QProcess::NormalExit && code == 0);
            const QString msg = ok ? tr("导出完成") : tr("导出失败");
            exportStatus_->setStyleSheet(ok ? QString()
                                            : QStringLiteral("color:#C0392B;"));
            exportStatus_->setText(msg);
            exportStatus_->setToolTip(ok ? exportPath_ : err);
            exportStatus_->setVisible(true);
            QTimer::singleShot(3000, exportStatus_, [this, msg]{
                if (exportStatus_->text() == msg)
                    exportStatus_->setVisible(false);
            });
        });

        const QString ps = QStringLiteral(
            "Compress-Archive -Path '%1\\*' -DestinationPath '%2' -Force")
            .arg(QDir::toNativeSeparators(store_->root),
                 QDir::toNativeSeparators(dest));
        exportProc_->start(QStringLiteral("powershell"),
                           {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), ps});
    });

    // 导入备份：异步解压到临时目录，定位含 config.json（或旧 state.json）的根，再合并覆盖到 data/；
    // 兼容本应用导出的包（内容直接在根）与带顶层文件夹的压缩包
    connect(importBtn_, &QPushButton::clicked, this, [this]{
        if (importProc_) return;
        const QString src = AppDialog::getOpenFileName(
            this, tr("导入数据备份"), QString(), tr("Zip 压缩包 (*.zip)"));
        if (src.isEmpty()) return;

        QMessageBox confirm(QMessageBox::Warning, tr("导入数据备份"),
            tr("导入将用备份中的内容覆盖当前设置与数据（图片、文字笔记等），"
               "建议先导出一份当前备份。是否继续？"),
            QMessageBox::Yes | QMessageBox::No);
        confirm.setDefaultButton(QMessageBox::No);
        if (confirm.exec() != QMessageBox::Yes) return;

        const QString ps = QStringLiteral(
            "$tmp = Join-Path $env:TEMP ('PicRope_import_' + [guid]::NewGuid().ToString());"
            "Expand-Archive -Path '%1' -DestinationPath $tmp -Force;"
            "$d = $tmp;"
            "if (-not (Test-Path (Join-Path $d 'config.json')) -and "
            "-not (Test-Path (Join-Path $d 'state.json'))) {"
            " $sub = Get-ChildItem -Path $tmp -Directory | Select-Object -First 1;"
            " if ($sub) { $d = $sub.FullName }"
            "};"
            "Copy-Item -Path (Join-Path $d '*') -Destination '%2' -Recurse -Force;"
            "Remove-Item -Path $tmp -Recurse -Force")
            .arg(QDir::toNativeSeparators(src),
                 QDir::toNativeSeparators(store_->root));

        importStatus_->setVisible(false);
        importBtn_->setEnabled(false);
        importBtn_->setText(tr("导入中…"));

        importProc_ = new QProcess(this);
        connect(importProc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int code, QProcess::ExitStatus st){
            QProcess *proc = importProc_;
            importProc_ = nullptr;
            const QString err = QString::fromLocal8Bit(proc->readAllStandardError());
            proc->deleteLater();

            importBtn_->setEnabled(true);
            importBtn_->setText(tr("导入"));
            const bool ok = (st == QProcess::NormalExit && code == 0);

            importStatus_->setStyleSheet(ok ? QString()
                                            : QStringLiteral("color:#C0392B;"));
            const QString msg = ok ? tr("导入完成") : tr("导入失败");
            importStatus_->setText(msg);
            importStatus_->setToolTip(ok ? QString() : err);
            importStatus_->setVisible(true);
            QTimer::singleShot(ok ? 5000 : 3000, importStatus_, [this, msg]{
                if (importStatus_->text() == msg)
                    importStatus_->setVisible(false);
            });
            if (!ok) return;   // 失败只在行内提示，不弹窗

            // 导入内容需重启才能完全生效
            QMessageBox done(QMessageBox::Question, tr("导入数据备份"),
                             tr("数据已导入，需要重启图绳才能完全生效，是否立即重启？"),
                             QMessageBox::Yes | QMessageBox::No);
            done.setDefaultButton(QMessageBox::Yes);
            if (done.exec() != QMessageBox::Yes) return;
            QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList());
            QCoreApplication::quit();
        });

        importProc_->start(QStringLiteral("powershell"),
                           {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), ps});
    });

    // 底部小字：说明数据清理的范围
    auto *cleanupNote = new QLabel(
        tr("说明：清除无关图片与清除无关视频只清理不受软件控制、"
           "通过移动或复制等方式放入对应文件夹的图片或视频。"), this);
    cleanupNote->setWordWrap(true);
    cleanupNote->setStyleSheet(QStringLiteral("QLabel{font-size:12px;color:%1;}")
        .arg(UiMode::pick(QStringLiteral("#6B7788"), QStringLiteral("#9AA5B8"))));
    root->addWidget(cleanupNote);

}

void SettingsDialog::buildOther(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("其他"), this);
    root->addWidget(title);
    root = addSectionCard(root);

    // 与数据分区一致：左侧描述 + 右侧按钮
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    auto *lab = new QLabel(tr("恢复默认设置"), this);
    lab->setObjectName(QStringLiteral("rowLabel"));
    row->addWidget(lab);
    row->addStretch(1);
    auto *resetBtn = new SettingsButton(tr("恢复默认"), this);
    resetBtn->setCursor(Qt::PointingHandCursor);
    resetBtn->setMinimumHeight(30);
    row->addWidget(resetBtn);
    root->addLayout(row);

    // 恢复默认设置：保留图片、文字与收集的文件，其余项还原，重启后完全生效
    connect(resetBtn, &QPushButton::clicked, this, [this]{
        QMessageBox box(QMessageBox::Warning, tr("恢复默认设置"),
                        tr("所有设置项将恢复为默认值（图片、文字笔记与收集的文件都会保留），"
                           "是否继续？"),
                        QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::No);
        if (box.exec() != QMessageBox::Yes) return;

        SavedState def;
        def.images = store_->state.images;
        def.collection = store_->state.collection;
        def.favoriteImages = store_->state.favoriteImages;
        def.recordingFavorites = store_->state.recordingFavorites;
        def.texts = store_->state.texts;
        def.colorHistory = store_->state.colorHistory;
        store_->state = def;
        store_->save();

        QMessageBox done(QMessageBox::Question, tr("恢复默认设置"),
                         tr("已恢复默认设置，重启后完全生效，是否立即重启图绳？"),
                         QMessageBox::Yes | QMessageBox::No);
        done.setDefaultButton(QMessageBox::Yes);
        if (done.exec() != QMessageBox::Yes) return;
        QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList());
        QCoreApplication::quit();
    });
}

void SettingsDialog::buildAbout(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("关于"), this);
    root->addWidget(title);
    root = addSectionCard(root);
    auto addRow = [this, root](QHBoxLayout *row){
        auto *container = new QWidget(this);
        container->setLayout(row);
        container->setFixedHeight(standardRowHeight_);
        root->addWidget(container);
        return container;
    };

    // 自动检查更新
    auto *autoRow = new QHBoxLayout;
    autoRow->setContentsMargins(0, 0, 0, 0);
    auto *autoLabel = new QLabel(tr("自动检查更新"), this);
    autoLabel->setObjectName(QStringLiteral("rowLabel"));
    autoRow->addWidget(autoLabel);
    autoRow->addStretch(1);

    auto *autoCheck = new ToggleSwitch(this);
    autoCheck->setChecked(store_->state.autoCheckUpdate);
    autoRow->addWidget(autoCheck);
    connect(autoCheck, &QCheckBox::toggled, this, [this](bool on){
        store_->state.autoCheckUpdate = on;
        store_->save();
    });
    addRow(autoRow);

    // 当前版本 + 检查结果 + 下载进度 + 检查更新，全部排在同一行
    auto *verRow = new QHBoxLayout;
    updateRow_ = verRow;
    verRow->setContentsMargins(0, 0, 0, 0);
    verRow->setSpacing(8);
    auto *verLabel = new QLabel(
        tr("当前版本为 %1").arg(QCoreApplication::applicationVersion()), this);
    verLabel->setObjectName(QStringLiteral("rowLabel"));
    verRow->addWidget(verLabel);

    // 检查结果提示（例如“当前已是最新版”）：紧跟在当前版本后面
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("status"));
    status_->setVisible(false);
    verRow->addWidget(status_);

    // 平时的弹簧：把「检查更新」按钮顶到最右；下载时让位给进度条
    verRow->addStretch(1);
    updateSpacerIndex_ = verRow->count() - 1;

    // 下载进度与百分比：显示在当前版本与「检查更新」按钮之间
    progress_ = new QProgressBar(this);
    progress_->setRange(0, 100);
    progress_->setValue(0);
    progress_->setTextVisible(false);
    progress_->setFixedHeight(12);
    progress_->setMinimumWidth(140);
    progress_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    progress_->setVisible(false);
    verRow->addWidget(progress_);

    percent_ = new QLabel(tr("0%"), this);
    percent_->setObjectName(QStringLiteral("percent"));
    percent_->setFixedWidth(40);
    percent_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    percent_->setVisible(false);
    verRow->addWidget(percent_);

    checkBtn_ = new SettingsButton(tr("检查更新"), this);
    checkBtn_->setCursor(Qt::PointingHandCursor);
    checkBtn_->setMinimumHeight(30);
    connect(checkBtn_, &QPushButton::clicked, this, &SettingsDialog::startManualCheck);
    verRow->addWidget(checkBtn_);
    addRow(verRow);

    // 项目主页：仿 GitHub 仓库链接的浅色胶囊按钮，点击用默认浏览器打开
    auto *projectRow = new QHBoxLayout;
    projectRow->setContentsMargins(0, 0, 0, 0);
    auto *projectLabel = new QLabel(tr("项目链接"), this);
    projectLabel->setObjectName(QStringLiteral("rowLabel"));
    projectRow->addWidget(projectLabel);
    projectRow->addStretch(1);
    auto *projectBtn = new SettingsButton(QStringLiteral("2058763315/qt_PicRope  ↗"), this);
    projectBtn->setCursor(Qt::PointingHandCursor);
    projectBtn->setToolTip(tr("在浏览器中打开 GitHub 项目页"));
    const QUrl projectUrl(QStringLiteral("https://github.com/2058763315/qt_PicRope"));
    connect(projectBtn, &QPushButton::clicked, this, [projectUrl]{
        QDesktopServices::openUrl(projectUrl);
    });
    projectRow->addWidget(projectBtn);
    addRow(projectRow);
}

void SettingsDialog::startManualCheck()
{
    if (downloading_) return;

    status_->setVisible(false);
    checkBtn_->setEnabled(false);
    checkBtn_->setText(tr("检查中…"));
    updater_->checkLatest();
}

void SettingsDialog::beginDownload(const QUrl &url)
{
    downloading_ = true;
    status_->setVisible(false);
    // 下载时弹簧让位，进度条拉伸占满版本号与按钮之间的全部空间
    updateRow_->setStretch(updateSpacerIndex_, 0);
    updateRow_->setStretch(updateRow_->indexOf(progress_), 1);
    checkBtn_->setEnabled(false);
    checkBtn_->setText(tr("下载中…"));
    progress_->setValue(0);
    percent_->setText(tr("0%"));
    progress_->setVisible(true);
    percent_->setVisible(true);
    updater_->download(url);
}

void SettingsDialog::launchInstaller(const QString &filePath)
{
    percent_->setText(tr("100%"));
    progress_->setValue(100);
    checkBtn_->setText(tr("正在安装…"));

    if (!QProcess::startDetached(filePath)) {
        downloading_ = false;
        resetUpdateUi();
        QMessageBox::warning(this, tr("检查更新"),
                             tr("无法启动安装程序：%1").arg(filePath));
        return;
    }
    QCoreApplication::quit();
}

void SettingsDialog::resetUpdateUi()
{
    downloading_ = false;
    status_->setVisible(false);
    checkBtn_->setEnabled(true);
    checkBtn_->setText(tr("检查更新"));
    // 恢复弹簧：按钮回到最右，进度条不再占位
    updateRow_->setStretch(updateSpacerIndex_, 1);
    updateRow_->setStretch(updateRow_->indexOf(progress_), 0);
    progress_->setVisible(false);
    percent_->setVisible(false);
}
