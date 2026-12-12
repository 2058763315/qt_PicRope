#include "screenshot.h"

#include "themes.h"
#include "win32.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QCloseEvent>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QLineF>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QStandardPaths>
#include <QStringList>
#include <QtMath>

namespace {

constexpr int kHandleSize = 12;
constexpr int kMinimumSelection = 4;

qreal annotationWidth(int index)
{
    static const qreal widths[] = { 2.2, 4.0, 6.5 };
    return widths[qBound(0, index, 2)];
}

int annotationFontSize(int index)
{
    static const int sizes[] = { 17, 24, 32 };
    return sizes[qBound(0, index, 2)];
}

const QVector<QColor> &annotationColors()
{
    static const QVector<QColor> colors = {
        QColor("#EF4444"), QColor("#F97316"), QColor("#EAB308"),
        QColor("#22C55E"), QColor("#3B82F6"), QColor("#A855F7"),
        QColor("#FFFFFF"), QColor("#1F2937")
    };
    return colors;
}

QString defaultCapturePath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dir.isEmpty()) dir = QDir::homePath();
    return QDir(dir).filePath(QObject::tr("截图_%1.png").arg(
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_hhmmss"))));
}

// 悬浮条统一使用浅色底，深色系统主题下也保持接近微信截图的观感。
class ShotBar : public QWidget
{
public:
    explicit ShotBar(QWidget *parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF body = QRectF(rect()).adjusted(3, 3, -3, -5);
        for (int i = 4; i >= 1; --i) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(15, 23, 42, 5 + (4 - i) * 2));
            p.drawRoundedRect(body.adjusted(-i * 0.4, -i * 0.2 + 1,
                                            i * 0.4, i * 0.5 + 1),
                              10 + i * 0.4, 10 + i * 0.4);
        }
        p.setPen(QPen(QColor("#D8DEE8"), 1));
        p.setBrush(QColor(252, 253, 255, 250));
        p.drawRoundedRect(body, 9, 9);
    }
};

enum class ShotIcon {
    Select, Rectangle, Ellipse, Arrow, Pen, Mosaic, Text,
    Undo, Redo, Save, Pin, Cancel, Done
};

enum class ShotButtonRole { Normal, Danger, Done };

