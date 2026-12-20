#include "panels.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QToolButton>
#include <QListWidget>
#include <QListView>
#include <QLineEdit>
#include <QAction>
#include <QMenu>
#include <QFile>
#include <QPlainTextEdit>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QHideEvent>
#include <QClipboard>
#include <QFontMetrics>
#include <QStyleFactory>
#include <QTimer>
#include <QIcon>
#include <QPixmap>
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include "dialog.h"

// 录屏胶卷缩略图：用 Media Foundation 解码视频首帧
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <QEvent>
#include <QWheelEvent>
#include <QScrollBar>
#include <QStyle>
#include <QItemSelectionModel>
#include <QHash>
#include <QStyledItemDelegate>
#include <QtMath>

#include "gallery.h"
#include "texts.h"
#include "themes.h"
#include "state.h"

namespace {
constexpr int kMargin = 14;

QIcon clearTextIcon()
{
    QPixmap pm(32, 32);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#8A94A6"), 1.7, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(5.0, 5.0), QPointF(11.0, 11.0));
    p.drawLine(QPointF(11.0, 5.0), QPointF(5.0, 11.0));
    p.end();
    return QIcon(pm);
}

// 收藏筛选按钮：不使用样式表边框，避免高 DPI 下 Qt 把顶部 1px 边框裁成
// 半像素而底部仍保留 2px；所有边线都在控件内部对称留出 1.5px。
class FavoriteFilterButton : public QPushButton
{
public:
    explicit FavoriteFilterButton(QWidget *parent = nullptr)
        : QPushButton(parent)
    {
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setStyleSheet(QStringLiteral("background:transparent;border:none;padding:0;"));
        QFont f = font();
        f.setPixelSize(13);
        f.setWeight(QFont::Medium);
        setFont(f);
        const QFontMetrics metrics(f);
        const int width = qMax(metrics.horizontalAdvance(tr("进入收藏")),
                               metrics.horizontalAdvance(tr("退出收藏"))) + 30;
        // 外形本体绘制为 36px 高，额外 2px 用于完整容纳上下描边。
        setFixedSize(qMax(86, width), 38);
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QPushButton::enterEvent(event);
        update();
    }

    void leaveEvent(QEvent *event) override
    {
        QPushButton::leaveEvent(event);
        update();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF body = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        const bool checked = isChecked();
        QColor background = checked
            ? Accent::soft()
            : (underMouse() ? UiMode::color("#F4F7FC", "#333B4A")
                            : UiMode::color("#FFFFFF", "#2C323F"));
        if (isDown())
            background = UiMode::color("#E8EEF8", "#3A4352");
        const QColor border = checked
            ? Accent::strong() : UiMode::color("#D4DCE8", "#485267");
        p.setPen(QPen(border, checked ? 1.5 : 1.0));
        p.setBrush(background);
        p.drawRoundedRect(body, 9, 9);
        p.setPen(checked ? Accent::softText()
                         : UiMode::color("#33405A", "#C9D2E2"));
        p.setFont(font());
        p.drawText(rect(), Qt::AlignCenter, text());
    }
};

// 标题栏开关按钮独立留出上下空隙，避免圆角高亮贴到布局边缘被裁切。
QWidget *wrapHeaderControl(QWidget *control, QWidget *parent)
{
    auto *wrap = new QWidget(parent);
    wrap->setFixedHeight(44);
    auto *layout = new QVBoxLayout(wrap);
    layout->setContentsMargins(0, 3, 0, 3);
    layout->setSpacing(0);
    if (auto *button = qobject_cast<QPushButton *>(control))
        button->setFixedHeight(38);
    layout->addWidget(control);
    return wrap;
}

struct ListSnapshot {
    QStringList selectedIds;
    QString currentId;
    int scrollPos = 0;
};

ListSnapshot captureListSnapshot(QListWidget *list)
{
    ListSnapshot snapshot;
    for (const QListWidgetItem *row : list->selectedItems())
        snapshot.selectedIds.append(row->data(Qt::UserRole).toString());
    if (const QListWidgetItem *row = list->currentItem())
        snapshot.currentId = row->data(Qt::UserRole).toString();
    snapshot.scrollPos = list->verticalScrollBar()->value();
    return snapshot;
}

void resetListToTop(QListWidget *list)
{
    list->clearSelection();
    list->setCurrentItem(nullptr);
    list->doItemsLayout();
    list->scrollToTop();
}

// 列表重建后恢复选中项与当前项：centerCurrent 为 true 时滚动定位到当前项
// （清空搜索保持选中）；否则保留原滚动位置，并在当前项不可见时滚入视野。
void restoreListState(QListWidget *list, const ListSnapshot &snapshot,
                      bool centerCurrent)
{
    list->clearSelection();
    QListWidgetItem *currentRow = nullptr;
    QListWidgetItem *firstSelected = nullptr;
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem *row = list->item(i);
        if (!(row->flags() & Qt::ItemIsEnabled)) continue;
        const QString id = row->data(Qt::UserRole).toString();
        if (!id.isEmpty() && snapshot.selectedIds.contains(id)) {
            row->setSelected(true);
            if (!firstSelected) firstSelected = row;
        }
        if (!snapshot.currentId.isEmpty() && id == snapshot.currentId)
            currentRow = row;
    }
    if (!currentRow) currentRow = firstSelected;
    if (currentRow)
        list->setCurrentItem(currentRow, QItemSelectionModel::NoUpdate);
    else
        list->setCurrentItem(nullptr);

    list->doItemsLayout();
    if (centerCurrent) {
        if (currentRow)
            list->scrollToItem(currentRow, QAbstractItemView::PositionAtCenter);
        else
            list->scrollToTop();
    } else {
        list->verticalScrollBar()->setValue(snapshot.scrollPos);
        if (currentRow
            && !list->visualItemRect(currentRow).intersects(list->viewport()->rect())) {
            list->scrollToItem(currentRow, QAbstractItemView::PositionAtCenter);
        }
    }
}

QString commonStyle()
{
    using UiMode::pick;
    return QStringLiteral("QWidget{font-family:'Microsoft YaHei UI','Segoe UI';color:")
        + pick("#2B3240", "#DDE3EE") + ";}"
        + "QToolButton#panelClose{border:none;background:transparent;border-radius:12px;}"
        + "QPushButton{background:" + pick("#FFFFFF", "#2C323F")
        + ";border:1px solid " + pick("#DCE2EC", "#434B5C")
        + ";border-radius:9px;padding:7px 15px;color:" + pick("#33405A", "#C9D2E2") + ";}"
        + "QPushButton:hover{background:" + pick("#F4F7FC", "#333B4A")
        + ";border-color:" + pick("#C9D3E2", "#4B5568") + ";}"
        + "QPushButton:disabled{background:" + pick("#F2F5FA", "#262B36")
        + ";border-color:" + pick("#E4E9F2", "#3A414F")
        + ";color:" + pick("#AEB7C4", "#6C7688") + ";}"
        + "QPushButton:checked{background:" + Accent::softHex()
        + ";border-color:" + Accent::strongHex()
        + ";color:" + Accent::softTextHex() + ";}"
        + "QPushButton#primary{background:" + Accent::hex() + ";border:1px solid " + Accent::hex() + ";color:#FFFFFF;font-weight:600;}"
        + "QPushButton#primary:hover{background:" + Accent::base().darker(112).name()
        + ";border-color:" + Accent::base().darker(112).name() + ";}"
        + "QPushButton#primary:disabled{background:" + Accent::softHex()
        + ";border-color:" + Accent::softHex()
        + ";color:" + Accent::strongHex() + ";}"
        + "QLineEdit{background:" + pick("#FFFFFF", "#2C323F")
        + ";border:1px solid " + pick("#DCE2EC", "#434B5C")
        + ";border-radius:9px;padding:7px 11px;selection-background-color:"
        + Accent::softHex() + ";}"
        + "QLineEdit:focus{border-color:" + Accent::strongHex() + ";}"
        + "QListWidget{background:" + pick("#F7F9FC", "#242934")
        + ";border:1px solid " + pick("#E4E9F1", "#3A414F")
        + ";border-radius:12px;padding:6px;outline:none;}"
        + "QListWidget::item{border-radius:9px;color:" + pick("#33405A", "#C9D2E2") + ";padding:5px;}"
        + "QListWidget::item:selected{background:" + Accent::softHex()
        + ";color:" + Accent::softTextHex() + ";}"
        + "QListWidget::item:hover{background:" + Accent::softHex() + ";}"
        + "QPlainTextEdit{background:" + pick("#FBFCFE", "#22262F")
        + ";border:1px solid " + pick("#E4E9F1", "#3A414F")
        + ";border-radius:12px;padding:10px;color:" + pick("#2B3240", "#DDE3EE")
        + ";selection-background-color:" + Accent::softHex() + ";}"
        + "QLabel#muted{color:" + pick("#7D8797", "#8B95A8") + ";}";
}

QIcon placeholderIcon()
{
    // 占位图标只画一次，避免列表刷新时重复绘制（首次打开卡顿的主要来源之一）
    static const QIcon icon = []{
        QPixmap pm(96, 96);
        pm.fill(QColor("#EDF1F8"));
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#C3CCDA"), 1.4));
        p.setBrush(Qt::NoBrush);
        const QRectF box(28, 30, 40, 34);
        p.drawRoundedRect(box, 6, 6);
        p.drawEllipse(QPointF(box.left() + 11, box.top() + 10), 3.6, 3.6);
        QPainterPath mount;
        mount.moveTo(box.left() + 4, box.bottom() - 6);
        mount.lineTo(box.left() + 15, box.top() + 15);
        mount.lineTo(box.left() + 23, box.bottom() - 10);
        mount.lineTo(box.right() - 4, box.bottom() - 6);
        p.drawPath(mount);
        return QIcon(pm);
    }();
    return icon;
}

