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
#include <QBuffer>
#include <QUuid>
#include <QThread>
#include <QPointer>
#include <memory>
#include <QPlainTextEdit>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QGuiApplication>
#include <QCoreApplication>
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
#include <QSlider>
#include <QButtonGroup>
#include <QGridLayout>
#include "win32.h"
#include <QAbstractItemModel>
#include <QFrame>
#include <QSet>
#include <QFileDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QImageReader>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QUrl>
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
#include <functional>

#include "gallery.h"
#include "texts.h"
#include "themes.h"
#include "state.h"
#include "clipboard.h"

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
        // 左右贴在快捷菜单旁（菜单在屏幕左侧时面板放到其右侧，避免重叠），上下在可用区域内居中
        const int gap = 18;
        const bool anchorOnLeft = anchor.center().x() < wa.center().x();
        int x = anchorOnLeft ? anchor.right() + 1 + gap
                             : anchor.left() - gap - width();
        int y = wa.top() + (wa.height() - height()) / 2;
        x = qMax(wa.left() + 12, qMin(x, wa.right() - width() - 12));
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
        dragOffset_ = Win32::nativeWindowDragOffset(this);
        e->accept();
    }
}

void PanelWindow::mouseMoveEvent(QMouseEvent *e)
{
    if (dragging_ && (e->buttons() & Qt::LeftButton))
        Win32::moveWindowToCursor(this, dragOffset_);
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
                // 内部复制带自有标记，避免被剪贴板收集后把该条重新置顶
                Clip::writeText(t.content);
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
    // 内部复制带自有标记，避免被剪贴板收集后把已有文字重新置顶
    Clip::writeText(parts.join(QStringLiteral("\n\n")));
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

// =====================================================================
//  CollageWindow — 拼图
// =====================================================================
namespace {
// 纯函数版拼图渲染：不访问任何界面控件，可在后台线程安全执行
QImage renderCollagePure(QVector<QImage> fullImages,
                         const QVector<QImage> &workImagesIn,
                         const QVector<QPointF> &offsetsIn,
                         const QVector<qreal> &zoomsIn,
                         int layoutValue, int pct, int scalePercent,
                         bool preview, const QSize &previewBox,
                         QSize *fullSize,
                         QVector<QRectF> *rectsOut = nullptr,
                         QVector<qreal> *rotationsOut = nullptr,
                         QVector<qreal> *aspectsOut = nullptr,
                         qreal *outScaleOut = nullptr)
{
    QVector<QImage> workImages = workImagesIn;
    QVector<QPointF> offsets = offsetsIn;
    QVector<qreal> zooms = zoomsIn;
    if (fullImages.isEmpty()) return QImage();
    int maxImages = 0;
    switch (layoutValue) {
    case 2: maxImages = 9; break;
    case 3: case 4: case 5: maxImages = 4; break;
    case 6: maxImages = 12; break;
    case 7: maxImages = 9; break;
    case 8: maxImages = 6; break;
    case 9: maxImages = 4; break;
    case 10: maxImages = 8; break;
    case 11: maxImages = 12; break;
    default: break;
    }
    if (maxImages > 0 && fullImages.size() > maxImages) {
        fullImages = fullImages.mid(0, maxImages);
        workImages = workImages.mid(0, maxImages);
        if (offsets.size() > maxImages) offsets = offsets.mid(0, maxImages);
        if (zooms.size() > maxImages) zooms = zooms.mid(0, maxImages);
    }
    const int n = fullImages.size();
    if (n <= 0 || workImages.size() < n) return QImage();

    auto aspectHeight = [](const QImage &img, int w) {
        return qMax(1, qRound(qreal(img.height()) * w / qMax(1, img.width())));
    };
    auto aspectWidth = [](const QImage &img, int h) {
        return qMax(1, qRound(qreal(img.width()) * h / qMax(1, img.height())));
    };

    QVector<QRectF> rects(n);
    QVector<QPainterPath> clips(n);
    QVector<qreal> rotations(n, 0.0);
    QVector<qreal> frameBorders(n, 0.0);
    QVector<qreal> frameBottoms(n, 0.0);
    QSize canvasSize(1, 1);

    switch (layoutValue) {
    case 0: {   // Vertical
        int targetW = 1;
        for (const QImage &img : fullImages) targetW = qMax(targetW, img.width());
        const int gap = qMax(0, qRound(targetW * pct / 100.0));
        int y = 0;
        for (int i = 0; i < n; ++i) {
            const int h = aspectHeight(fullImages.at(i), targetW);
            rects[i] = QRectF(0, y, targetW, h);
            y += h + (i + 1 < n ? gap : 0);
        }
        canvasSize = QSize(targetW, qMax(1, y));
        break;
    }
    case 1: {   // Horizontal
        int targetH = 1;
        for (const QImage &img : fullImages) targetH = qMax(targetH, img.height());
        const int gap = qMax(0, qRound(targetH * pct / 100.0));
        int x = 0;
        for (int i = 0; i < n; ++i) {
            const int w = aspectWidth(fullImages.at(i), targetH);
            rects[i] = QRectF(x, 0, w, targetH);
            x += w + (i + 1 < n ? gap : 0);
        }
        canvasSize = QSize(qMax(1, x), targetH);
        break;
    }
    case 2:
    case 3: {   // Grid / Grid2x2
        const int maxCols = layoutValue == 2 ? 3 : 2;
        const int cols = qMin(maxCols, n);
        const int rows = (n + cols - 1) / cols;
        int cellW = 1;
        int cellH = 1;
        for (const QImage &img : fullImages) {
            cellW = qMax(cellW, img.width());
            cellH = qMax(cellH, img.height());
        }
        const int gap = qMax(0, qRound(qMin(cellW, cellH) * pct / 100.0));
        canvasSize = QSize(cols * cellW + gap * (cols - 1),
                           rows * cellH + gap * (rows - 1));
        for (int i = 0; i < n; ++i) {
            const int col = i % cols;
            const int row = i / cols;
            const QRectF cell(col * (cellW + gap), row * (cellH + gap), cellW, cellH);
            const QImage &img = fullImages.at(i);
            const qreal s = qMin(qreal(cellW) / qMax(1, img.width()),
                                 qreal(cellH) / qMax(1, img.height()));
            const int tw = qMax(1, qRound(img.width() * s));
            const int th = qMax(1, qRound(img.height() * s));
            rects[i] = QRectF(cell.center().x() - tw / 2.0,
                              cell.center().y() - th / 2.0, tw, th);
        }
        break;
    }
    case 4: {   // HeroLeft
        if (n == 1) {
            rects[0] = QRectF(QPointF(0, 0), fullImages.at(0).size());
            canvasSize = fullImages.at(0).size();
            break;
        }
        if (n == 2) {
            const int h = qMax(fullImages.at(0).height(), fullImages.at(1).height());
            const int w0 = aspectWidth(fullImages.at(0), h);
            const int w1 = aspectWidth(fullImages.at(1), h);
            const int gap = qMax(0, qRound(qMin(w0, w1) * pct / 100.0));
            canvasSize = QSize(w0 + gap + w1, h);
            rects[0] = QRectF(0, 0, w0, h);
            rects[1] = QRectF(w0 + gap, 0, w1, h);
            break;
        }
        int rightW = 1;
        for (int i = 1; i < n; ++i) rightW = qMax(rightW, fullImages.at(i).width());
        const int gap = qMax(0, qRound(rightW * pct / 100.0));
        QVector<int> rh(n - 1);
        int rightH = 0;
        for (int i = 1; i < n; ++i) {
            rh[i - 1] = aspectHeight(fullImages.at(i), rightW);
            rightH += rh[i - 1] + (i < n - 1 ? gap : 0);
        }
        const int h = qMax(1, rightH);
        const int heroW = aspectWidth(fullImages.at(0), h);
        canvasSize = QSize(heroW + gap + rightW, h);
        rects[0] = QRectF(0, 0, heroW, h);
        int y = 0;
        for (int i = 1; i < n; ++i) {
            rects[i] = QRectF(heroW + gap, y, rightW, rh[i - 1]);
            y += rh[i - 1] + gap;
        }
        break;
    }
    case 5: {   // HeroTop
        if (n == 1) {
            rects[0] = QRectF(QPointF(0, 0), fullImages.at(0).size());
            canvasSize = fullImages.at(0).size();
            break;
        }
        int bottomH = 1;
        for (int i = 1; i < n; ++i) bottomH = qMax(bottomH, fullImages.at(i).height());
        const int gap = qMax(0, qRound(bottomH * pct / 100.0));
        QVector<int> bw(n - 1);
        int bottomW = 0;
        for (int i = 1; i < n; ++i) {
            bw[i - 1] = aspectWidth(fullImages.at(i), bottomH);
            bottomW += bw[i - 1] + (i < n - 1 ? gap : 0);
        }
        bottomW = qMax(1, bottomW);
        const int heroH = aspectHeight(fullImages.at(0), bottomW);
        canvasSize = QSize(bottomW, heroH + gap + bottomH);
        rects[0] = QRectF(0, 0, bottomW, heroH);
        int x = 0;
        for (int i = 1; i < n; ++i) {
            rects[i] = QRectF(x, heroH + gap, bw[i - 1], bottomH);
            x += bw[i - 1] + gap;
        }
        break;
    }
    case 6: {   // Masonry
        if (n == 1) {
            rects[0] = QRectF(QPointF(0, 0), fullImages.at(0).size());
            canvasSize = fullImages.at(0).size();
            break;
        }
        int colW = 1;
        for (const QImage &img : fullImages) colW = qMax(colW, img.width());
        const int gap = qMax(0, qRound(colW * pct / 100.0));
        int colY[2] = { 0, 0 };
        for (int i = 0; i < n; ++i) {
            const int col = colY[0] <= colY[1] ? 0 : 1;
            const int h = aspectHeight(fullImages.at(i), colW);
            const int x = col == 0 ? 0 : colW + gap;
            rects[i] = QRectF(x, colY[col], colW, h);
            colY[col] += h + gap;
        }
        int height = qMax(colY[0], colY[1]) - gap;
        canvasSize = QSize(2 * colW + gap, qMax(1, height));
        break;
    }
    case 7: {   // Circle：圆形裁剪，按网格 / 居中排列
        int base = 1;
        for (const QImage &img : fullImages)
            base = qMax(base, qMax(img.width(), img.height()));
        const qreal factor = n <= 1 ? 1.0 : (n <= 4 ? 0.68 : 0.56);
        const int cell = qMax(32, qRound(base * factor));
        const int cols = qMax(1, int(qCeil(qSqrt(qreal(n)))));
        const int rows = (n + cols - 1) / cols;
        const int gap = qMax(0, qRound(cell * pct / 100.0));
        canvasSize = QSize(cols * cell + (cols - 1) * gap,
                           rows * cell + (rows - 1) * gap);
        for (int i = 0; i < n; ++i) {
            const int row = i / cols;
            const int col = i % cols;
            const int itemsInRow = qMin(cols, n - row * cols);
            const int rowOffset = ((cols - itemsInRow) * (cell + gap)) / 2;
            const QRectF r(rowOffset + col * (cell + gap), row * (cell + gap), cell, cell);
            rects[i] = r;
            QPainterPath path;
            path.addEllipse(r);
            clips[i] = path;
        }
        break;
    }
    case 8: {   // Frame：拍立得相框网格
        int maxW = 1;
        int maxH = 1;
        for (const QImage &img : fullImages) {
            maxW = qMax(maxW, img.width());
            maxH = qMax(maxH, img.height());
        }
        const int cols = n <= 1 ? 1 : (n <= 4 ? 2 : 3);
        const int rows = (n + cols - 1) / cols;
        const int pad = qMax(6, qRound(qMin(maxW, maxH) * 0.05));
        const int bottomPad = qRound(pad * 2.2);
        const int outerW = maxW + pad * 2;
        const int outerH = maxH + pad + bottomPad;
        const int gap = qMax(pad / 2, qRound(qMin(maxW, maxH) * pct / 100.0));
        canvasSize = QSize(cols * outerW + (cols - 1) * gap,
                           rows * outerH + (rows - 1) * gap);
        for (int i = 0; i < n; ++i) {
            const int row = i / cols;
            const int col = i % cols;
            const int itemsInRow = qMin(cols, n - row * cols);
            const int rowOffset = ((cols - itemsInRow) * (outerW + gap)) / 2;
            const QRectF frameRect(rowOffset + col * (outerW + gap),
                                   row * (outerH + gap), outerW, outerH);
            rects[i] = frameRect.adjusted(pad, pad, -pad, -bottomPad);
            frameBorders[i] = pad;
            frameBottoms[i] = bottomPad;
        }
        break;
    }
    case 9: {   // Diagonal：斜切分栏
        const int W = qMax(1, fullImages.at(0).width());
        const int H = qMax(1, fullImages.at(0).height());
        canvasSize = QSize(W, H);
        if (n == 1) {
            rects[0] = QRectF(0, 0, W, H);
            break;
        }
        const qreal slant = W * 0.22;
        const qreal gap = qMin(W / qreal(n) * 0.35, qMin(W, H) * pct / 100.0);
        const qreal halfGap = gap / 2.0;
        auto cutTop = [&](int k) { return W * qreal(k) / n - slant / 2.0; };
        auto cutBot = [&](int k) { return W * qreal(k) / n + slant / 2.0; };
        for (int i = 0; i < n; ++i) {
            qreal lt = 0.0;
            qreal lb = 0.0;
            qreal rt = W;
            qreal rb = W;
            if (i > 0) {
                lt = qBound<qreal>(0.0, cutTop(i) - halfGap, W);
                lb = qBound<qreal>(0.0, cutBot(i) - halfGap, W);
            }
            if (i < n - 1) {
                rt = qBound<qreal>(0.0, cutTop(i + 1) + halfGap, W);
                rb = qBound<qreal>(0.0, cutBot(i + 1) + halfGap, W);
            }
            QPolygonF poly;
            poly << QPointF(lt, 0) << QPointF(rt, 0)
                 << QPointF(rb, H) << QPointF(lb, H);
            QPainterPath path;
            path.addPolygon(poly);
            path.closeSubpath();
            clips[i] = path;
            rects[i] = poly.boundingRect();
        }
        break;
    }
    case 10: {  // Montage：散落叠放的白边照片
        int maxW = 1;
        int maxH = 1;
        for (const QImage &img : fullImages) {
            maxW = qMax(maxW, img.width());
            maxH = qMax(maxH, img.height());
        }
        const int cols = n <= 1 ? 1 : (n <= 2 ? 2 : (n <= 6 ? 3 : 4));
        const int rows = (n + cols - 1) / cols;
        const int cellW = qMax(48, qRound(maxW * 0.72));
        const int cellH = qMax(48, qRound(maxH * 0.72));
        const int stepX = qMax(1, qRound(cellW * 0.74));
        const int stepY = qMax(1, qRound(cellH * 0.74));
        const int margin = qMax(12, qRound(qMin(cellW, cellH) * 0.12));
        canvasSize = QSize(stepX * (cols - 1) + cellW + margin * 2,
                           stepY * (rows - 1) + cellH + margin * 2);
        const int border = qMax(4, qRound(qMin(cellW, cellH) * 0.035));
        for (int i = 0; i < n; ++i) {
            const int row = i / cols;
            const int col = i % cols;
            const int itemsInRow = qMin(cols, n - row * cols);
            const int rowOffset = ((cols - itemsInRow) * stepX) / 2;
            const qreal jitterX = ((i % 3) - 1) * cellW * 0.04;
            const qreal jitterY = (((i / 2) % 3) - 1) * cellH * 0.04;
            const qreal x = margin + rowOffset + col * stepX + jitterX;
            const qreal y = margin + row * stepY + jitterY;
            rects[i] = QRectF(x, y, cellW, cellH);
            rotations[i] = (i % 2 == 0 ? -1.0 : 1.0) * (3.5 + (i % 4) * 1.6);
            frameBorders[i] = border;
            frameBottoms[i] = border;
        }
        break;
    }
    case 11: {  // Ring：环形排列的圆形照片
        int maxW = 1;
        int maxH = 1;
        for (const QImage &img : fullImages) {
            maxW = qMax(maxW, img.width());
            maxH = qMax(maxH, img.height());
        }
        const int base = qMax(maxW, maxH);
        const int thumb = qMax(48, qRound(base * 0.42));
        const int gap = qMax(2, qRound(thumb * pct / 100.0));
        if (n == 1) {
            const int side = thumb + gap * 2;
            canvasSize = QSize(side, side);
            const QRectF r(gap, gap, thumb, thumb);
            rects[0] = r;
            QPainterPath path;
            path.addEllipse(r);
            clips[0] = path;
            break;
        }
        constexpr qreal kPi = 3.14159265358979323846;
        const qreal sinHalf = qMax<qreal>(0.05, qSin(kPi / n));
        const qreal radius = qMax<qreal>((thumb + gap) / (2.0 * sinHalf), thumb * 0.5);
        const int margin = qMax(8, qRound(thumb * 0.08));
        const int side = qMax(1, qRound((radius + thumb / 2.0) * 2.0)) + margin * 2;
        canvasSize = QSize(side, side);
        const QPointF center(side / 2.0, side / 2.0);
        for (int i = 0; i < n; ++i) {
            const qreal angle = -kPi / 2.0 + 2.0 * kPi * i / n;
            const QPointF c(center.x() + radius * qCos(angle),
                            center.y() + radius * qSin(angle));
            const QRectF r(c.x() - thumb / 2.0, c.y() - thumb / 2.0, thumb, thumb);
            rects[i] = r;
            QPainterPath path;
            path.addEllipse(r);
            clips[i] = path;
        }
        break;
    }
    default:
        break;
    }

    const qreal scaleFactor = qBound<qreal>(0.05, scalePercent / 100.0, 1.0);
    if (fullSize) {
        *fullSize = QSize(qMax(1, qRound(canvasSize.width() * scaleFactor)),
                          qMax(1, qRound(canvasSize.height() * scaleFactor)));
    }
    qreal outScale = scaleFactor;
    if (preview) {
        const int maxW = qMax(1, previewBox.width() - 12);
        const int maxH = qMax(1, previewBox.height() - 12);
        outScale = qMin<qreal>(1.0, qMin(qreal(maxW) / qMax(1, canvasSize.width()),
                                         qreal(maxH) / qMax(1, canvasSize.height())));
    }
    if (rectsOut) *rectsOut = rects;
    if (rotationsOut) *rotationsOut = rotations;
    if (aspectsOut) {
        aspectsOut->resize(n);
        for (int i = 0; i < n; ++i)
            (*aspectsOut)[i] = qreal(qMax(1, fullImages.at(i).width()))
                / qMax(1, fullImages.at(i).height());
    }
    if (outScaleOut) *outScaleOut = outScale;

    const QSize outSize(qMax(1, qRound(canvasSize.width() * outScale)),
                        qMax(1, qRound(canvasSize.height() * outScale)));
    QImage canvas(outSize, QImage::Format_RGB32);
    canvas.fill(Qt::white);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, !preview);
    p.scale(outScale, outScale);
    for (int i = 0; i < n; ++i) {
        const QImage &src = preview ? workImages.at(i) : fullImages.at(i);
        if (src.isNull()) continue;
        const QRectF R = rects.at(i);
        if (R.width() <= 0.0 || R.height() <= 0.0) continue;
        const QPointF center = R.center();
        const qreal rotation = rotations.at(i);
        const QPointF rawOffset = i < offsets.size() ? offsets.at(i) : QPointF();
        const qreal zoom = qMax<qreal>(1.0, i < zooms.size() ? zooms.at(i) : 1.0);

        p.save();
        if (rotation != 0.0) {
            p.translate(center);
            p.rotate(rotation);
            p.translate(-center);
        }
        // 相框白边固定在框上，不随图片缩放 / 拖动
        if (frameBorders.at(i) > 0.0) {
            const qreal b = frameBorders.at(i);
            const qreal bottom = frameBottoms.at(i) > 0.0 ? frameBottoms.at(i) : b;
            const QRectF outer = R.adjusted(-b, -b, b, bottom);
            QPen framePen(QColor(0, 0, 0, 28));
            framePen.setCosmetic(true);
            p.setPen(framePen);
            p.setBrush(Qt::white);
            p.drawRect(outer);
        }
        // 裁剪到相框 / 形状内部
        if (!clips.at(i).isEmpty())
            p.setClipPath(clips.at(i), Qt::IntersectClip);
        else
            p.setClipRect(R, Qt::IntersectClip);

        // 保持比例覆盖相框的基准矩形
        const qreal imgAspect = qreal(qMax(1, src.width())) / qMax(1, src.height());
        const qreal frameAspect = R.width() / qMax<qreal>(0.0001, R.height());
        QRectF cover;
        qreal coverRatioX = 1.0;
        qreal coverRatioY = 1.0;
        if (imgAspect > frameAspect) {
            coverRatioX = imgAspect / frameAspect;
            const qreal w = R.height() * imgAspect;
            cover = QRectF(center.x() - w / 2.0, R.top(), w, R.height());
        } else {
            coverRatioY = frameAspect / imgAspect;
            const qreal h = R.width() / imgAspect;
            cover = QRectF(R.left(), center.y() - h / 2.0, R.width(), h);
        }
        // 限制偏移，保证缩放 / 拖动后仍铺满相框、不露白
        const qreal maxOffX = qMax<qreal>(0.0, (coverRatioX * zoom - 1.0) / 2.0);
        const qreal maxOffY = qMax<qreal>(0.0, (coverRatioY * zoom - 1.0) / 2.0);
        const QPointF offset(qBound(-maxOffX, rawOffset.x(), maxOffX),
                             qBound(-maxOffY, rawOffset.y(), maxOffY));
        p.translate(center + QPointF(offset.x() * R.width(), offset.y() * R.height()));
        p.scale(zoom, zoom);
        p.translate(-center);
        p.drawImage(cover, src);
        p.restore();
    }
    return canvas;
}

QString segmentedStyleSheet()
{
    return QStringLiteral("QFrame#seg{background:")
        + UiMode::pick("#EDF1F7", "#2A303C") + ";border-radius:9px;}"
        + "QFrame#seg QPushButton{background:transparent;border:none;border-radius:6px;"
        + "padding:5px 4px;color:" + UiMode::pick("#3A475C", "#C9D2E2") + ";font-size:13px;}"
        + "QFrame#seg QPushButton:hover{color:" + Accent::softTextHex() + ";}"
        + "QFrame#seg QPushButton:checked{background:" + UiMode::pick("#FFFFFF", "#3C465A")
        + ";color:" + Accent::softTextHex() + ";}";
}

QButtonGroup *makeFlatSegmented(QWidget *parent,
                                const QVector<QPair<QString, int>> &items,
                                int current)
{
    auto *wrap = new QFrame(parent);
    wrap->setObjectName(QStringLiteral("seg"));
    wrap->setStyleSheet(segmentedStyleSheet());
    auto *lay = new QHBoxLayout(wrap);
    lay->setContentsMargins(3, 3, 3, 3);
    lay->setSpacing(2);
    wrap->setFixedHeight(34);
    auto *group = new QButtonGroup(wrap);
    group->setExclusive(true);
    for (int i = 0; i < items.size(); ++i) {
        auto *btn = new QPushButton(items.at(i).first, wrap);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setProperty("segData", items.at(i).second);
        group->addButton(btn, i);
        lay->addWidget(btn, 1);
        if (items.at(i).second == current) btn->setChecked(true);
    }
    return group;
}

// 拼图方式下拉触发按钮：显示当前方式 + 主题色上下箭头
class LayoutPickerButton : public QPushButton
{
public:
    explicit LayoutPickerButton(QWidget *parent = nullptr) : QPushButton(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedHeight(34);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }

    void setLayoutText(const QString &text)
    {
        setText(text);
        setFixedWidth(qMax(150, fontMetrics().horizontalAdvance(text) + 62));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(QColor(UiMode::pick("#D8E1ED", "#3E4B62")), 1));
        p.setBrush(QColor(isDown() ? UiMode::pick("#F3F7FC", "#323E53")
                                   : UiMode::pick("#FFFFFF", "#283244")));
        p.drawRoundedRect(r, 10, 10);

        QFont f = font();
        f.setPixelSize(13);
        p.setFont(f);
        p.setPen(QColor(UiMode::pick("#2A364A", "#DDE7F5")));
        const QRectF textRect = r.adjusted(12, 0, -34, 0);
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(text(), Qt::ElideRight, int(textRect.width())));

        const QRectF box(r.right() - 26, r.center().y() - 10, 20, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(Accent::base());
        p.drawRoundedRect(box, 6, 6);
        p.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF c = box.center();
        p.drawLine(QPointF(c.x() - 4, c.y() - 2), QPointF(c.x(), c.y() - 6));
        p.drawLine(QPointF(c.x(), c.y() - 6), QPointF(c.x() + 4, c.y() - 2));
        p.drawLine(QPointF(c.x() - 4, c.y() + 2), QPointF(c.x(), c.y() + 6));
        p.drawLine(QPointF(c.x(), c.y() + 6), QPointF(c.x() + 4, c.y() + 2));
    }
};