void drawShotIcon(QPainter &p, ShotIcon icon, const QRectF &rect, const QColor &color)
{
    const QPointF c = rect.center();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    switch (icon) {
    case ShotIcon::Select: {
        QPolygonF cursor;
        cursor << QPointF(c.x() - 7, c.y() - 9)
               << QPointF(c.x() + 6, c.y() + 1)
               << QPointF(c.x() + 0.5, c.y() + 2)
               << QPointF(c.x() + 4, c.y() + 8)
               << QPointF(c.x() + 0.5, c.y() + 9.5)
               << QPointF(c.x() - 3, c.y() + 3.5)
               << QPointF(c.x() - 7, c.y() + 7)
               << QPointF(c.x() - 7, c.y() - 9);
        // 纯填充、不描边：默认 1.75px 笔触会在填充外再勾一圈，让光标显得发粗
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPolygon(cursor);
        break;
    }
    case ShotIcon::Rectangle:
        p.drawRect(QRectF(c.x() - 7.5, c.y() - 6, 15, 12));
        break;
    case ShotIcon::Ellipse:
        p.drawEllipse(QRectF(c.x() - 8, c.y() - 6, 16, 12));
        break;
    case ShotIcon::Arrow:
        p.drawLine(QPointF(c.x() - 7, c.y() + 7), QPointF(c.x() + 7, c.y() - 7));
        p.drawLine(QPointF(c.x() + 7, c.y() - 7), QPointF(c.x() + 0.5, c.y() - 6));
        p.drawLine(QPointF(c.x() + 7, c.y() - 7), QPointF(c.x() + 6, c.y() - 0.5));
        break;
    case ShotIcon::Pen: {
        QPainterPath path;
        path.moveTo(c.x() - 8, c.y() + 4);
        path.cubicTo(c.x() - 5, c.y() - 7, c.x() - 1, c.y() + 7,
                     c.x() + 2, c.y() - 3);
        path.cubicTo(c.x() + 4, c.y() - 9, c.x() + 6, c.y() + 2,
                     c.x() + 8, c.y() - 5);
        p.setPen(QPen(color, 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        break;
    }
    case ShotIcon::Mosaic:
        for (int y = 0; y < 3; ++y) {
            for (int x = 0; x < 3; ++x) {
                QColor cell = color;
                cell.setAlpha((x + y) % 2 ? 110 : 220);
                p.setPen(Qt::NoPen);
                p.setBrush(cell);
                p.fillRect(QRectF(c.x() - 8 + x * 5.4, c.y() - 8 + y * 5.4,
                                  5.4, 5.4), cell);
            }
        }
        p.setPen(QPen(color, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(c.x() - 8, c.y() - 8, 16.2, 16.2));
        break;
    case ShotIcon::Text: {
        QFont f = p.font();
        f.setPixelSize(18);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(c.x() - 9, c.y() - 10, 18, 20), Qt::AlignCenter,
                   QStringLiteral("T"));
        break;
    }
    case ShotIcon::Undo:
    case ShotIcon::Redo: {
        if (icon == ShotIcon::Redo) {
            p.translate(c);
            p.scale(-1, 1);
            p.translate(-c);
        }
        // 箭头 + 曲线合并进同一个 path 一次绘制。右侧为真正的半圆（半径 R），
        // 上边长度 : 下边长度 = 2 : 3；上边起点向左伸入箭头背部 1.5，
        // 填补 RoundCap 圆头间的空隙以消缝。redo 由外层镜像得到。
        QPainterPath path;
        const qreal topY = c.y() - 4;
        const qreal botY = c.y() + 8;
        const qreal backX = c.x() - 6;              // 箭头背部中心 = 上边起点
        const qreal topLen = 10.0;                  // 上边长度
        const qreal bottomLen = topLen * 3.0 / 2.0; // 下边长度（上:下 = 2:3）
        const qreal R = (botY - topY) / 2;          // 半圆半径
        const qreal midY = (topY + botY) / 2;
        const qreal midX = backX + topLen;          // 半圆圆心 x = 上/下边右端
        const qreal k = 0.5522847498 * R;           // 三次贝塞尔近似半圆弧常数
        const qreal bottomLeft = midX - bottomLen;  // 下边左端
        const qreal wing = 5.5;                     // 箭头翼长
        const qreal u = wing / qSqrt(2.0);          // 45° 的水平/竖直投影
        const QPointF tip(backX - u, topY);
        // 箭头两翼（夹角 90°：东北 45° / 东南 45°）
        path.moveTo(tip);
        path.lineTo(backX, topY - u);
        path.moveTo(tip);
        path.lineTo(backX, topY + u);
        // 上边（左端伸入箭头背部 1.5 消缝） → 右半圆 → 下边
        path.moveTo(backX - 1.5, topY);
        path.lineTo(midX, topY);
        path.cubicTo(midX + k, topY, midX + R, midY - k, midX + R, midY);
        path.cubicTo(midX + R, midY + k, midX + k, botY, midX, botY);
        path.lineTo(bottomLeft, botY);
        p.drawPath(path);
        break;
    }
    case ShotIcon::Save:
        p.drawLine(QPointF(c.x(), c.y() - 9), QPointF(c.x(), c.y() + 3));
        p.drawLine(QPointF(c.x() - 4, c.y() - 1), QPointF(c.x(), c.y() + 3));
        p.drawLine(QPointF(c.x() + 4, c.y() - 1), QPointF(c.x(), c.y() + 3));
        p.drawRoundedRect(QRectF(c.x() - 8, c.y() + 4, 16, 6), 1.5, 1.5);
        break;
    case ShotIcon::Pin: {
        p.save();
        p.translate(c);
        p.rotate(-35);
        QPolygonF head;
        head << QPointF(-6, -7) << QPointF(6, -7) << QPointF(4, -1)
             << QPointF(1.5, 1) << QPointF(-1.5, 1) << QPointF(-4, -1);
        p.drawPolygon(head);
        p.drawLine(QPointF(0, 1), QPointF(0, 9));
        p.drawLine(QPointF(-3, 9), QPointF(3, 9));
        p.restore();
        break;
    }
    case ShotIcon::Cancel:
        p.drawLine(QPointF(c.x() - 6, c.y() - 6), QPointF(c.x() + 6, c.y() + 6));
        p.drawLine(QPointF(c.x() + 6, c.y() - 6), QPointF(c.x() - 6, c.y() + 6));
        break;
    case ShotIcon::Done: {
        QPainterPath check;
        check.moveTo(c.x() - 7, c.y());
        check.lineTo(c.x() - 2, c.y() + 5);
        check.lineTo(c.x() + 8, c.y() - 6);
        p.setPen(QPen(color, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(check);
        break;
    }
    }
    p.restore();
}

class ShotIconButton : public QAbstractButton
{
public:
    ShotIconButton(ShotIcon icon, ShotButtonRole role, QWidget *parent = nullptr)
        : QAbstractButton(parent), icon_(icon), role_(role)
    {
        setFixedSize(34, 34);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF background = QRectF(rect()).adjusted(1, 1, -1, -1);
        QColor foreground("#475569");

        if (role_ == ShotButtonRole::Done) {
            QColor bg("#20B26B");
            if (underMouse()) bg = QColor("#25C477");
            if (isDown()) bg = QColor("#168E54");
            p.setPen(Qt::NoPen);
            p.setBrush(bg);
            p.drawRoundedRect(background, 7, 7);
            foreground = Qt::white;
        } else {
            if (isChecked()) {
                p.setPen(Qt::NoPen);
                p.setBrush(Accent::soft());
                p.drawRoundedRect(background, 7, 7);
                foreground = Accent::strong();
            } else if (isDown() || underMouse()) {
                p.setPen(Qt::NoPen);
                p.setBrush(isDown() ? QColor("#DFE6EF") : QColor("#EDF1F6"));
                p.drawRoundedRect(background, 7, 7);
            }
            if (role_ == ShotButtonRole::Danger && underMouse())
                foreground = QColor("#DC444C");
        }
        if (!isEnabled()) foreground = QColor("#B7BEC9");
        drawShotIcon(p, icon_, background, foreground);
    }

private:
    ShotIcon icon_;
    ShotButtonRole role_;
};

class ShotColorButton : public QAbstractButton
{
public:
    explicit ShotColorButton(const QColor &color, QWidget *parent = nullptr)
        : QAbstractButton(parent), color_(color)
    {
        setCheckable(true);
        setFixedSize(28, 28);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        // 取中心正方形区域绘制，保证色块始终是正圆（避免按钮非正方形时变椭圆）
        const QRectF bounds = QRectF(rect());
        const qreal side = qMin(bounds.width(), bounds.height());
        const QRectF outer = QRectF(bounds.center().x() - side / 2,
                                    bounds.center().y() - side / 2,
                                    side, side).adjusted(3, 3, -3, -3);
        if (isChecked()) {
            p.setPen(QPen(Accent::strong(), 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(outer);
        } else if (underMouse()) {
            p.setPen(QPen(QColor("#B8C2D0"), 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(outer);
        }
        const QRectF inner = outer.adjusted(3.2, 3.2, -3.2, -3.2);
        p.setPen(QPen(color_.lightness() > 245 ? QColor("#AEB8C6") : color_, 1));
        p.setBrush(color_);
        p.drawEllipse(inner);
    }

private:
    QColor color_;
};

class ShotWidthButton : public QAbstractButton
{
public:
    ShotWidthButton(int widthIndex, QWidget *parent = nullptr)
        : QAbstractButton(parent), widthIndex_(widthIndex)
    {
        setCheckable(true);
        setFixedSize(34, 28);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (isChecked() || underMouse()) {
            p.setPen(Qt::NoPen);
            p.setBrush(isChecked() ? Accent::soft() : QColor("#EDF1F6"));
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 5, 5);
        }
        p.setPen(QPen(isChecked() ? Accent::strong() : QColor("#526071"),
                      annotationWidth(widthIndex_), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(6, height() / 2.0), QPointF(width() - 6, height() / 2.0));
    }

private:
    int widthIndex_;
};

// 贴图窗口只在截图结果生成后创建，生命周期与截图蒙层相互独立。
class ShotPinWindow : public QWidget
{
public:
    ShotPinWindow(const QImage &image, qreal imageScale, QWidget *parent = nullptr)
        : QWidget(parent), image_(image)
    {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_DeleteOnClose);
        setFocusPolicy(Qt::StrongFocus);
        setWindowTitle(QObject::tr("截图贴图"));
        setCursor(Qt::OpenHandCursor);

        QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen) screen = QGuiApplication::primaryScreen();
        const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
        const qreal scale = qMax<qreal>(0.01, imageScale);
        qreal w = image_.width() / scale;
        qreal h = image_.height() / scale;
        const qreal shrink = qMin<qreal>(1.0, qMin(available.width() * 0.8 / qMax<qreal>(1, w),
                                                   available.height() * 0.8 / qMax<qreal>(1, h)));
        w *= shrink;
        h *= shrink;
        resize(qMax(1, qRound(w)), qMax(1, qRound(h)));

        QPoint pos = QCursor::pos() + QPoint(20, 20);
        pos.setX(qBound(available.left(), pos.x(),
                        qMax(available.left(), available.right() - width() + 1)));
        pos.setY(qBound(available.top(), pos.y(),
                        qMax(available.top(), available.bottom() - height() + 1)));
        move(pos);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(), Qt::white);
        p.drawImage(QRectF(rect()).adjusted(1, 1, -1, -1), image_);
        p.setPen(QPen(QColor(0, 0, 0, 80), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::RightButton) {
            showContextMenu(event->globalPosition().toPoint());
            return;
        }
        if (event->button() == Qt::LeftButton) {
            dragging_ = true;
            dragOffset_ = event->globalPosition().toPoint() - frameGeometry().topLeft();
            setCursor(Qt::ClosedHandCursor);
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (dragging_) move(event->globalPosition().toPoint() - dragOffset_);
    }

    void mouseReleaseEvent(QMouseEvent *) override
    {
        dragging_ = false;
        setCursor(Qt::OpenHandCursor);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) close();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape) close();
        else QWidget::keyPressEvent(event);
    }

private:
    void showContextMenu(const QPoint &globalPos)
    {
        QMenu menu(this);
        QAction *copyAction = menu.addAction(QObject::tr("复制图片"));
        QAction *saveAction = menu.addAction(QObject::tr("另存为 PNG…"));
        menu.addSeparator();
        QAction *closeAction = menu.addAction(QObject::tr("关闭贴图"));
        QAction *chosen = menu.exec(globalPos);
        if (chosen == copyAction) {
            QGuiApplication::clipboard()->setImage(image_);
        } else if (chosen == saveAction) {
            QString path = QFileDialog::getSaveFileName(this, QObject::tr("保存贴图"),
                defaultCapturePath(), QObject::tr("PNG 图像 (*.png)"));
            if (path.isEmpty()) return;
            if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".png");
            if (!image_.save(path, "PNG"))
                QMessageBox::warning(this, QObject::tr("保存失败"), QObject::tr("无法写入所选文件。"));
        } else if (chosen == closeAction) {
            close();
        }
    }

    QImage image_;
    QPoint dragOffset_;
    bool dragging_ = false;
};

} // namespace

ScreenshotOverlay::ScreenshotOverlay(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
    setWindowTitle(tr("区域截图"));

    // 必须在窗口显示前抓取，避免蒙层和工具栏进入桌面位图。
    captureScreens();
    setGeometry(virtualGeometry_);
    buildToolbars();
    updateUndoRedo();
    updateToolbars();
}

void ScreenshotOverlay::captureScreens()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    QRect united;
    bool first = true;
    pixelScale_ = 1.0;
    for (QScreen *screen : screens) {
        if (!screen) continue;
        united = first ? screen->geometry() : united.united(screen->geometry());
        first = false;
        pixelScale_ = qMax(pixelScale_, screen->devicePixelRatio());
    }
    if (first) united = QRect(0, 0, 1280, 800);
    virtualGeometry_ = united;

    // 不同 DPI 的屏幕无法共享一个逐像素原生画布：使用最高 DPR，
    // 高分屏不丢像素，较低 DPI 屏幕仅在组合时放大采样。
    desktop_ = QImage(QSize(qMax(1, qRound(virtualGeometry_.width() * pixelScale_)),
                            qMax(1, qRound(virtualGeometry_.height() * pixelScale_))),
                      QImage::Format_ARGB32_Premultiplied);
    desktop_.setDevicePixelRatio(1.0);
    desktop_.fill(Qt::black);

    QPainter painter(&desktop_);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (QScreen *screen : screens) {
        if (!screen) continue;
        const QPixmap pixmap = screen->grabWindow(0);
        if (pixmap.isNull()) continue;
        const QImage image = pixmap.toImage();
        const QRect geometry = screen->geometry();
        const QRectF target((geometry.left() - virtualGeometry_.left()) * pixelScale_,
                            (geometry.top() - virtualGeometry_.top()) * pixelScale_,
                            geometry.width() * pixelScale_,
                            geometry.height() * pixelScale_);
        painter.drawImage(target, image, QRectF(image.rect()));
    }
}

void ScreenshotOverlay::buildToolbars()
{
    toolbar_ = new ShotBar(this);
    optionsBar_ = new ShotBar(this);
    toolbar_->setObjectName(QStringLiteral("shotMainBar"));
    optionsBar_->setObjectName(QStringLiteral("shotOptionsBar"));

    auto *mainLayout = new QHBoxLayout(toolbar_);
    mainLayout->setContentsMargins(12, 6, 12, 7);
    mainLayout->setSpacing(5);

    auto addButton = [](QHBoxLayout *layout, QWidget *parent, ShotIcon icon,
                        const QString &tip, ShotButtonRole role) {
        auto *button = new ShotIconButton(icon, role, parent);
        button->setToolTip(tip);
        layout->addWidget(button);
        return button;
    };
    auto addSeparator = [](QHBoxLayout *layout, QWidget *parent) {
        auto *line = new QFrame(parent);
        line->setFrameShape(QFrame::VLine);
        line->setFrameShadow(QFrame::Plain);
        line->setStyleSheet(QStringLiteral("QFrame { color: #DCE2EB; }"));
        line->setFixedSize(1, 20);
        layout->addSpacing(4);
        layout->addWidget(line);
        layout->addSpacing(4);
    };

    toolGroup_ = new QButtonGroup(this);
    toolGroup_->setExclusive(true);
    auto addTool = [&](Tool tool, ShotIcon icon, const QString &tip) {
        ShotIconButton *button = addButton(mainLayout, toolbar_, icon, tip,
                                           ShotButtonRole::Normal);
        button->setCheckable(true);
        toolGroup_->addButton(button, static_cast<int>(tool));
    };

    addTool(Tool::Select, ShotIcon::Select, tr("选择 / 移动选区 (V)"));
    addTool(Tool::Rectangle, ShotIcon::Rectangle, tr("矩形标注 (R)"));
    addTool(Tool::Ellipse, ShotIcon::Ellipse, tr("椭圆标注 (E)"));
    addTool(Tool::Arrow, ShotIcon::Arrow, tr("箭头标注 (A)"));
    addTool(Tool::Pen, ShotIcon::Pen, tr("自由画笔 (F)"));
    addTool(Tool::Mosaic, ShotIcon::Mosaic, tr("马赛克 (M)"));
    addTool(Tool::Text, ShotIcon::Text, tr("点击输入文字 (T)"));
    addSeparator(mainLayout, toolbar_);

    undoButton_ = addButton(mainLayout, toolbar_, ShotIcon::Undo,
                            tr("撤销 (Ctrl+Z)"), ShotButtonRole::Normal);
    redoButton_ = addButton(mainLayout, toolbar_, ShotIcon::Redo,
                            tr("恢复 (Ctrl+Y / Ctrl+Shift+Z)"), ShotButtonRole::Normal);
    addSeparator(mainLayout, toolbar_);

    QAbstractButton *saveButton = addButton(mainLayout, toolbar_, ShotIcon::Save,
        tr("另存为 PNG (Ctrl+S)"), ShotButtonRole::Normal);
    QAbstractButton *pinButton = addButton(mainLayout, toolbar_, ShotIcon::Pin,
        tr("贴图置顶"), ShotButtonRole::Normal);
    QAbstractButton *cancelButton = addButton(mainLayout, toolbar_, ShotIcon::Cancel,
        tr("取消截图 (Esc)"), ShotButtonRole::Danger);
    QAbstractButton *doneButton = addButton(mainLayout, toolbar_, ShotIcon::Done,
        tr("完成截图 (Enter / 双击选区)"), ShotButtonRole::Done);

    connect(toolGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        setTool(static_cast<Tool>(id));
    });
    connect(undoButton_, &QAbstractButton::clicked, this, &ScreenshotOverlay::undo);
    connect(redoButton_, &QAbstractButton::clicked, this, &ScreenshotOverlay::redo);
    connect(saveButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::saveCapture);
    connect(pinButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::pinCapture);
    connect(cancelButton, &QAbstractButton::clicked, this, &QWidget::close);
    connect(doneButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::finishCapture);
    toolGroup_->button(static_cast<int>(Tool::Select))->setChecked(true);

    auto *optionsLayout = new QHBoxLayout(optionsBar_);
    optionsLayout->setContentsMargins(12, 5, 12, 7);
    optionsLayout->setSpacing(5);
    colorGroup_ = new QButtonGroup(this);
    colorGroup_->setExclusive(true);
    static const QStringList colorNames = {
        tr("红色"), tr("橙色"), tr("黄色"), tr("绿色"),
        tr("蓝色"), tr("紫色"), tr("白色"), tr("黑色")
    };
    const QVector<QColor> &colors = annotationColors();
    for (int i = 0; i < colors.size(); ++i) {
        auto *button = new ShotColorButton(colors.at(i), optionsBar_);
        button->setToolTip(tr("标注颜色：%1").arg(colorNames.value(i)));
        colorGroup_->addButton(button, i);
        optionsLayout->addWidget(button);
    }
    colorGroup_->button(0)->setChecked(true);
    color_ = colors.first();
    connect(colorGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        const QVector<QColor> &colors = annotationColors();
        if (id >= 0 && id < colors.size()) color_ = colors.at(id);
    });

    addSeparator(optionsLayout, optionsBar_);
    widthGroup_ = new QButtonGroup(this);
    widthGroup_->setExclusive(true);
    const QStringList widthNames = { tr("细"), tr("中"), tr("粗") };
    for (int i = 0; i < 3; ++i) {
        auto *button = new ShotWidthButton(i, optionsBar_);
        button->setToolTip(tr("线宽：%1").arg(widthNames.at(i)));
        widthGroup_->addButton(button, i);
        optionsLayout->addWidget(button);
    }
    widthGroup_->button(widthIndex_)->setChecked(true);
    connect(widthGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        widthIndex_ = qBound(0, id, 2);
    });

    toolbar_->adjustSize();
    optionsBar_->adjustSize();
    toolbar_->hide();
    optionsBar_->hide();
}