QIcon iconFor(const ImageContent &img, bool favorite = false)
{
    if (!favorite) {
        if (!img.thumbnail.isNull()) return QIcon(img.thumbnail);
        return placeholderIcon();
    }
    QPixmap pm = img.thumbnail.isNull() ? placeholderIcon().pixmap(96, 96)
                                       : img.thumbnail;

    // 已收藏图片在缩略图右上角叠加黄色星标，不添加额外底色
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal dpr = pm.devicePixelRatio();
    p.scale(dpr, dpr);
    const qreal width = pm.width() / dpr;
    const qreal radius = qMax<qreal>(12.0, width * 0.14);
    const QPointF center(width - radius - 3.0, radius + 3.0);
    p.setPen(Qt::NoPen);
    QPainterPath star;
    for (int i = 0; i < 10; ++i) {
        const qreal angle = -M_PI / 2.0 + i * M_PI / 5.0;
        const qreal r = (i % 2 == 0) ? radius * 0.72 : radius * 0.32;
        const QPointF point(center.x() + qCos(angle) * r,
                            center.y() + qSin(angle) * r);
        if (i == 0) star.moveTo(point);
        else star.lineTo(point);
    }
    star.closeSubpath();
    p.setBrush(QColor("#FFC400"));
    p.drawPath(star);
    p.end();
    return QIcon(pm);
}

// 收藏星标独立画在文字行右侧，避免占用正文与时间的绘制区域
class FavoriteStarDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        if (!index.data(Qt::UserRole + 1).toBool()) return;
        painter->save();
        painter->setPen(QColor("#FFC400"));
        QFont font = option.font;
        font.setPixelSize(18);
        painter->setFont(font);
        painter->drawText(option.rect.adjusted(0, 0, -12, 0),
                          Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("★"));
        painter->restore();
    }
};

// 取色记录卡片：顶部整块色样，下方 HEX / RGB / 最近使用时间，右下角收藏星标
class ColorHistoryDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(220, 126);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        const QString hex = index.data(Qt::UserRole).toString();
        if (hex.isEmpty()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRectF row = QRectF(option.rect).adjusted(4, 4, -4, -4);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        painter->setPen(QPen(selected ? Accent::strong()
                                      : UiMode::color("#E2E8F1", "#414A5A"),
                             selected ? 1.4 : 1));
        painter->setBrush(selected ? Accent::soft()
                                   : (hovered ? UiMode::color("#F5F8FC", "#303746")
                                              : UiMode::color("#FAFBFD", "#272D39")));
        painter->drawRoundedRect(row, 11, 11);

        const bool favorite = index.data(Qt::UserRole + 1).toBool();
        const QString rgb = index.data(Qt::UserRole + 2).toString();
        const QString when = index.data(Qt::UserRole + 3).toString();

        const QRectF swatch(row.left() + 10, row.top() + 10,
                            row.width() - 20, 38);
        painter->setPen(QPen(UiMode::color("#CBD5E3", "#536078"), 1));
        painter->setBrush(QColor(hex));
        painter->drawRoundedRect(swatch, 8, 8);
        painter->setPen(QPen(QColor(255, 255, 255, 150), 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(swatch.adjusted(1.5, 1.5, -1.5, -1.5), 6.5, 6.5);

        QFont hexFont = option.font;
        hexFont.setPixelSize(14);
        hexFont.setBold(true);
        painter->setFont(hexFont);
        painter->setPen(UiMode::color("#263247", "#E8EEF8"));
        painter->drawText(QRectF(row.left() + 12, row.top() + 52,
                                 row.width() - 24, 20),
                          Qt::AlignLeft | Qt::AlignVCenter, hex);

        QFont detailFont = option.font;
        detailFont.setPixelSize(12);
        painter->setFont(detailFont);
        painter->setPen(UiMode::color("#6A7689", "#99A7BA"));
        painter->drawText(QRectF(row.left() + 12, row.top() + 72,
                                 row.width() - 24, 18),
                          Qt::AlignLeft | Qt::AlignVCenter, rgb);
        painter->drawText(QRectF(row.left() + 12, row.top() + 91,
                                 row.width() - 24, 18),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          QObject::tr("最近使用 %1").arg(when));

        if (favorite) {
            QFont starFont = option.font;
            starFont.setPixelSize(21);
            painter->setFont(starFont);
            painter->setPen(QColor("#FFC400"));
            painter->drawText(QRectF(row.right() - 38, row.bottom() - 30,
                                     30, 26),
                              Qt::AlignCenter, QStringLiteral("★"));
        }
        painter->restore();
    }
};

// 关闭按钮：自绘「×」，两条斜线严格以按钮几何中心绘制，
// 文字「×」受字形行高影响会视觉偏下；悬停红底白叉
class PanelCloseButton : public QToolButton
{
public:
    explicit PanelCloseButton(QWidget *parent = nullptr) : QToolButton(parent)
    {
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool over = underMouse();
        if (over) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#E5484D"));
            p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
        }
        const QPointF c = QRectF(rect()).center();
        const qreal arm = width() * 0.20;
        p.setPen(QPen(over ? QColor(Qt::white) : UiMode::color("#7B8492", "#98A2B4"),
                      1.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(c.x() - arm, c.y() - arm), QPointF(c.x() + arm, c.y() + arm));
        p.drawLine(QPointF(c.x() + arm, c.y() - arm), QPointF(c.x() - arm, c.y() + arm));
    }
};
} // namespace

// =====================================================================
//  PanelWindow
// =====================================================================
PanelWindow::PanelWindow(const QString &title, QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setWindowTitle(title);
    setStyleSheet(commonStyle());

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(kMargin + 18, kMargin + 12, kMargin + 18, kMargin + 16);
    root->setSpacing(12);

    header_ = new QHBoxLayout;
    header_->setContentsMargins(0, 0, 0, 0);
    auto *titleLabel = new QLabel(title, this);
    titleLabel_ = titleLabel;
    QFont tf = titleLabel->font();
    tf.setPixelSize(18);
    tf.setBold(true);
    titleLabel->setFont(tf);
    header_->addWidget(titleLabel, 0, Qt::AlignVCenter);
    header_->addStretch(1);

    auto *close = new PanelCloseButton(this);
    closeBtn_ = close;
    close->setObjectName(QStringLiteral("panelClose"));
    close->setFixedSize(36, 36);
    close->setCursor(Qt::PointingHandCursor);
    close->setToolTip(tr("关闭"));
    connect(close, &QToolButton::clicked, this, &QWidget::hide);
    header_->addWidget(close, 0, Qt::AlignVCenter);
    root->addLayout(header_);

    content_ = new QVBoxLayout;
    content_->setContentsMargins(0, 0, 0, 0);
    content_->setSpacing(12);
    root->addLayout(content_, 1);
}

void PanelWindow::refreshUiMode()
{
    setStyleSheet(commonStyle());
    update();   // 面板底色 / 边框由 paintEvent 按 UiMode 重绘
}

void PanelWindow::showPanel(const QRect &anchor)
{
    QScreen *s = QGuiApplication::screenAt(anchor.center());
    if (!s) s = QGuiApplication::primaryScreen();

    auto placeOnScreen = [this, s, anchor]{
        const QRect wa = s ? s->availableGeometry() : QRect(0, 0, 1280, 800);
        // 贴在工具托板左侧并下移一段，避免与绳子上的图片卡片重叠；超出屏幕时向内夹紧
        const int gap = 18;
        const int downOffset = 96;
        int x = anchor.left() - gap - width();
        int y = anchor.top() + downOffset;
        x = qMax(wa.left() + 12, x);
        y = qMax(wa.top() + 12, qMin(y, wa.bottom() - height() - 12));
        move(x, y);
    };

    show();
    // 首次原生显示可能覆盖此前的位置；显示后及事件循环末尾均按目标屏幕重新定位
    placeOnScreen();
    QTimer::singleShot(0, this, placeOnScreen);
    raise();
    activateWindow();
}

void PanelWindow::hideEvent(QHideEvent *e)
{
    emit hidden();
    QWidget::hideEvent(e);
}

void PanelWindow::configureHeader(int height, int titlePx, int closeSize)
{
    if (titleLabel_) {
        QFont f = titleLabel_->font();
        f.setPixelSize(titlePx);
        titleLabel_->setFont(f);
        titleLabel_->setFixedHeight(height);          // 标题行整体高度
        titleLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }
    if (closeBtn_)
        closeBtn_->setFixedSize(closeSize, closeSize);
    // 标题行紧贴面板顶边，正好填满标题栏高度，内容区与标题栏之间保留间距
    if (auto *v = qobject_cast<QVBoxLayout *>(layout()))
        v->setContentsMargins(kMargin + 18, kMargin, kMargin + 18, kMargin + 16);
}

void PanelWindow::setHeaderTint(const QColor &color, int height)
{
    headerTint_ = color;
    headerTintHeight_ = height;
    update();
}

void PanelWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF panel(kMargin, kMargin, width() - 2 * kMargin, height() - 2 * kMargin);

    for (int i = 10; i >= 1; --i) {
        QColor c(14, 20, 32);
        c.setAlpha((11 - i) + 3);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(panel.adjusted(-i * 0.8, -i * 0.5 + 4, i * 0.8, i * 0.9 + 4),
                          18 + i * 0.7, 18 + i * 0.7);
    }
    p.setBrush(UiMode::isDark() ? QColor(32, 36, 44, 252) : QColor(253, 254, 255, 251));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(panel, 18, 18);

    // 标题栏底色：裁到面板圆角内，避免盖住圆角与边框
    if (headerTint_.isValid() && headerTintHeight_ > 0) {
        QPainterPath clip;
        clip.addRoundedRect(panel.adjusted(1, 1, -1, -1), 17, 17);
        p.save();
        p.setClipPath(clip);
        p.fillRect(QRectF(panel.left(), panel.top(), panel.width(), headerTintHeight_),
                   headerTint_);
        p.restore();
    }

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(UiMode::color("#DDE3EC", "#3A404C"), 1));
    p.drawRoundedRect(panel, 18, 18);
}

void PanelWindow::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    if (e->position().y() <= kMargin + 46) {
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
        e->accept();
    }
}

