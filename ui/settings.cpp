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
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QFileInfo>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMessageBox>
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
#include <QStyleFactory>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "state.h"
#include "themes.h"
#include "updater.h"

namespace {

// 勾选框：选中后蓝色底 + 白色对号，避免深色对号看不清
class WhiteCheckBox : public QCheckBox
{
public:
    explicit WhiteCheckBox(QWidget *parent = nullptr) : QCheckBox(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        QFont f = font();
        f.setPixelSize(16);
        setFont(f);
    }

    // 勾选框 + 右侧文字：有文字时宽度按文字实际宽度扩展
    QSize sizeHint() const override
    {
        const int tw = text().isEmpty() ? 0 : kTextGap + fontMetrics().horizontalAdvance(text());
        return QSize(20 + tw, qMax(20, fontMetrics().height() + 2));
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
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

        const bool on = isChecked();
        const qreal top = (height() - 18.4) / 2.0;
        const QRectF box(0.8, top + 0.8, 18.4, 18.4);

        QColor border = UiMode::color("#C6D0DF", "#4B5568");
        if (on) border = Accent::base();
        else if (underMouse()) border = Accent::strong();

        p.setPen(QPen(border, 1.3));
        p.setBrush(on ? Accent::base() : UiMode::color("#FFFFFF", "#2C323F"));
        p.drawRoundedRect(box, 5, 5);

        if (on) {
            // 对号按勾选框中心垂直居中
            p.save();
            p.translate(0, top);
            QPainterPath check;
            check.moveTo(5.0, 10.2);
            check.lineTo(8.4, 13.5);
            check.lineTo(15.0, 6.6);
            p.setPen(QPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(check);
            p.restore();
        }

        // 文字由本类自行绘制（不调用基类 paintEvent）
        if (!text().isEmpty()) {
            p.setPen(UiMode::color("#33405A", "#C9D2E2"));
            p.drawText(QRectF(kTextGap, 0, width() - kTextGap, height()),
                       Qt::AlignLeft | Qt::AlignVCenter, text());
        }
    }

private:
    static constexpr int kTextGap = 26;
};

// 设置页滑块不接收滚轮改值：忽略后事件继续向父级传播，由滚动区处理页面滚动
class NoWheelSlider : public QSlider
{
public:
    using QSlider::QSlider;

protected:
    void wheelEvent(QWheelEvent *event) override { event->ignore(); }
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
        + "QFrame#seg QPushButton:hover{color:" + Accent::softTextHex() + ";}"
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
        setFixedSize(150, 116);   // 一行四个外观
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
// 内容区顶部留白：快捷跳转与滚动高亮都按这个值对齐标题位置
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

    // 左右两栏：左侧分区导航，右侧滚动内容
    auto *split = new QWidget(this);
    auto *splitLayout = new QHBoxLayout(split);
    splitLayout->setContentsMargins(0, 0, 0, 0);
    splitLayout->setSpacing(14);

    // 内容放进滚动区：窗口高度不够时上下滑动，不再为了塞下内容拉高窗口
    scroll_ = new QScrollArea(split);
    scroll_->setObjectName(QStringLiteral("settingsScroll"));
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll_->viewport()->setAutoFillBackground(false);
    // 设置窗口本身是透明窗口：滚动区、内容容器都必须画白底，否则会透出桌面
    scroll_->setAutoFillBackground(true);
    QPalette scrollPal = scroll_->palette();
    scrollPal.setColor(QPalette::Window, UiMode::color("#FDFEFF", "#20242C"));
    scroll_->setPalette(scrollPal);

    auto *body = new QWidget;
    body->setObjectName(QStringLiteral("settingsBody"));
    // 只对容器自身设背景，避免级联把下拉弹层也刷成透明
    body->setAutoFillBackground(true);
    QPalette bodyPal = body->palette();
    bodyPal.setColor(QPalette::Window, UiMode::color("#FDFEFF", "#20242C"));
    body->setPalette(bodyPal);
    auto *root = new QVBoxLayout(body);
    root->setContentsMargins(0, kContentTop, 18, 0);   // 内容区上边距（与快捷跳转的定位基准一致）
    root->setSpacing(12);