bool ScreenshotOverlay::hasSelection() const
{
    return selection_.width() >= kMinimumSelection
        && selection_.height() >= kMinimumSelection;
}

void ScreenshotOverlay::setTool(Tool tool)
{
    if (tool_ == Tool::Text && tool != Tool::Text) commitTextEditor();
    tool_ = tool;
    if (QAbstractButton *button = toolGroup_->button(static_cast<int>(tool)))
        button->setChecked(true);
    setCursor(tool == Tool::Text ? Qt::IBeamCursor : Qt::CrossCursor);
    updateToolbars();
    update();
}

void ScreenshotOverlay::updateToolbars()
{
    if (!toolbar_ || !optionsBar_) return;
    const bool visible = hasSelection() && !autoWindowSelection_
        && operation_ != Operation::CreateSelection;
    toolbar_->setVisible(visible);
    optionsBar_->setVisible(visible && tool_ != Tool::Select);
    updateUndoRedo();
    if (!visible) return;

    toolbar_->adjustSize();
    optionsBar_->adjustSize();
    const QSize toolbarSize = toolbar_->sizeHint();
    const QSize optionsSize = optionsBar_->sizeHint();
    const int gap = 7;
    const int margin = 4;
    const bool optionsVisible = optionsBar_->isVisible();
    const int groupHeight = toolbarSize.height()
        + (optionsVisible ? optionsSize.height() + gap : 0);

    auto boundedX = [this, margin](int desired, int childWidth) {
        return qMax(margin, qMin(desired, qMax(margin, width() - childWidth - margin)));
    };

    int toolbarX = boundedX(qRound(selection_.center().x() - toolbarSize.width() / 2.0),
                            toolbarSize.width());
    int toolbarY;
    int optionsY;
    const int belowY = selection_.bottom() + 11;
    if (belowY + groupHeight <= height() - margin) {
        if (optionsVisible) {
            optionsY = belowY;
            toolbarY = optionsY + optionsSize.height() + gap;
        } else {
            optionsY = 0;
            toolbarY = belowY;
        }
    } else {
        toolbarY = selection_.top() - 10 - toolbarSize.height();
        optionsY = optionsVisible ? toolbarY - gap - optionsSize.height() : 0;
        if (toolbarY < margin || (optionsVisible && optionsY < margin)) {
            // 选区上下都没有足够空间时放在选区内部，并分别钳制到窗口内。
            toolbarY = qBound(margin, selection_.bottom() - toolbarSize.height() - 7,
                              qMax(margin, height() - toolbarSize.height() - margin));
            optionsY = optionsVisible
                ? qBound(margin, toolbarY - gap - optionsSize.height(),
                         qMax(margin, height() - optionsSize.height() - margin)) : 0;
        }
    }

    toolbar_->move(toolbarX, toolbarY);
    toolbar_->raise();
    if (optionsVisible) {
        const int optionsX = boundedX(toolbarX + (toolbarSize.width() - optionsSize.width()) / 2,
                                      optionsSize.width());
        optionsBar_->move(optionsX, optionsY);
        optionsBar_->raise();
    }
}