void PanelWindow::mouseMoveEvent(QMouseEvent *e)
{
    if (dragging_ && (e->buttons() & Qt::LeftButton))
        move(e->globalPosition().toPoint() - dragOffset_);
}

void PanelWindow::mouseReleaseEvent(QMouseEvent *)
{
    dragging_ = false;
}

// =====================================================================
//  BasketWindow
// =====================================================================
BasketWindow::BasketWindow(Gallery *gallery, StateStore *store, QWidget *parent)
    : PanelWindow(tr("图片篮子"), parent), gallery_(gallery), store_(store)
{
    setFixedSize(760, 540);

    // 搜索框放到标题栏，按文件名过滤
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(tr("搜索图片文件名…"));
    search_->setFixedWidth(360);
    search_->setMinimumHeight(30);   // 高度随字号自适应，避免文字上下被裁剪
    auto *clearBtn = new QToolButton(search_);
    clearBtn->setIcon(clearTextIcon());
    clearBtn->setIconSize(QSize(16, 16));
    clearBtn->setFixedSize(22, 22);
    clearBtn->setCursor(Qt::PointingHandCursor);
    clearBtn->setToolTip(tr("清空搜索"));
    clearBtn->setStyleSheet(QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:11px;}")
        + "QToolButton:hover{background:" + UiMode::pick("#DCE4F2", "#3A4356") + ";}"
        + "QToolButton:pressed{background:" + UiMode::pick("#C8D4E8", "#46516A") + ";}");
    search_->ensurePolished();
    clearBtn->move(360 - 26, (search_->sizeHint().height() - 22) / 2);
    connect(clearBtn, &QToolButton::clicked, search_, &QLineEdit::clear);
    search_->setTextMargins(10, 0, 28, 0);
    headerLayout()->insertSpacing(1, 12);
    headerLayout()->insertWidget(2, search_, 0, Qt::AlignVCenter);

    auto *tabRow = new QHBoxLayout;
    tabRow->setContentsMargins(2, 0, 0, 0);   // 给首个按钮的描边与圆角留出完整绘制空间
    tabRow->setSpacing(10);
    pendingTab_ = new QPushButton(tr("待挂"), this);
    allTab_ = new QPushButton(tr("已挂"), this);
    pendingTab_->setMinimumSize(96, 34);
    allTab_->setMinimumSize(96, 34);
    pendingTab_->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    allTab_->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    pendingTab_->setCheckable(true);
    allTab_->setCheckable(true);
    pendingTab_->setChecked(true);
    connect(pendingTab_, &QPushButton::clicked, this, [this]{ setTab(0); });
    connect(allTab_, &QPushButton::clicked, this, [this]{ setTab(1); });
    summary_ = new QLabel(this);
    summary_->setObjectName(QStringLiteral("muted"));
    QFont sf = summary_->font();
    sf.setPixelSize(14);
    summary_->setFont(sf);
    // 所有篮子图片都在同一个文件夹里，按钮直接打开该文件夹，无需选中图片
    locateBtn_ = new QPushButton(tr("打开文件夹"), this);
    locateBtn_->setMinimumHeight(30);
    locateBtn_->setCursor(Qt::PointingHandCursor);
    locateBtn_->setToolTip(tr("在资源管理器中打开图片所在文件夹"));
    favoriteBtn_ = new FavoriteFilterButton(this);
    favoriteBtn_->setText(tr("进入收藏"));
    favoriteBtn_->setCheckable(true);
    favoriteBtn_->setCursor(Qt::PointingHandCursor);
    favoriteBtn_->setToolTip(tr("只显示已收藏的图片"));
    tabRow->addWidget(pendingTab_);
    tabRow->addWidget(allTab_);
    tabRow->addStretch(1);
    tabRow->addWidget(favoriteBtn_, 0, Qt::AlignVCenter);
    tabRow->addWidget(locateBtn_, 0, Qt::AlignVCenter);
    contentLayout()->addLayout(tabRow);

    list_ = new QListWidget(this);
    list_->setViewMode(QListView::IconMode);
    list_->setIconSize(QSize(96, 96));
    list_->setGridSize(QSize(116, 132));
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setWordWrap(true);
    // 图标模式下 spacing 会额外加在每格两侧，导致算出的列数永远差一格、右侧留白，改为 0 由格子自身留白
    list_->setSpacing(0);
    list_->setUniformItemSizes(true);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->viewport()->installEventFilter(this);
    contentLayout()->addWidget(list_, 1);

    auto *bottom = new QHBoxLayout;
    tip_ = new QLabel(this);
    tip_->setObjectName(QStringLiteral("muted"));
    QFont tf2 = tip_->font();
    tf2.setPixelSize(14);
    tip_->setFont(tf2);
    tip_->setWordWrap(true);   // 英文说明按剩余宽度换行，避免与右侧操作按钮重叠
    tip_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    hangBtn_ = new QPushButton(tr("挂上绳子"), this);
    hangBtn_->setObjectName(QStringLiteral("primary"));
    hangBtn_->setMinimumHeight(36);
    hangBtn_->setCursor(Qt::PointingHandCursor);
    hangBtn_->setEnabled(false);
    deleteBtn_ = new QPushButton(tr("删除所选"), this);
    deleteBtn_->setMinimumHeight(36);
    deleteBtn_->setCursor(Qt::PointingHandCursor);
    deleteBtn_->setEnabled(false);
    bottom->addWidget(summary_, 0, Qt::AlignVCenter);
    bottom->addSpacing(14);
    bottom->addWidget(tip_, 1, Qt::AlignVCenter);
    bottom->addWidget(deleteBtn_);
    bottom->addWidget(hangBtn_);
    contentLayout()->addLayout(bottom);

    connect(list_, &QListWidget::itemSelectionChanged, this, [this]{ updateSummary(); });
    connect(search_, &QLineEdit::textChanged, this, [this]{ refresh(); });
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QListWidget::customContextMenuRequested, this, &BasketWindow::showListMenu);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it){
        if (!it || !(it->flags() & Qt::ItemIsEnabled)) return;
        // 待挂、已挂双击都用内置查看器预览
        emit openRequested(QStringList{ it->data(Qt::UserRole).toString() });
    });
    connect(hangBtn_, &QPushButton::clicked, this, [this]{
        QStringList paths;
        for (QListWidgetItem *it : list_->selectedItems())
            paths.append(it->data(Qt::UserRole).toString());
        if (paths.isEmpty()) return;
        if (tab_ == 0) emit hangRequested(paths);
        else emit unhangRequested(paths);
    });
    connect(deleteBtn_, &QPushButton::clicked, this, [this]{
        QStringList paths;
        for (QListWidgetItem *it : list_->selectedItems())
            paths.append(it->data(Qt::UserRole).toString());
        if (!paths.isEmpty()) emit deleteRequested(paths);
    });
    connect(locateBtn_, &QPushButton::clicked, this, [this]{ emit openFolderRequested(); });
    connect(favoriteBtn_, &QPushButton::clicked, this, &BasketWindow::toggleFavorites);
    // 隐藏时不必重建列表，打开面板时再刷新
    connect(gallery_, &Gallery::changed, this, [this]{
        if (isVisible()) refresh();
    });
    refresh();
}

void BasketWindow::setTab(int tab)
{
    if (tab_ == tab) return;
    tab_ = tab;
    pendingTab_->setChecked(tab == 0);
    allTab_->setChecked(tab == 1);
    refresh();
}

void BasketWindow::toggleFavorites()
{
    favoritesOnly_ = !favoritesOnly_;
    favoriteBtn_->setChecked(favoritesOnly_);
    favoriteBtn_->setText(favoritesOnly_ ? tr("退出收藏") : tr("进入收藏"));
    list_->clearSelection();
    list_->setCurrentItem(nullptr);
    refresh();
    list_->scrollToTop();
}

void BasketWindow::refresh()
{
    refreshing_ = true;
    const QString query = search_->text().trimmed();
    const bool cleared = !lastQuery_.isEmpty() && query.isEmpty();
    lastQuery_ = query;
    const bool keepSelection = cleared && store_->state.searchClearKeepSelection;
    const ListSnapshot snapshot = captureListSnapshot(list_);
    list_->clear();

    // 一行固定 6 张：格宽 = （列表总宽 - 边框 - 滚动条宽）/ 6，始终扣除滚动条宽度，
    // 这样滚动条出现与否都不改变列数与格宽，右侧始终预留出滚动条的位置；
    // 首次显示前先激活布局，否则取到的是默认尺寸
    list_->ensurePolished();
    if (QLayout *lay = layout()) lay->activate();
    const int sb = list_->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, list_);
    const int avail = list_->width() - 2 * list_->frameWidth() - sb;
    if (avail > 120) {
        const QSize grid(avail / 6, 140);
        if (grid != list_->gridSize()) list_->setGridSize(grid);
    }

    int pendingCount = 0;
    int hungCount = 0;
    for (const Gallery::ItemPtr &item : gallery_->collected) {
        if (favoritesOnly_ && !gallery_->isFavorite(item->path)) continue;
        if (gallery_->contains(item->path)) ++hungCount;
        else ++pendingCount;
    }
    pendingTab_->setText(tr("待挂 %1").arg(pendingCount));
    allTab_->setText(tr("已挂 %1").arg(hungCount));

    QVector<Gallery::ItemPtr> view;
    for (int i = gallery_->collected.size() - 1; i >= 0; --i) {
        const Gallery::ItemPtr &item = gallery_->collected[i];
        if (favoritesOnly_ && !gallery_->isFavorite(item->path)) continue;
        const bool hung = gallery_->contains(item->path);
        if (tab_ == 0 ? hung : !hung) continue;   // 待挂只看未挂，已挂只看已挂
        if (!query.isEmpty()
            && !QFileInfo(item->path).fileName().contains(query, Qt::CaseInsensitive)) continue;
        view.append(item);
    }

    for (const Gallery::ItemPtr &item : view) {
        const bool favorite = gallery_->isFavorite(item->path);
        auto *row = new QListWidgetItem(iconFor(item->image, favorite),
                                        QFileInfo(item->path).fileName(), list_);
        row->setData(Qt::UserRole, item->path);
        row->setToolTip(favorite ? item->path + QStringLiteral("\n") + tr("已收藏")
                                 : item->path);
        row->setSizeHint(QSize(112, 128));
        row->setTextAlignment(Qt::AlignHCenter | Qt::AlignBottom);
    }

    if (view.isEmpty()) {
        QString emptyText;
        if (favoritesOnly_) {
            if (!query.isEmpty()) emptyText = tr("没有匹配的收藏图片");
            else if (pendingCount + hungCount == 0) emptyText = tr("还没有收藏的图片");
            else if (tab_ == 0) emptyText = tr("没有待挂的收藏图片");
            else emptyText = tr("没有已挂的收藏图片");
        } else if (!query.isEmpty()) emptyText = tr("没有匹配的图片");
        else if (tab_ == 0) emptyText = tr("篮子里的图片都已挂上绳子");
        else emptyText = tr("还没有已挂上绳子的图片");
        auto *row = new QListWidgetItem(placeholderIcon(), emptyText, list_);
        row->setFlags(Qt::NoItemFlags);
        row->setSizeHint(QSize(112, 128));
        row->setTextAlignment(Qt::AlignHCenter | Qt::AlignBottom);
    }

    if (cleared && !keepSelection)
        resetListToTop(list_);
    else
        restoreListState(list_, snapshot, keepSelection);

    // 待挂 → 挂上绳子；已挂 → 取下绳子
    hangBtn_->setText(tab_ == 0 ? tr("挂上绳子")
                                : tr("取下绳子"));
    updateTip();

    refreshing_ = false;
    updateSummary();
}