// 拼图方式选择弹层：分组列表，当前项高亮
class LayoutPickerPopup : public QWidget
{
public:
    LayoutPickerPopup(QWidget *parent, int current,
                      const QVector<QPair<QString, QVector<QPair<QString, int>>>> &sections,
                      std::function<void(int)> onPick)
        : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
          onPick_(std::move(onPick))
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(8, 8, 8, 8);
        auto *card = new QFrame(this);
        card->setObjectName(QStringLiteral("layoutPickerCard"));
        card->setStyleSheet(QStringLiteral(
            "QFrame#layoutPickerCard{background:%1;border:1px solid %2;border-radius:14px;}"
            "QPushButton{text-align:left;border:none;border-radius:8px;padding:8px 12px;"
            "font-size:13px;background:transparent;color:%3;}"
            "QPushButton:hover{background:%4;}")
            .arg(UiMode::pick("#FFFFFF", "#222B3A"),
                 UiMode::pick("#DCE4F0", "#3A475D"),
                 UiMode::pick("#2A364A", "#DDE7F5"),
                 Accent::softHex()));
        outer->addWidget(card);
        auto *col = new QVBoxLayout(card);
        col->setContentsMargins(6, 6, 6, 6);
        col->setSpacing(2);
        for (const auto &section : sections) {
            auto *caption = new QLabel(section.first, card);
            QFont cf = font();
            cf.setPixelSize(11);
            cf.setWeight(QFont::DemiBold);
            caption->setFont(cf);
            caption->setStyleSheet(QStringLiteral("color:%1;padding:6px 10px 2px 10px;")
                .arg(UiMode::pick("#7D8797", "#8B95A8")));
            col->addWidget(caption);
            for (const auto &item : section.second) {
                auto *btn = new QPushButton(item.first, card);
                btn->setCursor(Qt::PointingHandCursor);
                btn->setFocusPolicy(Qt::NoFocus);
                btn->setFixedHeight(34);
                if (item.second == current) {
                    btn->setStyleSheet(QStringLiteral(
                        "QPushButton{text-align:left;border:none;border-radius:8px;"
                        "padding:8px 12px;font-size:13px;font-weight:600;"
                        "background:%1;color:#FFFFFF;}"
                        "QPushButton:hover{background:%2;}")
                        .arg(Accent::hex(), Accent::base().darker(110).name()));
                }
                const int value = item.second;
                connect(btn, &QPushButton::clicked, this, [this, value]{
                    if (onPick_) onPick_(value);
                    close();
                });
                col->addWidget(btn);
            }
        }
        setFixedWidth(220);
        adjustSize();
    }