void ScreenshotOverlay::updateUndoRedo()
{
    if (undoButton_) undoButton_->setEnabled(!annotations_.isEmpty());
    if (redoButton_) redoButton_->setEnabled(!redoAnnotations_.isEmpty());
}

int ScreenshotOverlay::handleAt(const QPointF &pos) const
{
    if (!hasSelection() || tool_ != Tool::Select) return -1;
    for (int i = 0; i < 8; ++i) {
        if (QRectF(handleRect(i)).contains(pos)) return i;
    }
    return -1;
}

QRect ScreenshotOverlay::handleRect(int index) const
{
    const int cx = selection_.left() + selection_.width() / 2;
    const int cy = selection_.top() + selection_.height() / 2;
    QPoint centers[8] = {
        selection_.topLeft(), QPoint(cx, selection_.top()), selection_.topRight(),
        QPoint(selection_.right(), cy), selection_.bottomRight(),
        QPoint(cx, selection_.bottom()), selection_.bottomLeft(),
        QPoint(selection_.left(), cy)
    };
    const QPoint center = centers[qBound(0, index, 7)];
    return QRect(center - QPoint(kHandleSize / 2, kHandleSize / 2),
                 QSize(kHandleSize, kHandleSize));
}

QPoint ScreenshotOverlay::clampToWindow(const QPointF &pos) const
{
    return QPoint(qBound(0, qRound(pos.x()), qMax(0, virtualGeometry_.width() - 1)),
                  qBound(0, qRound(pos.y()), qMax(0, virtualGeometry_.height() - 1)));
}

QPointF ScreenshotOverlay::clampToSelection(const QPointF &pos) const
{
    return QPointF(qBound<qreal>(selection_.left(), pos.x(), selection_.right()),
                   qBound<qreal>(selection_.top(), pos.y(), selection_.bottom()));
}

void ScreenshotOverlay::clearSelection()
{
    autoWindowSelection_ = false;
    selection_ = QRect();
    annotations_.clear();
    redoAnnotations_.clear();
    annotationsBeforeMove_.clear();
    hasDraft_ = false;
    movingTextIndex_ = -1;
    cancelTextEditor();
    updateUndoRedo();
    updateToolbars();
}

void ScreenshotOverlay::updateAutoWindow()
{
    // 仅在空闲 + 选择工具，且没有已确认选区时，才自动识别 / 切换窗口高亮
    if (operation_ != Operation::None || tool_ != Tool::Select) return;
    if (hasSelection() && !autoWindowSelection_) return;

    QRect w = Win32::topLevelWindowAt(windowHandle());
    if (w.isValid())
        w.translate(-virtualGeometry_.left(), -virtualGeometry_.top());

    if (w.isValid() && w.width() >= kMinimumSelection && w.height() >= kMinimumSelection) {
        if (w != selection_ || !autoWindowSelection_) {
            selection_ = w;
            autoWindowSelection_ = true;
            updateToolbars();
            update();
        }
    } else if (autoWindowSelection_) {
        clearSelection();
    }
}

void ScreenshotOverlay::updateCreatingSelection(const QPointF &pos, bool square)
{
    const QPoint current = clampToWindow(pos);
    const QPoint anchor = pressPoint_.toPoint();
    if (!square) {
        selection_ = QRect(anchor, current).normalized();
        return;
    }

    const int dx = current.x() - anchor.x();
    const int dy = current.y() - anchor.y();
    const int availableWidth = dx < 0 ? anchor.x()
        : qMax(0, virtualGeometry_.width() - 1 - anchor.x());
    const int availableHeight = dy < 0 ? anchor.y()
        : qMax(0, virtualGeometry_.height() - 1 - anchor.y());
    const int side = qMin(qMax(qAbs(dx), qAbs(dy)),
                          qMin(availableWidth, availableHeight));
    const QPoint end(anchor.x() + (dx < 0 ? -side : side),
                     anchor.y() + (dy < 0 ? -side : side));
    selection_ = QRect(anchor, end).normalized();
}

void ScreenshotOverlay::updateMovingSelection(const QPointF &pos)
{
    const QPointF delta = pos - pressPoint_;
    QPoint topLeft(qRound(pressSelection_.left() + delta.x()),
                   qRound(pressSelection_.top() + delta.y()));
    topLeft.setX(qBound(0, topLeft.x(),
                        qMax(0, virtualGeometry_.width() - pressSelection_.width())));
    topLeft.setY(qBound(0, topLeft.y(),
                        qMax(0, virtualGeometry_.height() - pressSelection_.height())));
    selection_ = QRect(topLeft, pressSelection_.size());

    // 移动选区时，已有标注保持与选区的相对位置。
    const QPointF actualDelta = selection_.topLeft() - pressSelection_.topLeft();
    annotations_ = annotationsBeforeMove_;
    for (Annotation &annotation : annotations_)
        annotation = translatedAnnotation(annotation, actualDelta);
}

void ScreenshotOverlay::updateMovingText(const QPointF &pos)
{
    if (movingTextIndex_ < 0 || movingTextIndex_ >= annotations_.size()) return;
    const QPointF topLeft = textBeforeMove_.rect.topLeft() + (pos - textPressPoint_);
    // 限制在选区内，避免移出后被导出裁剪掉。
    annotations_[movingTextIndex_].rect =
        QRectF(clampToSelection(topLeft), QSizeF(1, 1));
}