void BasketWindow::updateTip()
{
    tip_->setText(tr("双击预览图片；鼠标拖动可框选，或 Ctrl / Shift 点击多选"));
}

void BasketWindow::updateSummary()
{
    if (refreshing_) return;
    const int total = list_->count();
    const int selected = list_->selectedItems().size();
    if (selected > 0)
        summary_->setText(tr("已选择 %1 张").arg(selected));
    else if (total <= 0 || !(list_->item(0)->flags() & Qt::ItemIsEnabled))
        summary_->setText(tr("共 0 张"));
    else
        summary_->setText(tr("共 %1 张").arg(total));
    // 挂绳不挂图时，篮子的「挂上绳子 / 取下绳子」不可用
    if (hangBtn_)
        hangBtn_->setEnabled(selected > 0 && store_->state.shelfEnabled);
    if (deleteBtn_) deleteBtn_->setEnabled(selected > 0);
}

void BasketWindow::showListMenu(const QPoint &pos)
{
    QListWidgetItem *it = list_->itemAt(pos);
    if (!it || !(it->flags() & Qt::ItemIsEnabled)) return;
    if (!it->isSelected()) {
        list_->clearSelection();
        list_->setCurrentItem(it);
        it->setSelected(true);
    }
    QMenu menu(this);
    menu.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));   // 让 QSS 深色背景生效
    menu.setStyleSheet(
        QStringLiteral("QMenu{background:") + UiMode::pick("#FFFFFF", "#262B36")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F") + ";border-radius:10px;padding:6px;}"
        + "QMenu::item{padding:6px 26px 6px 14px;border-radius:6px;color:" + UiMode::pick("#2A303A", "#DDE3EE") + ";}"
        + "QMenu::item:selected{background:" + UiMode::pick("#EEF3FB", "#333B4A")
        + ";color:" + UiMode::pick("#12233E", "#CFE0FF") + ";}");
    QAction *copy = menu.addAction(tr("复制"));
    QAction *edit = menu.addAction(tr("编辑"));
    QAction *rename = menu.addAction(tr("重命名…"));
    QStringList selectedPaths;
    bool allFavorite = true;
    for (QListWidgetItem *selected : list_->selectedItems()) {
        const QString path = selected->data(Qt::UserRole).toString();
        selectedPaths.append(path);
        if (!gallery_->isFavorite(path)) allFavorite = false;
    }
    QAction *favorite = new QAction(allFavorite ? tr("取消收藏") : tr("收藏"), &menu);
    menu.insertAction(copy, favorite);
    QAction *chosen = menu.exec(list_->viewport()->mapToGlobal(pos));
    if (!chosen) return;
    if (chosen == favorite) {
        gallery_->setFavorite(selectedPaths, !allFavorite);
        return;
    }
    const QStringList paths{it->data(Qt::UserRole).toString()};
    if (chosen == copy) emit copyRequested(paths);
    else if (chosen == edit) emit editRequested(paths);
    else if (chosen == rename) renameItem(it);
}

void BasketWindow::renameItem(QListWidgetItem *item)
{
    if (!item || !(item->flags() & Qt::ItemIsEnabled)) return;
    const QString path = item->data(Qt::UserRole).toString();
    const QFileInfo info(path);

    bool ok = false;
    const QString input = AppDialog::getText(
        this, tr("重命名"),
        tr("新的文件名（不含扩展名）："), QLineEdit::Normal,
        info.completeBaseName(), &ok);
    if (!ok) return;

    const QString base = input.trimmed();
    if (base.isEmpty() || base == info.completeBaseName()) return;

    // 文件名不能包含路径分隔符与 Windows 保留字符
    static const QString invalid = QStringLiteral("\\/:*?\"<>|");
    for (const QChar &c : base) {
        if (invalid.contains(c)) {
            QMessageBox::warning(this, tr("重命名"),
                                 tr("文件名不能包含 \\ / : * ? \" < > | 等字符。"));
            return;
        }
    }

    const QString suffix = info.suffix();
    const QString newPath = info.absolutePath() + QLatin1Char('/') + base
        + (suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix);
    if (QFileInfo::exists(newPath)) {
        QMessageBox::warning(this, tr("重命名"),
                             tr("同名文件已存在，请换一个名字。"));
        return;
    }
    if (!QFile::rename(path, newPath)) {
        QMessageBox::warning(this, tr("重命名"),
                             tr("重命名失败，文件可能正被其他程序占用。"));
        return;
    }

    // 同步更新收藏记录中的路径（挂绳与篮子共享同一对象）
    Gallery::ItemPtr ptr = gallery_->byPath(path);
    if (ptr) gallery_->replace(ptr.data(), newPath);
    refresh();
}

// 图片篮子滚轮：按固定像素步进，避免一格滚轮翻过好几行
bool BasketWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == list_->viewport() && event->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(event);
        QScrollBar *sb = list_->verticalScrollBar();
        const int step = 44;                          // 每格滚轮滚动像素
        const int degrees = we->angleDelta().y() / 8; // 单位：度
        int notches = qRound(degrees / 15.0);
        if (notches == 0) notches = degrees > 0 ? 1 : -1;
        sb->setValue(sb->value() - notches * step);
        return true;
    }
    return PanelWindow::eventFilter(watched, event);
}

// =====================================================================
//  TextsWindow
// =====================================================================
TextsWindow::TextsWindow(TextCollection *texts, StateStore *store, QWidget *parent)
    : PanelWindow(tr("文字笔记"), parent), texts_(texts), store_(store)
{
    setFixedSize(760, 540);   // 与图片篮子等高

    search_ = new QLineEdit(this);
    search_->setPlaceholderText(tr("搜索文字…"));
    search_->setFixedWidth(360);
    search_->setMinimumHeight(30);   // 高度随字号自适应，避免文字上下被裁剪
    // 清空按钮：QLineEdit 内置 action 按钮自己重绘图标、不画样式表背景，
    // 所以这里用独立 QToolButton 盖在搜索框右侧，悬停背景才看得见
    auto *clearBtn = new QToolButton(search_);
    clearBtn->setIcon(clearTextIcon());
    clearBtn->setIconSize(QSize(16, 16));
    clearBtn->setFixedSize(22, 22);
    clearBtn->setCursor(Qt::PointingHandCursor);
    clearBtn->setToolTip(tr("清空搜索"));
    clearBtn->setStyleSheet(QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:11px;}")
        + "QToolButton:hover{background:" + UiMode::pick("#DCE4F2", "#3A4356") + ";}"
        + "QToolButton:pressed{background:" + UiMode::pick("#C8D4E8", "#46516A") + ";}");
    search_->ensurePolished();
    clearBtn->move(360 - 26, (search_->sizeHint().height() - 22) / 2);
    connect(clearBtn, &QToolButton::clicked, search_, &QLineEdit::clear);
    search_->setTextMargins(10, 0, 28, 0);
    // 搜索框放到标题栏，紧跟“文字笔记”标题，与关闭按钮同排
    headerLayout()->insertSpacing(1, 12);
    headerLayout()->insertWidget(2, search_, 0, Qt::AlignVCenter);
    favoriteBtn_ = new FavoriteFilterButton(this);
    favoriteBtn_->setText(tr("进入收藏"));
    favoriteBtn_->setMinimumHeight(30);
    favoriteBtn_->setCheckable(true);
    favoriteBtn_->setCursor(Qt::PointingHandCursor);
    favoriteBtn_->setToolTip(tr("只显示已收藏的文字"));
    headerLayout()->insertWidget(3, wrapHeaderControl(favoriteBtn_, this),
                                 0, Qt::AlignVCenter);

    auto *mid = new QHBoxLayout;
    mid->setSpacing(14);
    list_ = new QListWidget(this);
    list_->setFixedWidth(300);
    list_->setItemDelegate(new FavoriteStarDelegate(list_));
    list_->setWordWrap(false);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);   // 文字已在刷新时省略，避免出现底部横向滚动条
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->viewport()->installEventFilter(this);
    preview_ = new QPlainTextEdit(this);
    preview_->setReadOnly(true);
    preview_->setPlaceholderText(tr("选择左侧文字可查看全文"));
    mid->addWidget(list_);
    mid->addWidget(preview_, 1);
    contentLayout()->addLayout(mid, 1);

    auto *bottom = new QHBoxLayout;
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("muted"));
    QFont sf2 = status_->font();
    sf2.setPixelSize(14);
    status_->setFont(sf2);
    hint_ = new QLabel(tr("鼠标拖动可框选，或 Ctrl / Shift 点击多选"), this);
    hint_->setObjectName(QStringLiteral("muted"));
    hint_->setFont(sf2);
    hint_->setWordWrap(true);
    hint_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    copyBtn_ = new QPushButton(tr("复制所选"), this);
    deleteBtn_ = new QPushButton(tr("删除所选"), this);
    copyBtn_->setCursor(Qt::PointingHandCursor);
    deleteBtn_->setCursor(Qt::PointingHandCursor);
    copyBtn_->setEnabled(false);
    deleteBtn_->setEnabled(false);
    bottom->addWidget(status_, 0, Qt::AlignVCenter);
    bottom->addSpacing(12);
    bottom->addWidget(hint_, 1, Qt::AlignVCenter);
    bottom->addWidget(copyBtn_);
    bottom->addWidget(deleteBtn_);
    contentLayout()->addLayout(bottom);

    connect(search_, &QLineEdit::textChanged, this, [this]{ refresh(); });
    connect(favoriteBtn_, &QPushButton::clicked, this, &TextsWindow::toggleFavorites);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QListWidget::customContextMenuRequested, this, &TextsWindow::showListMenu);
    connect(list_, &QListWidget::currentItemChanged, this, [this]{ updatePreview(); });
    connect(list_, &QListWidget::itemSelectionChanged, this, [this]{
        const int n = list_->selectedItems().size();
        copyBtn_->setEnabled(n > 0);
        deleteBtn_->setEnabled(n > 0);
    });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it){
        if (!it) return;
        const QString id = it->data(Qt::UserRole).toString();
        for (const TextItem &t : texts_->items()) {
            if (t.id == id) {
                QGuiApplication::clipboard()->setText(t.content);
                flashStatus(tr("已复制到剪贴板"));
                break;
            }
        }
    });
    connect(copyBtn_, &QPushButton::clicked, this, &TextsWindow::copySelected);
    connect(deleteBtn_, &QPushButton::clicked, this, &TextsWindow::deleteSelected);
    // 隐藏时不必重建列表，打开面板时再刷新
    connect(texts_, &TextCollection::changed, this, [this]{
        if (isVisible()) refresh();
    });
    refresh();
}