private:
    std::function<void(int)> onPick_;
};
} // namespace

CollageWindow::CollageWindow(Gallery *gallery, QWidget *parent)
    : PanelWindow(tr("拼图"), parent), gallery_(gallery)
{
    setAcceptDrops(true);
    previewTimer_ = new QTimer(this);
    previewTimer_->setSingleShot(true);
    previewTimer_->setInterval(25);
    connect(previewTimer_, &QTimer::timeout, this, &CollageWindow::updatePreviewNow);

    auto *main = new QHBoxLayout;
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(16);

    QFont hf = font();
    hf.setPixelSize(13);

    auto *leftCol = new QVBoxLayout;
    leftCol->setContentsMargins(0, 0, 0, 0);
    leftCol->setSpacing(10);
    auto *pickHint = new QLabel(tr("导入的图片（可拖入文件）"), this);
    pickHint->setObjectName(QStringLiteral("muted"));
    pickHint->setFont(hf);
    pickHint->setFixedHeight(22);
    leftCol->addWidget(pickHint);
    reorderBtn_ = new QPushButton(tr("调整顺序"), this);
    reorderBtn_->setCheckable(true);
    reorderBtn_->setCursor(Qt::PointingHandCursor);
    reorderBtn_->setFocusPolicy(Qt::NoFocus);
    list_ = new QListWidget(this);
    list_->setIconSize(QSize(46, 46));
    list_->setSpacing(4);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(list_, &QListWidget::itemChanged, this, [this](QListWidgetItem *){
        if (!rebuilding_) updatePreview();
    });
    connect(list_->model(), &QAbstractItemModel::rowsMoved, this, [this]{
        if (!rebuilding_) updatePreview();
    });
    connect(list_->model(), &QAbstractItemModel::rowsInserted, this, [this]{
        if (!rebuilding_) updatePreview();
    });
    connect(list_->model(), &QAbstractItemModel::rowsRemoved, this, [this]{
        if (!rebuilding_) updatePreview();
    });
    connect(reorderBtn_, &QPushButton::toggled, this, [this](bool on){
        reorderBtn_->setText(on ? tr("完成") : tr("调整顺序"));
        if (on) {
            list_->setDragDropMode(QAbstractItemView::InternalMove);
            list_->setDragEnabled(true);
            list_->setAcceptDrops(true);
            list_->setDropIndicatorShown(true);
            list_->setDefaultDropAction(Qt::MoveAction);
            list_->setSelectionMode(QAbstractItemView::SingleSelection);
            list_->setCursor(Qt::OpenHandCursor);
        } else {
            list_->setDragDropMode(QAbstractItemView::NoDragDrop);
            list_->setDragEnabled(false);
            list_->setAcceptDrops(false);
            list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
            list_->setCursor(Qt::ArrowCursor);
            updatePreview();
        }
    });
    leftCol->addWidget(list_, 1);
    auto *leftBtns = new QHBoxLayout;
    leftBtns->setContentsMargins(0, 0, 0, 0);
    leftBtns->setSpacing(10);
    importBtn_ = new QPushButton(tr("导入图片"), this);
    removeBtn_ = new QPushButton(tr("移除所选"), this);
    importBtn_->setCursor(Qt::PointingHandCursor);
    removeBtn_->setCursor(Qt::PointingHandCursor);
    importBtn_->setFixedHeight(36);
    removeBtn_->setFixedHeight(36);
    reorderBtn_->setFixedHeight(36);
    // 三个按钮统一用较紧凑的内边距，英文短文案下也能等宽放下
    for (QPushButton *btn : { importBtn_, removeBtn_, reorderBtn_ })
        btn->setStyleSheet(QStringLiteral("QPushButton{padding:7px 4px;}"));
    leftBtns->addWidget(importBtn_);
    leftBtns->addWidget(removeBtn_);
    leftBtns->addWidget(reorderBtn_);
    leftCol->addLayout(leftBtns);
    main->addLayout(leftCol);

    // 左栏宽度按按钮 / 提示文案自适应：三个底部按钮等宽，切换“完成”时宽度不变
    importBtn_->ensurePolished();
    removeBtn_->ensurePolished();
    reorderBtn_->ensurePolished();
    pickHint->ensurePolished();
    const int btnSpacing = leftBtns->spacing();
    const int maxBtnHint = qMax(importBtn_->sizeHint().width(),
        qMax(removeBtn_->sizeHint().width(), reorderBtn_->sizeHint().width()));
    int leftWidth = qMax(260, qMax(pickHint->sizeHint().width(),
                                   3 * maxBtnHint + 2 * btnSpacing));
    const int bottomBtnWidth = qMax(maxBtnHint, (leftWidth - 2 * btnSpacing) / 3);
    leftWidth = qMax(leftWidth, 3 * bottomBtnWidth + 2 * btnSpacing);
    for (QPushButton *btn : { importBtn_, removeBtn_, reorderBtn_ }) {
        btn->setFixedWidth(bottomBtnWidth);
        btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }
    list_->setFixedWidth(leftWidth);

    auto *rightWrap = new QWidget(this);
    rightWrap->setFixedWidth(600);
    auto *rightCol = new QVBoxLayout(rightWrap);
    rightCol->setContentsMargins(0, 0, 0, 0);
    rightCol->setSpacing(10);

    // 拼图方式：点击下拉选择（默认竖拼），不再平铺所有方式
    struct LayoutSection {
        QString title;
        QVector<QPair<QString, int>> items;
    };
    const QVector<LayoutSection> sections = {
        { tr("常规拼图"), QVector<QPair<QString, int>>{
            { tr("竖拼"), 0 }, { tr("横拼"), 1 },
            { tr("九宫格拼"), 2 }, { tr("四宫格拼"), 3 } } },
        { tr("艺术拼图"), QVector<QPair<QString, int>>{
            { tr("左大右小"), 4 }, { tr("上大下小"), 5 }, { tr("双列瀑布"), 6 },
            { tr("圆形拼图"), 7 }, { tr("相框拼图"), 8 }, { tr("斜切拼"), 9 },
            { tr("蒙太奇拼图"), 10 }, { tr("环形拼图"), 11 } } }
    };
    QVector<QPair<QString, QVector<QPair<QString, int>>>> pickerSections;
    for (const LayoutSection &section : sections)
        pickerSections.append({ section.title, section.items });
    auto layoutName = [pickerSections](int value) {
        for (const auto &section : pickerSections)
            for (const auto &item : section.second)
                if (item.second == value) return item.first;
        return QString();
    };

    auto *layoutRow = new QHBoxLayout;
    layoutRow->setContentsMargins(0, 0, 0, 0);
    layoutRow->setSpacing(10);
    auto *layoutLabel = new QLabel(tr("拼图方式"), rightWrap);
    layoutLabel->setFont(hf);
    layoutLabel->setFixedHeight(34);
    layoutLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    layoutRow->addWidget(layoutLabel);
    layoutRow->addStretch(1);
    auto *layoutBtn = new LayoutPickerButton(rightWrap);
    layoutBtn_ = layoutBtn;
    layoutBtn->setLayoutText(layoutName(layoutValue_));
    layoutRow->addWidget(layoutBtn);
    rightCol->addLayout(layoutRow);
    connect(layoutBtn, &QPushButton::clicked, this,
            [this, layoutBtn, pickerSections, layoutName]{
        auto *popup = new LayoutPickerPopup(this, layoutValue_, pickerSections,
            [this, layoutBtn, layoutName](int value){
                layoutValue_ = qBound(0, value, 11);
                layoutBtn->setLayoutText(layoutName(layoutValue_));
                updatePreview();
            });
        popup->adjustSize();
        const QPoint anchor = layoutBtn->mapToGlobal(QPoint(layoutBtn->width(), layoutBtn->height()));
        int x = anchor.x() - popup->width();
        int y = anchor.y() + 6;
        QScreen *screen = QGuiApplication::screenAt(
            layoutBtn->mapToGlobal(layoutBtn->rect().center()));
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect avail = screen->availableGeometry();
            if (y + popup->height() > avail.bottom() - 8)
                y = layoutBtn->mapToGlobal(QPoint(0, 0)).y() - popup->height() - 6;
            x = qBound(avail.left() + 8, x,
                       qMax(avail.left() + 8, avail.right() - popup->width() - 8));
            y = qBound(avail.top() + 8, y,
                       qMax(avail.top() + 8, avail.bottom() - popup->height() - 8));
        }
        popup->move(x, y);
        popup->show();
        popup->raise();
    });

    auto *scaleRow = new QHBoxLayout;
    scaleRow->setContentsMargins(0, 0, 0, 0);
    scaleRow->setSpacing(10);
    auto *scaleLabel = new QLabel(tr("压缩比率"), rightWrap);
    scaleLabel->setFont(hf);
    scaleLabel->setFixedHeight(34);
    scaleRow->addWidget(scaleLabel);
    scaleRow->addStretch(1);
    scaleGroup_ = makeFlatSegmented(rightWrap, {
        {QStringLiteral("100%"), 100}, {QStringLiteral("75%"), 75},
        {QStringLiteral("50%"), 50}, {QStringLiteral("25%"), 25}
    }, 100);
    QWidget *scaleSeg = qobject_cast<QWidget *>(scaleGroup_->parent());
    scaleSeg->setFixedWidth(280);
    scaleRow->addWidget(scaleSeg);
    rightCol->addLayout(scaleRow);

    auto *gapRow = new QHBoxLayout;
    gapRow->setContentsMargins(0, 0, 0, 0);
    gapRow->setSpacing(10);
    auto *gapLabel = new QLabel(tr("图片缝隙"), rightWrap);
    gapLabel->setFont(hf);
    gapLabel->setFixedHeight(34);
    gapRow->addWidget(gapLabel);
    gapRow->addStretch(1);
    auto *gapStep = new QFrame(rightWrap);
    gapStep->setObjectName(QStringLiteral("gapStep"));
    gapStep->setStyleSheet(QStringLiteral(
        "QFrame#gapStep{background:%1;border-radius:9px;}"
        "QFrame#gapStep QPushButton{background:transparent;border:none;border-radius:6px;"
        "color:%2;font-size:16px;font-weight:600;padding:0;}"
        "QFrame#gapStep QPushButton:hover{background:%3;color:%4;}"
        "QFrame#gapStep QLineEdit{background:transparent;border:none;color:%5;font-size:13px;"
        "selection-background-color:%4;selection-color:%6;}")
        .arg(UiMode::pick("#EDF1F7", "#2A303C"),
             UiMode::pick("#3A475C", "#C9D2E2"),
             UiMode::pick("#FFFFFF", "#3C465A"),
             Accent::softTextHex(),
             UiMode::pick("#33405A", "#DDE3EE"),
             UiMode::pick("#FFFFFF", "#2A303C")));
    gapStep->setFixedHeight(34);
    auto *stepLay = new QHBoxLayout(gapStep);
    stepLay->setContentsMargins(3, 3, 3, 3);
    stepLay->setSpacing(2);
    auto *minusBtn = new QPushButton(QStringLiteral("−"), gapStep);
    auto *plusBtn = new QPushButton(QStringLiteral("+"), gapStep);
    minusBtn->setFixedSize(32, 28);
    plusBtn->setFixedSize(32, 28);
    minusBtn->setCursor(Qt::PointingHandCursor);
    plusBtn->setCursor(Qt::PointingHandCursor);
    minusBtn->setFocusPolicy(Qt::NoFocus);
    plusBtn->setFocusPolicy(Qt::NoFocus);
    gapValue_ = new QLineEdit(QStringLiteral("8%"), gapStep);
    gapValue_->setFont(hf);
    gapValue_->setFixedSize(52, 28);
    gapValue_->setAlignment(Qt::AlignCenter);
    gapValue_->setFrame(false);
    gapValue_->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("^[0-9]{0,2}%?$")), gapValue_));
    stepLay->addWidget(minusBtn);
    stepLay->addWidget(gapValue_);
    stepLay->addWidget(plusBtn);
    gapRow->addWidget(gapStep);
    rightCol->addLayout(gapRow);

    preview_ = new QLabel(rightWrap);
    preview_->setFixedWidth(600);
    preview_->setMinimumHeight(260);
    preview_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setMouseTracking(true);
    preview_->setCursor(Qt::ArrowCursor);
    preview_->setStyleSheet(QStringLiteral(
        "QLabel{background:%1;border:1px solid %2;border-radius:12px;color:%3;}")
        .arg(UiMode::pick("#EEF2F8", "#20242C"),
             UiMode::pick("#D8DEE8", "#3B4658"),
             UiMode::pick("#8A94A6", "#7C8799")));
    rightCol->addWidget(preview_, 1);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->setContentsMargins(0, 0, 0, 0);
    bottomRow->setSpacing(10);
    status_ = new QLabel(rightWrap);
    status_->setObjectName(QStringLiteral("muted"));
    status_->setFont(hf);
    status_->setFixedHeight(36);
    bottomRow->addWidget(status_, 1);
    copyBtn_ = new QPushButton(tr("复制到剪贴板"), rightWrap);
    saveBtn_ = new QPushButton(tr("保存为 PNG"), rightWrap);
    copyBtn_->setCursor(Qt::PointingHandCursor);
    saveBtn_->setCursor(Qt::PointingHandCursor);
    copyBtn_->setFixedHeight(36);
    saveBtn_->setFixedHeight(36);
    copyBtn_->ensurePolished();
    saveBtn_->ensurePolished();
    // 按文字宽度自适应，避免英文等较长文案被裁剪
    const QFontMetrics buttonFm(hf);
    copyBtn_->setFixedWidth(qMax(118, qMax(copyBtn_->sizeHint().width(),
                                           buttonFm.horizontalAdvance(tr("复制到剪贴板")) + 36)));
    saveBtn_->setFixedWidth(qMax(118, qMax(saveBtn_->sizeHint().width(),
                                           buttonFm.horizontalAdvance(tr("保存为 PNG")) + 36)));
    bottomRow->addWidget(copyBtn_);
    bottomRow->addWidget(saveBtn_);
    rightCol->addLayout(bottomRow);

    main->addWidget(rightWrap);
    contentLayout()->addLayout(main, 1);
    setFixedSize(leftWidth + 16 + 600 + 2 * (kMargin + 18), 720);

    connect(scaleGroup_, &QButtonGroup::idClicked, this, [this](int id){
        if (QAbstractButton *b = scaleGroup_->button(id))
            scalePercent_ = b->property("segData").toInt();
        updatePreview();
    });
    connect(minusBtn, &QPushButton::clicked, this, [this]{
        gapPercent_ = qMax(0, gapPercent_ - 1);
        gapValue_->setText(QStringLiteral("%1%").arg(gapPercent_));
        updatePreview();
    });
    connect(plusBtn, &QPushButton::clicked, this, [this]{
        gapPercent_ = qMin(50, gapPercent_ + 1);
        gapValue_->setText(QStringLiteral("%1%").arg(gapPercent_));
        updatePreview();
    });
    connect(gapValue_, &QLineEdit::editingFinished, this, [this]{
        QString text = gapValue_->text().trimmed();
        if (text.endsWith(QLatin1Char('%'))) text.chop(1);
        bool ok = false;
        int value = text.trimmed().toInt(&ok);
        if (!ok) value = gapPercent_;
        gapPercent_ = qBound(0, value, 50);
        gapValue_->setText(QStringLiteral("%1%").arg(gapPercent_));
        updatePreview();
    });
    connect(gapValue_, &QLineEdit::returnPressed, this, [this]{
        // 回车提交后主动取消焦点，避免输入框一直保持编辑状态
        gapValue_->clearFocus();
    });
    // 面板内很多控件是 NoFocus（按钮 / 标签 / 空白处），点击它们不会自动移走焦点，
    // 这里全局监听鼠标按下，点到缝隙输入框以外时主动让其失焦。
    qApp->installEventFilter(this);
    connect(importBtn_, &QPushButton::clicked, this, &CollageWindow::importImages);
    connect(removeBtn_, &QPushButton::clicked, this, &CollageWindow::removeSelected);
    connect(copyBtn_, &QPushButton::clicked, this, [this]{
        if (!copyBtn_->isEnabled()) return;
        copyBtn_->setEnabled(false);
        copyBtn_->setText(tr("复制中…"));
        status_->setText(tr("正在复制…"));
        // 先让按钮文字刷新到界面，再把渲染 / PNG 编码 / 落盘放到后台线程
        QTimer::singleShot(30, this, [this]{
            QVector<QImage> fullImages;
            QVector<QImage> workImages;
            QVector<QPointF> offsets;
            QVector<qreal> zooms;
            for (int i = 0; i < list_->count(); ++i) {
                QListWidgetItem *it = list_->item(i);
                if (it->checkState() != Qt::Checked) continue;
                const QString path = it->data(Qt::UserRole).toString();
                QImage full = fullCache_.value(path);
                if (full.isNull()) {
                    full = QImage(path);
                    if (full.isNull()) continue;
                    fullCache_.insert(path, full);
                }
                QImage work = previewCache_.value(path);
                if (work.isNull()) {
                    work = full;
                    if (qMax(full.width(), full.height()) > 1000)
                        work = full.scaled(1000, 1000, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    previewCache_.insert(path, work);
                }
                const ImageAdjust adj = adjustCache_.value(path);
                fullImages.append(full);
                workImages.append(work);
                offsets.append(adj.offset);
                zooms.append(adj.zoom);
            }
            if (fullImages.isEmpty()) {
                copyBtn_->setText(tr("复制到剪贴板"));
                copyBtn_->setEnabled(true);
                updatePreviewNow();
                return;
            }
            const int layoutValue = int(currentLayout());
            const int pct = gapPercent_;
            const int scalePct = scalePercent_;
            const QString inbox = (gallery_ && gallery_->store())
                ? gallery_->store()->inbox : QString();
            QPointer<CollageWindow> win(this);

            QThread *th = QThread::create([win, fullImages, workImages, offsets, zooms,
                                           layoutValue, pct, scalePct, inbox]{
                struct Result {
                    QImage image;
                    QImage thumb;
                    QByteArray png;
                    QByteArray fingerprint;
                    QString path;
                    bool ok = false;
                };
                auto res = std::make_shared<Result>();
                res->image = renderCollagePure(fullImages, workImages, offsets, zooms,
                                               layoutValue, pct, scalePct,
                                               false, QSize(), nullptr);
                if (!res->image.isNull()) {
                    QBuffer buf(&res->png);
                    buf.open(QIODevice::WriteOnly);
                    res->image.save(&buf, "PNG");
                    const QString dir = inbox.isEmpty() ? QDir::tempPath() : inbox;
                    QDir().mkpath(dir);
                    res->path = dir + QStringLiteral("/截图_") +
                        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")) +
                        QStringLiteral("_") +
                        QUuid::createUuid().toString(QUuid::WithoutBraces).left(8) +
                        QStringLiteral(".png");
                    QFile f(res->path);
                    if (f.open(QIODevice::WriteOnly)) {
                        f.write(res->png);
                        f.close();
                        res->ok = !res->png.isEmpty();
                    }
                    if (res->ok) {
                        res->fingerprint = ImageContent::fingerprintOf(res->image);
                        const int maxSide = 240;
                        QImage scaled = (res->image.width() >= res->image.height())
                            ? res->image.scaledToWidth(qMin(maxSide, res->image.width()),
                                                       Qt::SmoothTransformation)
                            : res->image.scaledToHeight(qMin(maxSide, res->image.height()),
                                                        Qt::SmoothTransformation);
                        res->thumb = scaled.convertToFormat(QImage::Format_ARGB32);
                    }
                }
                QMetaObject::invokeMethod(qApp, [win, res]{
                    if (!win) return;
                    CollageWindow *w = win.data();
                    w->copyBtn_->setText(tr("复制到剪贴板"));
                    w->copyBtn_->setEnabled(true);
                    if (!res->ok) {
                        w->status_->setText(tr("复制失败"));
                        return;
                    }
                    ImageContent content;
                    content.pixelWidth = res->image.width();
                    content.pixelHeight = res->image.height();
                    content.thumbnail = QPixmap::fromImage(res->thumb);
                    content.fingerprint = res->fingerprint;
                    emit w->collageCaptureReady(res->image, res->png, res->path, content);
                    w->status_->setText(tr("已复制到剪贴板"));
                    QTimer::singleShot(1500, w, [w]{ w->updatePreviewNow(); });
                }, Qt::QueuedConnection);
            });
            connect(th, &QThread::finished, th, &QObject::deleteLater);
            th->start();
        });
    });
    connect(saveBtn_, &QPushButton::clicked, this, [this]{
        const QString defaultPath = QDir(QDir::homePath()).filePath(
            tr("拼图_%1.png").arg(QDateTime::currentDateTime().toString(
                QStringLiteral("yyyyMMdd_hhmmss"))));
        QString path = AppDialog::getSaveFileName(this, tr("保存拼图"),
            defaultPath, tr("PNG 图像 (*.png)"));
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".png");
        const QImage img = finalCollage();
        if (img.isNull()) return;
        if (!img.save(path, "PNG"))
            QMessageBox::warning(this, tr("保存失败"), tr("无法写入所选文件。"));
        else
            status_->setText(tr("已保存：%1").arg(QFileInfo(path).fileName()));
    });

    updatePreview();
}