void ScreenshotOverlay::updateResizingSelection(const QPointF &pos)
{
    const QPoint current = clampToWindow(pos);
    int left = pressSelection_.left();
    int top = pressSelection_.top();
    int right = pressSelection_.right();
    int bottom = pressSelection_.bottom();

    if (activeHandle_ == 0 || activeHandle_ == 6 || activeHandle_ == 7)
        left = current.x();
    if (activeHandle_ == 2 || activeHandle_ == 3 || activeHandle_ == 4)
        right = current.x();
    if (activeHandle_ == 0 || activeHandle_ == 1 || activeHandle_ == 2)
        top = current.y();
    if (activeHandle_ == 4 || activeHandle_ == 5 || activeHandle_ == 6)
        bottom = current.y();

    selection_ = QRect(QPoint(left, top), QPoint(right, bottom)).normalized();
}

void ScreenshotOverlay::updateDraft(const QPointF &pos)
{
    if (!hasDraft_) return;
    const QPointF point = clampToSelection(pos);
    switch (draft_.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Mosaic:
        draft_.rect = QRectF(pressPoint_, point).normalized();
        break;
    case Annotation::Type::Arrow:
        draft_.p2 = point;
        break;
    case Annotation::Type::Pen:
        if (draft_.points.isEmpty()
            || QLineF(draft_.points.constLast(), point).length() >= 1.25) {
            draft_.points.append(point);
        }
        break;
    case Annotation::Type::Text:
        break;
    }
}

void ScreenshotOverlay::commitDraft()
{
    if (!hasDraft_) return;
    bool accept = false;
    switch (draft_.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Mosaic:
        accept = draft_.rect.width() >= 2 && draft_.rect.height() >= 2;
        break;
    case Annotation::Type::Arrow:
        accept = QLineF(draft_.p1, draft_.p2).length() >= 4;
        break;
    case Annotation::Type::Pen:
        accept = !draft_.points.isEmpty();
        break;
    case Annotation::Type::Text:
        break;
    }
    if (accept) pushAnnotation(draft_);
    draft_ = Annotation();
    hasDraft_ = false;
}

void ScreenshotOverlay::pushAnnotation(const Annotation &annotation)
{
    annotations_.append(annotation);
    redoAnnotations_.clear();
    updateUndoRedo();
}

void ScreenshotOverlay::undo()
{
    if (annotations_.isEmpty()) return;
    redoAnnotations_.append(annotations_.takeLast());
    updateUndoRedo();
    update();
}

void ScreenshotOverlay::redo()
{
    if (redoAnnotations_.isEmpty()) return;
    annotations_.append(redoAnnotations_.takeLast());
    updateUndoRedo();
    update();
}

ScreenshotOverlay::Annotation ScreenshotOverlay::translatedAnnotation(
    const Annotation &annotation, const QPointF &delta)
{
    Annotation result = annotation;
    result.rect.translate(delta);
    result.p1 += delta;
    result.p2 += delta;
    for (QPointF &point : result.points) point += delta;
    return result;
}

QRectF ScreenshotOverlay::textAnnotationRect(const Annotation &annotation) const
{
    if (annotation.type != Annotation::Type::Text || annotation.text.isEmpty())
        return QRectF();
    QFont font;
    font.setPixelSize(annotationFontSize(annotation.widthIndex));
    const QFontMetricsF metrics(font);
    // drawText 以 (rect.left(), rect.top() + ascent + 2) 为基线原点绘制。
    const QPointF baseline(annotation.rect.left(),
                           annotation.rect.top() + metrics.ascent() + 2);
    return metrics.boundingRect(annotation.text).translated(baseline)
        .adjusted(-3, -3, 3, 3);
}

int ScreenshotOverlay::textAnnotationAt(const QPointF &pos) const
{
    // 后绘制的覆盖在上层，从后往前找命中的最上层文字。
    for (int i = annotations_.size() - 1; i >= 0; --i) {
        const Annotation &a = annotations_.at(i);
        if (a.type != Annotation::Type::Text) continue;
        if (textAnnotationRect(a).contains(pos)) return i;
    }
    return -1;
}

void ScreenshotOverlay::createTextEditor(const QPointF &pos)
{
    if (textEditor_) commitTextEditor();
    if (!hasSelection()) return;

    const int editorWidth = qMin(240, qMax(100, selection_.width() - 8));
    const int editorHeight = qMax(32, annotationFontSize(widthIndex_) + 12);
    const QPointF point = clampToSelection(pos);
    int x = qRound(point.x());
    int y = qRound(point.y());
    x = qBound(selection_.left(), x,
               qMax(selection_.left(), selection_.right() - editorWidth + 1));
    y = qBound(selection_.top(), y,
               qMax(selection_.top(), selection_.bottom() - editorHeight + 1));
    x = qBound(0, x, qMax(0, width() - editorWidth));
    y = qBound(0, y, qMax(0, height() - editorHeight));

    textOrigin_ = QPointF(x, y);
    textEditor_ = new QLineEdit(this);
    textEditor_->setGeometry(x, y, editorWidth, editorHeight);
    QFont font = textEditor_->font();
    font.setPixelSize(annotationFontSize(widthIndex_));
    textEditor_->setFont(font);
    textEditor_->setStyleSheet(QStringLiteral(
        "QLineEdit { background: rgba(255,255,255,245); color: %1; "
        "border: 1px solid %2; border-radius: 3px; padding: 2px 5px; }")
        .arg(color_.name(), Accent::strong().name()));
    textEditor_->setPlaceholderText(tr("输入文字，Enter 提交"));
    textEditor_->installEventFilter(this);
    connect(textEditor_, &QLineEdit::editingFinished,
            this, &ScreenshotOverlay::commitTextEditor);
    textEditor_->show();
    textEditor_->raise();
    textEditor_->setFocus(Qt::MouseFocusReason);
}

void ScreenshotOverlay::commitTextEditor()
{
    QLineEdit *editor = textEditor_;
    if (!editor) return;
    const QString text = editor->text();
    const int editingIndex = editingTextIndex_;
    textEditor_ = nullptr;             // 先清空，避免 FocusOut/editingFinished 重入
    editingTextIndex_ = -1;
    editor->removeEventFilter(this);
    editor->hide();
    editor->deleteLater();

    if (editingIndex >= 0 && editingIndex < annotations_.size()) {
        // 编辑既有文字：原地替换；清空内容则移除该条。
        if (text.trimmed().isEmpty()) {
            annotations_.remove(editingIndex);
        } else {
            Annotation &a = annotations_[editingIndex];
            a.text = text;
            a.color = color_;
            a.widthIndex = widthIndex_;
            a.rect = QRectF(textOrigin_, QSizeF(1, 1));
        }
        redoAnnotations_.clear();
        updateUndoRedo();
    } else if (hasSelection() && !text.trimmed().isEmpty()) {
        Annotation annotation;
        annotation.type = Annotation::Type::Text;
        annotation.color = color_;
        annotation.widthIndex = widthIndex_;
        annotation.rect = QRectF(textOrigin_, QSizeF(1, 1));
        annotation.text = text;
        pushAnnotation(annotation);
    }
    setFocus(Qt::OtherFocusReason);
    update();
}

void ScreenshotOverlay::cancelTextEditor()
{
    QLineEdit *editor = textEditor_;
    if (!editor) return;
    textEditor_ = nullptr;
    editingTextIndex_ = -1;
    editor->removeEventFilter(this);
    editor->hide();
    editor->deleteLater();
}