void TextsWindow::toggleFavorites()
{
    favoritesOnly_ = !favoritesOnly_;
    favoriteBtn_->setChecked(favoritesOnly_);
    favoriteBtn_->setText(favoritesOnly_ ? tr("退出收藏") : tr("进入收藏"));
    list_->clearSelection();
    list_->setCurrentItem(nullptr);
    refresh();
    list_->scrollToTop();
}

void TextsWindow::refresh()
{
    refreshing_ = true;
    const QString query = search_->text().trimmed();
    const bool cleared = !lastQuery_.isEmpty() && query.isEmpty();
    lastQuery_ = query;
    const bool keepSelection = cleared && store_->state.searchClearKeepSelection;
    const ListSnapshot snapshot = captureListSnapshot(list_);
    list_->clear();

    const QFontMetrics fm(list_->font());
    int shown = 0;
    for (const TextItem &t : texts_->items()) {
        if (favoritesOnly_ && !t.favorite) continue;
        if (!query.isEmpty() && !t.content.contains(query, Qt::CaseInsensitive)) continue;
        QString line = t.content.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (line.isEmpty()) line = t.content.simplified();
        line = fm.elidedText(line, Qt::ElideRight, 240);
        const QString when = t.createdUtc.toLocalTime().toString(QStringLiteral("MM-dd HH:mm"));

        auto *row = new QListWidgetItem(QStringLiteral("%1\n%2").arg(line, when), list_);
        row->setData(Qt::UserRole, t.id);
        row->setData(Qt::UserRole + 1, t.favorite);
        if (t.favorite) row->setToolTip(tr("已收藏"));
        row->setSizeHint(QSize(260, 46));
        ++shown;
    }
    refreshing_ = false;

    if (cleared && !keepSelection)
        resetListToTop(list_);
    else
        restoreListState(list_, snapshot, keepSelection);

    if (shown == 0) {
        preview_->setPlainText(QString());
        preview_->setPlaceholderText(favoritesOnly_
            ? (query.isEmpty() ? tr("还没有收藏的文字") : tr("没有匹配的收藏文字"))
            : (query.isEmpty() ? tr("还没有收集到文字。复制文字后会自动出现在这里")
                               : tr("没有匹配的文字")));
        status_->setText(tr("共 0 条"));
        copyBtn_->setEnabled(false);
        deleteBtn_->setEnabled(false);
        return;
    }

    status_->setText(tr("共 %1 条").arg(shown));
    updatePreview();
    if (!list_->selectedItems().isEmpty()) {
        copyBtn_->setEnabled(true);
        deleteBtn_->setEnabled(true);
    }
}

void TextsWindow::showListMenu(const QPoint &pos)
{
    QListWidgetItem *it = list_->itemAt(pos);
    if (!it) return;
    if (!it->isSelected()) {
        list_->clearSelection();
        list_->setCurrentItem(it);
        it->setSelected(true);
    }
    QStringList ids;
    bool allFavorite = true;
    for (QListWidgetItem *selected : list_->selectedItems()) {
        const QString id = selected->data(Qt::UserRole).toString();
        ids.append(id);
        for (const TextItem &t : texts_->items()) {
            if (t.id != id) continue;
            if (!t.favorite) allFavorite = false;
            break;
        }
    }
    if (ids.isEmpty()) return;

    QMenu menu(this);
    menu.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    menu.setStyleSheet(
        QStringLiteral("QMenu{background:") + UiMode::pick("#FFFFFF", "#262B36")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F") + ";border-radius:10px;padding:6px;}"
        + "QMenu::item{padding:6px 26px 6px 14px;border-radius:6px;color:" + UiMode::pick("#2A303A", "#DDE3EE") + ";}"
        + "QMenu::item:selected{background:" + UiMode::pick("#EEF3FB", "#333B4A")
        + ";color:" + UiMode::pick("#12233E", "#CFE0FF") + ";}");
    QAction *favorite = menu.addAction(allFavorite ? tr("取消收藏") : tr("收藏"));
    if (menu.exec(list_->viewport()->mapToGlobal(pos)) == favorite)
        texts_->setFavorite(ids, !allFavorite);
}

void TextsWindow::updatePreview()
{
    QListWidgetItem *it = list_->currentItem();
    if (!it) {
        preview_->setPlainText(QString());
        return;
    }
    const QString id = it->data(Qt::UserRole).toString();
    for (const TextItem &t : texts_->items()) {
        if (t.id == id) { preview_->setPlainText(t.content); return; }
    }
    preview_->setPlainText(QString());
}

void TextsWindow::copySelected()
{
    QStringList parts;
    for (QListWidgetItem *it : list_->selectedItems()) {
        const QString id = it->data(Qt::UserRole).toString();
        for (const TextItem &t : texts_->items()) {
            if (t.id == id) { parts.append(t.content); break; }
        }
    }
    if (parts.isEmpty()) return;
    QGuiApplication::clipboard()->setText(parts.join(QStringLiteral("\n\n")));
    flashStatus(tr("已复制 %1 条").arg(parts.size()));
}

void TextsWindow::deleteSelected()
{
    QVector<TextItem *> targets;
    for (QListWidgetItem *it : list_->selectedItems()) {
        const QString id = it->data(Qt::UserRole).toString();
        for (TextItem &t : texts_->items()) {
            if (t.id == id) { targets.append(&t); break; }
        }
    }
    if (targets.isEmpty()) return;
    const int n = targets.size();
    texts_->removeMany(targets);
    flashStatus(tr("已删除 %1 条").arg(n));
}

void TextsWindow::flashStatus(const QString &text)
{
    status_->setText(text);
    QTimer::singleShot(1600, this, [this]{
        const int n = list_->count();
        status_->setText(tr("共 %1 条").arg(n));
    });
}

// 左侧列表滚轮：固定小幅像素滚动，避免一格翻一页导致阅读断档
bool TextsWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == list_->viewport() && event->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(event);
        QScrollBar *sb = list_->verticalScrollBar();
        const int step = 36;                          // 每格滚轮滚动像素
        const int degrees = we->angleDelta().y() / 8; // 单位：度
        int notches = qRound(degrees / 15.0);
        if (notches == 0) notches = degrees > 0 ? 1 : -1;
        sb->setValue(sb->value() - notches * step);
        return true;
    }
    return PanelWindow::eventFilter(watched, event);
}

