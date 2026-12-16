#include "screenshot.h"

#include "themes.h"
#include "state.h"
#include "texttools.h"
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
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QtMath>

namespace {

constexpr int kHandleSize = 12;
constexpr int kMinimumSelection = 4;

qreal annotationWidth(int index)
{
    static const qreal widths[] = { 2.2, 4.0, 6.5 };
    return widths[qBound(0, index, 2)];
}

// 点到线段的距离，用于箭头 / 画笔的命中判断
qreal pointSegmentDistance(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const qreal length2 = QPointF::dotProduct(ab, ab);
    if (length2 < 1e-6) return QLineF(p, a).length();
    const qreal t = qBound<qreal>(0.0, QPointF::dotProduct(p - a, ab) / length2, 1.0);
    return QLineF(p, a + ab * t).length();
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

// 长截图期间的取景框：边框画在选区外侧 2px 内，选区内部完全透明，
// 这样既能看见正在截取的范围，又不会被抓屏拍进画面。
class LongShotFrameWindow : public QWidget
{
public:
    explicit LongShotFrameWindow(const QRect &globalRect, QWidget *parent = nullptr)
        : QWidget(parent)
    {
        static constexpr int kBorder = 2;
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint
                       | Qt::WindowStaysOnTopHint
                       | Qt::WindowTransparentForInput);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setGeometry(globalRect.adjusted(-kBorder, -kBorder, kBorder, kBorder));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        static constexpr int kBorder = 2;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);
        QPen pen(Accent::strong());
        pen.setWidth(kBorder);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(rect()).adjusted(kBorder / 2.0, kBorder / 2.0,
                                           -kBorder / 2.0, -kBorder / 2.0));
    }
};

// 长截图期间右侧的实时预览：显示已拼接的长图整体（等比缩放适配）
class LongShotPreviewWindow : public QWidget
{
public:
    explicit LongShotPreviewWindow(QWidget *parent = nullptr) : QWidget(parent)
    {
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint
                       | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        resize(kPad * 2 + kMaxWidth, kPad * 2 + 60);
    }

    void setPreview(const QImage &image)
    {
        image_ = image;
        if (image_.isNull()) return;
        const QSize target = image_.size().scaled(QSize(kMaxWidth, kMaxHeight),
                                                  Qt::KeepAspectRatio);
        resize(target.width() + kPad * 2, target.height() + kPad * 2);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF body = QRectF(rect()).adjusted(1, 1, -1, -1);
        p.setPen(QPen(QColor("#C9D3E2"), 1));
        p.setBrush(QColor(252, 253, 255, 245));
        p.drawRoundedRect(body, 8, 8);
        if (image_.isNull()) return;

        const QRectF area = body.adjusted(kPad, kPad, -kPad, -kPad);
        if (area.width() < 2 || area.height() < 2) return;
        const QImage scaled = image_.scaled(area.size().toSize(), Qt::KeepAspectRatio,
                                           Qt::FastTransformation);
        p.drawImage(QPointF(area.center().x() - scaled.width() / 2.0,
                            area.center().y() - scaled.height() / 2.0), scaled);
    }

private:
    static constexpr int kMaxWidth = 150;
    static constexpr int kMaxHeight = 420;
    static constexpr int kPad = 6;
    QImage image_;
};