void ScreenshotOverlay::editTextAnnotation(int index)
{
    cancelTextEditor();
    if (index < 0 || index >= annotations_.size()) return;
    const Annotation &a = annotations_.at(index);
    if (a.type != Annotation::Type::Text || !hasSelection()) return;

    // 同步被编辑文字的颜色 / 线宽，工具栏按钮随之高亮。
    color_ = a.color;
    widthIndex_ = a.widthIndex;
    const QVector<QColor> &colors = annotationColors();
    for (int i = 0; i < colors.size(); ++i) {
        if (colors.at(i) == a.color) {
            if (QAbstractButton *b = colorGroup_->button(i)) b->setChecked(true);
            break;
        }
    }
    if (QAbstractButton *b = widthGroup_->button(widthIndex_)) b->setChecked(true);

    QFont font;
    font.setPixelSize(annotationFontSize(widthIndex_));
    const QFontMetricsF metrics(font);
    int editorWidth = qMin(240, qMax(100, selection_.width() - 8));
    editorWidth = qMax(editorWidth,
                       qRound(metrics.horizontalAdvance(a.text)) + 16);
    const int editorHeight = qMax(32, annotationFontSize(widthIndex_) + 12);
    int x = qRound(a.rect.left());
    int y = qRound(a.rect.top());
    x = qBound(selection_.left(), x,
               qMax(selection_.left(), selection_.right() - editorWidth + 1));
    y = qBound(selection_.top(), y,
               qMax(selection_.top(), selection_.bottom() - editorHeight + 1));
    x = qBound(0, x, qMax(0, width() - editorWidth));
    y = qBound(0, y, qMax(0, height() - editorHeight));

    textOrigin_ = QPointF(x, y);
    editingTextIndex_ = index;
    textEditor_ = new QLineEdit(this);
    textEditor_->setGeometry(x, y, editorWidth, editorHeight);
    textEditor_->setFont(font);
    textEditor_->setStyleSheet(QStringLiteral(
        "QLineEdit { background: rgba(255,255,255,245); color: %1; "
        "border: 1px solid %2; border-radius: 3px; padding: 2px 5px; }")
        .arg(color_.name(), Accent::strong().name()));
    textEditor_->setText(a.text);
    textEditor_->selectAll();
    textEditor_->installEventFilter(this);
    connect(textEditor_, &QLineEdit::editingFinished,
            this, &ScreenshotOverlay::commitTextEditor);
    textEditor_->show();
    textEditor_->raise();
    textEditor_->setFocus(Qt::MouseFocusReason);
}

QImage ScreenshotOverlay::renderedImage() const
{
    if (!hasSelection() || desktop_.isNull()) return QImage();
    const QRect outputSelection = selection_.intersected(
        QRect(0, 0, virtualGeometry_.width(), virtualGeometry_.height()));
    if (outputSelection.width() < kMinimumSelection
        || outputSelection.height() < kMinimumSelection) return QImage();

    QImage result(qMax(1, qRound(outputSelection.width() * pixelScale_)),
                  qMax(1, qRound(outputSelection.height() * pixelScale_)),
                  QImage::Format_ARGB32_Premultiplied);
    result.setDevicePixelRatio(1.0);   // image.width()/height() 就是导出物理像素
    result.setDotsPerMeterX(desktop_.dotsPerMeterX());
    result.setDotsPerMeterY(desktop_.dotsPerMeterY());
    result.fill(Qt::transparent);

    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(pixelScale_, pixelScale_);
    p.translate(-outputSelection.topLeft());
    p.drawImage(QRectF(0, 0, desktop_.width() / pixelScale_,
                       desktop_.height() / pixelScale_), desktop_);
    p.save();
    p.setClipRect(QRectF(outputSelection), Qt::IntersectClip);
    for (const Annotation &annotation : annotations_) drawAnnotation(p, annotation);
    p.restore();
    return result;
}