CollageWindow::~CollageWindow()
{
    if (qApp) qApp->removeEventFilter(this);
}

namespace {
QPointF rotateVectorDegrees(const QPointF &v, qreal degrees)
{
    const qreal rad = qDegreesToRadians(degrees);
    const qreal c = qCos(rad);
    const qreal s = qSin(rad);
    return QPointF(v.x() * c - v.y() * s, v.x() * s + v.y() * c);
}
} // namespace

QPointF CollageWindow::widgetToCanvas(const QPointF &widgetPos) const
{
    if (!preview_ || previewOutScale_ <= 0.0 || previewImageSize_.isEmpty())
        return QPointF();
    const QRect cr = preview_->contentsRect();
    const QPointF topLeft(cr.left() + (cr.width() - previewImageSize_.width()) / 2.0,
                          cr.top() + (cr.height() - previewImageSize_.height()) / 2.0);
    return (widgetPos - topLeft) / previewOutScale_;
}

int CollageWindow::previewFrameAt(const QPointF &widgetPos) const
{
    if (previewImageSize_.isEmpty()) return -1;
    const QPointF canvas = widgetToCanvas(widgetPos);
    for (int i = previewRects_.size() - 1; i >= 0; --i) {
        if (previewRects_.at(i).contains(canvas)) return i;
    }
    return -1;
}