enum class ShotIcon {
    Select, Rectangle, Ellipse, Arrow, Pen, Mosaic, Text,
    LongShot, Ocr, Translate,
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
        cursor << QPointF(c.x() - 6, c.y() - 8)
               << QPointF(c.x() + 5, c.y() + 0.5)
               << QPointF(c.x() + 0.5, c.y() + 1.5)
               << QPointF(c.x() + 3.5, c.y() + 6.5)
               << QPointF(c.x() + 0.5, c.y() + 8)
               << QPointF(c.x() - 2.5, c.y() + 3)
               << QPointF(c.x() - 6, c.y() + 6)
               << QPointF(c.x() - 6, c.y() - 8);
        // 纯填充、不描边：默认 1.75px 笔触会在填充外再勾一圈，让光标显得发粗
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPolygon(cursor);
        break;
    }
    case ShotIcon::Rectangle:
        p.drawRect(QRectF(c.x() - 7, c.y() - 5.5, 14, 11));
        break;
    case ShotIcon::Ellipse:
        p.drawEllipse(QRectF(c.x() - 7, c.y() - 5.5, 14, 11));
        break;
    case ShotIcon::Arrow:
        p.drawLine(QPointF(c.x() - 7, c.y() + 7), QPointF(c.x() + 7, c.y() - 7));
        p.drawLine(QPointF(c.x() + 7, c.y() - 7), QPointF(c.x() + 0.5, c.y() - 6));
        p.drawLine(QPointF(c.x() + 7, c.y() - 7), QPointF(c.x() + 6, c.y() - 0.5));
        break;
    case ShotIcon::Pen: {
        QPainterPath path;
        path.moveTo(c.x() - 7, c.y() + 3.5);
        path.cubicTo(c.x() - 4.4, c.y() - 6.1, c.x() - 0.9, c.y() + 6.1,
                     c.x() + 1.8, c.y() - 2.6);
        path.cubicTo(c.x() + 3.5, c.y() - 7.5, c.x() + 5.3, c.y() + 1.8,
                     c.x() + 7, c.y() - 4.4);
        p.setPen(QPen(color, 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        break;
    }
    case ShotIcon::Mosaic: {
        const qreal cell = 4.6;
        const qreal origin = -6.9;
        for (int y = 0; y < 3; ++y) {
            for (int x = 0; x < 3; ++x) {
                QColor shade = color;
                shade.setAlpha((x + y) % 2 ? 110 : 220);
                p.setPen(Qt::NoPen);
                p.setBrush(shade);
                p.fillRect(QRectF(c.x() + origin + x * cell, c.y() + origin + y * cell,
                                  cell, cell), shade);
            }
        }
        p.setPen(QPen(color, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(c.x() - 7, c.y() - 7, 14, 14));
        break;
    }
    case ShotIcon::Text: {
        QFont f = p.font();
        f.setPixelSize(16);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(c.x() - 7, c.y() - 8, 14, 16), Qt::AlignCenter,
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
        const qreal topY = c.y() - 5;
        const qreal botY = c.y() + 5;
        const qreal backX = c.x() - 4.5;            // 箭头背部中心 = 上边起点
        const qreal topLen = 6.5;                   // 上边长度
        const qreal bottomLen = 8.5;                // 下边长度（比上边略长）
        const qreal R = (botY - topY) / 2;          // 半圆半径
        const qreal midY = (topY + botY) / 2;
        const qreal midX = backX + topLen;          // 半圆圆心 x = 上/下边右端
        const qreal k = 0.5522847498 * R;           // 三次贝塞尔近似半圆弧常数
        const qreal bottomLeft = midX - bottomLen;  // 下边左端
        const qreal wing = 3.2;                     // 箭头翼长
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
        p.drawLine(QPointF(c.x(), c.y() - 7), QPointF(c.x(), c.y() + 2));
        p.drawLine(QPointF(c.x() - 3.5, c.y() - 1), QPointF(c.x(), c.y() + 2));
        p.drawLine(QPointF(c.x() + 3.5, c.y() - 1), QPointF(c.x(), c.y() + 2));
        p.drawRoundedRect(QRectF(c.x() - 7, c.y() + 3.5, 14, 5), 1.4, 1.4);
        break;
    case ShotIcon::LongShot: {
        // 竖向取景框：上下边实线、左右边虚线，中间上下双向箭头
        const qreal left = c.x() - 6;
        const qreal right = c.x() + 6;
        const qreal top = c.y() - 8;
        const qreal bottom = c.y() + 8;
        const qreal radius = 2.2;

        QPainterPath frame;
        frame.moveTo(left, top + radius);
        frame.quadTo(left, top, left + radius, top);
        frame.lineTo(right - radius, top);
        frame.quadTo(right, top, right, top + radius);
        frame.moveTo(right, bottom - radius);
        frame.quadTo(right, bottom, right - radius, bottom);
        frame.lineTo(left + radius, bottom);
        frame.quadTo(left, bottom, left, bottom - radius);
        p.drawPath(frame);

        // 左右两边画成虚线
        const qreal dashTop = top + radius + 1.3;
        const qreal dashBottom = bottom - radius - 1.3;
        const qreal span = (dashBottom - dashTop) / 3.0;
        for (int i = 0; i < 3; ++i) {
            const qreal y1 = dashTop + i * span;
            const qreal y2 = y1 + span * 0.6;
            p.drawLine(QPointF(left, y1), QPointF(left, y2));
            p.drawLine(QPointF(right, y1), QPointF(right, y2));
        }

        // 中间上下双向箭头
        p.drawLine(QPointF(c.x(), c.y() - 4), QPointF(c.x(), c.y() + 4));
        p.drawLine(QPointF(c.x() - 2.4, c.y() - 1.8), QPointF(c.x(), c.y() - 4));
        p.drawLine(QPointF(c.x() + 2.4, c.y() - 1.8), QPointF(c.x(), c.y() - 4));
        p.drawLine(QPointF(c.x() - 2.4, c.y() + 1.8), QPointF(c.x(), c.y() + 4));
        p.drawLine(QPointF(c.x() + 2.4, c.y() + 1.8), QPointF(c.x(), c.y() + 4));
        break;
    }
    case ShotIcon::Ocr: {
        // 取景框四角 + 两行文字
        const qreal halfW = 6.0;
        const qreal halfH = 7.0;
        const qreal arm = 3.0;
        // 左上
        p.drawLine(QPointF(c.x() - halfW, c.y() - halfH), QPointF(c.x() - halfW + arm, c.y() - halfH));
        p.drawLine(QPointF(c.x() - halfW, c.y() - halfH), QPointF(c.x() - halfW, c.y() - halfH + arm));
        // 右上
        p.drawLine(QPointF(c.x() + halfW, c.y() - halfH), QPointF(c.x() + halfW - arm, c.y() - halfH));
        p.drawLine(QPointF(c.x() + halfW, c.y() - halfH), QPointF(c.x() + halfW, c.y() - halfH + arm));
        // 左下
        p.drawLine(QPointF(c.x() - halfW, c.y() + halfH), QPointF(c.x() - halfW + arm, c.y() + halfH));
        p.drawLine(QPointF(c.x() - halfW, c.y() + halfH), QPointF(c.x() - halfW, c.y() + halfH - arm));
        // 右下
        p.drawLine(QPointF(c.x() + halfW, c.y() + halfH), QPointF(c.x() + halfW - arm, c.y() + halfH));
        p.drawLine(QPointF(c.x() + halfW, c.y() + halfH), QPointF(c.x() + halfW, c.y() + halfH - arm));
        // 文字行
        p.drawLine(QPointF(c.x() - 3, c.y() - 1), QPointF(c.x() + 3, c.y() - 1));
        p.drawLine(QPointF(c.x() - 3, c.y() + 2), QPointF(c.x() + 1.5, c.y() + 2));
        break;
    }
    case ShotIcon::Translate: {
        // 左侧字母 A + 右侧三行文字，表示语言互译
        p.drawLine(QPointF(c.x() - 6, c.y() + 5), QPointF(c.x() - 3.5, c.y() - 5));
        p.drawLine(QPointF(c.x() - 3.5, c.y() - 5), QPointF(c.x() - 1, c.y() + 5));
        p.drawLine(QPointF(c.x() - 5.2, c.y() + 1.2), QPointF(c.x() - 1.8, c.y() + 1.2));
        p.drawLine(QPointF(c.x() + 2, c.y() - 4.5), QPointF(c.x() + 6, c.y() - 4.5));
        p.drawLine(QPointF(c.x() + 2, c.y()), QPointF(c.x() + 6, c.y()));
        p.drawLine(QPointF(c.x() + 3.5, c.y() + 4.5), QPointF(c.x() + 6, c.y() + 4.5));
        break;
    }
    case ShotIcon::Pin: {
        p.save();
        p.translate(c);
        p.rotate(-35);
        QPolygonF head;
        head << QPointF(-5.5, -6.5) << QPointF(5.5, -6.5) << QPointF(3.6, -1)
             << QPointF(1.4, 1) << QPointF(-1.4, 1) << QPointF(-3.6, -1);
        p.drawPolygon(head);
        p.drawLine(QPointF(0, 1), QPointF(0, 8));
        p.drawLine(QPointF(-2.6, 8), QPointF(2.6, 8));
        p.restore();
        break;
    }
    case ShotIcon::Cancel:
        p.drawLine(QPointF(c.x() - 7, c.y() - 7), QPointF(c.x() + 7, c.y() + 7));
        p.drawLine(QPointF(c.x() + 7, c.y() - 7), QPointF(c.x() - 7, c.y() + 7));
        break;
    case ShotIcon::Done: {
        QPainterPath check;
        check.moveTo(c.x() - 6.5, c.y());
        check.lineTo(c.x() - 1.5, c.y() + 4.5);
        check.lineTo(c.x() + 7, c.y() - 5.5);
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

ScreenshotOverlay::ScreenshotOverlay(StateStore *store, QWidget *parent)
    : QWidget(parent)
{
    store_ = store;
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

    QAbstractButton *longShotButton = addButton(mainLayout, toolbar_, ShotIcon::LongShot,
        tr("长截图：滚动窗口自动拼接"), ShotButtonRole::Normal);
    QAbstractButton *ocrButton = addButton(mainLayout, toolbar_, ShotIcon::Ocr,
        tr("文字识别：识别选区内文字"), ShotButtonRole::Normal);
    QAbstractButton *translateButton = addButton(mainLayout, toolbar_, ShotIcon::Translate,
        tr("翻译：识别并翻译选区文字"), ShotButtonRole::Normal);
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
    connect(longShotButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::startLongShot);
    connect(ocrButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::startOcr);
    connect(translateButton, &QAbstractButton::clicked, this,
            &ScreenshotOverlay::startOcrAndTranslate);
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
    movingAnnotationIndex_ = -1;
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

QRectF ScreenshotOverlay::annotationBounds(const Annotation &annotation) const
{
    switch (annotation.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Mosaic:
        return annotation.rect.normalized();
    case Annotation::Type::Arrow:
        return QRectF(annotation.p1, annotation.p2).normalized();
    case Annotation::Type::Pen: {
        if (annotation.points.isEmpty()) return QRectF();
        QRectF bounds(annotation.points.constFirst(), QSizeF(0, 0));
        for (const QPointF &point : annotation.points)
            bounds = bounds.united(QRectF(point, QSizeF(0, 0)));
        return bounds;
    }
    case Annotation::Type::Text:
        return textAnnotationRect(annotation);
    }
    return QRectF();
}

int ScreenshotOverlay::annotationAt(const QPointF &pos, bool outlineOnly) const
{
    // 后绘制的覆盖在上层，从后往前找最上层命中的图形标注；文字由 textAnnotationAt 处理。
    // outlineOnly = true 时只命中描边（用于当前绘制工具下直接拖动同类标注，内部区域仍可绘制新标注）。
    for (int i = annotations_.size() - 1; i >= 0; --i) {
        const Annotation &a = annotations_.at(i);
        if (a.type == Annotation::Type::Text) continue;
        const qreal width = annotationWidth(a.widthIndex);
        const qreal tolerance = qMax<qreal>(6.0, width * 2.0 + 2.0);
        switch (a.type) {
        case Annotation::Type::Rectangle:
        case Annotation::Type::Mosaic: {
            const QRectF rect = a.rect.normalized();
            if (rect.width() < 1 || rect.height() < 1) break;
            const QRectF outer = rect.adjusted(-tolerance, -tolerance, tolerance, tolerance);
            if (!outer.contains(pos)) break;
            if (!outlineOnly) return i;
            const qreal inset = tolerance * 0.6;
            const QRectF inner = rect.adjusted(inset, inset, -inset, -inset);
            if (inner.width() <= 0 || inner.height() <= 0 || !inner.contains(pos)) return i;
            break;
        }
        case Annotation::Type::Ellipse: {
            const QRectF rect = a.rect.normalized();
            const qreal rx = rect.width() / 2.0;
            const qreal ry = rect.height() / 2.0;
            if (rx < 1 || ry < 1) break;
            auto inside = [&](qreal pad){
                const qreal ax = rx + pad;
                const qreal ay = ry + pad;
                if (ax <= 0.5 || ay <= 0.5) return false;
                const qreal dx = (pos.x() - rect.center().x()) / ax;
                const qreal dy = (pos.y() - rect.center().y()) / ay;
                return dx * dx + dy * dy <= 1.0;
            };
            if (!inside(tolerance)) break;
            if (!outlineOnly || !inside(-tolerance * 0.6)) return i;
            break;
        }
        case Annotation::Type::Arrow:
            if (QLineF(a.p1, a.p2).length() >= 1
                && pointSegmentDistance(pos, a.p1, a.p2) <= tolerance) return i;
            break;
        case Annotation::Type::Pen: {
            const QVector<QPointF> &points = a.points;
            if (points.size() == 1) {
                if (QLineF(pos, points.constFirst()).length() <= tolerance) return i;
            } else {
                for (int k = 1; k < points.size(); ++k) {
                    if (pointSegmentDistance(pos, points.at(k - 1), points.at(k))
                        <= tolerance) return i;
                }
            }
            break;
        }
        case Annotation::Type::Text:
            break;
        }
    }
    return -1;
}

bool ScreenshotOverlay::annotationMatchesTool(const Annotation &annotation) const
{
    switch (tool_) {
    case Tool::Rectangle: return annotation.type == Annotation::Type::Rectangle;
    case Tool::Ellipse:   return annotation.type == Annotation::Type::Ellipse;
    case Tool::Arrow:     return annotation.type == Annotation::Type::Arrow;
    case Tool::Pen:       return annotation.type == Annotation::Type::Pen;
    case Tool::Mosaic:    return annotation.type == Annotation::Type::Mosaic;
    case Tool::Select:
    case Tool::Text:      return false;
    }
    return false;
}

void ScreenshotOverlay::updateMovingAnnotation(const QPointF &pos)
{
    if (movingAnnotationIndex_ < 0 || movingAnnotationIndex_ >= annotations_.size()) return;
    QPointF delta = pos - annotationPressPoint_;
    // 限制在选区内：整个标注的包围盒不越出选区，避免移出后被导出裁剪掉。
    const QRectF bounds = annotationBounds(annotationBeforeMove_);
    if (!bounds.isNull()) {
        const qreal minX = selection_.left() - bounds.left();
        const qreal maxX = selection_.right() - bounds.right();
        const qreal minY = selection_.top() - bounds.top();
        const qreal maxY = selection_.bottom() - bounds.bottom();
        delta.setX(minX <= maxX ? qBound(minX, delta.x(), maxX) : 0.0);
        delta.setY(minY <= maxY ? qBound(minY, delta.y(), maxY) : 0.0);
    }
    annotations_[movingAnnotationIndex_] = translatedAnnotation(annotationBeforeMove_, delta);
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
    return selectionImage(true);
}

QImage ScreenshotOverlay::selectionImage(bool withAnnotations) const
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
    if (withAnnotations) {
        for (const Annotation &annotation : annotations_)
            drawAnnotation(p, annotation);
    }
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
            const int hit = annotationAt(pos);
            if (hit >= 0) {
                // 拖动已绘制的图形标注（矩形 / 椭圆 / 箭头 / 画笔 / 马赛克）
                operation_ = Operation::MoveAnnotation;
                movingAnnotationIndex_ = hit;
                annotationPressPoint_ = pos;
                annotationBeforeMove_ = annotations_.at(hit);
                redoAnnotations_.clear();
                updateUndoRedo();
                setCursor(Qt::ClosedHandCursor);
            } else {
                operation_ = Operation::MoveSelection;
                annotationsBeforeMove_ = annotations_;
                redoAnnotations_.clear();
                updateUndoRedo();
                setCursor(Qt::ClosedHandCursor);
            }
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
    // 当前绘制工具下，按住已有同类标注的描边也能直接拖动它；标注内部仍用于绘制新标注。
    const int outlineHit = annotationAt(pos, true);
    if (outlineHit >= 0 && annotationMatchesTool(annotations_.at(outlineHit))) {
        operation_ = Operation::MoveAnnotation;
        movingAnnotationIndex_ = outlineHit;
        annotationPressPoint_ = pos;
        annotationBeforeMove_ = annotations_.at(outlineHit);
        redoAnnotations_.clear();
        updateUndoRedo();
        setCursor(Qt::ClosedHandCursor);
        update();
        return;
    }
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
    case Operation::MoveAnnotation:
        updateMovingAnnotation(pos);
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
        } else if (tool_ != Tool::Text) {
            const int hit = annotationAt(pos, true);
            if (hit >= 0 && annotationMatchesTool(annotations_.at(hit)))
                setCursor(Qt::OpenHandCursor);
            else
                setCursor(Qt::CrossCursor);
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
    case Operation::MoveAnnotation:
        updateMovingAnnotation(event->position());
        operation_ = Operation::None;
        movingAnnotationIndex_ = -1;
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
    // 长截图期间蒙层已隐藏，Esc 交给控制条处理
    if (longShotBar_ && watched == longShotBar_ && event->type() == QEvent::KeyPress) {
        if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            cancelLongShot();
            return true;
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

// ---------------------------------------------------------------------
//  长截图与文字识别
// ---------------------------------------------------------------------

namespace {

constexpr int kLongShotMaxHeight = 20000;   // 拼接高度上限，避免内存失控

// 每行平均灰度：行投影特征，对水平方向的抗锯齿与轻微缩放不敏感
QVector<double> rowMeansOf(const QImage &gray)
{
    const int width = gray.width();
    const int height = gray.height();
    QVector<double> means(height, 0.0);
    const int colStep = qMax(1, width / 64);
    int samples = 0;
    for (int x = 0; x < width; x += colStep) ++samples;
    if (samples <= 0) return means;
    for (int y = 0; y < height; ++y) {
        const uchar *row = gray.constScanLine(y);
        double sum = 0.0;
        for (int x = 0; x < width; x += colStep) sum += row[x];
        means[y] = sum / samples;
    }
    return means;
}

// 模板放在 frame 第 y0 行时与原图的平均绝对差
double templateDiffAt(const QImage &grayFrame, const QImage &grayTemplate, int y0)
{
    const int height = grayTemplate.height();
    const int width = grayTemplate.width();
    if (y0 < 0 || y0 + height > grayFrame.height()) return 1e9;

    const int rowStep = qMax(1, height / 80);
    const int colStep = qMax(1, width / 48);
    double sum = 0.0;
    int count = 0;
    for (int i = 0; i < height; i += rowStep) {
        const uchar *rowTemplate = grayTemplate.constScanLine(i);
        const uchar *rowFrame = grayFrame.constScanLine(y0 + i);
        for (int x = 0; x < width; x += colStep) {
            sum += qAbs(int(rowTemplate[x]) - int(rowFrame[x]));
            ++count;
        }
    }
    return count > 0 ? sum / count : 1e9;
}

// 行投影代价：整体亮度起伏是否吻合（0 最好）
double meanProfileCost(const QVector<double> &tplMeans,
                       const QVector<double> &frameMeans, int y0)
{
    const int count = tplMeans.size();
    if (count <= 0 || y0 < 0 || y0 + count > frameMeans.size()) return 1.0;
    double sum = 0.0;
    for (int i = 0; i < count; ++i) sum += qAbs(tplMeans[i] - frameMeans[y0 + i]);
    return qMin(1.0, (sum / count) / 255.0);
}

// 行间梯度代价：只比较相邻行的亮度变化，抗整体明暗的微小漂移
double gradientProfileCost(const QVector<double> &tplMeans,
                           const QVector<double> &frameMeans, int y0)
{
    const int count = tplMeans.size();
    if (count < 2 || y0 < 0 || y0 + count > frameMeans.size()) return 1.0;
    double sum = 0.0;
    for (int i = 0; i + 1 < count; ++i) {
        const double tplStep = tplMeans[i + 1] - tplMeans[i];
        const double frameStep = frameMeans[y0 + i + 1] - frameMeans[y0 + i];
        sum += qAbs(tplStep - frameStep);
    }
    return qMin(1.0, (sum / (count - 1)) / 48.0);
}

// 多指标融合：像素差 + 行投影 + 行梯度加权，单一指标失手时其它指标兜底
double fusedMatchCost(const QImage &grayFrame, const QImage &grayTemplate,
                      const QVector<double> &tplMeans,
                      const QVector<double> &frameMeans, int y0)
{
    const double sad = templateDiffAt(grayFrame, grayTemplate, y0);
    if (sad > 1e8) return 1e9;   // 越界
    const double profile = meanProfileCost(tplMeans, frameMeans, y0);
    const double gradient = gradientProfileCost(tplMeans, frameMeans, y0);
    return 0.45 * (sad / 255.0) + 0.35 * profile + 0.20 * gradient;
}

// 在 frame 中查找模板（已拼接图的底部条带）的起始行；找不到返回 -1。
// 以已拼接长图为绝对锚点：只追加模板之后的新内容，避免误差累积。
int findTemplateY(const QImage &grayTemplate, const QImage &grayFrame)
{
    if (grayTemplate.isNull() || grayFrame.isNull()) return -1;
    if (grayTemplate.width() != grayFrame.width()) return -1;
    if (grayTemplate.height() < 40 || grayFrame.height() < grayTemplate.height()) return -1;

    // 模板过于平坦（纯色 / 空白）时无法可靠定位，宁愿这一帧不拼
    const QVector<double> tplMeans = rowMeansOf(grayTemplate);
    if (tplMeans.size() < 2) return -1;
    double mean = 0.0;
    for (double value : tplMeans) mean += value;
    mean /= tplMeans.size();
    double variance = 0.0;
    for (double value : tplMeans) variance += (value - mean) * (value - mean);
    variance /= tplMeans.size();
    if (variance < 3.0) return -1;

    const int width = grayTemplate.width();
    // 模板本身不高时不能缩放得太狠：缩放后行数太少会丢失区分度，导致误配
    int sampleWidth = qMin(160, width);
    const int minSmallRows = 40;
    if (grayTemplate.height() > 0) {
        const int needed = qCeil(qreal(minSmallRows) * width / grayTemplate.height());
        if (needed > sampleWidth) sampleWidth = qMin(width, needed);
    }
    const qreal scale = qreal(sampleWidth) / width;
    const int smallTH = qMax(1, qRound(grayTemplate.height() * scale));
    const int smallFH = qMax(1, qRound(grayFrame.height() * scale));
    const QImage smallTemplate = grayTemplate.scaled(sampleWidth, smallTH, Qt::IgnoreAspectRatio,
                                                     Qt::SmoothTransformation);
    const QImage smallFrame = grayFrame.scaled(sampleWidth, smallFH, Qt::IgnoreAspectRatio,
                                               Qt::SmoothTransformation);
    if (smallTH > smallFH) return -1;

    const int maxY = smallFH - smallTH;
    const int stepX = qMax(1, sampleWidth / 40);
    const int rowStep = qMax(1, smallTH / 60);

    // 粗搜：缩放图上逐位置求像素差，同时保留全部代价用于置信度判断
    QVector<double> coarseCosts(maxY + 1, 1e9);
    double bestCoarse = 1e9;
    int bestSmallY = -1;
    for (int y0 = maxY; y0 >= 0; --y0) {
        double sum = 0.0;
        int count = 0;
        for (int i = 0; i < smallTH; i += rowStep) {
            const uchar *rowTemplate = smallTemplate.constScanLine(i);
            const uchar *rowFrame = smallFrame.constScanLine(y0 + i);
            for (int x = 0; x < sampleWidth; x += stepX) {
                sum += qAbs(int(rowTemplate[x]) - int(rowFrame[x]));
                ++count;
            }
        }
        if (count == 0) continue;
        const double cost = sum / count;
        coarseCosts[y0] = cost;
        if (cost < bestCoarse - 0.2) {
            bestCoarse = cost;
            bestSmallY = y0;
        }
    }
    if (bestSmallY < 0 || bestCoarse > 16.0) return -1;

    // 置信度：最优位置必须明显优于其它位置，否则说明画面重复、判断不可靠
    double secondCoarse = 1e9;
    for (int y0 = 0; y0 <= maxY; ++y0) {
        if (qAbs(y0 - bestSmallY) <= 2) continue;
        if (coarseCosts[y0] < secondCoarse) secondCoarse = coarseCosts[y0];
    }
    if (secondCoarse < 1e9) {
        const double peakRatio = secondCoarse / qMax(0.5, bestCoarse);
        if (peakRatio < 1.25) return -1;
    }

    const qreal scaleY = qreal(smallFH) / grayFrame.height();
    const int guess = qRound(bestSmallY / (scaleY > 0 ? scaleY : 1.0));
    const int radius = qMax(4, qRound(2.0 / (scaleY > 0 ? scaleY : 1.0)));
    const QVector<double> frameMeans = rowMeansOf(grayFrame);

    int bestY = -1;
    double bestExact = 1e9;
    const int upper = grayFrame.height() - grayTemplate.height();
    for (int y0 = qMax(0, guess - radius); y0 <= qMin(upper, guess + radius); ++y0) {
        const double cost = fusedMatchCost(grayFrame, grayTemplate, tplMeans, frameMeans, y0);
        // 并列时保留更靠下的位置：重叠更多、追加更少，绝不重复拼接
        if (cost <= bestExact) {
            bestExact = cost;
            bestY = y0;
        }
    }
    if (bestY < 0 || bestExact > 0.24) return -1;
    return bestY;
}

// 轻量变化检测：只比较缩放后的灰度图，画面没动时直接跳过昂贵匹配
bool framesDiffer(const QImage &a, const QImage &b)
{
    if (a.isNull() || b.isNull() || a.size() != b.size()) return true;
    const int width = qMax(1, a.width() / 8);
    const int height = qMax(1, a.height() / 8);
    const QImage smallA = a.scaled(width, height, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                              .convertToFormat(QImage::Format_Grayscale8);
    const QImage smallB = b.scaled(width, height, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                              .convertToFormat(QImage::Format_Grayscale8);
    if (smallA.isNull() || smallB.isNull()) return true;

    double sum = 0.0;
    int count = 0;
    for (int y = 0; y < height; ++y) {
        const uchar *rowA = smallA.constScanLine(y);
        const uchar *rowB = smallB.constScanLine(y);
        for (int x = 0; x < width; ++x) {
            sum += qAbs(int(rowA[x]) - int(rowB[x]));
            ++count;
        }
    }
    return count > 0 && (sum / count) > 0.8;
}

} // namespace

QImage ScreenshotOverlay::grabRegion(const QRect &globalLogical) const
{
    if (globalLogical.isEmpty()) return QImage();
    QImage result(qMax(1, qRound(globalLogical.width() * pixelScale_)),
                  qMax(1, qRound(globalLogical.height() * pixelScale_)),
                  QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::black);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (QScreen *screen : QGuiApplication::screens()) {
        if (!screen) continue;
        const QRect geometry = screen->geometry();
        const QRect inter = geometry.intersected(globalLogical);
        if (inter.isEmpty()) continue;
        const QPixmap pixmap = screen->grabWindow(0);
        if (pixmap.isNull()) continue;
        const QImage image = pixmap.toImage();
        const qreal ratio = image.devicePixelRatio() > 0 ? image.devicePixelRatio() : 1.0;
        const QRectF target((inter.left() - globalLogical.left()) * pixelScale_,
                            (inter.top() - globalLogical.top()) * pixelScale_,
                            inter.width() * pixelScale_,
                            inter.height() * pixelScale_);
        const QRectF source((inter.left() - geometry.left()) * ratio,
                            (inter.top() - geometry.top()) * ratio,
                            inter.width() * ratio,
                            inter.height() * ratio);
        painter.drawImage(target, image, source);
    }
    return result;
}

void ScreenshotOverlay::buildLongShotBar()
{
    if (longShotBar_) return;

    longShotBar_ = new QWidget(nullptr,
        Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    longShotBar_->setAttribute(Qt::WA_StyledBackground, true);
    longShotBar_->setStyleSheet(QStringLiteral(
        "QWidget{background:#FCFDFF;border:1px solid #D8DEE8;border-radius:9px;}"
        "QLabel{font-size:13px;color:#33405A;border:none;}"
        "QPushButton{background:#FFFFFF;border:1px solid #DCE2EC;border-radius:7px;"
        "padding:4px 14px;color:#33405A;font-size:13px;}"
        "QPushButton:hover{border-color:#BFC9DA;}"));
    longShotBar_->setFocusPolicy(Qt::StrongFocus);
    longShotBar_->installEventFilter(this);

    auto *layout = new QHBoxLayout(longShotBar_);
    layout->setContentsMargins(14, 8, 12, 8);
    layout->setSpacing(10);

    longShotStatus_ = new QLabel(tr("滚动截图中：请用滚轮上下滚动窗口"), longShotBar_);
    layout->addWidget(longShotStatus_);

    auto *doneBtn = new QPushButton(tr("完成"), longShotBar_);
    doneBtn->setCursor(Qt::PointingHandCursor);
    auto *cancelBtn = new QPushButton(tr("取消"), longShotBar_);
    cancelBtn->setCursor(Qt::PointingHandCursor);
    layout->addWidget(doneBtn);
    layout->addWidget(cancelBtn);

    connect(doneBtn, &QPushButton::clicked, this, &ScreenshotOverlay::finishLongShot);
    connect(cancelBtn, &QPushButton::clicked, this, &ScreenshotOverlay::cancelLongShot);

    longShotBar_->adjustSize();
    const QSize barSize = longShotBar_->sizeHint();

    QScreen *screen = QGuiApplication::screenAt(longShotGlobal_.center());
    if (!screen) screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);

    int x = longShotGlobal_.center().x() - barSize.width() / 2;
    x = qBound(avail.left() + 8, x, qMax(avail.left() + 8, avail.right() - barSize.width() - 8));
    int y = longShotGlobal_.bottom() + 14;
    if (y + barSize.height() > avail.bottom())
        y = longShotGlobal_.top() - barSize.height() - 14;
    y = qBound(avail.top() + 8, y,
               qMax(avail.top() + 8, avail.bottom() - barSize.height() - 8));
    longShotBar_->move(x, y);
}

void ScreenshotOverlay::updateLongShotPreview()
{
    if (!longShotPreview_) return;
    auto *preview = static_cast<LongShotPreviewWindow *>(longShotPreview_);
    preview->setPreview(longShotImage_);

    const QSize size = preview->size();
    QScreen *screen = QGuiApplication::screenAt(longShotGlobal_.center());
    if (!screen) screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);

    // 优先放在选区右侧，空间不足时放左侧
    int x = longShotGlobal_.right() + 16;
    if (x + size.width() > avail.right() - 8)
        x = longShotGlobal_.left() - size.width() - 16;
    x = qBound(avail.left() + 8, x,
               qMax(avail.left() + 8, avail.right() - size.width() - 8));

    int y = longShotGlobal_.top();
    y = qBound(avail.top() + 8, y,
               qMax(avail.top() + 8, avail.bottom() - size.height() - 8));

    const QRect previewRect(x, y, size.width(), size.height());
    if (previewRect.intersects(longShotGlobal_)) {
        // 选区几乎占满屏幕时无处安放：隐藏，避免被拍进长图
        preview->hide();
        return;
    }
    preview->move(x, y);
    preview->show();
    preview->raise();
}

void ScreenshotOverlay::startLongShot()
{
    if (longShotActive_ || !hasSelection()) return;
    commitTextEditor();

    longShotGlobal_ = selection_.translated(virtualGeometry_.topLeft());
    // 首帧取打开截图时抓到的原始画面（不含蒙层与标注）
    longShotImage_ = selectionImage(false);
    if (longShotImage_.isNull()) return;
    longShotLast_ = longShotImage_;

    longShotActive_ = true;
    hide();                    // 隐藏蒙层，后续抓帧才能拿到真实画面

    // 蒙层隐藏后单独显示取景框，让用户仍能看见正在截取的范围
    longShotFrame_ = new LongShotFrameWindow(longShotGlobal_);
    longShotFrame_->show();
    longShotFrame_->raise();

    buildLongShotBar();
    longShotBar_->show();
    longShotBar_->raise();
    longShotBar_->activateWindow();
    longShotBar_->setFocus();

    // 右侧实时预览：显示已拼接的长图整体
    longShotPreview_ = new LongShotPreviewWindow();
    updateLongShotPreview();
    longShotBar_->raise();

    longShotTimer_ = new QTimer(this);
    connect(longShotTimer_, &QTimer::timeout, this, &ScreenshotOverlay::appendLongShotFrame);
    longShotTimer_->start(80);
}

void ScreenshotOverlay::appendLongShotFrame()
{
    if (!longShotActive_) return;

    // 控制条若与选区重叠会被拍进画面，抓帧前临时隐藏
    bool hidBar = false;
    if (longShotBar_ && longShotBar_->isVisible()
        && longShotBar_->frameGeometry().intersects(longShotGlobal_)) {
        longShotBar_->hide();
        hidBar = true;
    }
    const QImage frame = grabRegion(longShotGlobal_);
    if (hidBar) longShotBar_->show();
    if (frame.isNull() || longShotImage_.isNull()) return;
    if (frame.width() != longShotImage_.width()) return;   // 缩放变化，放弃该帧

    // 画面未变化（用户还没滚动）时直接跳过，不做昂贵匹配
    if (!longShotLast_.isNull() && longShotLast_.size() == frame.size()
        && !framesDiffer(longShotLast_, frame)) {
        return;
    }

    // 以已拼接图为绝对锚点定位。滚动越快，单帧位移越大，越需要更小的模板
    // 来覆盖更大的位移：依次尝试 45% / 30% / 20% 高度的底部条带。
    // 全部失败就放弃这一帧——宁可缺一小段，也绝不错位。
    const QImage grayFrame = frame.convertToFormat(QImage::Format_Grayscale8);
    int matchedY = -1;
    int templateHeight = 0;
    for (int percent : {45, 30, 20}) {
        const int height = qMin(longShotImage_.height(),
                                qRound(frame.height() * percent / 100.0));
        if (height < 60) continue;
        const QImage grayTemplate =
            longShotImage_.copy(0, longShotImage_.height() - height,
                                longShotImage_.width(), height)
                .convertToFormat(QImage::Format_Grayscale8);
        const int y0 = findTemplateY(grayTemplate, grayFrame);
        if (y0 >= 0) {
            // 模板顶到帧顶：真实滚动量可能超出该模板的可测上限，
            // 结果会被钳制成「帧高 - 模板高」，换更小的模板继续尝试
            if (y0 <= 2 && percent > 20) continue;
            matchedY = y0;
            templateHeight = height;
            break;
        }
    }

    longShotLast_ = frame;
    if (matchedY < 0) return;

    const int newTop = matchedY + templateHeight;
    if (newTop >= frame.height()) return;   // 画面没有新内容
    int addRows = frame.height() - newTop;

    addRows = qMin(addRows, frame.height());
    if (longShotImage_.height() + addRows > kLongShotMaxHeight) {
        finishLongShot();
        return;
    }

    QImage merged(longShotImage_.width(),
                  longShotImage_.height() + addRows,
                  QImage::Format_ARGB32_Premultiplied);
    merged.fill(Qt::black);
    QPainter painter(&merged);
    painter.drawImage(0, 0, longShotImage_);
    painter.drawImage(0, longShotImage_.height(), frame,
                      0, frame.height() - addRows, merged.width(), addRows);
    painter.end();
    longShotImage_ = merged;
    updateLongShotPreview();

    if (longShotStatus_) {
        longShotStatus_->setText(tr("已拼接 %1 像素，滚动到底后点「完成」")
                                     .arg(longShotImage_.height()));
    }
}

void ScreenshotOverlay::finishLongShot()
{
    if (!longShotActive_) return;
    longShotActive_ = false;

    if (longShotTimer_) {
        longShotTimer_->stop();
        longShotTimer_->deleteLater();
        longShotTimer_ = nullptr;
    }
    if (longShotBar_) {
        longShotBar_->removeEventFilter(this);
        longShotBar_->hide();
        longShotBar_->deleteLater();
        longShotBar_ = nullptr;
    }
    if (longShotFrame_) {
        longShotFrame_->hide();
        longShotFrame_->deleteLater();
        longShotFrame_ = nullptr;
    }
    if (longShotPreview_) {
        longShotPreview_->hide();
        longShotPreview_->deleteLater();
        longShotPreview_ = nullptr;
    }
    longShotStatus_ = nullptr;
    longShotLast_ = QImage();

    const QImage result = longShotImage_;
    longShotImage_ = QImage();
    if (!result.isNull() && !capturedEmitted_) {
        capturedEmitted_ = true;
        emit captured(result);
    }
    close();
}

void ScreenshotOverlay::cancelLongShot()
{
    if (!longShotActive_) return;
    longShotActive_ = false;

    if (longShotTimer_) {
        longShotTimer_->stop();
        longShotTimer_->deleteLater();
        longShotTimer_ = nullptr;
    }
    if (longShotBar_) {
        longShotBar_->removeEventFilter(this);
        longShotBar_->hide();
        longShotBar_->deleteLater();
        longShotBar_ = nullptr;
    }
    if (longShotFrame_) {
        longShotFrame_->hide();
        longShotFrame_->deleteLater();
        longShotFrame_ = nullptr;
    }
    if (longShotPreview_) {
        longShotPreview_->hide();
        longShotPreview_->deleteLater();
        longShotPreview_ = nullptr;
    }
    longShotStatus_ = nullptr;
    longShotImage_ = QImage();
    longShotLast_ = QImage();
    close();
}

void ScreenshotOverlay::startOcrAndTranslate()
{
    if (!hasSelection()) return;
    commitTextEditor();

    // 与识别一致：用不含标注的原图，避免箭头、马赛克干扰
    const QImage image = selectionImage(false);
    if (image.isNull()) return;

    if (!textTools_) {
        textTools_ = new TextToolsWindow(store_);
        textTools_->setAttribute(Qt::WA_DeleteOnClose);
        connect(textTools_, &QObject::destroyed, this, [this]{ textTools_ = nullptr; });
    }
    textTools_->beginOcrAndTranslate(image, store_ ? store_->state.ocrLanguage : 0);
    textTools_->showNear(selection_.translated(virtualGeometry_.topLeft()));
}

void ScreenshotOverlay::startOcr()
{
    if (!hasSelection()) return;
    commitTextEditor();

    // 用不含标注的原图识别，避免箭头、马赛克干扰识别结果
    const QImage image = selectionImage(false);
    if (image.isNull()) return;

    if (!textTools_) {
        textTools_ = new TextToolsWindow(store_);
        textTools_->setAttribute(Qt::WA_DeleteOnClose);
        connect(textTools_, &QObject::destroyed, this, [this]{ textTools_ = nullptr; });
    }
    textTools_->beginOcr(image, store_ ? store_->state.ocrLanguage : 0);
    textTools_->showNear(selection_.translated(virtualGeometry_.topLeft()));
}