void ScreenshotOverlay::drawAnnotation(QPainter &p, const Annotation &annotation) const
{
    const QColor color = annotation.color.isValid() ? annotation.color : color_;
    const qreal width = annotationWidth(annotation.widthIndex);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    switch (annotation.type) {
    case Annotation::Type::Rectangle:
        p.drawRect(annotation.rect);
        break;
    case Annotation::Type::Ellipse:
        p.drawEllipse(annotation.rect);
        break;
    case Annotation::Type::Arrow: {
        QLineF line(annotation.p1, annotation.p2);
        if (line.length() < 0.01) break;
        const qreal ux = line.dx() / line.length();
        const qreal uy = line.dy() / line.length();
        const qreal headLength = 9.0 + width * 2.2;
        const qreal headHalfWidth = headLength * 0.48;
        const QPointF base = annotation.p2 - QPointF(ux * headLength, uy * headLength);
        const QPointF normal(-uy * headHalfWidth, ux * headHalfWidth);
        QPolygonF head;
        head << annotation.p2 << base + normal << base - normal;
        // 直线只画到箭头底部 base：若画到尖顶 p2，RoundCap 的半圆帽会伸出
        // 尖顶之外把箭头顶圆。停在 base，圆帽留在填充三角形内部，尖顶保持锐利。
        p.drawLine(annotation.p1, base);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPolygon(head);
        break;
    }
    case Annotation::Type::Pen: {
        const QVector<QPointF> &points = annotation.points;
        if (points.isEmpty()) break;
        if (points.size() == 1) {
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawEllipse(points.first(), width / 2.0, width / 2.0);
            break;
        }
        QPainterPath path;
        path.moveTo(points.constFirst());
        if (points.size() == 2) {
            path.lineTo(points.constLast());
        } else {
            for (int i = 1; i < points.size() - 1; ++i) {
                const QPointF middle = (points.at(i) + points.at(i + 1)) / 2.0;
                path.quadTo(points.at(i), middle);
            }
            path.lineTo(points.constLast());
        }
        p.drawPath(path);
        break;
    }
    case Annotation::Type::Mosaic: {
        const QRectF rect = annotation.rect.normalized().intersected(QRectF(selection_));
        if (rect.width() < 1 || rect.height() < 1 || desktop_.isNull()) break;
        QRect source = QRectF(rect.left() * pixelScale_, rect.top() * pixelScale_,
                              rect.width() * pixelScale_, rect.height() * pixelScale_)
            .toAlignedRect().intersected(desktop_.rect());
        if (source.isEmpty()) break;
        const int block = qMax(3, qRound((5 + annotation.widthIndex * 3) * pixelScale_));
        const QSize smallSize(qMax(1, (source.width() + block - 1) / block),
                              qMax(1, (source.height() + block - 1) / block));
        const QImage small = desktop_.copy(source).scaled(
            smallSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.setClipRect(rect, Qt::IntersectClip);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.drawImage(rect, small);
        break;
    }
    case Annotation::Type::Text: {
        QFont font = p.font();
        font.setPixelSize(annotationFontSize(annotation.widthIndex));
        p.setFont(font);
        p.setPen(color);
        p.setBrush(Qt::NoBrush);
        const QFontMetricsF metrics(font);
        p.drawText(QPointF(annotation.rect.left(),
                           annotation.rect.top() + metrics.ascent() + 2),
                   annotation.text);
        break;
    }
    }
    p.restore();
}

void ScreenshotOverlay::drawMagnifier(QPainter &p) const
{
    if (!mouseInside_ || textEditor_ || desktop_.isNull()) return;
    if (hasSelection() && operation_ != Operation::CreateSelection) return;

    constexpr qreal diameter = 104.0;
    constexpr qreal zoom = 3.0;
    QRectF target(mousePosition_.x() + 20, mousePosition_.y() + 20, diameter, diameter);
    if (target.right() > width() - 5) target.moveRight(mousePosition_.x() - 20);
    if (target.bottom() > height() - 5) target.moveBottom(mousePosition_.y() - 20);
    target.moveLeft(qBound(5.0, target.left(), qMax(5.0, width() - diameter - 5)));
    target.moveTop(qBound(5.0, target.top(), qMax(5.0, height() - diameter - 5)));

    const qreal logicalSourceSize = diameter / zoom;
    const QRectF source((mousePosition_.x() - logicalSourceSize / 2.0) * pixelScale_,
                        (mousePosition_.y() - logicalSourceSize / 2.0) * pixelScale_,
                        logicalSourceSize * pixelScale_, logicalSourceSize * pixelScale_);

    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath circle;
    circle.addEllipse(target);
    p.setClipPath(circle);
    p.drawImage(target, desktop_, source);
    p.setPen(QPen(QColor(255, 255, 255, 150), 1));
    p.drawLine(QPointF(target.center().x() - 6, target.center().y()),
               QPointF(target.center().x() + 6, target.center().y()));
    p.drawLine(QPointF(target.center().x(), target.center().y() - 6),
               QPointF(target.center().x(), target.center().y() + 6));
    p.restore();
    p.setPen(QPen(Qt::white, 3));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(target);
    p.setPen(QPen(Accent::strong(), 1.4));
    p.drawEllipse(target);
}

void ScreenshotOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(rect()), desktop_, QRectF(desktop_.rect()));

    // 先整体压暗，再把选区内的原始桌面位图绘制回来。
    p.fillRect(rect(), QColor(7, 12, 22, 128));
    if (!selection_.isNull() && selection_.isValid()) {
        const QRectF source(selection_.left() * pixelScale_, selection_.top() * pixelScale_,
                            selection_.width() * pixelScale_, selection_.height() * pixelScale_);
        p.drawImage(QRectF(selection_), desktop_, source);
    }

    if (hasSelection()) {
        p.save();
        p.setClipRect(QRectF(selection_), Qt::IntersectClip);
        for (const Annotation &annotation : annotations_) drawAnnotation(p, annotation);
        if (hasDraft_) drawAnnotation(p, draft_);
        p.restore();
    }

    if (!selection_.isNull() && selection_.isValid()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 0, 0, 145), 3));
        p.drawRect(QRectF(selection_).adjusted(-0.5, -0.5, 0.5, 0.5));
        p.setPen(QPen(Accent::strong(), 1.4));
        p.drawRect(QRectF(selection_).adjusted(0.3, 0.3, -0.3, -0.3));

        QFont labelFont = p.font();
        labelFont.setPixelSize(12);
        p.setFont(labelFont);
        const QString sizeText = autoWindowSelection_
            ? tr("%1 × %2    点击确认 · 拖动自定义选区")
                .arg(qRound(selection_.width() * pixelScale_))
                .arg(qRound(selection_.height() * pixelScale_))
            : operation_ == Operation::CreateSelection
            ? tr("%1 × %2    Shift 正方形")
                .arg(qRound(selection_.width() * pixelScale_))
                .arg(qRound(selection_.height() * pixelScale_))
            : tr("%1 × %2    双击 / Enter 完成")
                .arg(qRound(selection_.width() * pixelScale_))
                .arg(qRound(selection_.height() * pixelScale_));
        const QFontMetricsF metrics(labelFont);
        const QRectF label(0, 0, metrics.horizontalAdvance(sizeText) + 18, 25);
        qreal labelX = qBound(4.0, qreal(selection_.left()),
                              qMax(4.0, width() - label.width() - 4));
        qreal labelY = selection_.top() - label.height() - 7;
        if (labelY < 4) labelY = selection_.top() + 7;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(16, 24, 39, 215));
        p.drawRoundedRect(label.translated(labelX, labelY), 5, 5);
        p.setPen(Qt::white);
        p.drawText(label.translated(labelX, labelY), Qt::AlignCenter, sizeText);
    } else {
        const QString hint = tr("移动鼠标识别窗口 · 拖拽创建选区 · Shift 正方形 · Esc 取消");
        QFont hintFont = p.font();
        hintFont.setPixelSize(15);
        p.setFont(hintFont);
        const QFontMetricsF metrics(hintFont);
        QRectF hintRect(0, 0, metrics.horizontalAdvance(hint) + 34, 44);
        hintRect.moveCenter(QPointF(width() / 2.0, qMax(40.0, height() * 0.12)));
        p.setPen(QPen(QColor(255, 255, 255, 45), 1));
        p.setBrush(QColor(16, 24, 39, 215));
        p.drawRoundedRect(hintRect, 9, 9);
        p.setPen(Qt::white);
        p.drawText(hintRect, Qt::AlignCenter, hint);
    }

    if (hasSelection() && !autoWindowSelection_ && tool_ == Tool::Select) {
        for (int i = 0; i < 8; ++i) {
            p.setPen(QPen(Accent::strong(), 1.4));
            p.setBrush(Qt::white);
            p.drawRect(QRectF(handleRect(i)).adjusted(1, 1, -1, -1));
        }
    }
    drawMagnifier(p);
}

void ScreenshotOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        // 右键退出截图，与 Esc 等价；先放弃未提交的文字输入。
        cancelTextEditor();
        close();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    const QPointF pos = event->position();
    mousePosition_ = pos.toPoint();
    mouseInside_ = true;

    if (autoWindowSelection_) {
        if (QRectF(selection_).contains(pos)) {
            // 点在高亮窗口内 → 进入"待确认"状态：
            //   松开前若移动超过拖拽阈值 → 转为从该点开始的自定义框选；
            //   否则（纯点击）→ 确认整个窗口为选区。
            operation_ = Operation::WindowClick;
            pressPoint_ = clampToWindow(pos);
            setCursor(Qt::PointingHandCursor);
        } else {
            // 点在高亮窗口外 → 从此处开始自定义框选
            autoWindowSelection_ = false;
            clearSelection();
            operation_ = Operation::CreateSelection;
            pressPoint_ = clampToWindow(pos);
            selection_ = QRect(pressPoint_.toPoint(), QSize(1, 1));
            updateToolbars();
        }
        update();
        return;
    }

    if (!hasSelection()) {
        clearSelection();
        operation_ = Operation::CreateSelection;
        pressPoint_ = clampToWindow(pos);
        selection_ = QRect(pressPoint_.toPoint(), QSize(1, 1));
        updateToolbars();
        update();
        return;
    }

    if (tool_ == Tool::Select) {
        const int textHit = textAnnotationAt(pos);
        if (textHit >= 0) {
            operation_ = Operation::MoveText;
            movingTextIndex_ = textHit;
            textPressPoint_ = pos;
            textBeforeMove_ = annotations_[textHit];
            redoAnnotations_.clear();
            updateUndoRedo();
            setCursor(Qt::ClosedHandCursor);
            update();
            return;
        }
        const int handle = handleAt(pos);
        pressPoint_ = pos;
        pressSelection_ = selection_;
        if (handle >= 0) {
            operation_ = Operation::ResizeSelection;
            activeHandle_ = handle;
        } else if (QRectF(selection_).contains(pos)) {
            operation_ = Operation::MoveSelection;
            annotationsBeforeMove_ = annotations_;
            redoAnnotations_.clear();
            updateUndoRedo();
            setCursor(Qt::ClosedHandCursor);
        } else {
            clearSelection();
            operation_ = Operation::CreateSelection;
            pressPoint_ = clampToWindow(pos);
            selection_ = QRect(pressPoint_.toPoint(), QSize(1, 1));
            updateToolbars();
        }
        update();
        return;
    }

    if (tool_ == Tool::Text) {
        const int textHit = textAnnotationAt(pos);
        if (textHit >= 0) {
            operation_ = Operation::MoveText;
            movingTextIndex_ = textHit;
            textPressPoint_ = pos;
            textBeforeMove_ = annotations_[textHit];
            redoAnnotations_.clear();
            updateUndoRedo();
            setCursor(Qt::ClosedHandCursor);
            update();
        } else if (QRectF(selection_).contains(pos)) {
            createTextEditor(pos);
        }
        return;
    }

    if (!QRectF(selection_).contains(pos)) return;
    operation_ = Operation::DrawAnnotation;
    pressPoint_ = clampToSelection(pos);
    draft_ = Annotation();
    draft_.color = color_;
    draft_.widthIndex = widthIndex_;
    switch (tool_) {
    case Tool::Rectangle: draft_.type = Annotation::Type::Rectangle; break;
    case Tool::Ellipse: draft_.type = Annotation::Type::Ellipse; break;
    case Tool::Arrow: draft_.type = Annotation::Type::Arrow; break;
    case Tool::Pen: draft_.type = Annotation::Type::Pen; break;
    case Tool::Mosaic: draft_.type = Annotation::Type::Mosaic; break;
    case Tool::Select:
    case Tool::Text: break;
    }
    draft_.p1 = pressPoint_;
    draft_.p2 = pressPoint_;
    draft_.rect = QRectF(pressPoint_, QSizeF(0, 0));
    if (draft_.type == Annotation::Type::Pen) draft_.points.append(pressPoint_);
    hasDraft_ = true;
    update();
}