void CollageWindow::clampAdjustment(ImageAdjust &adj, int index) const
{
    if (index < 0 || index >= previewRects_.size()) return;
    const QRectF R = previewRects_.at(index);
    if (R.width() <= 0.0 || R.height() <= 0.0) return;
    const qreal frameAspect = R.width() / R.height();
    const qreal imgAspect = index < previewAspects_.size()
        ? previewAspects_.at(index) : frameAspect;
    adj.zoom = qMax<qreal>(1.0, adj.zoom);
    qreal coverRatioX = 1.0;
    qreal coverRatioY = 1.0;
    if (imgAspect > frameAspect) coverRatioX = imgAspect / frameAspect;
    else coverRatioY = frameAspect / imgAspect;
    const qreal maxX = qMax<qreal>(0.0, (coverRatioX * adj.zoom - 1.0) / 2.0);
    const qreal maxY = qMax<qreal>(0.0, (coverRatioY * adj.zoom - 1.0) / 2.0);
    adj.offset.setX(qBound(-maxX, adj.offset.x(), maxX));
    adj.offset.setY(qBound(-maxY, adj.offset.y(), maxY));
}

void CollageWindow::applyPreviewZoom(int index, qreal newZoom, const QPointF &canvasPos)
{
    if (index < 0 || index >= previewPaths_.size() || index >= previewRects_.size())
        return;
    const QString path = previewPaths_.at(index);
    ImageAdjust adj = adjustCache_.value(path);
    const QRectF R = previewRects_.at(index);
    const qreal oldZoom = qMax<qreal>(1.0, adj.zoom);
    newZoom = qBound<qreal>(1.0, newZoom, 5.0);
    if (qAbs(newZoom - oldZoom) < 1e-6) return;
    const QPointF center = R.center();
    const qreal rotation = index < previewRotations_.size() ? previewRotations_.at(index) : 0.0;
    QPointF local = canvasPos - center;
    if (rotation != 0.0) local = rotateVectorDegrees(local, -rotation);
    QPointF offsetPx(adj.offset.x() * R.width(), adj.offset.y() * R.height());
    const qreal ratio = newZoom / oldZoom;
    // 以光标位置为锚点缩放，保持光标下的画面不漂移
    offsetPx = offsetPx * ratio + local * (1.0 - ratio);
    adj.zoom = newZoom;
    adj.offset = QPointF(offsetPx.x() / qMax<qreal>(1.0, R.width()),
                         offsetPx.y() / qMax<qreal>(1.0, R.height()));
    clampAdjustment(adj, index);
    adjustCache_.insert(path, adj);
    updatePreview();
}