// =====================================================================
//  ColorHistoryWindow — 取色记录
// =====================================================================
ColorHistoryWindow::ColorHistoryWindow(StateStore *store, QWidget *parent)
    : PanelWindow(tr("取色记录"), parent), store_(store)
{
    setFixedSize(760, 540);

    search_ = new QLineEdit(this);
    search_->setPlaceholderText(tr("搜索 HEX 或 RGB…"));
    search_->setFixedWidth(360);
    search_->setMinimumHeight(30);
    auto *clearSearchBtn = new QToolButton(search_);
    clearSearchBtn->setIcon(clearTextIcon());
    clearSearchBtn->setIconSize(QSize(16, 16));
    clearSearchBtn->setFixedSize(22, 22);
    clearSearchBtn->setCursor(Qt::PointingHandCursor);
    clearSearchBtn->setToolTip(tr("清空搜索"));
    clearSearchBtn->setStyleSheet(QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:11px;}")
        + "QToolButton:hover{background:" + UiMode::pick("#DCE4F2", "#3A4356") + ";}"
        + "QToolButton:pressed{background:" + UiMode::pick("#C8D4E8", "#46516A") + ";}");
    search_->ensurePolished();
    clearSearchBtn->move(360 - 26, (search_->sizeHint().height() - 22) / 2);
    connect(clearSearchBtn, &QToolButton::clicked, search_, &QLineEdit::clear);
    search_->setTextMargins(10, 0, 28, 0);
    headerLayout()->insertSpacing(1, 12);
    headerLayout()->insertWidget(2, search_, 0, Qt::AlignVCenter);

    favoriteBtn_ = new FavoriteFilterButton(this);
    favoriteBtn_->setText(tr("进入收藏"));
    favoriteBtn_->setMinimumHeight(30);
    favoriteBtn_->setCheckable(true);
    favoriteBtn_->setCursor(Qt::PointingHandCursor);
    favoriteBtn_->setToolTip(tr("只显示已收藏的颜色"));
    headerLayout()->insertWidget(3, wrapHeaderControl(favoriteBtn_, this),
                                 0, Qt::AlignVCenter);

    list_ = new QListWidget(this);
    list_->setItemDelegate(new ColorHistoryDelegate(list_));
    list_->setViewMode(QListView::IconMode);
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setUniformItemSizes(true);
    list_->setSpacing(0);
    list_->setGridSize(QSize(220, 126));
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setMouseTracking(true);
    list_->viewport()->setMouseTracking(true);
    list_->viewport()->installEventFilter(this);
    contentLayout()->addWidget(list_, 1);

    auto *bottom = new QHBoxLayout;
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("muted"));
    QFont sf = status_->font();
    sf.setPixelSize(14);
    status_->setFont(sf);

    copyHexBtn_ = new QPushButton(tr("复制 HEX"), this);
    copyHexBtn_->setObjectName(QStringLiteral("primary"));
    copyRgbBtn_ = new QPushButton(tr("复制 RGB"), this);
    deleteBtn_ = new QPushButton(tr("删除所选"), this);
    for (QPushButton *button : { copyHexBtn_, copyRgbBtn_, deleteBtn_ }) {
        button->setMinimumHeight(36);
        button->setCursor(Qt::PointingHandCursor);
        button->setEnabled(false);
    }
    copyHexBtn_->setEnabled(false);
    bottom->addWidget(status_, 0, Qt::AlignVCenter);
    bottom->addStretch(1);
    bottom->addWidget(copyHexBtn_);
    bottom->addWidget(copyRgbBtn_);
    bottom->addWidget(deleteBtn_);
    contentLayout()->addLayout(bottom);

    connect(search_, &QLineEdit::textChanged, this, [this]{ refresh(); });
    connect(favoriteBtn_, &QPushButton::clicked, this, &ColorHistoryWindow::toggleFavorites);
    connect(copyHexBtn_, &QPushButton::clicked, this, [this]{ copySelected(false); });
    connect(copyRgbBtn_, &QPushButton::clicked, this, [this]{ copySelected(true); });
    connect(deleteBtn_, &QPushButton::clicked, this, &ColorHistoryWindow::deleteSelected);
    connect(list_, &QListWidget::itemSelectionChanged, this, [this]{
        const bool any = !list_->selectedItems().isEmpty();
        copyHexBtn_->setEnabled(any);
        copyRgbBtn_->setEnabled(any);
        deleteBtn_->setEnabled(any);
    });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item){
        if (!item || item->data(Qt::UserRole).toString().isEmpty()) return;
        QGuiApplication::clipboard()->setText(item->data(Qt::UserRole).toString());
        flashStatus(tr("已复制 HEX"));
    });
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QListWidget::customContextMenuRequested,
            this, &ColorHistoryWindow::showListMenu);
    refresh();
}

void ColorHistoryWindow::toggleFavorites()
{
    favoritesOnly_ = !favoritesOnly_;
    favoriteBtn_->setChecked(favoritesOnly_);
    favoriteBtn_->setText(favoritesOnly_ ? tr("退出收藏") : tr("进入收藏"));
    list_->clearSelection();
    list_->setCurrentItem(nullptr);
    refresh();
    list_->scrollToTop();
}