void ScreenshotOverlay::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = event->position();
    mousePosition_ = pos.toPoint();
    mouseInside_ = true;

    switch (operation_) {
    case Operation::CreateSelection:
        updateCreatingSelection(pos, event->modifiers().testFlag(Qt::ShiftModifier));
        break;
    case Operation::MoveSelection:
        updateMovingSelection(pos);
        break;
    case Operation::ResizeSelection:
        updateResizingSelection(pos);
        break;
    case Operation::DrawAnnotation:
        updateDraft(pos);
        break;
    case Operation::MoveText:
        updateMovingText(pos);
        break;
    case Operation::WindowClick: {
        // 点在高亮窗口内后移动：超过拖拽阈值即转为自定义框选（锚点为按下位置）
        const QPointF delta = pos - pressPoint_;
        const int slop = qMax(2, QApplication::startDragDistance());
        if (qAbs(delta.x()) > slop || qAbs(delta.y()) > slop) {
            autoWindowSelection_ = false;
            operation_ = Operation::CreateSelection;
            selection_ = QRect(pressPoint_.toPoint(), QSize(1, 1));
            updateCreatingSelection(pos,
                                    event->modifiers().testFlag(Qt::ShiftModifier));
            setCursor(Qt::CrossCursor);
        }
        break;
    }
    case Operation::None: {
        updateAutoWindow();
        if (autoWindowSelection_) {
            setCursor(Qt::PointingHandCursor);
            break;
        }
        if (textAnnotationAt(pos) >= 0) {
            setCursor(Qt::OpenHandCursor);
            break;
        }
        if (tool_ == Tool::Select) {
            const int handle = handleAt(pos);
            if (handle >= 0) {
                if (handle == 0 || handle == 4) setCursor(Qt::SizeFDiagCursor);
                else if (handle == 2 || handle == 6) setCursor(Qt::SizeBDiagCursor);
                else if (handle == 1 || handle == 5) setCursor(Qt::SizeVerCursor);
                else setCursor(Qt::SizeHorCursor);
            } else if (hasSelection() && QRectF(selection_).contains(pos)) {
                setCursor(Qt::OpenHandCursor);
            } else {
                setCursor(Qt::CrossCursor);
            }
        } else {
            setCursor(tool_ == Tool::Text ? Qt::IBeamCursor : Qt::CrossCursor);
        }
        break;
    }
    }
    if (operation_ == Operation::MoveSelection
        || operation_ == Operation::ResizeSelection) {
        updateToolbars();
    }
    update();
}

void ScreenshotOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }

    switch (operation_) {
    case Operation::CreateSelection:
        updateCreatingSelection(event->position(),
                                event->modifiers().testFlag(Qt::ShiftModifier));
        operation_ = Operation::None;
        if (!hasSelection()) clearSelection();
        else setTool(Tool::Select);
        break;
    case Operation::MoveSelection:
        updateMovingSelection(event->position());
        operation_ = Operation::None;
        annotationsBeforeMove_.clear();
        break;
    case Operation::ResizeSelection:
        updateResizingSelection(event->position());
        operation_ = Operation::None;
        activeHandle_ = -1;
        if (!hasSelection()) clearSelection();
        break;
    case Operation::DrawAnnotation:
        updateDraft(event->position());
        commitDraft();
        operation_ = Operation::None;
        break;
    case Operation::MoveText:
        updateMovingText(event->position());
        operation_ = Operation::None;
        movingTextIndex_ = -1;
        break;
    case Operation::WindowClick:
        // 未拖动（纯点击）→ 确认高亮窗口为正式选区
        autoWindowSelection_ = false;
        operation_ = Operation::None;
        setTool(Tool::Select);
        break;
    case Operation::None:
        break;
    }
    updateToolbars();
    update();
}

void ScreenshotOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && hasSelection()) {
        // 双击已有文字 → 编辑；双击选区内空白 → 完成截图。
        const int hit = textAnnotationAt(event->position());
        if (hit >= 0) {
            operation_ = Operation::None;
            movingTextIndex_ = -1;
            editTextAnnotation(hit);
            return;
        }
        if (QRectF(selection_).contains(event->position())) {
            finishCapture();
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void ScreenshotOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Save)) {
        saveCapture();
        return;
    }
    if (event->matches(QKeySequence::Redo)
        || (event->key() == Qt::Key_Z
            && event->modifiers().testFlag(Qt::ControlModifier)
            && event->modifiers().testFlag(Qt::ShiftModifier))) {
        redo();
        return;
    }
    if (event->matches(QKeySequence::Undo)) {
        undo();
        return;
    }
    if (event->key() == Qt::Key_Y && event->modifiers().testFlag(Qt::ControlModifier)) {
        redo();
        return;
    }

    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    if (event->modifiers().testFlag(Qt::ControlModifier)
        || event->modifiers().testFlag(Qt::AltModifier)
        || event->modifiers().testFlag(Qt::MetaModifier)) {
        QWidget::keyPressEvent(event);
        return;
    }

    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        finishCapture();
        return;
    case Qt::Key_V: setTool(Tool::Select); return;
    case Qt::Key_R: setTool(Tool::Rectangle); return;
    case Qt::Key_E: setTool(Tool::Ellipse); return;
    case Qt::Key_A: setTool(Tool::Arrow); return;
    case Qt::Key_F: setTool(Tool::Pen); return;
    case Qt::Key_M: setTool(Tool::Mosaic); return;
    case Qt::Key_T: setTool(Tool::Text); return;
    default: break;
    }
    QWidget::keyPressEvent(event);
}

bool ScreenshotOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == textEditor_ && textEditor_) {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                cancelTextEditor();
                setFocus(Qt::OtherFocusReason);
                return true;
            }
            if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
                commitTextEditor();
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            commitTextEditor();
            return false;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ScreenshotOverlay::leaveEvent(QEvent *event)
{
    mouseInside_ = false;
    update();
    QWidget::leaveEvent(event);
}

void ScreenshotOverlay::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    setFocus(Qt::ActiveWindowFocusReason);
    updateAutoWindow();   // 启动即识别光标下的窗口
}

void ScreenshotOverlay::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateToolbars();
}

void ScreenshotOverlay::closeEvent(QCloseEvent *event)
{
    cancelTextEditor();
    QWidget::closeEvent(event);
}

void ScreenshotOverlay::finishCapture()
{
    if (capturedEmitted_) return;
    commitTextEditor();
    const QImage image = renderedImage();
    if (image.isNull()) return;
    capturedEmitted_ = true;
    emit captured(image);
    close();
}

void ScreenshotOverlay::saveCapture()
{
    commitTextEditor();
    const QImage image = renderedImage();
    if (image.isNull()) return;
    QString path = QFileDialog::getSaveFileName(this, tr("保存截图"),
        defaultCapturePath(), tr("PNG 图像 (*.png)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".png");
    if (!image.save(path, "PNG"))
        QMessageBox::warning(this, tr("保存失败"), tr("无法写入所选文件。"));
}

void ScreenshotOverlay::pinCapture()
{
    commitTextEditor();
    const QImage image = renderedImage();
    if (image.isNull()) return;
    auto *pin = new ShotPinWindow(image, pixelScale_);
    pin->show();
    pin->raise();
    pin->activateWindow();
    close();
}