bool CollageWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress && gapValue_ && gapValue_->hasFocus()) {
        QWidget *clicked = qobject_cast<QWidget *>(watched);
        if (clicked && clicked != gapValue_ && !gapValue_->isAncestorOf(clicked))
            gapValue_->clearFocus();
    }
    if (watched == preview_) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                const int idx = previewFrameAt(me->position());
                if (idx >= 0) {
                    draggingPreviewIndex_ = idx;
                    dragLastWidgetPos_ = me->position();
                    preview_->setCursor(Qt::ClosedHandCursor);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (draggingPreviewIndex_ >= 0) {
                const int idx = draggingPreviewIndex_;
                if (idx < previewPaths_.size() && idx < previewRects_.size()
                    && previewOutScale_ > 0.0) {
                    const QString path = previewPaths_.at(idx);
                    ImageAdjust adj = adjustCache_.value(path);
                    const QRectF R = previewRects_.at(idx);
                    QPointF delta = (me->position() - dragLastWidgetPos_) / previewOutScale_;
                    const qreal rotation = idx < previewRotations_.size()
                        ? previewRotations_.at(idx) : 0.0;
                    if (rotation != 0.0) delta = rotateVectorDegrees(delta, -rotation);
                    adj.offset += QPointF(delta.x() / qMax<qreal>(1.0, R.width()),
                                          delta.y() / qMax<qreal>(1.0, R.height()));
                    clampAdjustment(adj, idx);
                    adjustCache_.insert(path, adj);
                    dragLastWidgetPos_ = me->position();
                    updatePreview();
                }
                return true;
            }
            const int idx = previewFrameAt(me->position());
            preview_->setCursor(idx >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
            return false;
        } else if (event->type() == QEvent::MouseButtonRelease) {
            if (draggingPreviewIndex_ >= 0) {
                draggingPreviewIndex_ = -1;
                const int idx = previewFrameAt(static_cast<QMouseEvent *>(event)->position());
                preview_->setCursor(idx >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
                return true;
            }
        } else if (event->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(event);
            const int idx = previewFrameAt(we->position());
            if (idx >= 0 && previewOutScale_ > 0.0) {
                const QString path = previewPaths_.at(idx);
                const ImageAdjust adj = adjustCache_.value(path);
                const qreal step = qPow(1.15, we->angleDelta().y() / 120.0);
                if (qAbs(step - 1.0) > 1e-6)
                    applyPreviewZoom(idx, adj.zoom * step, widgetToCanvas(we->position()));
                return true;
            }
        } else if (event->type() == QEvent::Leave) {
            if (draggingPreviewIndex_ < 0) preview_->setCursor(Qt::ArrowCursor);
        }
    }
    return PanelWindow::eventFilter(watched, event);
}