    buildFeatures(root);
    root->addSpacing(10);
    buildShortcuts(root);
    root->addSpacing(10);
    buildAppearance(root);
    root->addSpacing(10);
    buildData(root);
    root->addSpacing(10);
    buildOther(root);
    root->addSpacing(10);
    buildAbout(root);
    root->addStretch(1);

    scroll_->setWidget(body);
    splitLayout->addWidget(buildNav(), 0);
    splitLayout->addWidget(scroll_, 1);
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
}

int SettingsDialog::scrollValue() const
{
    return scroll_ ? scroll_->verticalScrollBar()->value() : 0;
}

void SettingsDialog::setScrollValue(int v)
{
    if (scroll_) scroll_->verticalScrollBar()->setValue(v);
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

    // 托盘侧可能改过的开关与下拉，这里一并同步（不触发回写）
    auto syncCheck = [](QCheckBox *box, bool on){
        if (!box) return;
        const QSignalBlocker b(box);
        box->setChecked(on);
    };
    syncCheck(clipCheck_, store_->state.collectClipboard);
    syncCheck(textCheck_, store_->state.collectTextClipboard);
    syncCheck(hangCheck_, store_->state.autoHang);

    syncSegmented(sizeGroup_, store_->state.cardSize);
    syncSegmented(opacityGroup_, store_->state.shelfOpacity);
    syncSegmented(delayGroup_, store_->state.hideDelayMs);
    syncSegmented(renderGroup_, store_->state.textRendering);

    if (hotkeyEdit_) {
        const QSignalBlocker b(hotkeyEdit_);
        hotkeyEdit_->setKeySequence(QKeySequence(store_->state.toggleHotkey));
    }

    if (cleanCheck_) {
        const QSignalBlocker b(cleanCheck_);
        cleanCheck_->setChecked(store_->state.autoClean);
        if (limitBox_) limitBox_->setVisible(store_->state.autoClean);
    }
    if (imageLimitSpin_) {
        const QSignalBlocker b(imageLimitSpin_);
        imageLimitSpin_->setValue(store_->state.imageLimit);
    }
    if (textLimitSpin_) {
        const QSignalBlocker b(textLimitSpin_);
        textLimitSpin_->setValue(store_->state.textLimit);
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

    const QVector<QPair<QString, QString>> items = {
        {QStringLiteral("features"),   tr("功能")},
        {QStringLiteral("shortcuts"),  tr("快捷键")},
        {QStringLiteral("appearance"), tr("外观")},
        {QStringLiteral("data"),       tr("数据")},
        {QStringLiteral("other"),      tr("其他")},
        {QStringLiteral("about"),      tr("关于")},
    };
    int id = 0;
    for (const auto &it : items) {
        auto *btn = new QPushButton(it.second, nav);
        btn->setObjectName(QStringLiteral("navBtn"));
        btn->setStyleSheet(navButtonStyle());
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        // 高度向上取整到 4 的倍数，保证每行顶部都落在整像素上，描边四边等粗
        btn->ensurePolished();
        btn->setFixedHeight(((btn->sizeHint().height() + 3) / 4) * 4);
        navGroup_->addButton(btn, id++);
        lay->addWidget(btn);
        const QString key = it.first;
        connect(btn, &QPushButton::clicked, this, [this, key]{
            // 点击后短暂锁定高亮：否则滚动到目标位置时，滚动信号会按当前
            // 位置把高亮改回上一分区（数据 / 关于位于底部时尤其明显）
            navPinning_ = true;
            QTimer::singleShot(400, this, [this]{ navPinning_ = false; });
            scrollToSection(key);
        });
    }
    lay->addStretch(1);
    if (auto *first = navGroup_->button(0)) first->setChecked(true);

    // 滚动时根据当前位置高亮对应分区
    if (scroll_) {
        connect(scroll_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v){
            if (navPinning_) return;   // 点击跳转的锁定期内不按位置改高亮
            const QStringList keys = {QStringLiteral("features"), QStringLiteral("shortcuts"),
                                      QStringLiteral("appearance"), QStringLiteral("data"),
                                      QStringLiteral("other"), QStringLiteral("about")};
            int best = 0;
            for (int i = 0; i < keys.size(); ++i) {
                QWidget *w = anchors_.value(keys.at(i));
                if (w && w->y() - kContentTop <= v) best = i;
            }
            // 滚到底部时，标题可能仍在视口下方，按可视范围补选最后一个
            auto *bar = scroll_->verticalScrollBar();
            if (bar->value() >= bar->maximum() - 2) {
                const int bottom = v + scroll_->viewport()->height();
                for (int i = 0; i < keys.size(); ++i) {
                    QWidget *w = anchors_.value(keys.at(i));
                    if (w && w->y() <= bottom) best = i;
                }
            }
            if (navGroup_ && navGroup_->button(best))
                navGroup_->button(best)->setChecked(true);
        });
    }
    return nav;
}

void SettingsDialog::scrollToSection(const QString &key)
{
    QWidget *w = anchors_.value(key);
    if (!scroll_ || !w) return;
    scroll_->verticalScrollBar()->setValue(qMax(0, w->y() - kContentTop));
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
    auto *title = makeSectionTitle(tr("功能"), this);
    anchors_.insert(QStringLiteral("features"), title);
    root->addWidget(title);
    root = addSectionCard(root);

    // 鼠标移到屏幕顶部自动弹出挂绳：与托盘菜单共用同一份状态，改动会持久化
    auto *edgeRow = new QHBoxLayout;
    edgeRow->setContentsMargins(0, 0, 0, 0);
    auto *edgeLabel = new QLabel(
        tr("鼠标移到屏幕顶部自动弹出挂绳"), this);
    edgeLabel->setObjectName(QStringLiteral("rowLabel"));
    edgeRow->addWidget(edgeLabel);
    edgeRow->addStretch(1);

    auto *edgeCheck = new WhiteCheckBox(this);
    edgeCheck_ = edgeCheck;
    edgeCheck->setChecked(store_->state.edgePopup);
    edgeRow->addWidget(edgeCheck);
    connect(edgeCheck, &QCheckBox::toggled, this, [this](bool on){
        store_->state.edgePopup = on;
        store_->save();
        emit edgePopupChanged(on);
    });
    root->addLayout(edgeRow);

    // 剪贴板收集与新图片自动上绳：一行一项，标签在左、勾选框在右，与其它开关样式一致
    auto addSwitchRow = [this, root](const QString &text, bool on) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(text, this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *box = new WhiteCheckBox(this);
        box->setChecked(on);
        row->addWidget(box);
        root->addLayout(row);
        return box;
    };

    clipCheck_ = addSwitchRow(tr("剪贴板收集 · 图片"), store_->state.collectClipboard);
    connect(clipCheck_, &QCheckBox::toggled, this, [this](bool on){
        emit collectClipboardChanged(on);
    });

    textCheck_ = addSwitchRow(tr("剪贴板收集 · 文字"), store_->state.collectTextClipboard);
    connect(textCheck_, &QCheckBox::toggled, this, [this](bool on){
        emit collectTextClipboardChanged(on);
    });

    hangCheck_ = addSwitchRow(tr("新图片自动上绳"), store_->state.autoHang);
    connect(hangCheck_, &QCheckBox::toggled, this, [this](bool on){
        emit autoHangChanged(on);
    });

    // 开机自启：状态以注册表 Run 项为准，因此安装版在安装向导里勾选的自启
    // 在这里会显示为已勾选，取消勾选即可关闭；绿色版也能直接用这里开启。
    auto *startRow = new QHBoxLayout;
    startRow->setContentsMargins(0, 0, 0, 0);
    auto *startLabel = new QLabel(tr("开机时自动启动图绳"), this);
    startLabel->setObjectName(QStringLiteral("rowLabel"));
    startRow->addWidget(startLabel);
    startRow->addStretch(1);

    auto *startCheck = new WhiteCheckBox(this);
    startCheck_ = startCheck;
    startCheck->setChecked(autoStartEnabled());
    startRow->addWidget(startCheck);
    connect(startCheck, &QCheckBox::toggled, this, [](bool on){
        setAutoStartEnabled(on);
    });
    root->addLayout(startRow);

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
    root->addLayout(langRow);

    // 自动清理：勾选后在下方展开图片与文字的数量上限，默认各 200
    auto *cleanRow = new QHBoxLayout;
    cleanRow->setContentsMargins(0, 0, 0, 0);
    auto *cleanLabel = new QLabel(tr("自动清理"), this);
    cleanLabel->setObjectName(QStringLiteral("rowLabel"));
    cleanRow->addWidget(cleanLabel);
    cleanRow->addStretch(1);

    auto *cleanCheck = new WhiteCheckBox(this);
    cleanCheck_ = cleanCheck;
    cleanCheck->setChecked(store_->state.autoClean);
    cleanRow->addWidget(cleanCheck);
    root->addLayout(cleanRow);

    auto *limitBox = new QWidget(this);
    limitBox_ = limitBox;
    auto *limitLayout = new QVBoxLayout(limitBox);
    limitLayout->setContentsMargins(16, 0, 0, 0);
    limitLayout->setSpacing(10);

    auto makeLimitRow = [this, limitLayout](const QString &text, int value) -> QSpinBox * {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        auto *lab = new QLabel(text, this);
        lab->setObjectName(QStringLiteral("rowLabel"));
        row->addWidget(lab);
        row->addStretch(1);
        auto *spin = new QSpinBox(this);
        if (UiMode::isDark()) {
            // 深色：SpinBox 的文本区是内部 QLineEdit，外壳 QSS 管不到它，
            // 用 Fusion + QPalette 同时设定文本区底色、文字与上下箭头颜色
            spin->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
            QPalette pal = spin->palette();
            const QColor bg(QStringLiteral("#2C323F"));
            const QColor fg(QStringLiteral("#C9D2E2"));
            pal.setColor(QPalette::Base, bg);
            pal.setColor(QPalette::Text, fg);
            pal.setColor(QPalette::Button, bg);
            pal.setColor(QPalette::ButtonText, fg);
            pal.setColor(QPalette::Window, bg);
            pal.setColor(QPalette::WindowText, fg);
            pal.setColor(QPalette::Highlight, Accent::base());
            pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#FFFFFF")));
            spin->setPalette(pal);
        }
        spin->setRange(1, 99999);
        spin->setSingleStep(10);
        spin->setValue(value);
        spin->setFixedWidth(80);              // 缩短宽度
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);   // 取消上下箭头
        spin->setAlignment(Qt::AlignCenter);  // 数字居中
        spin->installEventFilter(this);   // 屏蔽滚轮改值，避免滚动设置页时误改
        row->addWidget(spin);
        limitLayout->addLayout(row);
        return spin;
    };
    imageLimitSpin_ = makeLimitRow(tr("图片篮子上限"), store_->state.imageLimit);
    textLimitSpin_ = makeLimitRow(tr("文字笔记上限"), store_->state.textLimit);
    limitBox->setVisible(store_->state.autoClean);
    root->addWidget(limitBox);