void ColorHistoryWindow::refresh()
{
    refreshing_ = true;
    const QString query = search_->text().trimmed();
    const bool cleared = !lastQuery_.isEmpty() && query.isEmpty();
    lastQuery_ = query;
    const bool keepSelection = cleared && store_->state.searchClearKeepSelection;
    const ListSnapshot snapshot = captureListSnapshot(list_);
    list_->clear();

    int shown = 0;
    for (const ColorRecord &record : store_->state.colorHistory) {
        if (favoritesOnly_ && !record.favorite) continue;
        const QColor color(record.hex);
        if (!color.isValid()) continue;
        const QString rgb = tr("RGB %1, %2, %3")
            .arg(color.red()).arg(color.green()).arg(color.blue());
        if (!query.isEmpty()
            && !record.hex.contains(query, Qt::CaseInsensitive)
            && !rgb.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        auto *item = new QListWidgetItem(list_);
        item->setData(Qt::UserRole, record.hex);
        item->setData(Qt::UserRole + 1, record.favorite);
        item->setData(Qt::UserRole + 2, rgb);
        item->setData(Qt::UserRole + 3,
                      record.lastPickedUtc.toLocalTime().toString(
                          QStringLiteral("MM-dd HH:mm")));
        item->setSizeHint(QSize(220, 126));
        item->setToolTip(tr("%1\n%2\n首次 %3\n最近 %4")
            .arg(record.hex, rgb,
                 record.firstPickedUtc.toLocalTime().toString(
                     QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                 record.lastPickedUtc.toLocalTime().toString(
                     QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
        ++shown;
    }

    updateGridSize(shown);
    if (shown == 0) {
        QString empty;
        if (!query.isEmpty()) empty = favoritesOnly_ ? tr("没有匹配的收藏颜色")
                                                     : tr("没有匹配的颜色");
        else if (favoritesOnly_ && !store_->state.colorHistory.isEmpty())
            empty = tr("还没有收藏的颜色");
        else empty = tr("还没有取色记录。使用取色器后会自动出现在这里");
        auto *item = new QListWidgetItem(empty, list_);
        item->setFlags(Qt::NoItemFlags);
        item->setSizeHint(QSize(100, 110));
        item->setTextAlignment(Qt::AlignCenter);
    }
    if (cleared && !keepSelection)
        resetListToTop(list_);
    else
        restoreListState(list_, snapshot, keepSelection);

    status_->setText(tr("共 %1 种颜色").arg(shown));
    const bool any = !list_->selectedItems().isEmpty();
    copyHexBtn_->setEnabled(any);
    copyRgbBtn_->setEnabled(any);
    deleteBtn_->setEnabled(any);
    refreshing_ = false;
}

void ColorHistoryWindow::copySelected(bool rgb)
{
    QStringList values;
    for (QListWidgetItem *item : list_->selectedItems()) {
        const QString hex = item->data(Qt::UserRole).toString();
        if (hex.isEmpty()) continue;
        if (rgb) {
            const QColor color(hex);
            values.append(QStringLiteral("rgb(%1, %2, %3)")
                              .arg(color.red()).arg(color.green()).arg(color.blue()));
        } else {
            values.append(hex);
        }
    }
    if (values.isEmpty()) return;
    QGuiApplication::clipboard()->setText(values.join(QLatin1Char('\n')));
    flashStatus(rgb ? tr("已复制 RGB") : tr("已复制 HEX"));
}

void ColorHistoryWindow::deleteSelected()
{
    QStringList ids;
    for (QListWidgetItem *item : list_->selectedItems()) {
        const QString hex = item->data(Qt::UserRole).toString();
        if (!hex.isEmpty()) ids.append(hex);
    }
    if (ids.isEmpty()) return;
    for (int i = store_->state.colorHistory.size() - 1; i >= 0; --i) {
        if (ids.contains(store_->state.colorHistory.at(i).hex,
                         Qt::CaseInsensitive)) {
            store_->state.colorHistory.removeAt(i);
        }
    }
    store_->save();
    refresh();
    emit changed();
}

void ColorHistoryWindow::showListMenu(const QPoint &pos)
{
    QListWidgetItem *clicked = list_->itemAt(pos);
    if (!clicked || !(clicked->flags() & Qt::ItemIsEnabled)) return;
    if (!clicked->isSelected()) {
        list_->clearSelection();
        clicked->setSelected(true);
        list_->setCurrentItem(clicked);
    }

    bool allFavorite = true;
    for (QListWidgetItem *item : list_->selectedItems()) {
        if (!item->data(Qt::UserRole + 1).toBool()) {
            allFavorite = false;
            break;
        }
    }
    QMenu menu(this);
    menu.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    menu.setStyleSheet(
        QStringLiteral("QMenu{background:") + UiMode::pick("#FFFFFF", "#262B36")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F")
        + ";border-radius:10px;padding:6px;}"
        + "QMenu::item{padding:6px 26px 6px 14px;border-radius:6px;color:"
        + UiMode::pick("#2A303A", "#DDE3EE") + ";}"
        + "QMenu::item:selected{background:" + UiMode::pick("#EEF3FB", "#333B4A")
        + ";color:" + UiMode::pick("#12233E", "#CFE0FF") + ";}");
    QAction *copyHex = menu.addAction(tr("复制 HEX"));
    QAction *copyRgb = menu.addAction(tr("复制 RGB"));
    QAction *favorite = menu.addAction(allFavorite ? tr("取消收藏") : tr("收藏"));
    QAction *remove = menu.addAction(tr("删除所选"));
    QAction *chosen = menu.exec(list_->viewport()->mapToGlobal(pos));
    if (!chosen) return;
    if (chosen == copyHex) {
        copySelected(false);
    } else if (chosen == copyRgb) {
        copySelected(true);
    } else if (chosen == favorite) {
        QStringList ids;
        for (QListWidgetItem *item : list_->selectedItems()) {
            const QString hex = item->data(Qt::UserRole).toString();
            if (!hex.isEmpty()) ids.append(hex);
        }
        for (ColorRecord &record : store_->state.colorHistory) {
            if (ids.contains(record.hex, Qt::CaseInsensitive))
                record.favorite = !allFavorite;
        }
        store_->save();
        refresh();
        emit changed();
    } else if (chosen == remove) {
        deleteSelected();
    }
}

void ColorHistoryWindow::updateGridSize(int shown)
{
    list_->ensurePolished();
    if (QLayout *layout = this->layout()) layout->activate();
    // 滚动条按需显示，但三列宽度始终按完整滚动条宽度预留，避免滚动条
    // 出现 / 消失时最后一列变窄或整行重新排布。
    const int scrollbar = list_->style()->pixelMetric(
        QStyle::PM_ScrollBarExtent, nullptr, list_);
    const int available = qMax(120, list_->width() - 2 * list_->frameWidth()
                                      - scrollbar - 12);
    if (shown == 0) {
        list_->setGridSize(QSize(qMax(120, available), 126));
        return;
    }
    // 固定三列；始终扣除滚动条宽度，出现滚动条前后每列宽度不变化。
    list_->setGridSize(QSize(qMax(150, available / 3), 126));
}

void ColorHistoryWindow::flashStatus(const QString &text)
{
    status_->setText(text);
    int shown = 0;
    for (int i = 0; i < list_->count(); ++i) {
        if (!list_->item(i)->data(Qt::UserRole).toString().isEmpty()) ++shown;
    }
    QTimer::singleShot(1600, this, [this, text, shown]{
        if (status_->text() == text)
            status_->setText(tr("共 %1 种颜色").arg(shown));
    });
}

bool ColorHistoryWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == list_->viewport() && event->type() == QEvent::Wheel) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        QScrollBar *bar = list_->verticalScrollBar();
        const int degrees = wheel->angleDelta().y() / 8;
        int notches = qRound(degrees / 15.0);
        if (notches == 0) notches = degrees > 0 ? 1 : -1;
        bar->setValue(bar->value() - notches * 42);
        return true;
    }
    return PanelWindow::eventFilter(watched, event);
}

// =====================================================================
//  RecordingsWindow — 录屏胶卷
// =====================================================================
static QString formatRecordSize(qint64 bytes)
{
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(double(bytes) / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(double(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(double(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

// 软件启动后首次用到时初始化 Media Foundation，之后保持常驻
static bool ensureMediaFoundation()
{
    // 需要完整初始化（LITE 模式下 Source Reader 无法工作）
    static const bool ready = SUCCEEDED(MFStartup(MF_VERSION, 0));
    return ready;
}

// 解码视频首帧（RGB32）；失败返回空图
static QImage videoFirstFrame(const QString &path)
{
    if (!ensureMediaFoundation()) return QImage();
    IMFSourceReader *reader = nullptr;
    const QString native = QDir::toNativeSeparators(path);
    // 开启高级视频处理，才能把 H.264 解码结果直接转换成 RGB32
    IMFAttributes *attrs = nullptr;
    MFCreateAttributes(&attrs, 1);
    if (attrs)
        attrs->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
    HRESULT hr = MFCreateSourceReaderFromURL(
        reinterpret_cast<LPCWSTR>(native.utf16()), attrs, &reader);
    if (attrs) attrs->Release();
    if (FAILED(hr) || !reader) return QImage();

    reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);

    bool typeOk = false;
    IMFMediaType *outType = nullptr;
    if (SUCCEEDED(MFCreateMediaType(&outType)) && outType) {
        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        typeOk = SUCCEEDED(reader->SetCurrentMediaType(
            static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, outType));
        outType->Release();
    }
    if (!typeOk) { reader->Release(); return QImage(); }

    UINT32 width = 0, height = 0;
    IMFMediaType *current = nullptr;
    if (SUCCEEDED(reader->GetCurrentMediaType(
            static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &current)) && current) {
        MFGetAttributeSize(current, MF_MT_FRAME_SIZE, &width, &height);
        current->Release();
    }

    QImage result;
    if (width > 0 && height > 0) {
        for (int attempt = 0; attempt < 30; ++attempt) {
            DWORD flags = 0;
            LONGLONG timestamp = 0;
            IMFSample *sample = nullptr;
            hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                    0, nullptr, &flags, &timestamp, &sample);
            if (FAILED(hr)) break;
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                if (sample) sample->Release();
                break;
            }
            if (!sample) continue;
            IMFMediaBuffer *buffer = nullptr;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && buffer) {
                BYTE *data = nullptr;
                DWORD length = 0;
                if (SUCCEEDED(buffer->Lock(&data, nullptr, &length)) && data) {
                    const QImage view(data, int(width), int(height), int(width * 4),
                                      QImage::Format_RGB32);
                    result = view.copy();
                    buffer->Unlock();
                }
                buffer->Release();
            }
            sample->Release();
            break;
        }
    }
    reader->Release();
    return result;
}

static QPixmap recordPlaceholderPixmap()
{
    static const QPixmap pm = []{
        QPixmap pix(192, 192);
        pix.setDevicePixelRatio(2.0);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#E8EDF5"));
        p.drawRoundedRect(QRectF(12, 20, 72, 56), 9, 9);
        p.setBrush(QColor("#A9B4C5"));
        QPainterPath tri;
        tri.moveTo(41, 37); tri.lineTo(60, 48); tri.lineTo(41, 59); tri.closeSubpath();
        p.drawPath(tri);
        return pix;
    }();
    return pm;
}

// 首帧居中裁成方形圆角缩略图，右下角叠播放角标（按 96×96 逻辑像素绘制；
// QPainter 对 DPR=2 的 QPixmap 已自动放大坐标，不能再手动 scale）
static QPixmap recordPixmap(const QImage &frame)
{
    QPixmap pm(192, 192);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, 96, 96), 9, 9);
    p.save();
    p.setClipPath(clip);
    if (frame.isNull()) {
        p.fillRect(QRectF(0, 0, 96, 96), QColor("#E8EDF5"));
    } else {
        // 取原图居中的最大正方形，保持原始比例不拉伸
        QRectF source;
        if (frame.width() >= frame.height()) {
            const qreal side = frame.height();
            source = QRectF((frame.width() - side) / 2.0, 0, side, side);
        } else {
            const qreal side = frame.width();
            source = QRectF(0, (frame.height() - side) / 2.0, side, side);
        }
        p.drawImage(QRectF(0, 0, 96, 96), frame, source);
    }
    QLinearGradient shade(0, 58, 0, 96);
    shade.setColorAt(0, QColor(0, 0, 0, 0));
    shade.setColorAt(1, QColor(0, 0, 0, 95));
    p.fillRect(QRectF(0, 58, 96, 38), shade);
    p.restore();

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(16, 22, 34, 175));
    p.drawEllipse(QPointF(78, 78), 11, 11);
    p.setBrush(QColor(255, 255, 255, 240));
    QPainterPath play;
    play.moveTo(74.6, 72.4); play.lineTo(84.2, 78); play.lineTo(74.6, 83.6); play.closeSubpath();
    p.drawPath(play);
    return pm;
}

// 带缓存的首帧缩略图（未收藏版本）：同一文件未改动时不重复解码
static QPixmap recordThumbPixmap(const QFileInfo &info)
{
    static QHash<QString, QPixmap> cache;
    const QString key = info.absoluteFilePath() + QLatin1Char('|')
        + QString::number(info.lastModified().toMSecsSinceEpoch());
    const auto hit = cache.constFind(key);
    if (hit != cache.constEnd()) return hit.value();
    if (cache.size() > 256) cache.clear();
    const QImage frame = videoFirstFrame(info.absoluteFilePath());
    const QPixmap pm = frame.isNull() ? recordPlaceholderPixmap() : recordPixmap(frame);
    cache.insert(key, pm);
    return pm;
}

static QIcon recordThumbFor(const QFileInfo &info, bool favorite)
{
    QPixmap pm = recordThumbPixmap(info);
    if (favorite) {
        // 已收藏：右上角叠加黄色星标，与图片篮子一致
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal radius = 10.0;
        const QPointF center(96.0 - radius - 3.0, radius + 3.0);
        p.setPen(Qt::NoPen);
        QPainterPath star;
        for (int i = 0; i < 10; ++i) {
            const qreal angle = -M_PI / 2.0 + i * M_PI / 5.0;
            const qreal r = (i % 2 == 0) ? radius * 0.72 : radius * 0.32;
            const QPointF pt(center.x() + qCos(angle) * r, center.y() + qSin(angle) * r);
            if (i == 0) star.moveTo(pt); else star.lineTo(pt);
        }
        star.closeSubpath();
        p.setBrush(QColor("#FFC400"));
        p.drawPath(star);
    }
    return QIcon(pm);
}

RecordingsWindow::RecordingsWindow(StateStore *store, QWidget *parent)
    : PanelWindow(tr("录屏胶卷"), parent), store_(store)
{
    setFixedSize(760, 540);   // 与图片篮子、文字笔记统一尺寸

    search_ = new QLineEdit(this);
    search_->setPlaceholderText(tr("搜索录屏文件名…"));
    search_->setFixedWidth(360);
    search_->setMinimumHeight(30);
    auto *clearBtn = new QToolButton(search_);
    clearBtn->setIcon(clearTextIcon());
    clearBtn->setIconSize(QSize(16, 16));
    clearBtn->setFixedSize(22, 22);
    clearBtn->setCursor(Qt::PointingHandCursor);
    clearBtn->setToolTip(tr("清空搜索"));
    clearBtn->setStyleSheet(QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:11px;}")
        + "QToolButton:hover{background:" + UiMode::pick("#DCE4F2", "#3A4356") + ";}"
        + "QToolButton:pressed{background:" + UiMode::pick("#C8D4E8", "#46516A") + ";}");
    search_->ensurePolished();
    clearBtn->move(360 - 26, (search_->sizeHint().height() - 22) / 2);
    connect(clearBtn, &QToolButton::clicked, search_, &QLineEdit::clear);
    search_->setTextMargins(10, 0, 28, 0);
    headerLayout()->insertSpacing(1, 12);
    headerLayout()->insertWidget(2, search_, 0, Qt::AlignVCenter);
    favoriteBtn_ = new FavoriteFilterButton(this);
    favoriteBtn_->setText(tr("进入收藏"));
    favoriteBtn_->setMinimumHeight(30);
    favoriteBtn_->setCheckable(true);
    favoriteBtn_->setCursor(Qt::PointingHandCursor);
    favoriteBtn_->setToolTip(tr("只显示已收藏的录屏"));
    headerLayout()->insertWidget(3, wrapHeaderControl(favoriteBtn_, this),
                                 0, Qt::AlignVCenter);

    list_ = new QListWidget(this);
    list_->setViewMode(QListView::IconMode);
    list_->setIconSize(QSize(96, 96));
    list_->setGridSize(QSize(116, 140));
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setWordWrap(true);
    // 图标模式下 spacing 会额外加在每格两侧，导致列数差一格、右侧留白，改为 0 由格子自身留白
    list_->setSpacing(0);
    list_->setUniformItemSizes(true);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->viewport()->installEventFilter(this);
    contentLayout()->addWidget(list_, 1);

    auto *bottom = new QHBoxLayout;
    summary_ = new QLabel(this);
    summary_->setObjectName(QStringLiteral("muted"));
    QFont sf = summary_->font();
    sf.setPixelSize(14);
    summary_->setFont(sf);
    auto *tip = new QLabel(tr("双击播放视频；鼠标拖动可框选，右键可定位或删除"), this);
    tip->setObjectName(QStringLiteral("muted"));
    tip->setFont(sf);
    tip->setWordWrap(true);
    tip->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    deleteBtn_ = new QPushButton(tr("删除所选"), this);
    deleteBtn_->setMinimumHeight(36);
    deleteBtn_->setCursor(Qt::PointingHandCursor);
    deleteBtn_->setEnabled(false);
    auto *locateBtn = new QPushButton(tr("打开文件夹"), this);
    locateBtn->setMinimumHeight(36);
    locateBtn->setCursor(Qt::PointingHandCursor);
    bottom->addWidget(summary_, 0, Qt::AlignVCenter);
    bottom->addSpacing(12);
    bottom->addWidget(tip, 1, Qt::AlignVCenter);
    bottom->addWidget(deleteBtn_);
    bottom->addWidget(locateBtn);
    contentLayout()->addLayout(bottom);

    connect(search_, &QLineEdit::textChanged, this, [this]{ refresh(); });
    connect(list_, &QListWidget::itemSelectionChanged, this, [this]{
        if (refreshing_) return;
        updateSummary();
    });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it){
        if (!it || !(it->flags() & Qt::ItemIsEnabled)) return;
        emit openRequested(QStringList{ it->data(Qt::UserRole).toString() });
    });
    connect(locateBtn, &QPushButton::clicked, this, &RecordingsWindow::openFolderRequested);
    connect(favoriteBtn_, &QPushButton::clicked, this, &RecordingsWindow::toggleFavorites);
    connect(deleteBtn_, &QPushButton::clicked, this, [this]{
        QStringList paths;
        for (QListWidgetItem *it : list_->selectedItems())
            if (it->flags() & Qt::ItemIsEnabled)
                paths.append(it->data(Qt::UserRole).toString());
        if (!paths.isEmpty()) emit deleteRequested(paths);
    });
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QListWidget::customContextMenuRequested, this, &RecordingsWindow::showListMenu);
    refresh();
}