CollageWindow::Layout CollageWindow::currentLayout() const
{
    return static_cast<Layout>(qBound(0, layoutValue_, 11));
}

void CollageWindow::refresh()
{
    updatePreview();
}

void CollageWindow::addImages(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    QSet<QString> existing;
    for (int i = 0; i < list_->count(); ++i)
        existing.insert(QFileInfo(list_->item(i)->data(Qt::UserRole).toString())
                            .absoluteFilePath().toLower());
    rebuilding_ = true;
    bool added = false;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (!info.isFile()) continue;
        const QString absolute = info.absoluteFilePath();
        if (existing.contains(absolute.toLower())) continue;
        QImage img(absolute);
        if (img.isNull()) continue;
        fullCache_.insert(absolute, img);
        QImage work = img;
        if (qMax(img.width(), img.height()) > 1000)
            work = img.scaled(1000, 1000, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        previewCache_.insert(absolute, work);
        auto *row = new QListWidgetItem(list_);
        QPixmap thumb = QPixmap::fromImage(img.scaled(
            QSize(92, 92), Qt::KeepAspectRatio, Qt::FastTransformation));
        row->setIcon(QIcon(thumb));
        row->setText(info.fileName());
        row->setData(Qt::UserRole, absolute);
        row->setToolTip(absolute);
        row->setFlags(row->flags() | Qt::ItemIsUserCheckable
                      | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
        row->setCheckState(Qt::Checked);
        row->setSizeHint(QSize(200, 54));
        existing.insert(absolute.toLower());
        added = true;
    }
    rebuilding_ = false;
    if (added) updatePreview();
}

void CollageWindow::importImages()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("导入图片"),
        QDir::homePath(),
        tr("图片 (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.tif *.tiff)"));
    addImages(files);
}