    connect(cleanCheck, &QCheckBox::toggled, this, [this](bool on){
        store_->state.autoClean = on;
        store_->save();
        if (limitBox_) limitBox_->setVisible(on);
        refreshStorageDetail();   // 自动清理勾选状态决定明细里是否显示上限
    });
    connect(imageLimitSpin_, &QSpinBox::editingFinished, this, [this]{ applyLimitChange(true); });
    connect(textLimitSpin_, &QSpinBox::editingFinished, this, [this]{ applyLimitChange(false); });
}

void SettingsDialog::applyLimitChange(bool images)
{
    if (limitPrompting_) return;   // 弹窗获得焦点会再次触发 editingFinished，避免重复弹窗
    QSpinBox *spin = images ? imageLimitSpin_ : textLimitSpin_;
    if (!spin) return;
    const int value = spin->value();
    int &limit = images ? store_->state.imageLimit : store_->state.textLimit;
    if (limit == value) return;

    const int current = images ? store_->state.collection.size()
                               : store_->state.texts.size();
    if (current > value) {
        // 当前数量已超过新上限：先确认，选「否」则取消本次修改
        const QString text = images
            ? tr("当前已存储 %1 张图片，超过新的上限 %2。是否确定修改？")
                  .arg(current).arg(value)
            : tr("当前已存储 %1 条文字，超过新的上限 %2。是否确定修改？")
                  .arg(current).arg(value);
        QMessageBox box(QMessageBox::Question, tr("自动清理"), text,
                        QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::No);
        limitPrompting_ = true;
        const int ret = box.exec();
        limitPrompting_ = false;
        if (ret != QMessageBox::Yes) {
            const QSignalBlocker blocker(spin);
            spin->setValue(limit);   // 取消修改，恢复原上限
            return;
        }
    }

    limit = value;
    store_->save();
}

bool SettingsDialog::eventFilter(QObject *watched, QEvent *event)
{
    // 上限数值框：忽略滚轮，避免在设置页滚动时误改数值
    if ((watched == imageLimitSpin_ || watched == textLimitSpin_)
        && event->type() == QEvent::Wheel) {
        return true;
    }
    // 上限数值框：回车提交后失焦，不再停留在编辑状态
    if ((watched == imageLimitSpin_ || watched == textLimitSpin_)
        && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            auto *spin = qobject_cast<QSpinBox *>(watched);
            QTimer::singleShot(0, spin, [spin]{ spin->clearFocus(); });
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
    if (watched == hotkeyEdit_ && event->type() == QEvent::FocusIn) {
        // 点击聚焦后清空，居中提示等待用户按下新键
        const QSignalBlocker blocker(hotkeyEdit_);
        hotkeyEdit_->clear();
        applyHotkeyPlaceholder();
    } else if (watched == hotkeyEdit_ && event->type() == QEvent::FocusOut) {
        QTimer::singleShot(0, this, [this]{ applyHotkeyPlaceholder(); });
    } else if (watched == hotkeyLine_ && event->type() == QEvent::Resize) {
        if (hotkeyHint_) hotkeyHint_->setGeometry(hotkeyLine_->rect());
    } else if (watched == hotkeyEdit_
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
            QTimer::singleShot(0, this, [this, modifiers]{
                if (!hotkeyLine_ || !hotkeyEdit_->hasFocus()
                    || !hotkeyEdit_->keySequence().isEmpty()) return;
                QStringList keys;
                if (modifiers & Qt::ControlModifier) keys << QStringLiteral("Ctrl");
                if (modifiers & Qt::AltModifier)     keys << QStringLiteral("Alt");
                if (modifiers & Qt::ShiftModifier)   keys << QStringLiteral("Shift");
                if (modifiers & Qt::MetaModifier)    keys << QStringLiteral("Win");
                hotkeyLine_->setText(keys.join(QStringLiteral("+")));
                applyHotkeyPlaceholder();
            });
        } else if (event->type() == QEvent::KeyPress
                   && keyEvent->key() != Qt::Key_unknown) {
            // 等 QKeySequenceEdit 收下主键后立即退出编辑，后续按键不再被录入。
            QTimer::singleShot(0, hotkeyEdit_, [this]{ hotkeyEdit_->clearFocus(); });
        }
    }
    return PanelWindow::eventFilter(watched, event);
}

void SettingsDialog::applyHotkeyPlaceholder()
{
    if (!hotkeyEdit_) return;
    if (!hotkeyLine_) {
        hotkeyLine_ = hotkeyEdit_->findChild<QLineEdit *>();
        if (hotkeyLine_)
            hotkeyLine_->installEventFilter(this);
    }
    if (!hotkeyLine_) return;

    if (!hotkeyHint_) {
        // Qt 在聚焦且居中对齐时不绘制 QLineEdit 占位提示，因此用透明子标签绘制。
        hotkeyHint_ = new QLabel(tr("请按下快捷键…"), hotkeyLine_);
        hotkeyHint_->setAlignment(Qt::AlignCenter);
        hotkeyHint_->setFocusPolicy(Qt::NoFocus);
        hotkeyHint_->setAttribute(Qt::WA_TransparentForMouseEvents);
        hotkeyHint_->setStyleSheet(QStringLiteral("QLabel{background:transparent;color:")
            + UiMode::pick("#98A2B3", "#7E8AA0") + ";}");
    }
    hotkeyLine_->setPlaceholderText(QString());
    hotkeyLine_->setAlignment(Qt::AlignCenter);
    hotkeyHint_->setFont(hotkeyLine_->font());
    hotkeyHint_->setGeometry(hotkeyLine_->rect());
    const bool showHint = hotkeyLine_->text().isEmpty() && hotkeyEdit_->hasFocus();
    hotkeyHint_->setVisible(showHint);
    if (showHint) hotkeyHint_->raise();
}

void SettingsDialog::buildShortcuts(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("快捷键"), this);
    anchors_.insert(QStringLiteral("shortcuts"), title);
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
        root->addLayout(r);
    };

    // 五条快捷键行统一高度：以只读按键框的自然高度为准，再把可修改的输入框压到同高
    const QString boxStyle = QStringLiteral("QLabel{background:")
        + UiMode::pick("#F4F7FC", "#2A303C")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F")
        + ";border-radius:8px;padding:4px 12px;color:" + UiMode::pick("#6B7486", "#8B95A8") + ";}";
    int rowH = 0;
    {
        QLabel probe(QStringLiteral("Ag"), this);
        probe.setStyleSheet(boxStyle);
        rowH = probe.sizeHint().height();
    }

    // 不可修改的快捷键：只读按键框 + 锁标，鼠标悬停给出说明提示
    auto keyBox = [this, &boxStyle](const QString &keys, const QString &tip) -> QWidget * {
        auto *wrap = new QWidget(this);
        auto *h = new QHBoxLayout(wrap);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(6);
        auto *lab = new QLabel(keys, wrap);
        lab->setAlignment(Qt::AlignCenter);
        lab->setFixedWidth(170);   // 与可编辑热键框同宽，五行左右缘对齐
        lab->setStyleSheet(boxStyle);
        auto *lock = new QLabel(QStringLiteral("\U0001F512"), wrap);
        lock->setAlignment(Qt::AlignCenter);
        lock->setFixedWidth(22);   // 锁位固定宽，第一行用同宽占位对齐
        lock->setStyleSheet(QStringLiteral("color:#9AA4B2;"));
        h->addWidget(lab);
        h->addWidget(lock);
        wrap->setToolTip(tip);
        lab->setToolTip(tip);
        lock->setToolTip(tip);
        return wrap;
    };

    // 可修改：显示/收起挂绳（默认 Ctrl+Alt+T）
    auto *edit = new QKeySequenceEdit(this);
    hotkeyEdit_ = edit;
    edit->setMaximumSequenceLength(1);
    edit->setClearButtonEnabled(false);
    edit->setFixedWidth(170);
    edit->setCursor(Qt::PointingHandCursor);
    edit->setKeySequence(QKeySequence(store_->state.toggleHotkey));
    if (rowH > 0) edit->setFixedHeight(rowH);   // 与下方四项等高，避免首行偏高
    applyHotkeyPlaceholder();
    edit->installEventFilter(this);
    // 与只读行同构：按键框 + 锁位宽度的空白占位，保证五行按键框左右缘完全对齐
    auto *editWrap = new QWidget(this);
    auto *eh = new QHBoxLayout(editWrap);
    eh->setContentsMargins(0, 0, 0, 0);
    eh->setSpacing(6);
    eh->addWidget(edit);
    auto *lockSpace = new QWidget(editWrap);
    lockSpace->setFixedWidth(22);
    eh->addWidget(lockSpace);
    addRow(tr("显示 / 收起挂绳"), editWrap);

    // 不可修改：系统默认与查看器内置
    addRow(tr("区域截图"), keyBox(QStringLiteral("Win + Shift + S"),
        tr("系统默认截图快捷键，无法在此修改，可在 Windows 设置中更改。")));
    addRow(tr("图片查看器 · 切换图片"), keyBox(QStringLiteral("← / →"),
        tr("图片查看器内置快捷键，无法在此修改。")));
    addRow(tr("图片查看器 · 缩放复位"), keyBox(QStringLiteral("0"),
        tr("图片查看器内置快捷键，无法在此修改。")));
    addRow(tr("图片查看器 · 关闭"), keyBox(QStringLiteral("Esc"),
        tr("图片查看器内置快捷键，无法在此修改。")));

    connect(edit, &QKeySequenceEdit::editingFinished, this, [this, edit]{
        edit->clearFocus();   // 完整组合键或取消录入后均退出编辑，避免继续捕获按键
        const QKeySequence seq = edit->keySequence();
        auto restore = [this, edit]{
            const QSignalBlocker b(edit);
            edit->setKeySequence(QKeySequence(store_->state.toggleHotkey));
            applyHotkeyPlaceholder();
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
        if (text == store_->state.toggleHotkey) { applyHotkeyPlaceholder(); return; }
        store_->state.toggleHotkey = text;
        store_->save();
        emit toggleHotkeyChanged(text);
        applyHotkeyPlaceholder();
    });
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
        "QFrame#seg QPushButton:hover,QFrame#seg QPushButton:checked{color:%1;}")
        .arg(Accent::softTextHex());
    for (QFrame *seg : findChildren<QFrame *>(QStringLiteral("seg")))
        seg->setStyleSheet(seg->property("segBase").toString() + segAccent);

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

    hotkeyLine_->setStyleSheet(QStringLiteral(
        "QLineEdit{background:%1;border:1px solid %2;border-radius:8px;padding:4px 12px;color:%3;"
        "selection-background-color:%4;selection-color:%5;}"
        "QLineEdit:focus{border-color:%6;}")
        .arg(UiMode::pick("#FFFFFF", "#2C323F"))
        .arg(UiMode::pick("#DCE2EC", "#434B5C"))
        .arg(UiMode::pick("#33405A", "#C9D2E2"))
        .arg(Accent::softHex())
        .arg(Accent::softTextHex())
        .arg(Accent::strongHex()));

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
    anchors_.insert(QStringLiteral("appearance"), title);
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

        accentCustomBtn_ = new QPushButton(tr("自定义"), this);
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
            l->setFixedWidth(64);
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
            {{tr("平滑"), 2}, {tr("清晰"), 1}},
            store_->state.textRendering);
        root->addLayout(row);
        connect(renderGroup_, &QButtonGroup::idClicked, this, [this](int id){
            const int mode = renderGroup_->button(id)->property("segData").toInt();
            if (store_->state.textRendering == mode) return;
            store_->state.textRendering = mode;
            store_->save();
            emit textRenderingChanged();
        });
    }

    // 卡片尺寸 / 挂绳不透明度 / 收起延迟：分段平铺，改动立即生效并持久化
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
    addIntSeg(tr("收起延迟"), &delayGroup_,
              {{QStringLiteral("0.3s"), 300}, {QStringLiteral("0.8s"), 800},
               {QStringLiteral("1.2s"), 1200}, {QStringLiteral("1.5s"), 1500}},
              store_->state.hideDelayMs, &SettingsDialog::hideDelayChanged);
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

    const QString ps = QStringLiteral(
        "$root = '%1';"
        "$img = Get-ChildItem -LiteralPath (Join-Path $root 'Captures') -Recurse -File "
        "-ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum;"
        "$all = Get-ChildItem -LiteralPath $root -Recurse -File "
        "-ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum;"
        "'{0}|{1}' -f [int64]$img.Sum, [int64]$all.Sum")
        .arg(QDir::toNativeSeparators(store_->root));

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
        const bool ok = (st == QProcess::NormalExit && code == 0 && parts.size() == 2);
        if (!ok) {
            storageSummary_->setStyleSheet(QStringLiteral("color:#C0392B;"));
            storageSummary_->setText(tr("扫描失败"));
            storageSummary_->setToolTip(err);
            return;
        }

        storageImgBytes_ = parts.at(0).toLongLong();
        storageTotalBytes_ = parts.at(1).toLongLong();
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

    QString txt = tr("%1 条").arg(store_->state.texts.size());
    if (showLimit)
        txt += tr("（上限 %1 条）").arg(store_->state.textLimit);
    storageTxt_->setText(txt);

    storageOther_->setText(formatBytes(qMax<qint64>(0, storageTotalBytes_ - storageImgBytes_)));
    storageTotal_->setText(formatBytes(storageTotalBytes_));
}