QString RecordingsWindow::folderPath() const
{
    QString folder = store_->state.recordFolder;
    if (folder.isEmpty()) folder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
    return folder;
}

void RecordingsWindow::refresh()
{
    refreshing_ = true;
    const QString query = search_->text().trimmed();
    const bool cleared = !lastQuery_.isEmpty() && query.isEmpty();
    lastQuery_ = query;
    const bool keepSelection = cleared && store_->state.searchClearKeepSelection;
    const ListSnapshot snapshot = captureListSnapshot(list_);
    list_->clear();

    // 一行固定 6 个：格宽 =（列表总宽 - 边框 - 滚动条宽）/ 6，始终预留滚动条位置，
    // 滚动条出现与否都不改变列数与格宽
    list_->ensurePolished();
    if (QLayout *lay = layout()) lay->activate();
    const int sb = list_->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, list_);
    const int avail = list_->width() - 2 * list_->frameWidth() - sb;
    if (avail > 120) {
        const QSize grid(avail / 6, 140);
        if (grid != list_->gridSize()) list_->setGridSize(grid);
    }

    const QFileInfoList files = QDir(folderPath()).entryInfoList(
        QStringList() << QStringLiteral("*.mp4"), QDir::Files, QDir::Time);
    for (const QFileInfo &fi : files) {
        if (!query.isEmpty() && !fi.fileName().contains(query, Qt::CaseInsensitive))
            continue;
        const bool favorite = isFavorite(fi.absoluteFilePath());
        if (favoritesOnly_ && !favorite) continue;
        auto *item = new QListWidgetItem(recordThumbFor(fi, favorite), fi.fileName(), list_);
        item->setData(Qt::UserRole, fi.absoluteFilePath());
        item->setToolTip(favorite
            ? fi.absoluteFilePath() + QStringLiteral("\n") + tr("已收藏")
            : fi.absoluteFilePath());
        item->setSizeHint(QSize(112, 138));
        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignBottom);
    }
    if (list_->count() == 0) {
        QString emptyText;
        if (favoritesOnly_) {
            emptyText = query.isEmpty() ? tr("还没有收藏的录屏")
                                        : tr("没有匹配的收藏录屏");
        } else {
            emptyText = query.isEmpty() ? tr("还没有录制的视频记录哦")
                                        : tr("没有匹配的录屏");
        }
        auto *empty = new QListWidgetItem(recordPlaceholderPixmap(), emptyText, list_);
        empty->setFlags(Qt::NoItemFlags);
        empty->setSizeHint(QSize(112, 138));
        empty->setTextAlignment(Qt::AlignHCenter | Qt::AlignBottom);
    }
    if (cleared && !keepSelection)
        resetListToTop(list_);
    else
        restoreListState(list_, snapshot, keepSelection);
    refreshing_ = false;
    updateSummary();
}

bool RecordingsWindow::isFavorite(const QString &path) const
{
    return store_->state.recordingFavorites.contains(path);
}

void RecordingsWindow::setFavorite(const QStringList &paths, bool on)
{
    QStringList &favorites = store_->state.recordingFavorites;
    for (const QString &path : paths) {
        const bool has = favorites.contains(path);
        if (on && !has) favorites.append(path);
        else if (!on && has) favorites.removeAll(path);
    }
    store_->save();
    refresh();
}

void RecordingsWindow::toggleFavorites()
{
    favoritesOnly_ = !favoritesOnly_;
    favoriteBtn_->setChecked(favoritesOnly_);
    favoriteBtn_->setText(favoritesOnly_ ? tr("退出收藏") : tr("进入收藏"));
    list_->clearSelection();
    list_->setCurrentItem(nullptr);
    refresh();
    list_->scrollToTop();
}

void RecordingsWindow::updateSummary()
{
    const int total = list_->count();
    const bool hasItems = total > 0 && (list_->item(0)->flags() & Qt::ItemIsEnabled);
    const int selected = list_->selectedItems().size();
    if (selected > 0) {
        summary_->setText(tr("已选择 %1 个").arg(selected));
    } else if (!hasItems) {
        summary_->setText(tr("共 0 个录屏"));
    } else {
        const QFileInfoList files = QDir(folderPath()).entryInfoList(
            QStringList() << QStringLiteral("*.mp4"), QDir::Files);
        qint64 bytes = 0;
        for (const QFileInfo &fi : files) bytes += fi.size();
        summary_->setText(tr("共 %1 个录屏 · %2").arg(files.size()).arg(formatRecordSize(bytes)));
    }
    if (deleteBtn_) deleteBtn_->setEnabled(selected > 0);
}

void RecordingsWindow::showListMenu(const QPoint &pos)
{
    QListWidgetItem *item = list_->itemAt(pos);
    if (!item || !(item->flags() & Qt::ItemIsEnabled)) return;
    if (!item->isSelected()) {
        list_->clearSelection();
        list_->setCurrentItem(item);
        item->setSelected(true);
    }
    QStringList selectedPaths;
    bool allFavorite = true;
    for (QListWidgetItem *selected : list_->selectedItems()) {
        if (!(selected->flags() & Qt::ItemIsEnabled)) continue;
        const QString p = selected->data(Qt::UserRole).toString();
        selectedPaths.append(p);
        if (!isFavorite(p)) allFavorite = false;
    }
    if (selectedPaths.isEmpty()) return;
    QMenu menu(this);
    menu.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    menu.setStyleSheet(
        QStringLiteral("QMenu{background:") + UiMode::pick("#FFFFFF", "#262B36")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F") + ";border-radius:10px;padding:6px;}"
        + "QMenu::item{padding:6px 26px 6px 14px;border-radius:6px;color:" + UiMode::pick("#2A303A", "#DDE3EE") + ";}"
        + "QMenu::item:selected{background:" + UiMode::pick("#EEF3FB", "#333B4A")
        + ";color:" + UiMode::pick("#12233E", "#CFE0FF") + ";}");
    QAction *favorite = menu.addAction(allFavorite ? tr("取消收藏") : tr("收藏"));
    QAction *play = menu.addAction(tr("播放"));
    QAction *locate = menu.addAction(tr("在文件夹中显示"));
    menu.addSeparator();
    QAction *del = menu.addAction(tr("删除（移入回收站）"));
    QAction *chosen = menu.exec(list_->viewport()->mapToGlobal(pos));
    if (!chosen) return;
    if (chosen == favorite) {
        setFavorite(selectedPaths, !allFavorite);
        return;
    }
    if (chosen == play) emit openRequested(QStringList{ selectedPaths.first() });
    else if (chosen == locate) emit locateRequested(selectedPaths.first());
    else if (chosen == del) emit deleteRequested(selectedPaths);
}

// 录屏胶卷滚轮：固定小幅像素滚动，避免一格滚轮翻过好几行
bool RecordingsWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == list_->viewport() && event->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(event);
        QScrollBar *sb = list_->verticalScrollBar();
        const int step = 44;
        const int degrees = we->angleDelta().y() / 8;
        int notches = qRound(degrees / 15.0);
        if (notches == 0) notches = degrees > 0 ? 1 : -1;
        sb->setValue(sb->value() - notches * step);
        return true;
    }
    return PanelWindow::eventFilter(watched, event);
}