void CollageWindow::removeSelected()
{
    const QList<QListWidgetItem *> selected = list_->selectedItems();
    if (selected.isEmpty()) return;
    for (QListWidgetItem *it : selected) {
        const QString path = it->data(Qt::UserRole).toString();
        fullCache_.remove(path);
        previewCache_.remove(path);
        adjustCache_.remove(path);
        delete it;
    }
    draggingPreviewIndex_ = -1;
    updatePreview();
}

void CollageWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!event->mimeData() || !event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }
    for (const QUrl &url : event->mimeData()->urls()) {
        if (!url.isLocalFile()) continue;
        QImageReader reader(url.toLocalFile());
        if (reader.canRead()) {
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

void CollageWindow::dropEvent(QDropEvent *event)
{
    if (!event->mimeData() || !event->mimeData()->hasUrls()) return;
    QStringList paths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile()) paths.append(url.toLocalFile());
    }
    addImages(paths);
    event->acceptProposedAction();
}

void CollageWindow::updatePreview()
{
    finalDirty_ = true;
    if (!previewTimer_) { updatePreviewNow(); return; }
    // 拖动滑块时按节流方式持续刷新，避免每次事件都重绘或一直等到松手
    if (!previewTimer_->isActive()) previewTimer_->start();
}

void CollageWindow::updatePreviewNow()
{
    QSize fullSize;
    const QImage img = renderCollage(true, &fullSize);
    if (img.isNull()) {
        previewPaths_.clear();
        previewRects_.clear();
        previewRotations_.clear();
        previewAspects_.clear();
        previewImageSize_ = QSize();
        previewOutScale_ = 1.0;
        draggingPreviewIndex_ = -1;
        preview_->setPixmap(QPixmap());
        preview_->setText(tr("请选择至少一张图片"));
        status_->setText(tr("共 0 张"));
        copyBtn_->setEnabled(false);
        saveBtn_->setEnabled(false);
        return;
    }
    previewImageSize_ = img.size();
    preview_->setText(QString());
    preview_->setPixmap(QPixmap::fromImage(img));
    int count = 0;
    for (int i = 0; i < list_->count(); ++i)
        if (list_->item(i)->checkState() == Qt::Checked) ++count;
    int maxCount = 0;
    switch (currentLayout()) {
    case Layout::Grid: maxCount = 9; break;
    case Layout::Grid2x2:
    case Layout::HeroLeft:
    case Layout::HeroTop: maxCount = 4; break;
    case Layout::Masonry: maxCount = 12; break;
    case Layout::Circle: maxCount = 9; break;
    case Layout::Frame: maxCount = 6; break;
    case Layout::Diagonal: maxCount = 4; break;
    case Layout::Montage: maxCount = 8; break;
    case Layout::Ring: maxCount = 12; break;
    default: break;
    }
    if (maxCount > 0 && count > maxCount) count = maxCount;
    status_->setText(tr("共 %1 张 · %2 × %3").arg(count).arg(fullSize.width()).arg(fullSize.height()));
    copyBtn_->setEnabled(true);
    saveBtn_->setEnabled(true);
}

QImage CollageWindow::finalCollage()
{
    if (finalDirty_ || finalCache_.isNull()) {
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        finalCache_ = renderCollage(false);
        finalDirty_ = false;
        QGuiApplication::restoreOverrideCursor();
    }
    return finalCache_;
}

QImage CollageWindow::renderCollage(bool preview, QSize *fullSize)
{
    QVector<QImage> fullImages;
    QVector<QImage> workImages;
    QVector<QPointF> offsets;
    QVector<qreal> zooms;
    QVector<QString> paths;
    for (int i = 0; i < list_->count(); ++i) {
        QListWidgetItem *it = list_->item(i);
        if (it->checkState() != Qt::Checked) continue;
        const QString path = it->data(Qt::UserRole).toString();
        QImage full = fullCache_.value(path);
        if (full.isNull()) {
            full = QImage(path);
            if (full.isNull()) continue;
            fullCache_.insert(path, full);
        }
        QImage work = previewCache_.value(path);
        if (work.isNull()) {
            work = full;
            if (qMax(full.width(), full.height()) > 1000)
                work = full.scaled(1000, 1000, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            previewCache_.insert(path, work);
        }
        const ImageAdjust adj = adjustCache_.value(path);
        fullImages.append(full);
        workImages.append(work);
        offsets.append(adj.offset);
        zooms.append(adj.zoom);
        paths.append(path);
    }
    if (fullImages.isEmpty()) return QImage();
    QVector<QRectF> rects;
    QVector<qreal> rotations;
    QVector<qreal> aspects;
    qreal outScale = 1.0;
    const QImage img = renderCollagePure(fullImages, workImages, offsets, zooms,
                                         int(currentLayout()), gapPercent_, scalePercent_,
                                         preview, preview_ ? preview_->size() : QSize(600, 380),
                                         fullSize,
                                         preview ? &rects : nullptr,
                                         preview ? &rotations : nullptr,
                                         preview ? &aspects : nullptr,
                                         preview ? &outScale : nullptr);
    if (preview) {
        const int shown = qMin(rects.size(), paths.size());
        previewPaths_ = paths.mid(0, shown);
        previewRects_ = rects;
        previewRotations_ = rotations;
        previewAspects_ = aspects;
        previewOutScale_ = outScale;
    }
    return img;
}