void SettingsDialog::buildData(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("数据"), this);
    anchors_.insert(QStringLiteral("data"), title);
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
    storageBtn_ = new QPushButton(tr("扫描"), storageHeader_);
    storageBtn_->setCursor(Qt::PointingHandCursor);
    storageBtn_->setMinimumHeight(30);
    storageRow->addWidget(storageBtn_);
    storageCol->addWidget(storageHeader_);

    storageDetail_ = new QWidget(storageBox);
    auto *detailGrid = new QGridLayout(storageDetail_);
    detailGrid->setContentsMargins(0, 0, 0, 0);
    detailGrid->setHorizontalSpacing(16);
    detailGrid->setVerticalSpacing(6);
    const QStringList names = {tr("图片"), tr("文字笔记"), tr("配置与其它"), tr("总计")};
    QLabel **targets[] = {&storageImg_, &storageTxt_, &storageOther_, &storageTotal_};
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

    exportBtn_ = new QPushButton(tr("导出"), this);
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
    importBtn_ = new QPushButton(tr("导入"), this);
    importBtn_->setCursor(Qt::PointingHandCursor);
    importBtn_->setMinimumHeight(30);
    importRow->addWidget(importBtn_);
    root->addLayout(importRow);

    // 打开数据目录
    auto *openRow = makeRow(tr("打开数据目录"));
    openRow->addStretch(1);
    auto *openBtn = new QPushButton(tr("打开"), this);
    openBtn->setCursor(Qt::PointingHandCursor);
    openBtn->setMinimumHeight(30);
    openRow->addWidget(openBtn);
    root->addLayout(openRow);

    // 数据维护：仅清理 Captures 中未被任何图片记录引用的文件
    auto *orphanRow = makeRow(tr("清除无关图片"));
    orphanRow->addStretch(1);
    auto *orphanBtn = new QPushButton(tr("清理"), this);
    orphanBtn->setCursor(Qt::PointingHandCursor);
    orphanBtn->setMinimumHeight(30);
    orphanRow->addWidget(orphanBtn);
    root->addLayout(orphanRow);

    auto *clearImagesRow = makeRow(tr("清空图片篮子"));
    clearImagesRow->addStretch(1);
    auto *clearImagesBtn = new QPushButton(tr("清空"), this);
    clearImagesBtn->setCursor(Qt::PointingHandCursor);
    clearImagesBtn->setMinimumHeight(30);
    clearImagesRow->addWidget(clearImagesBtn);
    root->addLayout(clearImagesRow);

    auto *clearTextsRow = makeRow(tr("清空文字笔记"));
    clearTextsRow->addStretch(1);
    auto *clearTextsBtn = new QPushButton(tr("清空"), this);
    clearTextsBtn->setCursor(Qt::PointingHandCursor);
    clearTextsBtn->setMinimumHeight(30);
    clearTextsRow->addWidget(clearTextsBtn);
    root->addLayout(clearTextsRow);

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

    connect(openBtn, &QPushButton::clicked, this, [this]{
        QDesktopServices::openUrl(QUrl::fromLocalFile(store_->root));
    });

    // 导出备份：异步调用系统 PowerShell 压缩 data/，按 zip 增长估算进度
    connect(exportBtn_, &QPushButton::clicked, this, [this]{
        if (exportProc_) return;
        const QString defName = QStringLiteral("PicRope-backup-%1.zip")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        const QString dest = QFileDialog::getSaveFileName(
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

    // 导入备份：异步解压到临时目录，定位含 state.json 的根，再合并覆盖到 data/；
    // 兼容本应用导出的包（内容直接在根）与带顶层文件夹的压缩包
    connect(importBtn_, &QPushButton::clicked, this, [this]{
        if (importProc_) return;
        const QString src = QFileDialog::getOpenFileName(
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
            "if (-not (Test-Path (Join-Path $d 'state.json'))) {"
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

}

void SettingsDialog::buildOther(QVBoxLayout *root)
{
    auto *title = makeSectionTitle(tr("其他"), this);
    anchors_.insert(QStringLiteral("other"), title);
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
    auto *resetBtn = new QPushButton(tr("恢复默认"), this);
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
        def.texts = store_->state.texts;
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
    anchors_.insert(QStringLiteral("about"), title);
    root->addWidget(title);
    root = addSectionCard(root);

    // 自动检查更新
    auto *autoRow = new QHBoxLayout;
    autoRow->setContentsMargins(0, 0, 0, 0);
    auto *autoLabel = new QLabel(tr("自动检查更新"), this);
    autoLabel->setObjectName(QStringLiteral("rowLabel"));
    autoRow->addWidget(autoLabel);
    autoRow->addStretch(1);

    auto *autoCheck = new WhiteCheckBox(this);
    autoCheck->setChecked(store_->state.autoCheckUpdate);
    autoRow->addWidget(autoCheck);
    connect(autoCheck, &QCheckBox::toggled, this, [this](bool on){
        store_->state.autoCheckUpdate = on;
        store_->save();
    });
    root->addLayout(autoRow);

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

    checkBtn_ = new QPushButton(tr("检查更新"), this);
    checkBtn_->setCursor(Qt::PointingHandCursor);
    checkBtn_->setMinimumHeight(30);
    connect(checkBtn_, &QPushButton::clicked, this, &SettingsDialog::startManualCheck);
    verRow->addWidget(checkBtn_);
    root->addLayout(verRow);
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
