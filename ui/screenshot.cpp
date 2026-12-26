#include "screenshot.h"

#include "themes.h"
#include "state.h"
#include "scrollstitcher.h"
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
#include <QDialog>
#include <QDir>
#include <QEnterEvent>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPointer>
#include <QPolygonF>
#include <QPushButton>
#include <QResizeEvent>
#include <QRunnable>
#include <QScreen>
#include <QSettings>
#include <QShowEvent>
#include <QStandardPaths>
#include <QStackedWidget>
#include <QStringList>
#include <QTimer>
#include <QThreadPool>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>
#include <functional>
#include "dialog.h"

namespace {

constexpr int kHandleSize = 12;
constexpr int kMinimumSelection = 4;
constexpr qreal kMosaicBrushSize = 28.0;
constexpr qreal kStickerDefaultSize = 112.0;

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

QRectF pointListBounds(const QVector<QPointF> &points)
{
    if (points.isEmpty()) return QRectF();
    qreal minX = points.constFirst().x();
    qreal maxX = minX;
    qreal minY = points.constFirst().y();
    qreal maxY = minY;
    for (const QPointF &point : points) {
        minX = qMin(minX, point.x());
        maxX = qMax(maxX, point.x());
        minY = qMin(minY, point.y());
        maxY = qMax(maxY, point.y());
    }
    return QRectF(minX, minY, maxX - minX, maxY - minY);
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

QRectF stickerPlacementRect(const QImage &image, const QRect &selection,
                            const QPointF &centerPos)
{
    if (image.isNull() || selection.width() < kMinimumSelection
        || selection.height() < kMinimumSelection) return QRectF();
    const qreal maxSide = qMin(kStickerDefaultSize,
                               qreal(qMin(selection.width() - 4, selection.height() - 4)));
    if (maxSide < 2) return QRectF();
    const qreal factor = qMin(maxSide / image.width(), maxSide / image.height());
    const qreal w = image.width() * factor;
    const qreal h = image.height() * factor;
    const qreal x = qBound<qreal>(selection.left(), centerPos.x() - w / 2.0,
                                  qMax<qreal>(selection.left(),
                                               selection.right() - w + 1.0));
    const qreal y = qBound<qreal>(selection.top(), centerPos.y() - h / 2.0,
                                  qMax<qreal>(selection.top(),
                                               selection.bottom() - h + 1.0));
    return QRectF(x, y, w, h);
}

QPointF rotatedPoint(const QPointF &point, const QPointF &center, qreal degrees)
{
    if (qAbs(degrees) < 0.0001) return point;
    const qreal radians = qDegreesToRadians(degrees);
    const qreal c = qCos(radians);
    const qreal s = qSin(radians);
    const QPointF delta = point - center;
    return center + QPointF(delta.x() * c - delta.y() * s,
                            delta.x() * s + delta.y() * c);
}

// 将桌面原图的局部区域转换为指定马赛克 / 模糊效果，输出尺寸与 source 相同。
QImage mosaickedImage(const QImage &source, int effectIndex, qreal pixelScale)
{
    if (source.isNull()) return QImage();
    const QImage input = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = input.width();
    const int h = input.height();
    const qreal scale = qMax<qreal>(1.0, pixelScale);

    if (effectIndex == 6) {   // 全黑
        QImage out(input.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::black);
        return out;
    }

    if (effectIndex == 2) {   // 模糊：缩小采样再平滑放大
        const int denom = qMax(4, qRound(12.0 * scale));
        const QSize low(qMax(1, w / denom), qMax(1, h / denom));
        QImage blurred = input.scaled(low, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        return blurred.scaled(input.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    if (effectIndex <= 1) {   // 小格 / 大格像素化
        const qreal logicalBlock = effectIndex == 0 ? 5.0 : 8.0;
        const int block = qMax(3, qRound(logicalBlock * scale));
        const QSize small((w + block - 1) / block, (h + block - 1) / block);
        const QImage tiny = input.scaled(small, Qt::IgnoreAspectRatio,
                                         Qt::FastTransformation);
        return tiny.scaled(input.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }

    QImage out(input.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing, true);

    if (effectIndex == 3) {   // 波点
        const int block = qMax(5, qRound(10.0 * scale));
        const int cols = (w + block - 1) / block;
        const int rows = (h + block - 1) / block;
        const QImage sample = input.scaled(cols, rows, Qt::IgnoreAspectRatio,
                                           Qt::SmoothTransformation);
        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < cols; ++col) {
                const QRectF cell(col * block, row * block,
                                  qMin(block, w - col * block),
                                  qMin(block, h - row * block));
                const QColor c = sample.pixelColor(col, row).toRgb();
                painter.fillRect(cell, c.darker(155));
                const qreal diameter = qMax<qreal>(2.0, block * 0.72);
                painter.setPen(Qt::NoPen);
                painter.setBrush(c.lighter(108));
                painter.drawEllipse(cell.center(), diameter / 2.0, diameter / 2.0);
            }
        }
        return out;
    }

    if (effectIndex == 4) {   // 晶体切面
        const int block = qMax(6, qRound(13.0 * scale));
        const int cols = (w + block - 1) / block;
        const int rows = (h + block - 1) / block;
        const QImage sample = input.scaled(cols, rows, Qt::IgnoreAspectRatio,
                                           Qt::SmoothTransformation);
        const qreal edgeWidth = qMax<qreal>(0.75, 0.75 * scale);
        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < cols; ++col) {
                const QRectF cell(col * block, row * block,
                                  qMin(block, w - col * block),
                                  qMin(block, h - row * block));
                const QColor c = sample.pixelColor(col, row).toRgb();
                const QPointF center = cell.center();
                const QPointF tl = cell.topLeft();
                const QPointF tr = cell.topRight();
                const QPointF br = cell.bottomRight();
                const QPointF bl = cell.bottomLeft();
                painter.setPen(Qt::NoPen);
                QPolygonF polygon;
                polygon << tl << tr << center;
                painter.setBrush(c.lighter(122));
                painter.drawPolygon(polygon);
                polygon.clear();
                polygon << tr << br << center;
                painter.setBrush(c.darker(132));
                painter.drawPolygon(polygon);
                polygon.clear();
                polygon << br << bl << center;
                painter.setBrush(c.darker(112));
                painter.drawPolygon(polygon);
                polygon.clear();
                polygon << bl << tl << center;
                painter.setBrush(c.lighter(110));
                painter.drawPolygon(polygon);
                painter.setPen(QPen(c.darker(190), edgeWidth));
                painter.drawLine(tl, tr);
                painter.drawLine(tr, br);
                painter.drawLine(br, bl);
                painter.drawLine(bl, tl);
            }
        }
        return out;
    }

    // 砖纹：错缝排列，并保留清晰的灰缝
    const int brickW = qMax(8, qRound(22.0 * scale));
    const int brickH = qMax(5, qRound(10.0 * scale));
    const int sourceCols = qMax(1, w / qMax(4, qRound(8.0 * scale)));
    const int sourceRows = qMax(1, h / qMax(4, qRound(8.0 * scale)));
    const QImage sample = input.scaled(sourceCols, sourceRows, Qt::IgnoreAspectRatio,
                                       Qt::SmoothTransformation);
    const qreal mortarWidth = qMax<qreal>(1.0, scale);
    for (int row = 0, y = 0; y < h; ++row, y += brickH) {
        const int offset = row % 2 ? brickW / 2 : 0;
        for (int x = -offset; x < w; x += brickW) {
            const int left = qMax(0, x);
            const int right = qMin(w, x + brickW);
            const int bottom = qMin(h, y + brickH);
            if (right <= left || bottom <= y) continue;
            const QRectF cell(left, y, right - left, bottom - y);
            const int sx = qBound(0, qRound((left + right) * 0.5
                                            / qMax(1, w) * sample.width()),
                                  sample.width() - 1);
            const int sy = qBound(0, qRound(qreal(y) / qMax(1, h) * sample.height()),
                                  sample.height() - 1);
            const QColor c = sample.pixelColor(sx, sy).toRgb();
            painter.fillRect(cell, c.darker(108));
            painter.setPen(QPen(c.darker(195), mortarWidth));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(cell.adjusted(mortarWidth / 2.0, mortarWidth / 2.0,
                                           -mortarWidth / 2.0, -mortarWidth / 2.0));
        }
    }
    return out;
}

QImage builtInStickerImage(int kind)
{
    QImage image(512, 512, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(4.0, 4.0);

    auto faceDots = [&](const QColor &color, qreal y,
                        qreal leftX = 47.0, qreal rightX = 81.0) {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(leftX, y), 4.2, 6.0);
        p.drawEllipse(QPointF(rightX, y), 4.2, 6.0);
    };
    auto smile = [&](const QColor &color, const QRectF &rect, qreal width = 4.0) {
        p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(rect, 205 * 16, 130 * 16);
    };

    switch (kind) {
    case 0: {   // 心动
        QPainterPath heart;
        heart.moveTo(64, 108);
        heart.cubicTo(51, 94, 18, 72, 18, 45);
        heart.cubicTo(18, 26, 34, 17, 49, 21);
        heart.cubicTo(56, 23, 62, 28, 64, 35);
        heart.cubicTo(67, 28, 73, 23, 80, 21);
        heart.cubicTo(95, 17, 111, 26, 111, 45);
        heart.cubicTo(111, 72, 79, 94, 64, 108);
        p.setPen(QPen(QColor("#4B3342"), 4.5));
        p.setBrush(QColor("#FF5D86"));
        p.drawPath(heart);
        faceDots(QColor("#292833"), 56);
        smile(QColor("#292833"), QRectF(45, 56, 38, 28), 3.6);
        p.setPen(QPen(QColor("#FFD5DF"), 4.0, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(30, 28, 23, 24), 115 * 16, 70 * 16);
        break;
    }
    case 1: {   // 小星星
        QPolygonF star;
        constexpr qreal pi = 3.14159265358979323846;
        for (int i = 0; i < 10; ++i) {
            const qreal radius = i % 2 ? 27.0 : 51.0;
            const qreal angle = -pi / 2.0 + i * pi / 5.0;
            star << QPointF(64 + radius * qCos(angle),
                            64 + radius * qSin(angle));
        }
        p.setPen(QPen(QColor("#6A4A18"), 4.0, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#FFD34E"));
        p.drawPolygon(star);
        faceDots(QColor("#4D3516"), 62, 49, 79);
        smile(QColor("#4D3516"), QRectF(48, 64, 32, 19), 3.2);
        break;
    }
    case 2: {   // 棉花糖
        QPainterPath ghost;
        ghost.moveTo(29, 96);
        ghost.cubicTo(25, 76, 23, 54, 31, 37);
        ghost.cubicTo(40, 19, 55, 13, 67, 14);
        ghost.cubicTo(86, 15, 101, 33, 102, 58);
        ghost.cubicTo(103, 73, 100, 88, 98, 98);
        ghost.cubicTo(88, 108, 81, 89, 71, 99);
        ghost.cubicTo(61, 109, 53, 89, 43, 100);
        ghost.cubicTo(38, 105, 34, 103, 29, 96);
        p.setPen(QPen(QColor("#67649B"), 4.2, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#D9DBFF"));
        p.drawPath(ghost);
        faceDots(QColor("#33314E"), 56, 46, 80);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FF9DBA"));
        p.drawEllipse(QPointF(37, 67), 7, 4);
        p.drawEllipse(QPointF(91, 67), 7, 4);
        p.setBrush(QColor("#4B456A"));
        p.drawEllipse(QPointF(64, 75), 6, 7);
        break;
    }
    case 3: {   // 墨镜酷仔
        p.setPen(QPen(QColor("#6F5B23"), 4.0));
        p.setBrush(QColor("#FFD552"));
        p.drawEllipse(QRectF(16, 16, 96, 96));
        p.setPen(QPen(QColor("#292833"), 5.0, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#343640"));
        p.drawRoundedRect(QRectF(28, 48, 32, 21), 9, 9);
        p.drawRoundedRect(QRectF(68, 48, 32, 21), 9, 9);
        p.drawLine(QPointF(60, 55), QPointF(68, 55));
        p.drawLine(QPointF(28, 55), QPointF(20, 51));
        p.drawLine(QPointF(100, 55), QPointF(108, 51));
        p.setPen(QPen(QColor("#FFFFFF"), 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(36, 54), QPointF(45, 54));
        p.drawLine(QPointF(76, 54), QPointF(85, 54));
        smile(QColor("#6F5B23"), QRectF(46, 70, 36, 24), 3.5);
        break;
    }
    case 4: {   // 闪电
        p.setPen(QPen(QColor("#292E63"), 4.0));
        p.setBrush(QColor("#3D4382"));
        p.drawEllipse(QRectF(14, 14, 100, 100));
        QPolygonF bolt;
        bolt << QPointF(70, 19) << QPointF(39, 66) << QPointF(62, 66)
             << QPointF(54, 108) << QPointF(91, 53) << QPointF(68, 53);
        p.setPen(QPen(QColor("#6B4D13"), 3.0, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#FFD94E"));
        p.drawPolygon(bolt);
        p.setPen(QPen(QColor(255, 255, 255, 170), 2.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(90, 49), QPointF(99, 49));
        p.drawLine(QPointF(94.5, 44.5), QPointF(94.5, 53.5));
        break;
    }
    case 5: {   // 神秘特工
        p.setPen(QPen(QColor("#1D243F"), 4.0));
        p.setBrush(QColor("#252B44"));
        p.drawEllipse(QRectF(15, 15, 98, 98));
        p.setPen(QPen(QColor("#E2A68D"), 3.2));
        p.setBrush(QColor("#F7BE9B"));
        p.drawRoundedRect(QRectF(31, 48, 66, 27), 11, 11);
        p.setPen(QPen(QColor("#4C2D2B"), 3.2, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#2D2730"));
        p.drawEllipse(QPointF(49, 62), 3.2, 4.2);
        p.drawEllipse(QPointF(79, 62), 3.2, 4.2);
        p.drawLine(QPointF(41, 54), QPointF(54, 57));
        p.drawLine(QPointF(87, 54), QPointF(74, 57));
        p.setPen(QPen(QColor("#F7BE9B"), 3.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(48, 83), QPointF(80, 83));
        break;
    }
    case 6: {   // 橘子猫
        QPolygonF ears;
        ears << QPointF(30, 51) << QPointF(28, 22) << QPointF(49, 39);
        p.setPen(QPen(QColor("#71451E"), 3.8, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#F6A63D"));
        p.drawPolygon(ears);
        ears.clear();
        ears << QPointF(98, 51) << QPointF(100, 22) << QPointF(79, 39);
        p.drawPolygon(ears);
        p.setBrush(QColor("#F7AC42"));
        p.drawEllipse(QRectF(24, 31, 80, 79));
        p.setPen(QPen(QColor("#A45C1D"), 3.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(53, 35), QPointF(55, 43));
        p.drawLine(QPointF(64, 33), QPointF(64, 42));
        p.drawLine(QPointF(75, 35), QPointF(73, 43));
        faceDots(QColor("#432C23"), 63, 47, 81);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#492D27"));
        QPolygonF nose;
        nose << QPointF(60, 71) << QPointF(68, 71) << QPointF(64, 76);
        p.drawPolygon(nose);
        p.setPen(QPen(QColor("#5B382A"), 2.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(64, 76), QPointF(64, 82));
        p.drawArc(QRectF(54, 76, 10, 9), 190 * 16, 160 * 16);
        p.drawArc(QRectF(64, 76, 10, 9), 190 * 16, 160 * 16);
        break;
    }
    case 7: {   // 糯米兔
        p.setPen(QPen(QColor("#6B5668"), 4.0));
        p.setBrush(QColor("#F8F5FC"));
        p.drawRoundedRect(QRectF(34, 14, 20, 48), 10, 10);
        p.drawRoundedRect(QRectF(74, 14, 20, 48), 10, 10);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#F3C7DA"));
        p.drawRoundedRect(QRectF(39, 20, 10, 32), 5, 5);
        p.drawRoundedRect(QRectF(79, 20, 10, 32), 5, 5);
        p.setPen(QPen(QColor("#6B5668"), 4.0));
        p.setBrush(QColor("#F8F5FC"));
        p.drawEllipse(QRectF(21, 45, 86, 66));
        faceDots(QColor("#39313E"), 72, 47, 81);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#E986A5"));
        p.drawEllipse(QPointF(64, 81), 5, 4);
        p.drawEllipse(QPointF(36, 82), 7, 4);
        p.drawEllipse(QPointF(92, 82), 7, 4);
        p.setPen(QPen(QColor("#5B4656"), 2.8, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(54, 82, 20, 14), 205 * 16, 130 * 16);
        break;
    }
    case 8: {   // 小棕熊
        p.setPen(QPen(QColor("#6E4529"), 4.0));
        p.setBrush(QColor("#B97846"));
        p.drawEllipse(QPointF(34, 38), 18, 18);
        p.drawEllipse(QPointF(94, 38), 18, 18);
        p.drawEllipse(QRectF(20, 31, 88, 81));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#D89B67"));
        p.drawEllipse(QPointF(34, 40), 10, 10);
        p.drawEllipse(QPointF(94, 40), 10, 10);
        p.setBrush(QColor("#E8C4A2"));
        p.drawEllipse(QRectF(43, 66, 42, 32));
        faceDots(QColor("#3A2A21"), 65, 48, 80);
        p.setBrush(QColor("#3A2A21"));
        p.drawEllipse(QPointF(64, 76), 5.5, 4.5);
        p.setPen(QPen(QColor("#4A3024"), 2.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(64, 80), QPointF(64, 86));
        p.drawArc(QRectF(54, 80, 10, 8), 200 * 16, 130 * 16);
        p.drawArc(QRectF(64, 80, 10, 8), 210 * 16, 130 * 16);
        break;
    }
    case 9: {   // 小柴犬
        QPolygonF ears;
        ears << QPointF(27, 51) << QPointF(30, 21) << QPointF(52, 38);
        p.setPen(QPen(QColor("#795029"), 4.0, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#E39A45"));
        p.drawPolygon(ears);
        ears.clear();
        ears << QPointF(101, 51) << QPointF(98, 21) << QPointF(76, 38);
        p.drawPolygon(ears);
        p.setBrush(QColor("#E9A14C"));
        p.drawEllipse(QRectF(21, 31, 86, 80));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FFF1DF"));
        p.drawEllipse(QRectF(40, 65, 48, 38));
        faceDots(QColor("#342923"), 64, 47, 81);
        p.setBrush(QColor("#342923"));
        p.drawEllipse(QPointF(64, 75), 5, 4);
        p.setPen(QPen(QColor("#4A382B"), 2.7, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(64, 78), QPointF(64, 84));
        p.drawArc(QRectF(54, 78, 10, 8), 200 * 16, 130 * 16);
        p.drawArc(QRectF(64, 78, 10, 8), 210 * 16, 130 * 16);
        break;
    }
    case 10: {  // 团子熊猫
        p.setPen(QPen(QColor("#252830"), 4.0));
        p.setBrush(QColor("#262A32"));
        p.drawEllipse(QPointF(33, 35), 18, 18);
        p.drawEllipse(QPointF(95, 35), 18, 18);
        p.setBrush(QColor("#F8F8FC"));
        p.drawEllipse(QRectF(20, 26, 88, 86));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#292C34"));
        p.drawEllipse(QPointF(45, 62), 12, 17);
        p.drawEllipse(QPointF(83, 62), 12, 17);
        p.setBrush(QColor("#FFFFFF"));
        p.drawEllipse(QPointF(47, 60), 3.2, 4.5);
        p.drawEllipse(QPointF(81, 60), 3.2, 4.5);
        p.setBrush(QColor("#292C34"));
        p.drawEllipse(QPointF(64, 78), 6, 4.5);
        p.setPen(QPen(QColor("#292C34"), 2.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(64, 82), QPointF(64, 87));
        p.drawArc(QRectF(53, 78, 11, 9), 200 * 16, 140 * 16);
        p.drawArc(QRectF(64, 78, 11, 9), 200 * 16, 140 * 16);
        break;
    }
    default: {  // 青蛙王子
        p.setPen(QPen(QColor("#3E7132"), 4.0));
        p.setBrush(QColor("#7DD056"));
        p.drawEllipse(QRectF(17, 34, 94, 79));
        p.setBrush(QColor("#99E06E"));
        p.drawEllipse(QPointF(39, 33), 18, 18);
        p.drawEllipse(QPointF(89, 33), 18, 18);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FFFFFF"));
        p.drawEllipse(QPointF(39, 33), 10, 10);
        p.drawEllipse(QPointF(89, 33), 10, 10);
        p.setBrush(QColor("#2F4230"));
        p.drawEllipse(QPointF(40, 35), 4.2, 5.2);
        p.drawEllipse(QPointF(88, 35), 4.2, 5.2);
        p.setBrush(QColor("#FF9EB2"));
        p.drawEllipse(QPointF(32, 69), 8, 4.5);
        p.drawEllipse(QPointF(96, 69), 8, 4.5);
        smile(QColor("#365C2D"), QRectF(39, 55, 50, 42), 4.2);
        QPolygonF crown;
        crown << QPointF(53, 20) << QPointF(57, 10) << QPointF(64, 17)
              << QPointF(72, 9) << QPointF(75, 20);
        p.setPen(QPen(QColor("#9B6A13"), 2.7, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#FFD34E"));
        p.drawPolygon(crown);
        break;
    }
    }
    return image;
}

QVector<QImage> builtInStickers()
{
    static const QVector<QImage> stickers = [] {
        QVector<QImage> images;
        for (int i = 0; i < 12; ++i) images.append(builtInStickerImage(i));
        return images;
    }();
    return stickers;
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

// 长截图期间的取景框：边框与选区之间保留透明间隔，且不生成系统投影。
// 高 DPI 下窗口坐标会取整，紧贴选区的 2px 外框仍可能压进一个物理像素，
// 所以必须把主题色边框放到选区之外足够远的位置。
class LongShotFrameWindow : public QWidget
{
public:
    explicit LongShotFrameWindow(const QRect &globalRect, QWidget *parent = nullptr)
        : QWidget(parent)
    {
        static constexpr int kBorder = 2;
        static constexpr int kGap = 6;
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint
                       | Qt::WindowStaysOnTopHint
                       | Qt::WindowTransparentForInput
                       | Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        const int margin = kBorder + kGap;
        setGeometry(globalRect.adjusted(-margin, -margin, margin, margin));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        static constexpr int kBorder = 2;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);
        const QColor color = Accent::strong();
        const int w = width();
        const int h = height();
        p.fillRect(0, 0, w, kBorder, color);
        p.fillRect(0, h - kBorder, w, kBorder, color);
        p.fillRect(0, kBorder, kBorder, qMax(0, h - 2 * kBorder), color);
        p.fillRect(w - kBorder, kBorder, kBorder,
                   qMax(0, h - 2 * kBorder), color);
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

    void setPreview(const QImage &source, const QRect &contentRect)
    {
        image_ = QImage();
        if (source.isNull() || contentRect.isEmpty()) {
            update();
            return;
        }
        const QSize target = contentRect.size().scaled(QSize(kMaxWidth, kMaxHeight),
                                                       Qt::KeepAspectRatio);
        image_ = QImage(target, QImage::Format_ARGB32_Premultiplied);
        image_.fill(Qt::transparent);
        QPainter painter(&image_);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        painter.drawImage(QRect(QPoint(0, 0), target), source,
                          QRectF(contentRect));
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
        p.drawImage(QPointF(area.center().x() - image_.width() / 2.0,
                            area.center().y() - image_.height() / 2.0), image_);
    }

private:
    static constexpr int kMaxWidth = 150;
    static constexpr int kMaxHeight = 420;
    static constexpr int kPad = 6;
    QImage image_;
};

enum class ShotIcon {
    Select, Rectangle, Ellipse, Arrow, Line, DashedArrow, Pen, Mosaic, Text,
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
    case ShotIcon::Line:
        p.drawLine(QPointF(c.x() - 7, c.y() + 7), QPointF(c.x() + 7, c.y() - 7));
        break;
    case ShotIcon::DashedArrow: {
        QPen dashPen(color, 1.75, Qt::CustomDashLine, Qt::RoundCap, Qt::RoundJoin);
        dashPen.setDashPattern({ 2.6, 2.4 });
        p.setPen(dashPen);
        p.drawLine(QPointF(c.x() - 7, c.y() + 7), QPointF(c.x() + 5.6, c.y() - 5.6));
        p.setPen(QPen(color, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(c.x() + 7, c.y() - 7), QPointF(c.x() + 0.5, c.y() - 6));
        p.drawLine(QPointF(c.x() + 7, c.y() - 7), QPointF(c.x() + 6, c.y() - 0.5));
        break;
    }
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

enum class LongShotModeGlyph {
    Vertical,
    Horizontal,
    Omnidirectional
};

void drawLongShotModeGlyph(QPainter &p, LongShotModeGlyph glyph,
                           const QRectF &rect, const QColor &color)
{
    if (glyph == LongShotModeGlyph::Vertical) {
        drawShotIcon(p, ShotIcon::LongShot, rect, color);
        return;
    }
    if (glyph == LongShotModeGlyph::Horizontal) {
        p.save();
        p.translate(rect.center());
        p.rotate(90);
        p.translate(-rect.center());
        drawShotIcon(p, ShotIcon::LongShot, rect, color);
        p.restore();
        return;
    }

    const QPointF c = rect.center();
    const qreal half = 6.4;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(c.x() - half, c.y() - half, half * 2, half * 2));

    // 中间四向箭头表示可以沿任意方向补齐。
    const qreal reach = 3.9;
    p.setPen(QPen(color, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(c.x() - reach, c.y()), QPointF(c.x() + reach, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - reach), QPointF(c.x(), c.y() + reach));
    const qreal wing = 1.8;
    p.drawLine(QPointF(c.x() - reach, c.y()),
               QPointF(c.x() - reach + wing, c.y() - wing));
    p.drawLine(QPointF(c.x() - reach, c.y()),
               QPointF(c.x() - reach + wing, c.y() + wing));
    p.drawLine(QPointF(c.x() + reach, c.y()),
               QPointF(c.x() + reach - wing, c.y() - wing));
    p.drawLine(QPointF(c.x() + reach, c.y()),
               QPointF(c.x() + reach - wing, c.y() + wing));
    p.drawLine(QPointF(c.x(), c.y() - reach),
               QPointF(c.x() - wing, c.y() - reach + wing));
    p.drawLine(QPointF(c.x(), c.y() - reach),
               QPointF(c.x() + wing, c.y() - reach + wing));
    p.drawLine(QPointF(c.x(), c.y() + reach),
               QPointF(c.x() - wing, c.y() + reach - wing));
    p.drawLine(QPointF(c.x(), c.y() + reach),
               QPointF(c.x() + wing, c.y() + reach - wing));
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

class LongShotModeOption : public QAbstractButton
{
public:
    LongShotModeOption(LongShotModeGlyph glyph, const QString &text,
                       QWidget *parent = nullptr)
        : QAbstractButton(parent), glyph_(glyph)
    {
        setText(text);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        QFont f = font();
        f.setPixelSize(13);
        f.setWeight(QFont::Medium);
        setFont(f);
        const QFontMetrics metrics(f);
        const int width = 10 + 18 + 7 + metrics.horizontalAdvance(text) + 10;
        setFixedSize(qMax(76, width), 36);
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QAbstractButton::enterEvent(event);
        update();
    }

    void leaveEvent(QEvent *event) override
    {
        QAbstractButton::leaveEvent(event);
        update();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF background = QRectF(rect()).adjusted(1, 1, -1, -1);
        const bool active = isDown() || underMouse();
        if (active) {
            p.setPen(Qt::NoPen);
            p.setBrush(Accent::soft());
            p.drawRoundedRect(background, 7, 7);
        }

        const QColor foreground = active
            ? Accent::strong() : UiMode::color("#33405A", "#DCE4F2");
        const QRectF iconRect(9, (height() - 18) / 2.0, 18, 18);
        drawLongShotModeGlyph(p, glyph_, iconRect, foreground);

        p.setPen(foreground);
        p.setFont(font());
        const QRectF textRect(34, 0, width() - 42, height());
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text());
    }

private:
    LongShotModeGlyph glyph_;
};

class LongShotModePopup : public QWidget
{
public:
    explicit LongShotModePopup(std::function<void(int)> onChosen,
                               QWidget *parent = nullptr)
        : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint
                               | Qt::NoDropShadowWindowHint),
          onChosen_(std::move(onChosen))
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setFocusPolicy(Qt::StrongFocus);
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(6, 6, 6, 6);
        layout->setSpacing(2);
        const struct {
            LongShotModeGlyph glyph;
            const char *text;
        } items[] = {
            { LongShotModeGlyph::Vertical, QT_TRANSLATE_NOOP("ScreenshotOverlay", "纵向长截图") },
            { LongShotModeGlyph::Horizontal, QT_TRANSLATE_NOOP("ScreenshotOverlay", "横向长截图") },
            { LongShotModeGlyph::Omnidirectional, QT_TRANSLATE_NOOP("ScreenshotOverlay", "全向长截图") }
        };
        for (int i = 0; i < 3; ++i) {
            auto *option = new LongShotModeOption(
                items[i].glyph,
                QCoreApplication::translate("ScreenshotOverlay", items[i].text),
                this);
            connect(option, &QAbstractButton::clicked, this, [this, i]{
                const auto callback = onChosen_;
                close();
                if (callback) callback(i);
            });
            layout->addWidget(option);
        }
        adjustSize();
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape) {
            close();
            return;
        }
        QWidget::keyPressEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF body = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(UiMode::color("#D5DDE9", "#3B4658"), 1));
        p.setBrush(UiMode::color("#FFFFFF", "#252C38"));
        p.drawRoundedRect(body, 10, 10);
    }

private:
    std::function<void(int)> onChosen_;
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

enum class ShotMosaicGlyph {
    None,
    Rectangle,
    Ellipse,
    Smudge,
    Sticker
};

class ShotMosaicChoiceButton : public QAbstractButton
{
public:
    ShotMosaicChoiceButton(const QString &text, ShotMosaicGlyph glyph,
                           bool checkable, QWidget *parent = nullptr)
        : QAbstractButton(parent), glyph_(glyph)
    {
        setText(text);
        setCheckable(checkable);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(sizeHint());
    }

    QSize sizeHint() const override
    {
        QFont f = font();
        f.setPixelSize(13);
        const QFontMetrics metrics(f);
        const int glyphWidth = glyph_ == ShotMosaicGlyph::None ? 0 : 23;
        const int width = 24 + glyphWidth + metrics.horizontalAdvance(text());
        return QSize(qMax(46, width), 30);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF background = QRectF(rect()).adjusted(1, 1, -1, -1);
        if (isChecked()) {
            p.setPen(Qt::NoPen);
            p.setBrush(Accent::soft());
            p.drawRoundedRect(background, 6, 6);
        } else if (underMouse()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#EDF1F6"));
            p.drawRoundedRect(background, 6, 6);
        }

        const QColor foreground = isChecked()
            ? Accent::strong()
            : (isEnabled() ? QColor("#4E5D70") : QColor("#B7BEC9"));
        QFont f = font();
        f.setPixelSize(13);
        f.setBold(isChecked());
        p.setFont(f);
        const QFontMetrics metrics(f);
        const int glyphWidth = glyph_ == ShotMosaicGlyph::None ? 0 : 23;
        const int contentWidth = glyphWidth + metrics.horizontalAdvance(text());
        const qreal startX = (width() - contentWidth) / 2.0;

        if (glyph_ != ShotMosaicGlyph::None) {
            const QPointF c(startX + 8.5, height() / 2.0);
            p.setPen(QPen(foreground, 1.65, Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            switch (glyph_) {
            case ShotMosaicGlyph::Rectangle:
                p.drawRoundedRect(QRectF(c.x() - 7, c.y() - 5.5, 14, 11), 1.5, 1.5);
                break;
            case ShotMosaicGlyph::Ellipse:
                p.drawEllipse(QRectF(c.x() - 7, c.y() - 5.5, 14, 11));
                break;
            case ShotMosaicGlyph::Smudge: {
                QPainterPath path;
                path.moveTo(c.x() - 7, c.y() + 3.5);
                path.cubicTo(c.x() - 4, c.y() - 6.5, c.x() - 1, c.y() + 6.5,
                             c.x() + 2, c.y() - 2.5);
                path.cubicTo(c.x() + 3.7, c.y() - 7, c.x() + 5.5, c.y() + 2,
                             c.x() + 7, c.y() - 4);
                p.setPen(QPen(foreground, 2.0, Qt::SolidLine,
                              Qt::RoundCap, Qt::RoundJoin));
                p.drawPath(path);
                break;
            }
            case ShotMosaicGlyph::Sticker: {
                p.drawEllipse(QRectF(c.x() - 7, c.y() - 7, 14, 14));
                p.setBrush(foreground);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(c.x() - 2.5, c.y() - 2), 1.1, 1.1);
                p.drawEllipse(QPointF(c.x() + 2.5, c.y() - 2), 1.1, 1.1);
                p.setPen(QPen(foreground, 1.35, Qt::SolidLine, Qt::RoundCap));
                p.setBrush(Qt::NoBrush);
                p.drawArc(QRectF(c.x() - 4.3, c.y() - 2.5, 8.6, 6.0),
                          205 * 16, 130 * 16);
                break;
            }
            case ShotMosaicGlyph::None:
                break;
            }
        }

        p.setPen(foreground);
        const QRectF textRect(startX + glyphWidth, 0,
                              metrics.horizontalAdvance(text()), height());
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text());
    }

private:
    ShotMosaicGlyph glyph_;
};

class StickerTileButton : public QAbstractButton
{
public:
    StickerTileButton(const QImage &image, bool loading, const QString &label,
                      QWidget *parent = nullptr)
        : QAbstractButton(parent), image_(image),
          label_(label), loading_(loading)
    {
        setFixedSize(136, 146);
        setCheckable(true);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setToolTip(label);
    }

    QImage image() const { return image_; }
    bool isLoading() const { return loading_; }
    void setImage(const QImage &image) { image_ = image; loading_ = false; update(); }
    void setLoading(bool loading) { loading_ = loading; update(); }
    void setLoadingPhase(int phase) { loadingPhase_ = phase; if (loading_) update(); }
    void setRemovable(bool removable) { removable_ = removable; update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        // 所有状态使用完全相同的描边宽度和圆角矩形，状态下切换时覆盖范围一致；
        // 不能只在选中态使用更粗描边，否则高 DPI 下取消选中/移出悬停后会留下顶部红边。
        p.fillRect(rect(), QColor(UiMode::pick("#FFFFFF", "#222B3A")));
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF background = QRectF(rect()).adjusted(1, 1, -1, -1);
        const bool selected = isChecked();
        p.setPen(QPen(QColor(selected ? Accent::hex()
                                      : (underMouse() ? Accent::hex()
                                                      : UiMode::pick("#D8E1ED", "#435168"))),
                      1.6));
        p.setBrush(selected ? Accent::soft()
                            : (underMouse() ? UiMode::pick("#F7FAFF", "#293548")
                                            : UiMode::pick("#FFFFFF", "#263143")));
        p.drawRoundedRect(background, 13, 13);

        const QRectF area(background.left() + 15, background.top() + 9,
                          background.width() - 30, 96);
        if (loading_ || image_.isNull()) {
            const QRectF placeholder = area.adjusted(12, 3, -12, -3);
            const QColor placeholderFill = UiMode::color("#F3F6FA", "#2D394B");
            const QColor placeholderLine = UiMode::color("#B8C4D4", "#718198");
            p.setPen(QPen(placeholderLine, 1.2));
            p.setBrush(placeholderFill);
            p.drawRoundedRect(placeholder, 12, 12);

            // 柔和图片占位符，在其上叠加加载圆环。
            QPainterPath mountains;
            mountains.moveTo(placeholder.left() + 15, placeholder.bottom() - 15);
            mountains.lineTo(placeholder.center().x() - 7, placeholder.center().y() + 5);
            mountains.lineTo(placeholder.center().x() + 3, placeholder.center().y() + 14);
            mountains.lineTo(placeholder.center().x() + 14, placeholder.center().y() + 2);
            mountains.lineTo(placeholder.right() - 15, placeholder.bottom() - 15);
            p.setPen(QPen(placeholderLine, 1.6, Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(mountains);
            p.drawEllipse(QPointF(placeholder.center().x() + 15,
                                  placeholder.top() + 18), 4.0, 4.0);

            if (loading_) {
                const QPointF center = placeholder.center();
                const QRectF ring(center.x() - 12, center.y() - 12, 24, 24);
                p.setPen(QPen(QColor(placeholderLine.red(), placeholderLine.green(),
                                     placeholderLine.blue(), 115),
                              2.4, Qt::SolidLine, Qt::RoundCap));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(ring);
                p.setPen(QPen(Accent::base(), 2.6, Qt::SolidLine, Qt::RoundCap));
                p.drawArc(ring, -(loadingPhase_ * 24) * 16, 105 * 16);
            }
        } else {
            const QSize target = image_.size().scaled(area.size().toSize(),
                                                      Qt::KeepAspectRatio);
            const QRectF imageRect(area.center().x() - target.width() / 2.0,
                                   area.center().y() - target.height() / 2.0,
                                   target.width(), target.height());
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(imageRect, image_);
        }

        QFont labelFont = p.font();
        labelFont.setPixelSize(13);
        labelFont.setBold(selected);
        p.setFont(labelFont);
        p.setPen(selected ? Accent::softText()
                          : QColor(UiMode::pick("#445269", "#C8D4E4")));
        const QRectF labelRect(background.left() + 8, background.bottom() - 32,
                               background.width() - 16, 24);
        const QString shown = QFontMetrics(labelFont).elidedText(
            label_, Qt::ElideMiddle, qMax(1, int(labelRect.width())));
        p.drawText(labelRect, Qt::AlignCenter, shown);

        if (selected) {
            const QPointF center(removable_ ? background.left() + 16
                                            : background.right() - 16,
                                 background.top() + 16);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(Accent::hex()));
            p.drawEllipse(center, 9, 9);
            p.setPen(QPen(Qt::white, 2.0, Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(center + QPointF(-3.8, 0.2), center + QPointF(-0.8, 3.0));
            p.drawLine(center + QPointF(-0.8, 3.0), center + QPointF(4.2, -3.0));
        }
    }

    void enterEvent(QEnterEvent *event) override
    {
        QAbstractButton::enterEvent(event);
        update(rect());
    }

    void leaveEvent(QEvent *event) override
    {
        QAbstractButton::leaveEvent(event);
        update(rect());
    }

private:
    QImage image_;
    QString label_;
    bool loading_ = false;
    int loadingPhase_ = 0;
    bool removable_ = false;
};

class StickerPreviewWidget : public QWidget
{
public:
    explicit StickerPreviewWidget(QWidget *parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(230);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setImage(const QImage &image, bool loading = false)
    {
        image_ = image;
        loading_ = loading;
        update();
    }

    void setLoadingPhase(int phase)
    {
        loadingPhase_ = phase;
        if (loading_) update();
    }

    void setLoading(bool loading)
    {
        loading_ = loading;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF canvas = QRectF(rect()).adjusted(2, 2, -2, -2);
        QPainterPath clip;
        clip.addRoundedRect(canvas, 11, 11);
        p.save();
        p.setClipPath(clip);
        const int cell = 12;
        for (int y = int(canvas.top()); y < canvas.bottom(); y += cell) {
            for (int x = int(canvas.left()); x < canvas.right(); x += cell) {
                const bool odd = ((x - int(canvas.left())) / cell
                                  + (y - int(canvas.top())) / cell) % 2;
                p.fillRect(QRect(x, y, cell, cell),
                           odd ? QColor(UiMode::pick("#EEF2F7", "#303C50"))
                               : QColor(UiMode::pick("#FAFBFD", "#3A475C")));
            }
        }
        if (!image_.isNull()) {
            const QRectF area = canvas.adjusted(14, 12, -14, -12);
            const QSize target = image_.size().scaled(area.size().toSize(),
                                                      Qt::KeepAspectRatio);
            const QRectF imageRect(area.center().x() - target.width() / 2.0,
                                   area.center().y() - target.height() / 2.0,
                                   target.width(), target.height());
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(imageRect, image_);
        } else if (loading_) {
            const QRectF area = canvas.adjusted(26, 22, -26, -22);
            p.setPen(Qt::NoPen);
            p.setBrush(UiMode::color("#EEF3F9", "#2B3749"));
            p.drawRoundedRect(area, 14, 14);
            const QPointF center = area.center();
            const QRectF ring(center.x() - 18, center.y() - 18, 36, 36);
            p.setPen(QPen(UiMode::color("#B6C2D2", "#6E7E94"), 3.0,
                          Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(ring);
            p.setPen(QPen(Accent::base(), 3.2, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(ring, -(loadingPhase_ * 24) * 16, 105 * 16);
        }
        p.restore();
        p.setPen(QPen(QColor(UiMode::pick("#DFE6F0", "#435168")), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(canvas, 11, 11);
    }

private:
    QImage image_;
    bool loading_ = false;
    int loadingPhase_ = 0;
};

class StickerTabButton : public QAbstractButton
{
public:
    explicit StickerTabButton(const QString &text, QWidget *parent = nullptr)
        : QAbstractButton(parent)
    {
        setText(text);
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(sizeHint());
    }

    QSize sizeHint() const override
    {
        QFont f = font();
        f.setPixelSize(14);
        f.setBold(true);
        const QFontMetrics metrics(f);
        return QSize(qMax(92, metrics.horizontalAdvance(text()) + 38), 34);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(UiMode::pick("#FFFFFF", "#222B3A")));
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF body = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);

        if (isChecked()) {
            p.setPen(QPen(QColor(Accent::hex()), 1.35));
            p.setBrush(Accent::soft());
            p.drawRoundedRect(body, 9, 9);
        } else if (underMouse()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(UiMode::pick("#F1F5FA", "#2E3A4E")));
            p.drawRoundedRect(body, 9, 9);
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::NoBrush);
        }

        QFont f = font();
        f.setPixelSize(14);
        f.setBold(isChecked());
        p.setFont(f);
        p.setPen(isChecked()
            ? Accent::softText()
            : QColor(UiMode::pick("#64748B", "#AAB8CA")));
        p.drawText(rect(), Qt::AlignCenter, text());
    }
};

class StickerDialogSurface : public QWidget
{
public:
    explicit StickerDialogSurface(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF body = QRectF(rect()).adjusted(18, 18, -18, -18);
        // 用少量叠层替代对整个弹窗做高斯模糊的 QGraphicsEffect，
        // 首帧打开更快，同时保留边缘层次。
        const int alpha = UiMode::isDark() ? 18 : 7;
        for (int i = 6; i >= 1; --i) {
            QColor shadow(8, 18, 34);
            shadow.setAlpha(alpha);
            p.setPen(Qt::NoPen);
            p.setBrush(shadow);
            p.drawRoundedRect(
                body.adjusted(-i * 1.1, -i * 0.7 + 5,
                              i * 1.1, i * 1.1 + 5),
                18 + i * 0.6, 18 + i * 0.6);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(UiMode::pick("#FFFFFF", "#222B3A")));
        p.drawRoundedRect(body, 18, 18);
    }
};

class StickerDialog : public QDialog
{
public:
    explicit StickerDialog(QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setWindowTitle(QObject::tr("选择贴画"));
        setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint
                       | Qt::WindowStaysOnTopHint | Qt::WindowSystemMenuHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setModal(true);

        loadEntries();

        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        auto *surfaceHost = new StickerDialogSurface(this);
        auto *surfaceLayout = new QGridLayout(surfaceHost);
        surfaceLayout->setContentsMargins(18, 18, 18, 18);
        surfaceLayout->setSpacing(0);
        outer->addWidget(surfaceHost);

        auto *card = new QFrame(surfaceHost);
        card_ = card;
        card->setObjectName(QStringLiteral("stickerDialogCard"));
        card->setAttribute(Qt::WA_StyledBackground, true);
        surfaceLayout->addWidget(card, 0, 0);

        auto *layout = new QVBoxLayout(card);
        layout->setContentsMargins(24, 20, 24, 22);
        layout->setSpacing(16);

        auto *head = new QHBoxLayout;
        head->setContentsMargins(0, 0, 0, 0);
        head->setSpacing(8);
        auto *title = new QLabel(QObject::tr("选择贴画"), card);
        title->setObjectName(QStringLiteral("stickerDialogTitle"));
        head->addWidget(title);
        head->addSpacing(18);

        builtTab_ = new StickerTabButton(QObject::tr("内置贴画"), card);
        customTab_ = new StickerTabButton(QObject::tr("我的贴画"), card);
        auto *tabs = new QButtonGroup(this);
        tabs->setExclusive(true);
        for (StickerTabButton *tab : { builtTab_, customTab_ }) {
            tabs->addButton(tab);
            head->addWidget(tab);
        }
        builtTab_->setChecked(true);

        head->addStretch(1);

        auto *close = new QPushButton(QStringLiteral("×"), card);
        close->setObjectName(QStringLiteral("stickerDialogClose"));
        close->setFixedSize(28, 28);
        close->setCursor(Qt::PointingHandCursor);
        close->setFocusPolicy(Qt::NoFocus);
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        head->addWidget(close);
        layout->addLayout(head);

        auto *contentLayout = new QHBoxLayout;
        contentLayout->setContentsMargins(0, 0, 0, 0);
        contentLayout->setSpacing(18);

        pages_ = new QStackedWidget(card);
        pages_->setObjectName(QStringLiteral("stickerPages"));
        pages_->setFixedSize(574, 458);

        auto *builtPage = new QWidget(pages_);
        builtPage->setObjectName(QStringLiteral("stickerPage"));
        auto *builtPageLayout = new QVBoxLayout(builtPage);
        builtPageLayout->setContentsMargins(0, 0, 0, 0);
        builtPageLayout->setSpacing(0);
        builtGrid_ = new QGridLayout;
        builtGrid_->setContentsMargins(0, 0, 0, 0);
        builtGrid_->setHorizontalSpacing(10);
        builtGrid_->setVerticalSpacing(10);
        builtGrid_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        builtPageLayout->addLayout(builtGrid_, 0);
        builtPageLayout->addStretch(1);
        pages_->addWidget(builtPage);

        auto *customPage = new QWidget(pages_);
        customPage->setObjectName(QStringLiteral("stickerPage"));
        auto *customPageLayout = new QVBoxLayout(customPage);
        customPageLayout->setContentsMargins(0, 0, 0, 0);
        customPageLayout->setSpacing(0);
        customEmpty_ = new QLabel(
            QObject::tr("还没有我的贴画，点击右下角导入贴画"), customPage);
        customEmpty_->setObjectName(QStringLiteral("stickerEmptyText"));
        customEmpty_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        customPageLayout->addWidget(customEmpty_, 0, Qt::AlignLeft | Qt::AlignTop);
        customGrid_ = new QGridLayout;
        customGrid_->setContentsMargins(0, 0, 0, 0);
        customGrid_->setHorizontalSpacing(10);
        customGrid_->setVerticalSpacing(10);
        customGrid_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        customPageLayout->addLayout(customGrid_, 0);
        customPageLayout->addStretch(1);
        pages_->addWidget(customPage);

        contentLayout->addWidget(pages_, 0);

        auto *previewCard = new QFrame(card);
        previewCard->setObjectName(QStringLiteral("stickerPreviewCard"));
        previewCard->setFixedWidth(280);
        auto *previewLayout = new QVBoxLayout(previewCard);
        previewLayout->setContentsMargins(16, 14, 16, 16);
        previewLayout->setSpacing(8);
        previewWidget_ = new StickerPreviewWidget(previewCard);
        previewLayout->addWidget(previewWidget_);
        previewName_ = new QLabel(previewCard);
        previewName_->setObjectName(QStringLiteral("stickerPreviewName"));
        previewName_->setAlignment(Qt::AlignCenter);
        previewLayout->addWidget(previewName_);
        previewMeta_ = new QLabel(previewCard);
        previewMeta_->setObjectName(QStringLiteral("stickerPreviewMeta"));
        previewMeta_->setAlignment(Qt::AlignCenter);
        previewLayout->addWidget(previewMeta_);
        previewLayout->addStretch(1);
        auto *previewHint = new QLabel(
            QObject::tr("双击贴画，或选中后点击使用"), previewCard);
        previewHint->setObjectName(QStringLiteral("stickerPreviewHint"));
        previewHint->setAlignment(Qt::AlignCenter);
        previewHint->setWordWrap(true);
        previewLayout->addWidget(previewHint);
        contentLayout->addWidget(previewCard, 1);
        layout->addLayout(contentLayout);

        auto *footer = new QHBoxLayout;
        footer->setContentsMargins(0, 0, 0, 0);
        footer->setSpacing(12);
        auto *navWrap = new QWidget(card);
        navWrap->setFixedWidth(574);
        auto *nav = new QHBoxLayout(navWrap);
        nav->setContentsMargins(0, 0, 0, 0);
        nav->setSpacing(12);
        nav->addStretch(1);
        previousButton_ = new QPushButton(QObject::tr("上一页"), navWrap);
        previousButton_->setObjectName(QStringLiteral("stickerPageButton"));
        previousButton_->setCursor(Qt::PointingHandCursor);
        previousButton_->setFocusPolicy(Qt::NoFocus);
        pageLabel_ = new QLabel(navWrap);
        pageLabel_->setObjectName(QStringLiteral("stickerPageLabel"));
        pageLabel_->setAlignment(Qt::AlignCenter);
        nextButton_ = new QPushButton(QObject::tr("下一页"), navWrap);
        nextButton_->setObjectName(QStringLiteral("stickerPageButton"));
        nextButton_->setCursor(Qt::PointingHandCursor);
        nextButton_->setFocusPolicy(Qt::NoFocus);
        nav->addWidget(previousButton_);
        nav->addWidget(pageLabel_);
        nav->addWidget(nextButton_);
        nav->addStretch(1);
        footer->addWidget(navWrap);
        footer->addStretch(1);
        importButton_ = new QPushButton(QObject::tr("导入贴画"), card);
        importButton_->setObjectName(QStringLiteral("stickerImportButton"));
        importButton_->setCursor(Qt::PointingHandCursor);
        importButton_->setFocusPolicy(Qt::NoFocus);
        importButton_->setFixedSize(156, 42);
        footer->addWidget(importButton_);
        useButton_ = new QPushButton(QObject::tr("使用贴画"), card);
        useButton_->setObjectName(QStringLiteral("stickerUseButton"));
        useButton_->setCursor(Qt::PointingHandCursor);
        useButton_->setFocusPolicy(Qt::NoFocus);
        useButton_->setFixedSize(156, 42);
        footer->addWidget(useButton_);
        layout->addLayout(footer);

        connect(builtTab_, &QAbstractButton::clicked, this, [this]{ showTab(0); });
        connect(customTab_, &QAbstractButton::clicked, this, [this]{ showTab(1); });
        connect(importButton_, &QPushButton::clicked,
                this, &StickerDialog::chooseCustomImage);
        connect(previousButton_, &QPushButton::clicked, this, [this]{
            if (currentPage_ > 0) {
                --currentPage_;
                refreshCurrentPage();
            }
        });
        connect(nextButton_, &QPushButton::clicked, this, [this]{
            ++currentPage_;
            refreshCurrentPage();
        });
        connect(useButton_, &QPushButton::clicked, this, &StickerDialog::acceptSelection);

        selectedKey_ = -1;
        previewKey_ = -1;
        if (!entries_.isEmpty()) {
            selectedKey_ = 0;
            previewKey_ = 0;
        }
        refreshCurrentPage();

        loadingTimer_ = new QTimer(this);
        loadingTimer_->setInterval(80);
        connect(loadingTimer_, &QTimer::timeout,
                this, &StickerDialog::advanceLoadingAnimation);
        loadingTimer_->start();
        // 先让对话框完成首帧显示，再在后台生成 / 解码原始 512px 图片。
        QTimer::singleShot(35, this, &StickerDialog::beginAsyncLoad);

        const QString surfaceColor = UiMode::pick("#FFFFFF", "#222B3A");
        const QString subSurface = UiMode::pick("#F8FAFD", "#1C2534");
        const QString border = UiMode::pick("#D9E2EF", "#3C4960");
        const QString text = UiMode::pick("#172337", "#EEF4FF");
        const QString muted = UiMode::pick("#718096", "#9CACC1");
        const QString hover = UiMode::pick("#EEF3FA", "#303B4E");
        setStyleSheet(QStringLiteral(
            "QFrame#stickerDialogCard{background:%1;border:1px solid %2;border-radius:18px;}"
            "QFrame#stickerPreviewCard{background:%3;border:1px solid %2;border-radius:14px;}"
            "QLabel#stickerDialogTitle{color:%4;font-size:21px;font-weight:800;}"
            "QLabel#stickerPreviewName{color:%4;font-size:16px;font-weight:750;}"
            "QLabel#stickerPreviewMeta,QLabel#stickerPreviewHint{color:%5;font-size:12px;}"
            "QLabel#stickerPageLabel{color:%5;font-size:13px;min-width:42px;}"
            "QLabel#stickerEmptyText{color:%5;font-size:14px;padding:18px 0;}"
            "QStackedWidget#stickerPages,QWidget#stickerPage{background:transparent;}"
            "QPushButton#stickerDialogClose{background:transparent;border:0;border-radius:14px;"
            "color:%5;font-size:20px;padding:0;}"
            "QPushButton#stickerDialogClose:hover{background:#E5484D;color:#FFFFFF;}"
            "QPushButton#stickerDialogClose:pressed{background:#D83E44;color:#FFFFFF;}"
            "QPushButton#stickerTileRemove{background:%1;border:1px solid %2;"
            "border-radius:11px;color:%5;font-size:14px;padding:0;}"
            "QPushButton#stickerTileRemove:hover{background:#FCE8EB;border-color:#E47782;"
            "color:#C83E49;}"
            "QPushButton#stickerUseButton,QPushButton#stickerImportButton{border-radius:10px;"
            "background:%7;border:1px solid %7;color:white;font-size:14px;font-weight:750;}"
            "QPushButton#stickerUseButton:hover,QPushButton#stickerImportButton:hover{"
            "background:%8;border-color:%8;}"
            "QPushButton#stickerUseButton:disabled,QPushButton#stickerImportButton:disabled{"
            "background:#BFC8D5;border-color:#BFC8D5;color:#F4F7FB;}"
            "QPushButton#stickerPageButton{min-height:34px;padding:0 15px;border-radius:8px;"
            "background:%6;border:1px solid transparent;color:%5;font-size:13px;}"
            "QPushButton#stickerPageButton:hover{background:%3;color:%4;}"
            "QPushButton#stickerPageButton:disabled{color:#AEB8C7;background:%9;}"
        )
            .arg(surfaceColor, border, subSurface, text, muted, hover,
                 Accent::hex(), Accent::base().darker(112).name(),
                 UiMode::pick("#F2F5F9", "#253043")));
    }

    QVector<QImage> chosenImages() const { return chosenImages_; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonDblClick) {
            if (auto *button = dynamic_cast<StickerTileButton *>(watched)) {
                const int index = button->property("stickerIndex").toInt();
                if (index >= 0 && index < entries_.size()) {
                    const Entry &entry = entries_.at(index);
                    if (entry.loading || entry.image.isNull()) return true;
                    chosenImages_.clear();
                    chosenImages_.append(entry.image);
                    accept();
                    return true;
                }
            }
        }
        return QDialog::eventFilter(watched, event);
    }

private:
    struct Entry {
        QImage image;
        QString name;
        QString path;
        bool builtIn = false;
        bool loading = false;
    };

    static QImage loadStickerImage(const QString &path)
    {
        QImage image(path);
        if (image.isNull()) return QImage();
        if (image.width() > 512 || image.height() > 512) {
            image = image.scaled(512, 512, Qt::KeepAspectRatio,
                                 Qt::SmoothTransformation);
        }
        return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }

    void loadEntries()
    {
        const QStringList builtNames = {
            QObject::tr("心动"), QObject::tr("小星星"), QObject::tr("棉花糖"),
            QObject::tr("墨镜酷仔"), QObject::tr("闪电"), QObject::tr("神秘特工"),
            QObject::tr("橘子猫"), QObject::tr("糯米兔"), QObject::tr("小棕熊"),
            QObject::tr("小柴犬"), QObject::tr("团子熊猫"), QObject::tr("青蛙王子")
        };
        for (int i = 0; i < builtNames.size(); ++i) {
            Entry entry;
            entry.name = builtNames.at(i);
            entry.builtIn = true;
            entry.loading = true;
            entries_.append(entry);
        }

        QSettings settings;
        const QStringList customPaths = settings.value(QStringLiteral("Sticker/CustomPaths"))
                                            .toStringList();
        for (const QString &path : customPaths) {
            const QFileInfo info(path);
            if (!info.exists() || !info.isFile()) continue;
            Entry entry;
            entry.name = info.completeBaseName();
            entry.path = path;
            entry.loading = true;
            entries_.append(entry);
        }
    }

    class BuiltInLoadTask : public QRunnable
    {
    public:
        explicit BuiltInLoadTask(StickerDialog *dialog) : dialog_(dialog) {}
        void run() override
        {
            const QVector<QImage> images = builtInStickers();
            const QPointer<StickerDialog> dialog = dialog_;
            if (!dialog) return;
            QMetaObject::invokeMethod(dialog.data(), [dialog, images]{
                if (dialog) dialog->applyBuiltInImages(images);
            }, Qt::QueuedConnection);
        }

    private:
        QPointer<StickerDialog> dialog_;
    };

    struct CustomJob {
        QString path;
    };

    class CustomLoadTask : public QRunnable
    {
    public:
        CustomLoadTask(StickerDialog *dialog, const QVector<CustomJob> &jobs)
            : dialog_(dialog), jobs_(jobs) {}

        void run() override
        {
            QVector<QPair<QString, QImage>> loaded;
            loaded.reserve(jobs_.size());
            for (const CustomJob &job : jobs_) {
                const QImage image = StickerDialog::loadStickerImage(job.path);
                loaded.append(qMakePair(job.path, image));
            }
            const QPointer<StickerDialog> dialog = dialog_;
            if (!dialog) return;
            QMetaObject::invokeMethod(dialog.data(), [dialog, loaded]{
                if (dialog) dialog->applyCustomImages(loaded);
            }, Qt::QueuedConnection);
        }

    private:
        QPointer<StickerDialog> dialog_;
        QVector<CustomJob> jobs_;
    };

    void beginAsyncLoad()
    {
        if (loadStarted_) return;
        loadStarted_ = true;
        QThreadPool::globalInstance()->start(new BuiltInLoadTask(this));

        QVector<CustomJob> customJobs;
        for (int i = 0; i < entries_.size(); ++i) {
            const Entry &entry = entries_.at(i);
            if (!entry.builtIn && entry.loading)
                customJobs.append({ entry.path });
        }
        if (!customJobs.isEmpty())
            QThreadPool::globalInstance()->start(new CustomLoadTask(this, customJobs));
    }

    void applyBuiltInImages(const QVector<QImage> &images)
    {
        int imageIndex = 0;
        for (Entry &entry : entries_) {
            if (!entry.builtIn) continue;
            if (imageIndex < images.size())
                entry.image = images.at(imageIndex);
            ++imageIndex;
            entry.loading = false;
        }
        syncVisibleTiles();
        updatePreview();
        updateLoadingTimer();
    }

    void applyCustomImages(const QVector<QPair<QString, QImage>> &loaded)
    {
        for (const auto &item : loaded) {
            const QString &path = item.first;
            for (Entry &entry : entries_) {
                if (entry.builtIn || entry.path != path) continue;
                entry.image = item.second;
                entry.loading = false;
                break;
            }
        }
        syncVisibleTiles();
        updatePreview();
        updateLoadingTimer();
    }

    void syncVisibleTiles()
    {
        for (QGridLayout *grid : { builtGrid_, customGrid_ }) {
            if (!grid) continue;
            for (int i = 0; i < grid->count(); ++i) {
                QLayoutItem *item = grid->itemAt(i);
                if (!item) continue;
                auto *button = dynamic_cast<StickerTileButton *>(item->widget());
                if (!button) continue;
                const int key = button->property("stickerIndex").toInt();
                if (key < 0 || key >= entries_.size()) continue;
                const Entry &entry = entries_.at(key);
                if (!entry.image.isNull()) button->setImage(entry.image);
                else button->setLoading(entry.loading);
                button->setLoadingPhase(loadingPhase_);
            }
        }
    }

    void advanceLoadingAnimation()
    {
        loadingPhase_ = (loadingPhase_ + 1) % 15;
        bool anyLoading = false;
        for (const Entry &entry : entries_) {
            if (entry.loading) {
                anyLoading = true;
                break;
            }
        }
        if (!anyLoading) {
            if (loadingTimer_) loadingTimer_->stop();
            syncVisibleTiles();
            return;
        }
        for (QGridLayout *grid : { builtGrid_, customGrid_ }) {
            if (!grid) continue;
            for (int i = 0; i < grid->count(); ++i) {
                QLayoutItem *item = grid->itemAt(i);
                if (!item) continue;
                auto *button = dynamic_cast<StickerTileButton *>(item->widget());
                if (!button) continue;
                const int key = button->property("stickerIndex").toInt();
                if (key >= 0 && key < entries_.size() && entries_.at(key).loading)
                    button->setLoadingPhase(loadingPhase_);
            }
        }
        if (previewWidget_) previewWidget_->setLoadingPhase(loadingPhase_);
    }

    void updateLoadingTimer()
    {
        bool anyLoading = false;
        for (const Entry &entry : entries_) {
            if (entry.loading) {
                anyLoading = true;
                break;
            }
        }
        if (!loadingTimer_) return;
        if (anyLoading) loadingTimer_->start();
        else loadingTimer_->stop();
    }

    QVector<int> entryIndicesForTab(int tab) const
    {
        QVector<int> indices;
        for (int i = 0; i < entries_.size(); ++i) {
            if (entries_.at(i).builtIn == (tab == 0)) indices.append(i);
        }
        return indices;
    }

    void clearGrid(QGridLayout *grid)
    {
        while (QLayoutItem *item = grid->takeAt(0)) {
            if (QWidget *widget = item->widget()) {
                // 立即隐藏，避免已淘汰的贴画卡片在 deleteLater 生效前叠出一层边框。
                widget->hide();
                widget->deleteLater();
            }
            delete item;
        }
    }

    StickerTileButton *makeTile(int index, QWidget *parent)
    {
        const Entry &entry = entries_.at(index);
        auto *button = new StickerTileButton(entry.image, entry.loading,
                                             entry.name, parent);
        button->setLoadingPhase(loadingPhase_);
        button->setProperty("stickerIndex", index);
        button->setChecked(selectedKey_ == index);
        button->installEventFilter(this);
        if (!entry.builtIn) {
            button->setRemovable(true);
            auto *remove = new QPushButton(QStringLiteral("×"), button);
            remove->setObjectName(QStringLiteral("stickerTileRemove"));
            remove->setToolTip(QObject::tr("删除贴图"));
            remove->setFixedSize(22, 22);
            remove->move(button->width() - 27, 5);
            remove->setCursor(Qt::PointingHandCursor);
            remove->setFocusPolicy(Qt::NoFocus);
            remove->raise();
            connect(remove, &QPushButton::clicked, this, [this, index]{
                removeCustomEntry(index);
            });
        }
        connect(button, &QAbstractButton::clicked, this, [this, index](bool checked){
            selectedKey_ = checked ? index : -1;
            previewKey_ = selectedKey_;
            syncTileChecks();
            updatePreview();
        });
        return button;
    }

    void syncTileChecks()
    {
        for (QGridLayout *grid : { builtGrid_, customGrid_ }) {
            if (!grid) continue;
            for (int i = 0; i < grid->count(); ++i) {
                QLayoutItem *item = grid->itemAt(i);
                if (!item) continue;
                auto *button = dynamic_cast<StickerTileButton *>(item->widget());
                if (!button) continue;
                const int key = button->property("stickerIndex").toInt();
                button->setChecked(key == selectedKey_);
                button->update(button->rect());
                if (card_) card_->update(button->geometry().adjusted(-2, -2, 2, 2));
            }
        }
    }

    void refreshCurrentPage()
    {
        const QVector<int> indices = entryIndicesForTab(currentTab_);
        const int pageCount = qMax(1, (indices.size() + kPageSize - 1) / kPageSize);
        currentPage_ = qBound(0, currentPage_, pageCount - 1);
        if (previousButton_) previousButton_->setEnabled(currentPage_ > 0);
        if (nextButton_) nextButton_->setEnabled(currentPage_ + 1 < pageCount);
        if (pageLabel_) {
            pageLabel_->setText(QObject::tr("%1 / %2")
                                    .arg(currentPage_ + 1).arg(pageCount));
        }

        QGridLayout *grid = currentTab_ == 0 ? builtGrid_ : customGrid_;
        clearGrid(grid);
        const int begin = currentPage_ * kPageSize;
        const int end = qMin(indices.size(), begin + kPageSize);
        for (int i = begin; i < end; ++i) {
            const int local = i - begin;
            StickerTileButton *button = makeTile(indices.at(i), card_);
            grid->addWidget(button, local / 4, local % 4);
        }
        if (customEmpty_) customEmpty_->setVisible(currentTab_ == 1 && indices.isEmpty());
        updatePreview();
    }

    void showTab(int tab)
    {
        currentTab_ = tab;
        currentPage_ = 0;
        pages_->setCurrentIndex(tab);
        previewKey_ = selectedKey_;
        refreshCurrentPage();
    }

    void updatePreview()
    {
        int key = previewKey_;
        if (selectedKey_ < 0 || selectedKey_ >= entries_.size())
            selectedKey_ = -1;
        key = selectedKey_;
        previewKey_ = key;
        if (key < 0) {
            previewWidget_->setImage(QImage(), false);
            previewName_->setText(QObject::tr("未选择贴画"));
            previewMeta_->clear();
        } else {
            const Entry &entry = entries_.at(key);
            previewWidget_->setImage(entry.image, entry.loading);
            previewWidget_->setLoadingPhase(loadingPhase_);
            previewName_->setText(entry.name);
            if (entry.loading) {
                previewMeta_->setText(QObject::tr("正在加载贴画…"));
            } else if (entry.image.isNull()) {
                previewMeta_->setText(QObject::tr("图片无法读取"));
            } else {
                previewMeta_->setText((entry.builtIn
                    ? QObject::tr("内置贴画 · %1 × %2 px")
                    : QObject::tr("我的贴画 · %1 × %2 px"))
                    .arg(entry.image.width()).arg(entry.image.height()));
            }
        }
        const bool ready = selectedKey_ >= 0 && selectedKey_ < entries_.size()
            && !entries_.at(selectedKey_).loading
            && !entries_.at(selectedKey_).image.isNull();
        if (useButton_) useButton_->setEnabled(ready);
    }

    void acceptSelection()
    {
        chosenImages_.clear();
        if (selectedKey_ >= 0 && selectedKey_ < entries_.size()) {
            const Entry &entry = entries_.at(selectedKey_);
            if (!entry.loading && !entry.image.isNull())
                chosenImages_.append(entry.image);
        }
        if (!chosenImages_.isEmpty()) accept();
    }

    void removeCustomEntry(int index)
    {
        if (index < 0 || index >= entries_.size() || entries_.at(index).builtIn)
            return;
        const AppDialog::StandardButton answer = AppDialog::question(
            this, QObject::tr("删除贴图"),
            QObject::tr("要从「我的贴画」中删除这张图片吗？原文件不会被删除。"),
            AppDialog::Yes | AppDialog::No, AppDialog::No);
        if (answer != AppDialog::Yes) return;

        const QString path = entries_.at(index).path;
        QSettings settings;
        QStringList paths = settings.value(QStringLiteral("Sticker/CustomPaths"))
                                .toStringList();
        paths.removeAll(path);
        settings.setValue(QStringLiteral("Sticker/CustomPaths"), paths);

        entries_.removeAt(index);
        if (selectedKey_ == index) {
            selectedKey_ = -1;
        } else if (selectedKey_ > index) {
            --selectedKey_;
        }
        previewKey_ = selectedKey_;
        refreshCurrentPage();
    }

    void chooseCustomImage()
    {
        const QString path = AppDialog::getOpenFileName(
            this, QObject::tr("选择自定义贴画"), QString(),
            QObject::tr("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp)"));
        if (path.isEmpty()) return;
        const QImage image = loadStickerImage(path);
        if (image.isNull()) {
            AppDialog::warning(this, QObject::tr("无法读取贴图"),
                               QObject::tr("所选文件不是可读取的图片，请换一张图片重试。"));
            return;
        }

        int index = -1;
        for (int i = 0; i < entries_.size(); ++i) {
            if (!entries_.at(i).builtIn && entries_.at(i).path == path) {
                index = i;
                break;
            }
        }
        if (index < 0) {
            Entry entry;
            entry.image = image;
            entry.name = QFileInfo(path).completeBaseName();
            entry.path = path;
            entries_.append(entry);
            index = entries_.size() - 1;

            QSettings settings;
            QStringList paths = settings.value(QStringLiteral("Sticker/CustomPaths"))
                                    .toStringList();
            paths.removeAll(path);
            paths.prepend(path);
            settings.setValue(QStringLiteral("Sticker/CustomPaths"), paths);
        }

        selectedKey_ = index;
        previewKey_ = index;
        currentTab_ = 1;
        const QVector<int> custom = entryIndicesForTab(1);
        const int pos = custom.indexOf(index);
        currentPage_ = pos >= 0 ? pos / kPageSize : 0;
        pages_->setCurrentIndex(1);
        if (customTab_) customTab_->setChecked(true);
        refreshCurrentPage();
    }

    static constexpr int kPageSize = 12;
    QWidget *card_ = nullptr;
    QStackedWidget *pages_ = nullptr;
    QGridLayout *builtGrid_ = nullptr;
    QGridLayout *customGrid_ = nullptr;
    QLabel *customEmpty_ = nullptr;
    StickerPreviewWidget *previewWidget_ = nullptr;
    QLabel *previewName_ = nullptr;
    QLabel *previewMeta_ = nullptr;
    QLabel *pageLabel_ = nullptr;
    StickerTabButton *builtTab_ = nullptr;
    StickerTabButton *customTab_ = nullptr;
    QPushButton *importButton_ = nullptr;
    QPushButton *previousButton_ = nullptr;
    QPushButton *nextButton_ = nullptr;
    QPushButton *useButton_ = nullptr;
    QTimer *loadingTimer_ = nullptr;
    QVector<Entry> entries_;
    int selectedKey_ = -1;
    QVector<QImage> chosenImages_;
    int previewKey_ = -1;
    int currentTab_ = 0;
    int currentPage_ = 0;
    int loadingPhase_ = 0;
    bool loadStarted_ = false;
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
            dragOffset_ = Win32::nativeWindowDragOffset(this);
            setCursor(Qt::ClosedHandCursor);
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        Q_UNUSED(event)
        if (dragging_) Win32::moveWindowToCursor(this, dragOffset_);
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
            QString path = AppDialog::getSaveFileName(this, QObject::tr("保存贴图"),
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

void warmUpStickerAssets()
{
    class WarmStickerTask : public QRunnable
    {
    public:
        void run() override
        {
            builtInStickers();
        }
    };
    QThreadPool::globalInstance()->start(new WarmStickerTask);
}

void ScreenshotOverlay::initOverlay(StateStore *store, bool embedded)
{
    store_ = store;
    if (!embedded) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(tr("区域截图"));
    }
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    installEventFilter(this);
    setCursor(Qt::CrossCursor);
}

ScreenshotOverlay::ScreenshotOverlay(StateStore *store, QWidget *parent)
    : QWidget(parent)
{
    initOverlay(store, false);
    // 必须在窗口显示前抓取，避免蒙层和工具栏进入桌面位图。
    captureScreens();
    setGeometry(virtualGeometry_);
    buildToolbars();
    updateUndoRedo();
    updateToolbars();
}

ScreenshotOverlay::ScreenshotOverlay(StateStore *store, const QImage &editImage,
                                     QWidget *parent, bool embedded)
    : QWidget(parent)
{
    imageEditMode_ = true;
    embeddedEditor_ = embedded;
    initOverlay(store, embedded);
    if (!embedded) {
        setWindowTitle(tr("图片编辑"));

        // 编辑已有图片无需抓屏，只计算多屏虚拟桌面范围用于铺满窗口
        QRect united;
        bool first = true;
        qreal scale = 1.0;
        for (QScreen *screen : QGuiApplication::screens()) {
            if (!screen) continue;
            const QRect geometry = screen->geometry();
            united = first ? geometry : united.united(geometry);
            first = false;
            scale = qMax(scale, screen->devicePixelRatio());
        }
        virtualGeometry_ = first ? QRect(0, 0, 1280, 800) : united;
        pixelScaleX_ = pixelScaleY_ = pixelScale_ = scale;
        QScreen *target = QGuiApplication::screenAt(QCursor::pos());
        if (!target) target = QGuiApplication::primaryScreen();
        longShotGlobal_ = target ? target->geometry() : virtualGeometry_;
        setGeometry(virtualGeometry_);
    } else {
        virtualGeometry_ = QRect(mapToGlobal(QPoint(0, 0)), size());
    }
    buildToolbars();
    updateUndoRedo();
    updateToolbars();
    enterLongShotEditor(editImage);
}

ScreenshotOverlay::~ScreenshotOverlay()
{
    if (longShotWheel_) longShotWheel_->stop();
}

void ScreenshotOverlay::captureScreens()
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

    // 统一以“物理像素桌面”为底图：不同缩放比例的显示器在 Qt 逻辑坐标里
    // 会产生空隙/重叠，直接按逻辑并集拼图会出现黑带；按真实物理位置拼接则
    // 与显示器实际排列一致。窗口逻辑坐标按主屏 DPR 归一化，保证无空隙，
    // 且与 Qt 窗口默认所在屏幕的缩放一致。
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

QPointF ScreenshotOverlay::localPointToQtLogical(const QPointF &local) const
{
    if (screenLayouts_.isEmpty() || embeddedEditor_)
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

QRect ScreenshotOverlay::localRectToQtLogical(const QRect &local) const
{
    if (screenLayouts_.isEmpty() || embeddedEditor_)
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

QRect ScreenshotOverlay::qtLogicalRectToLocal(const QRect &qt) const
{
    if (screenLayouts_.isEmpty() || embeddedEditor_)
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

void ScreenshotOverlay::buildToolbars()
{
    toolbar_ = new ShotBar(this);
    optionsBar_ = new ShotBar(this);
    normalOptions_ = new QWidget(optionsBar_);
    mosaicOptions_ = new QWidget(optionsBar_);
    normalOptions_->setAttribute(Qt::WA_TranslucentBackground);
    mosaicOptions_->setAttribute(Qt::WA_TranslucentBackground);
    toolbar_->setObjectName(QStringLiteral("shotMainBar"));
    optionsBar_->setObjectName(QStringLiteral("shotOptionsBar"));

    auto *optionsOuter = new QHBoxLayout(optionsBar_);
    optionsOuter->setContentsMargins(0, 0, 0, 0);
    optionsOuter->setSpacing(0);
    optionsOuter->addWidget(normalOptions_);
    optionsOuter->addWidget(mosaicOptions_);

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
    addTool(Tool::DashedArrow, ShotIcon::DashedArrow, tr("虚线箭头 (D)"));
    addTool(Tool::Line, ShotIcon::Line, tr("直线 (L)"));
    addTool(Tool::Pen, ShotIcon::Pen, tr("自由画笔 (F)"));
    addTool(Tool::Text, ShotIcon::Text, tr("点击输入文字 (T)"));
    addSeparator(mainLayout, toolbar_);
    addTool(Tool::Mosaic, ShotIcon::Mosaic, tr("马赛克 (M)"));

    longShotButton_ = addButton(mainLayout, toolbar_, ShotIcon::LongShot,
        tr("长截图：纵向 / 横向 / 全向滚动拼接"), ShotButtonRole::Normal);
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
        imageEditMode_ ? tr("取消编辑 (Esc)") : tr("取消截图 (Esc)"), ShotButtonRole::Danger);
    QAbstractButton *doneButton = addButton(mainLayout, toolbar_, ShotIcon::Done,
        imageEditMode_ ? tr("完成编辑 (Enter / 双击选区)") : tr("完成截图 (Enter / 双击选区)"),
        ShotButtonRole::Done);

    connect(toolGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        setTool(static_cast<Tool>(id));
    });
    connect(undoButton_, &QAbstractButton::clicked, this, &ScreenshotOverlay::undo);
    connect(redoButton_, &QAbstractButton::clicked, this, &ScreenshotOverlay::redo);
    connect(longShotButton_, &QAbstractButton::clicked, this, [this]{
        auto *popup = new LongShotModePopup([this](int mode) {
            static constexpr LongShotDirection directions[] = {
                LongShotDirection::Vertical,
                LongShotDirection::Horizontal,
                LongShotDirection::Omnidirectional
            };
            longShotDirection_ = directions[qBound(0, mode, 2)];
            startLongShot();
        }, this);
        popup->adjustSize();

        const QPoint buttonTopLeft = longShotButton_->mapToGlobal(QPoint(0, 0));
        QScreen *screen = QGuiApplication::screenAt(
            longShotButton_->mapToGlobal(longShotButton_->rect().center()));
        if (!screen) screen = QGuiApplication::primaryScreen();
        const QRect avail = screen ? screen->availableGeometry()
                                   : QRect(0, 0, 1280, 800);
        int x = buttonTopLeft.x() + longShotButton_->width() / 2
            - popup->width() / 2;
        x = qBound(avail.left() + 8, x,
                   qMax(avail.left() + 8,
                        avail.right() - popup->width() - 8));
        int y = buttonTopLeft.y() + longShotButton_->height() + 6;
        if (y + popup->height() > avail.bottom() - 7) {
            y = buttonTopLeft.y() - popup->height() - 6;
        }
        y = qBound(avail.top() + 8, y,
                   qMax(avail.top() + 8,
                        avail.bottom() - popup->height() - 8));
        popup->move(x, y);
        popup->show();
        popup->raise();
        popup->setFocus(Qt::PopupFocusReason);
    });
    connect(ocrButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::startOcr);
    connect(translateButton, &QAbstractButton::clicked, this,
            &ScreenshotOverlay::startOcrAndTranslate);
    connect(saveButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::saveCapture);
    connect(pinButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::pinCapture);
    connect(cancelButton, &QAbstractButton::clicked, this, &QWidget::close);
    connect(doneButton, &QAbstractButton::clicked, this, &ScreenshotOverlay::finishCapture);
    toolGroup_->button(static_cast<int>(Tool::Select))->setChecked(true);

    auto *optionsLayout = new QHBoxLayout(normalOptions_);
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

    auto *mosaicLayout = new QHBoxLayout(mosaicOptions_);
    mosaicLayout->setContentsMargins(12, 5, 12, 7);
    mosaicLayout->setSpacing(3);

    mosaicShapeGroup_ = new QButtonGroup(this);
    mosaicShapeGroup_->setExclusive(true);
    const QStringList shapeNames = { tr("矩形"), tr("圆形"), tr("涂抹") };
    const QVector<ShotMosaicGlyph> shapeGlyphs = {
        ShotMosaicGlyph::Rectangle, ShotMosaicGlyph::Ellipse, ShotMosaicGlyph::Smudge
    };
    for (int i = 0; i < shapeNames.size(); ++i) {
        auto *button = new ShotMosaicChoiceButton(
            shapeNames.at(i), shapeGlyphs.at(i), true, mosaicOptions_);
        button->setToolTip(tr("马赛克范围：%1").arg(shapeNames.at(i)));
        mosaicShapeGroup_->addButton(button, i);
        mosaicLayout->addWidget(button);
    }
    mosaicShapeGroup_->button(static_cast<int>(mosaicShape_))->setChecked(true);
    connect(mosaicShapeGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        mosaicShape_ = static_cast<MosaicShape>(qBound(0, id, 2));
        update();
    });

    addSeparator(mosaicLayout, mosaicOptions_);
    mosaicEffectGroup_ = new QButtonGroup(this);
    mosaicEffectGroup_->setExclusive(true);
    const QStringList effectNames = {
        tr("小格"), tr("大格"), tr("模糊"), tr("波点"),
        tr("晶体"), tr("砖纹"), tr("全黑")
    };
    for (int i = 0; i < effectNames.size(); ++i) {
        auto *button = new ShotMosaicChoiceButton(
            effectNames.at(i), ShotMosaicGlyph::None, true, mosaicOptions_);
        button->setToolTip(tr("马赛克效果：%1").arg(effectNames.at(i)));
        mosaicEffectGroup_->addButton(button, i);
        mosaicLayout->addWidget(button);
    }
    mosaicEffectGroup_->button(static_cast<int>(mosaicEffect_))->setChecked(true);
    connect(mosaicEffectGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        mosaicEffect_ = static_cast<MosaicEffect>(qBound(0, id, 6));
        update();
    });

    addSeparator(mosaicLayout, mosaicOptions_);
    auto *stickerButton = new ShotMosaicChoiceButton(
        tr("贴图"), ShotMosaicGlyph::Sticker, false, mosaicOptions_);
    stickerButton->setToolTip(tr("选择系统自带贴图或本地自定义图片"));
    connect(stickerButton, &QAbstractButton::clicked,
            this, &ScreenshotOverlay::openStickerPicker);
    mosaicLayout->addWidget(stickerButton);
    mosaicOptions_->hide();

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
    if (operation_ != Operation::None) finishPointerOperation(true);
    if (tool_ == Tool::Text && tool != Tool::Text) commitTextEditor();
    if (tool != Tool::Select) selectedStickerIndex_ = -1;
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
    if (longShotButton_) longShotButton_->setVisible(!longShotEditorActive_);
    toolbar_->setVisible(visible);
    optionsBar_->setVisible(visible && tool_ != Tool::Select);
    if (normalOptions_ && mosaicOptions_) {
        normalOptions_->setVisible(tool_ != Tool::Mosaic);
        mosaicOptions_->setVisible(tool_ == Tool::Mosaic);
        optionsBar_->layout()->activate();
    }
    updateUndoRedo();
    if (!visible) return;

    if (embeddedEditor_) {
        // 嵌入查看器：编辑工具栏固定贴在底部，选项栏位于工具栏正上方
        toolbar_->adjustSize();
        optionsBar_->adjustSize();
        const QSize toolbarSize = toolbar_->sizeHint();
        const QSize optionsSize = optionsBar_->sizeHint();
        const int margin = 6;
        const int gap = 6;
        const int toolbarX = qMax(margin, (width() - toolbarSize.width()) / 2);
        const int toolbarY = height() - margin - toolbarSize.height();
        toolbar_->move(toolbarX, toolbarY);
        toolbar_->raise();
        const bool optionsVisible = visible && tool_ != Tool::Select;
        if (optionsVisible) {
            const int optionsX = qMax(margin, (width() - optionsSize.width()) / 2);
            optionsBar_->move(optionsX, toolbarY - gap - optionsSize.height());
            optionsBar_->raise();
        }
        return;
    }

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
    if (!hasSelection() || tool_ != Tool::Select || selectedStickerIndex_ >= 0)
        return -1;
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
    const QRect bounds = longShotEditorActive_
        ? longShotEditorViewport_.toAlignedRect()
        : QRect(QPoint(0, 0), virtualGeometry_.size());
    return QPoint(qBound(bounds.left(), qRound(pos.x()), qMax(bounds.left(), bounds.right())),
                  qBound(bounds.top(), qRound(pos.y()), qMax(bounds.top(), bounds.bottom())));
}

QPointF ScreenshotOverlay::clampToSelection(const QPointF &pos) const
{
    return QPointF(qBound<qreal>(selection_.left(), pos.x(), selection_.right()),
                   qBound<qreal>(selection_.top(), pos.y(), selection_.bottom()));
}

void ScreenshotOverlay::clearSelection()
{
    smudgeDragging_ = false;
    if (smudgeTimer_) {
        smudgeTimer_->stop();
        smudgeTimer_->deleteLater();
        smudgeTimer_ = nullptr;
    }
    autoWindowSelection_ = false;
    selection_ = QRect();
    annotations_.clear();
    redoAnnotations_.clear();
    annotationsBeforeMove_.clear();
    hasDraft_ = false;
    movingTextIndex_ = -1;
    movingAnnotationIndex_ = -1;
    selectedStickerIndex_ = -1;
    stickerTransformIndex_ = -1;
    stickerResizeHandle_ = -1;
    cancelTextEditor();
    updateUndoRedo();
    updateToolbars();
}

void ScreenshotOverlay::updateAutoWindow()
{
    // 仅在空闲 + 选择工具，且没有已确认选区时，才自动识别 / 切换窗口高亮
    if (longShotEditorActive_) return;
    if (operation_ != Operation::None || tool_ != Tool::Select) return;
    if (hasSelection() && !autoWindowSelection_) return;

    QRect w = Win32::topLevelWindowAt(windowHandle());
    if (w.isValid())
        w = qtLogicalRectToLocal(w);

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
    const QRect bounds = longShotEditorActive_
        ? longShotEditorViewport_.toAlignedRect()
        : QRect(QPoint(0, 0), virtualGeometry_.size());
    const int availableWidth = dx < 0 ? anchor.x() - bounds.left()
        : qMax(0, bounds.right() - anchor.x());
    const int availableHeight = dy < 0 ? anchor.y() - bounds.top()
        : qMax(0, bounds.bottom() - anchor.y());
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
    const QRect bounds = longShotEditorActive_
        ? longShotEditorViewport_.toAlignedRect()
        : QRect(QPoint(0, 0), virtualGeometry_.size());
    topLeft.setX(qBound(bounds.left(), topLeft.x(),
                        qMax(bounds.left(),
                             bounds.right() - pressSelection_.width() + 1)));
    topLeft.setY(qBound(bounds.top(), topLeft.y(),
                        qMax(bounds.top(),
                             bounds.bottom() - pressSelection_.height() + 1)));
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

bool ScreenshotOverlay::annotationCanTransform(const Annotation &annotation) const
{
    switch (annotation.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Arrow:
    case Annotation::Type::Line:
    case Annotation::Type::Pen:
    case Annotation::Type::Sticker:
    case Annotation::Type::Text:
        return true;
    case Annotation::Type::Mosaic:
        return false;
    }
    return false;
}

QRectF ScreenshotOverlay::annotationLocalBounds(const Annotation &annotation) const
{
    switch (annotation.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Sticker:
        return annotation.rect.normalized();
    case Annotation::Type::Arrow:
    case Annotation::Type::Line: {
        QRectF bounds = QRectF(annotation.p1, annotation.p2).normalized();
        if (bounds.width() < 28) {
            const qreal grow = (28 - bounds.width()) / 2.0;
            bounds.adjust(-grow, 0, grow, 0);
        }
        if (bounds.height() < 28) {
            const qreal grow = (28 - bounds.height()) / 2.0;
            bounds.adjust(0, -grow, 0, grow);
        }
        return bounds;
    }
    case Annotation::Type::Pen: {
        if (annotation.points.isEmpty()) return QRectF();
        QRectF bounds = pointListBounds(annotation.points);
        const qreal width = annotationWidth(annotation.widthIndex)
            * qMax<qreal>(0.12, annotation.scaleFactor);
        bounds = bounds.adjusted(-width / 2.0, -width / 2.0,
                                 width / 2.0, width / 2.0);
        if (bounds.width() < 28) {
            const qreal grow = (28 - bounds.width()) / 2.0;
            bounds.adjust(-grow, 0, grow, 0);
        }
        if (bounds.height() < 28) {
            const qreal grow = (28 - bounds.height()) / 2.0;
            bounds.adjust(0, -grow, 0, grow);
        }
        return bounds;
    }
    case Annotation::Type::Text:
        return textAnnotationRect(annotation);
    case Annotation::Type::Mosaic:
        return QRectF();
    }
    return QRectF();
}

QRectF ScreenshotOverlay::annotationBounds(const Annotation &annotation) const
{
    switch (annotation.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Arrow:
    case Annotation::Type::Line:
    case Annotation::Type::Pen:
    case Annotation::Type::Text:
    case Annotation::Type::Sticker: {
        const QVector<QPointF> corners = stickerCorners(annotation);
        if (corners.isEmpty()) return annotationLocalBounds(annotation);
        return pointListBounds(corners);
    }
    case Annotation::Type::Mosaic:
        return annotation.rect.normalized();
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
        QPointF testPos = pos;
        if (annotationCanTransform(a) && qAbs(a.rotation) > 0.001) {
            testPos = rotatedPoint(pos, annotationLocalBounds(a).center(), -a.rotation);
        }
        const qreal width = annotationWidth(a.widthIndex)
            * ((a.type == Annotation::Type::Arrow || a.type == Annotation::Type::Line
                || a.type == Annotation::Type::Pen)
                   ? qMax<qreal>(0.2, a.scaleFactor) : 1.0);
        const qreal tolerance = qMax<qreal>(6.0, width * 2.0 + 2.0);
        switch (a.type) {
        case Annotation::Type::Rectangle: {
            const QRectF rect = a.rect.normalized();
            if (rect.width() < 1 || rect.height() < 1) break;
            const QRectF outer = rect.adjusted(-tolerance, -tolerance, tolerance, tolerance);
            if (!outer.contains(testPos)) break;
            if (!outlineOnly) return i;
            const qreal inset = tolerance * 0.6;
            const QRectF inner = rect.adjusted(inset, inset, -inset, -inset);
            if (inner.width() <= 0 || inner.height() <= 0 || !inner.contains(testPos)) return i;
            break;
        }
        case Annotation::Type::Mosaic: {
            if (a.mosaicShape == MosaicShape::Smudge) {
                const qreal brushTolerance = qMax<qreal>(15.0, kMosaicBrushSize / 2.0);
                const QVector<QPointF> &points = a.points;
                if (points.size() == 1) {
                    if (QLineF(testPos, points.constFirst()).length() <= brushTolerance)
                        return i;
                } else {
                    for (int k = 1; k < points.size(); ++k) {
                        if (pointSegmentDistance(testPos, points.at(k - 1), points.at(k))
                            <= brushTolerance) return i;
                    }
                }
                break;
            }
            const QRectF rect = a.rect.normalized();
            if (rect.width() < 1 || rect.height() < 1) break;
            const QRectF outer = rect.adjusted(-tolerance, -tolerance, tolerance, tolerance);
            if (!outer.contains(testPos)) break;
            if (!outlineOnly) return i;
            if (a.mosaicShape == MosaicShape::Ellipse) {
                const qreal rx = rect.width() / 2.0;
                const qreal ry = rect.height() / 2.0;
                const qreal dx = (testPos.x() - rect.center().x()) / qMax<qreal>(1, rx);
                const qreal dy = (testPos.y() - rect.center().y()) / qMax<qreal>(1, ry);
                if (dx * dx + dy * dy <= 1.0) return i;
            } else {
                const qreal inset = tolerance * 0.6;
                const QRectF inner = rect.adjusted(inset, inset, -inset, -inset);
                if (inner.width() <= 0 || inner.height() <= 0
                    || !inner.contains(testPos)) return i;
            }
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
                const qreal dx = (testPos.x() - rect.center().x()) / ax;
                const qreal dy = (testPos.y() - rect.center().y()) / ay;
                return dx * dx + dy * dy <= 1.0;
            };
            if (!inside(tolerance)) break;
            if (!outlineOnly || !inside(-tolerance * 0.6)) return i;
            break;
        }
        case Annotation::Type::Arrow:
        case Annotation::Type::Line:
            if (QLineF(a.p1, a.p2).length() >= 1
                && pointSegmentDistance(testPos, a.p1, a.p2) <= tolerance) return i;
            break;
        case Annotation::Type::Pen: {
            const QVector<QPointF> &points = a.points;
            if (points.size() == 1) {
                if (QLineF(testPos, points.constFirst()).length() <= tolerance) return i;
            } else {
                for (int k = 1; k < points.size(); ++k) {
                    if (pointSegmentDistance(testPos, points.at(k - 1), points.at(k))
                        <= tolerance) return i;
                }
            }
            break;
        }
        case Annotation::Type::Sticker: {
            const QRectF rect = a.rect.normalized();
            if (rect.contains(testPos)) return i;
            break;
        }
        case Annotation::Type::Text:
            break;
        }
    }
    return -1;
}

QVector<QPointF> ScreenshotOverlay::stickerCorners(const Annotation &annotation) const
{
    if (!annotationCanTransform(annotation)) return {};
    const QRectF rect = annotationLocalBounds(annotation);
    if (rect.isEmpty() && rect.width() < 1 && rect.height() < 1) return {};
    const QPointF center = rect.center();
    const QPointF tl = rotatedPoint(rect.topLeft(), center, annotation.rotation);
    const QPointF tr = rotatedPoint(rect.topRight(), center, annotation.rotation);
    const QPointF br = rotatedPoint(rect.bottomRight(), center, annotation.rotation);
    const QPointF bl = rotatedPoint(rect.bottomLeft(), center, annotation.rotation);
    return {
        tl, tr, br, bl
    };
}

QPointF ScreenshotOverlay::stickerTopCenter(const Annotation &annotation) const
{
    const QVector<QPointF> corners = stickerCorners(annotation);
    if (corners.size() != 4) return QPointF();
    return (corners.at(0) + corners.at(1)) / 2.0;
}

QPointF ScreenshotOverlay::stickerRotationHandle(const Annotation &annotation) const
{
    const QVector<QPointF> corners = stickerCorners(annotation);
    if (corners.size() != 4) return QPointF();
    const QPointF center = annotationLocalBounds(annotation).center();
    const QPointF top = (corners.at(0) + corners.at(1)) / 2.0;
    QLineF outward(center, top);
    if (outward.length() < 0.01) return top;
    outward.setLength(outward.length() + 28.0);
    return outward.p2();
}

int ScreenshotOverlay::stickerTransformHandleAt(const QPointF &pos) const
{
    if (selectedStickerIndex_ < 0 || selectedStickerIndex_ >= annotations_.size())
        return 0;
    const Annotation &annotation = annotations_.at(selectedStickerIndex_);
    if (!annotationCanTransform(annotation)) return 0;
    if (QLineF(pos, stickerRotationHandle(annotation)).length() <= 11.0)
        return 1;
    const QVector<QPointF> corners = stickerCorners(annotation);
    for (int i = 0; i < corners.size(); ++i) {
        if (QLineF(pos, corners.at(i)).length() <= 10.0) return 2 + i;
    }
    const QPointF edges[] = {
        (corners.at(0) + corners.at(1)) / 2.0,
        (corners.at(1) + corners.at(2)) / 2.0,
        (corners.at(2) + corners.at(3)) / 2.0,
        (corners.at(3) + corners.at(0)) / 2.0
    };
    for (int i = 0; i < 4; ++i) {
        if (QLineF(pos, edges[i]).length() <= 9.0) return 6 + i;
    }
    return 0;
}

Qt::CursorShape ScreenshotOverlay::annotationTransformCursor(
    const QPointF &pos, int handle) const
{
    if (handle == 1) return Qt::PointingHandCursor;
    if (handle >= 6 && selectedStickerIndex_ >= 0
        && selectedStickerIndex_ < annotations_.size()) {
        const Annotation &annotation = annotations_.at(selectedStickerIndex_);
        static constexpr qreal vx[4] = { 0.0, 1.0, 0.0, -1.0 };
        static constexpr qreal vy[4] = { -1.0, 0.0, 1.0, 0.0 };
        const int edge = handle - 6;
        const QPointF local(vx[edge], vy[edge]);
        const QPointF world = rotatedPoint(local, QPointF(), annotation.rotation);
        return qAbs(world.x()) > qAbs(world.y())
            ? Qt::SizeHorCursor : Qt::SizeVerCursor;
    }
    if (handle >= 2 && selectedStickerIndex_ >= 0
        && selectedStickerIndex_ < annotations_.size()) {
        const Annotation &annotation = annotations_.at(selectedStickerIndex_);
        const QPointF center = annotationLocalBounds(annotation).center();
        const QPointF local = rotatedPoint(pos, center, -annotation.rotation);
        const QPointF delta = local - center;
        // 左上/右下为 FDiag（↖↘），右上/左下为 BDiag（↗↙）。
        return delta.x() * delta.y() >= 0.0
            ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
    }
    return Qt::SizeFDiagCursor;
}

void ScreenshotOverlay::updateStickerTransform(const QPointF &pos)
{
    if (stickerTransformIndex_ < 0
        || stickerTransformIndex_ >= annotations_.size()) return;
    Annotation &annotation = annotations_[stickerTransformIndex_];
    if (!annotationCanTransform(annotation)) return;
    const QPointF center = annotationLocalBounds(annotation).center();

    if (operation_ == Operation::RotateSticker) {
        const QPointF delta = pos - center;
        if (QLineF(QPointF(), delta).length() < 2.0) return;
        const qreal angle = qRadiansToDegrees(qAtan2(delta.y(), delta.x()));
        qreal rotation = angle + stickerRotationOffset_;
        while (rotation > 180.0) rotation -= 360.0;
        while (rotation <= -180.0) rotation += 360.0;
        annotation.rotation = rotation;
        return;
    }

    if (operation_ != Operation::ResizeSticker) return;
    if (stickerResizeHandle_ < 0 || stickerResizeHandle_ > 7) return;
    const QPointF clamped = clampToSelection(pos);
    const QVector<QPointF> startCorners = stickerCorners(transformStartAnnotation_);
    if (startCorners.size() != 4) return;
    const QPointF anchorWorld = [&]() {
        if (stickerResizeHandle_ <= 3)
            return startCorners.at((stickerResizeHandle_ + 2) % 4);
        switch (stickerResizeHandle_) {
        case 4: return (startCorners.at(2) + startCorners.at(3)) / 2.0;
        case 5: return (startCorners.at(0) + startCorners.at(3)) / 2.0;
        case 6: return (startCorners.at(0) + startCorners.at(1)) / 2.0;
        default: return (startCorners.at(1) + startCorners.at(2)) / 2.0;
        }
    }();
    const QRectF selectionBounds = QRectF(selection_).adjusted(-0.5, -0.5, 0.5, 0.5);
    auto fitsSelection = [&](const Annotation &candidate) {
        const QVector<QPointF> corners = stickerCorners(candidate);
        if (corners.size() != 4) return false;
        for (const QPointF &corner : corners)
            if (!selectionBounds.contains(corner)) return false;
        return true;
    };

    Annotation candidate = resizedAnnotationFromHandle(
        transformStartAnnotation_, stickerResizeHandle_, clamped);
    if (!fitsSelection(candidate)) {
        // 旋转后的框在斜向拖动时可能先碰到选区边界。沿“对角锚点 → 指针”
        // 方向二分，保留允许的最大宽高，避免整个标注越出导出范围。
        QPointF low = anchorWorld;
        QPointF high = clamped;
        Annotation best = resizedAnnotationFromHandle(
            transformStartAnnotation_, stickerResizeHandle_, low);
        if (fitsSelection(best)) {
            for (int i = 0; i < 22; ++i) {
                const QPointF mid = (low + high) / 2.0;
                const Annotation test = resizedAnnotationFromHandle(
                    transformStartAnnotation_, stickerResizeHandle_, mid);
                if (fitsSelection(test)) {
                    low = mid;
                    best = test;
                } else {
                    high = mid;
                }
            }
        }
        candidate = best;
    }
    annotation = candidate;
}

ScreenshotOverlay::Annotation ScreenshotOverlay::resizedAnnotationFromHandle(
    const Annotation &start, int handle, const QPointF &pointerWorld) const
{
    Annotation target = start;
    const QRectF startBounds = annotationLocalBounds(start);
    if (startBounds.width() < 0.001 || startBounds.height() < 0.001)
        return target;
    const QVector<QPointF> corners = stickerCorners(start);
    if (corners.size() != 4 || handle < 0 || handle > 7) return target;

    static constexpr qreal signsX[8] = {
        -1.0, 1.0, 1.0, -1.0, 0.0, 1.0, 0.0, -1.0
    };
    static constexpr qreal signsY[8] = {
        -1.0, -1.0, 1.0, 1.0, -1.0, 0.0, 1.0, 0.0
    };
    QPointF anchorWorld;
    if (handle <= 3) {
        anchorWorld = corners.at((handle + 2) % 4);
    } else {
        switch (handle) {
        case 4: anchorWorld = (corners.at(2) + corners.at(3)) / 2.0; break;
        case 5: anchorWorld = (corners.at(0) + corners.at(3)) / 2.0; break;
        case 6: anchorWorld = (corners.at(0) + corners.at(1)) / 2.0; break;
        default: anchorWorld = (corners.at(1) + corners.at(2)) / 2.0; break;
        }
    }
    const QPointF pointerLocal = rotatedPoint(
        pointerWorld, anchorWorld, -start.rotation);
    const QPointF delta = pointerLocal - anchorWorld;
    const qreal minSize = (start.type == Annotation::Type::Arrow
                           || start.type == Annotation::Type::Line
                           || start.type == Annotation::Type::Pen) ? 28.0 : 12.0;
    const bool resizeX = signsX[handle] != 0.0;
    const bool resizeY = signsY[handle] != 0.0;
    const qreal width = resizeX
        ? qMax(minSize, delta.x() * signsX[handle]) : startBounds.width();
    const qreal height = resizeY
        ? qMax(minSize, delta.y() * signsY[handle]) : startBounds.height();
    const QPointF localCenter(resizeX ? signsX[handle] * width / 2.0 : 0.0,
                              resizeY ? signsY[handle] * height / 2.0 : 0.0);
    const QPointF centerWorld = anchorWorld
        + rotatedPoint(localCenter, QPointF(), start.rotation);
    const qreal scaleX = width / startBounds.width();
    const qreal scaleY = height / startBounds.height();
    const QPointF oldCenter = startBounds.center();
    const auto mapPoint = [&](const QPointF &point) {
        return centerWorld + QPointF((point.x() - oldCenter.x()) * scaleX,
                                     (point.y() - oldCenter.y()) * scaleY);
    };

    switch (start.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Sticker:
        target.rect = QRectF(centerWorld - QPointF(width / 2.0, height / 2.0),
                             QSizeF(width, height));
        break;
    case Annotation::Type::Arrow:
    case Annotation::Type::Line:
        target.p1 = mapPoint(start.p1);
        target.p2 = mapPoint(start.p2);
        break;
    case Annotation::Type::Pen:
        target.points.clear();
        target.points.reserve(start.points.size());
        for (const QPointF &point : start.points)
            target.points.append(mapPoint(point));
        break;
    case Annotation::Type::Text: {
        target.stretchX = qBound<qreal>(0.05, start.stretchX * scaleX, 20.0);
        target.stretchY = qBound<qreal>(0.05, start.stretchY * scaleY, 20.0);
        target.rect = QRectF(QPointF(0, 0), QSizeF(1, 1));
        const QRectF zeroRect = textAnnotationRect(target);
        const QPointF desiredTopLeft =
            centerWorld - QPointF(width / 2.0, height / 2.0);
        target.rect.moveTopLeft(desiredTopLeft - zeroRect.topLeft());
        break;
    }
    case Annotation::Type::Mosaic:
        break;
    }
    return target;
}

void ScreenshotOverlay::scaleAnnotationFrom(Annotation &target, const Annotation &start,
                                            qreal scale, const QPointF &center) const
{
    target = start;
    switch (start.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
    case Annotation::Type::Sticker: {
        const QSizeF size(start.rect.width() * scale, start.rect.height() * scale);
        target.rect = QRectF(center - QPointF(size.width() / 2.0,
                                              size.height() / 2.0), size);
        break;
    }
    case Annotation::Type::Arrow:
    case Annotation::Type::Line:
        target.p1 = center + (start.p1 - center) * scale;
        target.p2 = center + (start.p2 - center) * scale;
        target.scaleFactor = qBound<qreal>(0.2, start.scaleFactor * scale, 6.0);
        break;
    case Annotation::Type::Pen:
        target.points.clear();
        target.points.reserve(start.points.size());
        for (const QPointF &point : start.points)
            target.points.append(center + (point - center) * scale);
        target.scaleFactor = qBound<qreal>(0.2, start.scaleFactor * scale, 6.0);
        break;
    case Annotation::Type::Text:
        target.scaleFactor = qBound<qreal>(0.2, start.scaleFactor * scale, 8.0);
        target.rect.translate(center - textAnnotationRect(target).center());
        break;
    case Annotation::Type::Mosaic:
        break;
    }
}

bool ScreenshotOverlay::annotationMatchesTool(const Annotation &annotation) const
{
    switch (tool_) {
    case Tool::Rectangle: return annotation.type == Annotation::Type::Rectangle;
    case Tool::Ellipse:   return annotation.type == Annotation::Type::Ellipse;
    case Tool::Arrow:     return annotation.type == Annotation::Type::Arrow
                                 && !annotation.dashed;
    case Tool::Line:      return annotation.type == Annotation::Type::Line;
    case Tool::DashedArrow: return annotation.type == Annotation::Type::Arrow
                                 && annotation.dashed;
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
    if (longShotEditorActive_) {
        const QRect full = longShotEditorViewport_.toAlignedRect();
        if (full.isEmpty()) return;
        const QPoint current(qBound(full.left(), qRound(pos.x()), full.right()),
                             qBound(full.top(), qRound(pos.y()), full.bottom()));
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
        selection_ = QRect(QPoint(left, top), QPoint(right, bottom))
                         .normalized().intersected(full);
        if (!selection_.isEmpty() && longShotEditorScale_ > 0.0001) {
            longShotEditorCropEdited_ = true;
            longShotEditorCrop_ = QRectF(
                (selection_.left() - longShotEditorViewport_.left())
                    / longShotEditorScale_,
                (selection_.top() - longShotEditorViewport_.top())
                    / longShotEditorScale_,
                selection_.width() / longShotEditorScale_,
                selection_.height() / longShotEditorScale_)
                    .intersected(QRectF(longShotEditorSource_.rect()));
        }
        return;
    }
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
        draft_.rect = QRectF(pressPoint_, point).normalized();
        break;
    case Annotation::Type::Mosaic:
        if (draft_.mosaicShape == MosaicShape::Smudge) {
            if (draft_.points.isEmpty()
                || QLineF(draft_.points.constLast(), point).length() >= 2.0) {
                draft_.points.append(point);
            }
            if (!draft_.points.isEmpty()) {
                const QRectF bounds = pointListBounds(draft_.points);
                const qreal radius = kMosaicBrushSize / 2.0;
                draft_.rect = bounds.adjusted(-radius, -radius, radius, radius);
            }
        } else {
            draft_.rect = QRectF(pressPoint_, point).normalized();
        }
        break;
    case Annotation::Type::Arrow:
    case Annotation::Type::Line:
        draft_.p2 = point;
        break;
    case Annotation::Type::Pen:
        if (draft_.points.isEmpty()
            || QLineF(draft_.points.constLast(), point).length() >= 1.25) {
            draft_.points.append(point);
        }
        break;
    case Annotation::Type::Text:
    case Annotation::Type::Sticker:
        break;
    }
}

void ScreenshotOverlay::appendSmudgePoint(const QPointF &pos)
{
    if ((!smudgeDragging_ && operation_ != Operation::DrawSmudge)
        || !hasDraft_ || draft_.type != Annotation::Type::Mosaic
        || draft_.mosaicShape != MosaicShape::Smudge) return;
    const QPointF point = clampToSelection(pos);
    if (draft_.points.isEmpty()) {
        draft_.points.append(point);
    } else {
        const QPointF last = draft_.points.constLast();
        const QLineF segment(last, point);
        if (segment.length() < 0.75) return;
        // 快速拖动时按 3px 间距补点，确保笔迹始终连续而不是只落下几个孤立点。
        const int steps = qBound(1, qCeil(segment.length() / 3.0), 96);
        const QPointF delta = point - last;
        for (int i = 1; i <= steps; ++i)
            draft_.points.append(last + delta * (qreal(i) / steps));
    }

    const QRectF bounds = pointListBounds(draft_.points);
    const qreal radius = kMosaicBrushSize / 2.0;
    draft_.rect = bounds.adjusted(-radius, -radius, radius, radius);
    update();
}

int ScreenshotOverlay::commitDraft()
{
    if (!hasDraft_) return -1;
    auto boundedSize = [&](QSizeF desired, const QPointF &near) {
        const qreal areaW = qMax<qreal>(1.0, selection_.width());
        const qreal areaH = qMax<qreal>(1.0, selection_.height());
        const qreal margin = qMin<qreal>(4.0, qMin(areaW, areaH) * 0.1);
        const qreal maxW = qMax<qreal>(1.0, areaW - margin * 2.0);
        const qreal maxH = qMax<qreal>(1.0, areaH - margin * 2.0);
        desired.setWidth(qMin(desired.width(), maxW));
        desired.setHeight(qMin(desired.height(), maxH));
        QPointF center = near;
        center.setX(qBound(selection_.left() + desired.width() / 2.0 + margin,
                           center.x(),
                           selection_.left() + areaW - desired.width() / 2.0 - margin));
        center.setY(qBound(selection_.top() + desired.height() / 2.0 + margin,
                           center.y(),
                           selection_.top() + areaH - desired.height() / 2.0 - margin));
        return QRectF(center - QPointF(desired.width() / 2.0,
                                       desired.height() / 2.0), desired);
    };

    // 单击绘制工具时生成可直接变换的默认对象；拖拽仍按手势尺寸创建。
    if (draft_.type == Annotation::Type::Rectangle
        && (draft_.rect.width() < 4 || draft_.rect.height() < 4)) {
        draft_.rect = boundedSize(QSizeF(180, 110), pressPoint_);
    } else if (draft_.type == Annotation::Type::Ellipse
               && (draft_.rect.width() < 4 || draft_.rect.height() < 4)) {
        draft_.rect = boundedSize(QSizeF(140, 100), pressPoint_);
    } else if ((draft_.type == Annotation::Type::Arrow
                || draft_.type == Annotation::Type::Line)
               && QLineF(draft_.p1, draft_.p2).length() < 6) {
        const qreal areaW = qMax<qreal>(1.0, selection_.width() - 8.0);
        const qreal half = qMin<qreal>(78.0, qMax<qreal>(4.0,
                                                         areaW * 0.25));
        const qreal marginY = qMin<qreal>(18.0, selection_.height() * 0.25);
        const QPointF center(
            qBound(selection_.left() + half, pressPoint_.x(),
                   selection_.left() + qMax<qreal>(1.0, selection_.width()) - half),
            qBound(selection_.top() + marginY, pressPoint_.y(),
                   selection_.top() + selection_.height() - marginY));
        draft_.p1 = QPointF(center.x() - half, center.y());
        draft_.p2 = QPointF(center.x() + half, center.y());
    } else if (draft_.type == Annotation::Type::Pen && draft_.points.size() <= 1) {
        const qreal areaW = qMax<qreal>(1.0, selection_.width() - 8.0);
        const qreal half = qMin<qreal>(66.0, qMax<qreal>(4.0,
                                                         areaW * 0.22));
        const qreal margin = qMin<qreal>(4.0,
            qMin(selection_.width(), selection_.height()) * 0.1);
        const qreal y = qBound(selection_.top() + margin, pressPoint_.y(),
                               selection_.top() + selection_.height() - margin);
        const qreal left = qBound(selection_.left() + margin, pressPoint_.x() - half,
                                  selection_.left() + qMax<qreal>(1.0, selection_.width())
                                      - margin - half * 2.0);
        draft_.points.clear();
        for (int i = 0; i <= 12; ++i)
            draft_.points.append(QPointF(left + half * 2.0 * i / 12.0, y));
    }

    bool accept = false;
    switch (draft_.type) {
    case Annotation::Type::Rectangle:
    case Annotation::Type::Ellipse:
        accept = draft_.rect.width() >= 2 && draft_.rect.height() >= 2;
        break;
    case Annotation::Type::Mosaic:
        accept = draft_.mosaicShape == MosaicShape::Smudge
            ? !draft_.points.isEmpty()
            : draft_.rect.width() >= 2 && draft_.rect.height() >= 2;
        break;
    case Annotation::Type::Arrow:
    case Annotation::Type::Line:
        accept = QLineF(draft_.p1, draft_.p2).length() >= 4;
        break;
    case Annotation::Type::Pen:
        accept = !draft_.points.isEmpty();
        break;
    case Annotation::Type::Text:
    case Annotation::Type::Sticker:
        break;
    }
    int committed = -1;
    const Annotation::Type committedType = draft_.type;
    if (accept) {
        committed = annotations_.size();
        pushAnnotation(draft_);
    }
    draft_ = Annotation();
    hasDraft_ = false;
    if (committed >= 0 && (committedType == Annotation::Type::Rectangle
                           || committedType == Annotation::Type::Ellipse
                           || committedType == Annotation::Type::Arrow
                           || committedType == Annotation::Type::Line
                           || committedType == Annotation::Type::Pen)) {
        setTool(Tool::Select);
        selectedStickerIndex_ = committed;
        setCursor(Qt::OpenHandCursor);
        update();
    }
    return committed;
}

void ScreenshotOverlay::finishPointerOperation(bool commit)
{
    smudgeDragging_ = false;
    if (smudgeTimer_) {
        smudgeTimer_->stop();
        smudgeTimer_->deleteLater();
        smudgeTimer_ = nullptr;
    }
    if (operation_ == Operation::None && !hasDraft_) return;

    const Operation finished = operation_;
    if (commit) {
        if (hasDraft_) commitDraft();
    } else {
        // 中止当前手势时恢复拖动前的几何状态，避免撤销后仍保留半截移动结果。
        switch (finished) {
        case Operation::MoveSelection:
            annotations_ = annotationsBeforeMove_;
            break;
        case Operation::MoveText:
            if (movingTextIndex_ >= 0 && movingTextIndex_ < annotations_.size())
                annotations_[movingTextIndex_] = textBeforeMove_;
            break;
        case Operation::MoveAnnotation:
            if (movingAnnotationIndex_ >= 0
                && movingAnnotationIndex_ < annotations_.size()) {
                annotations_[movingAnnotationIndex_] = annotationBeforeMove_;
            }
            break;
        case Operation::RotateSticker:
        case Operation::ResizeSticker:
            if (stickerTransformIndex_ >= 0
                && stickerTransformIndex_ < annotations_.size()) {
                annotations_[stickerTransformIndex_] = transformStartAnnotation_;
            }
            break;
        default:
            break;
        }
        draft_ = Annotation();
        hasDraft_ = false;
    }

    operation_ = Operation::None;
    activeHandle_ = -1;
    movingTextIndex_ = -1;
    movingAnnotationIndex_ = -1;
    stickerTransformIndex_ = -1;
    stickerResizeHandle_ = -1;
    annotationsBeforeMove_.clear();

    if (finished == Operation::CreateSelection) {
        if (!hasSelection()) clearSelection();
        else setTool(Tool::Select);
    } else if (finished == Operation::ResizeSelection) {
        if (!hasSelection()) clearSelection();
    } else if (finished == Operation::WindowClick && commit) {
        autoWindowSelection_ = false;
        setTool(Tool::Select);
    }

    updateToolbars();
    update();
}

void ScreenshotOverlay::pushAnnotation(const Annotation &annotation)
{
    annotations_.append(annotation);
    redoAnnotations_.clear();
    updateUndoRedo();
}

void ScreenshotOverlay::undo()
{
    if (operation_ != Operation::None || hasDraft_) {
        finishPointerOperation(false);
        return;
    }
    if (annotations_.isEmpty()) return;
    redoAnnotations_.append(annotations_.takeLast());
    if (selectedStickerIndex_ >= annotations_.size()) selectedStickerIndex_ = -1;
    updateUndoRedo();
    update();
}

void ScreenshotOverlay::redo()
{
    if (operation_ != Operation::None || hasDraft_) {
        finishPointerOperation(false);
        return;
    }
    if (redoAnnotations_.isEmpty()) return;
    annotations_.append(redoAnnotations_.takeLast());
    if (selectedStickerIndex_ >= annotations_.size()) selectedStickerIndex_ = -1;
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
    font.setPixelSize(qMax(6, qRound(annotationFontSize(annotation.widthIndex)
                                     * qMax<qreal>(0.2, annotation.scaleFactor))));
    const QFontMetricsF metrics(font);
    // drawText 以 (rect.left(), rect.top() + ascent + 2) 为基线原点绘制。
    const QPointF baseline(annotation.rect.left(),
                           annotation.rect.top() + metrics.ascent() + 2);
    const QRectF base = metrics.boundingRect(annotation.text).translated(baseline)
        .adjusted(-3, -3, 3, 3);
    const QPointF anchor = annotation.rect.topLeft();
    const auto stretched = [&](const QPointF &point) {
        return anchor + QPointF((point.x() - anchor.x())
                                    * qMax<qreal>(0.05, annotation.stretchX),
                                (point.y() - anchor.y())
                                    * qMax<qreal>(0.05, annotation.stretchY));
    };
    return QRectF(stretched(base.topLeft()), stretched(base.bottomRight()))
        .normalized();
}

int ScreenshotOverlay::textAnnotationAt(const QPointF &pos) const
{
    // 后绘制的覆盖在上层，从后往前找命中的最上层文字。
    for (int i = annotations_.size() - 1; i >= 0; --i) {
        const Annotation &a = annotations_.at(i);
        if (a.type != Annotation::Type::Text) continue;
        const QRectF rect = textAnnotationRect(a);
        const QPointF local = rotatedPoint(pos, rect.center(), -a.rotation);
        if (rect.contains(local)) return i;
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

    int selectedIndex = -1;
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
            selectedIndex = editingIndex;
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
        selectedIndex = annotations_.size() - 1;
    }
    if (selectedIndex >= 0) {
        setTool(Tool::Select);
        selectedStickerIndex_ = selectedIndex;
        setCursor(Qt::OpenHandCursor);
    } else {
        selectedStickerIndex_ = -1;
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
    const int fontSize = qMax(6, qRound(annotationFontSize(widthIndex_)
                                       * qMax<qreal>(0.2, a.scaleFactor)));
    font.setPixelSize(fontSize);
    const QFontMetricsF metrics(font);
    int editorWidth = qMin(240, qMax(100, selection_.width() - 8));
    editorWidth = qMax(editorWidth,
                       qRound(metrics.horizontalAdvance(a.text)) + 16);
    const int editorHeight = qMax(32, fontSize + 12);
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
    if (!hasSelection()) return QImage();

    QImage source;
    QRectF outputSelection;
    qreal outputScaleX = pixelScaleX_;
    qreal outputScaleY = pixelScaleY_;
    if (longShotEditorActive_) {
        source = longShotEditorSource_;
        outputSelection = QRectF(selection_).intersected(longShotEditorViewport_);
        outputScaleX = outputScaleY =
            1.0 / qMax<qreal>(0.0001, longShotEditorScale_);
    } else {
        source = desktop_;
        outputSelection = QRectF(selection_).intersected(
            QRectF(0, 0, virtualGeometry_.width(), virtualGeometry_.height()));
    }
    if (source.isNull() || outputSelection.width() < kMinimumSelection
        || outputSelection.height() < kMinimumSelection) return QImage();

    QSize outputSize;
    if (longShotEditorActive_) {
        outputSize = QSize(
            qMax(1, qRound(outputSelection.width() * outputScaleX)),
            qMax(1, qRound(outputSelection.height() * outputScaleY)));
    } else {
        // 以物理画布边界为基准计算左右/上下端点，而不是先把逻辑宽度乘倍率
        // 再单独四舍五入。整屏选区因此严格等于 desktop_ 的原生宽高。
        const int left = qBound(0, qRound(outputSelection.left() * outputScaleX),
                                desktop_.width());
        const int right = qBound(0,
            qRound((outputSelection.left() + outputSelection.width()) * outputScaleX),
            desktop_.width());
        const int top = qBound(0, qRound(outputSelection.top() * outputScaleY),
                               desktop_.height());
        const int bottom = qBound(0,
            qRound((outputSelection.top() + outputSelection.height()) * outputScaleY),
            desktop_.height());
        outputSize = QSize(qMax(1, right - left), qMax(1, bottom - top));
    }
    QImage result(outputSize, QImage::Format_ARGB32_Premultiplied);
    result.setDevicePixelRatio(1.0);   // image.width()/height() 就是导出物理像素
    result.setDotsPerMeterX(source.dotsPerMeterX());
    result.setDotsPerMeterY(source.dotsPerMeterY());
    result.fill(Qt::transparent);

    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(outputScaleX, outputScaleY);
    p.translate(-outputSelection.topLeft());
    if (longShotEditorActive_) {
        p.drawImage(longShotEditorViewport_, source);
    } else {
        p.drawImage(QRectF(0, 0, desktop_.width() / pixelScaleX_,
                           desktop_.height() / pixelScaleY_), desktop_);
    }
    p.save();
    p.setClipRect(outputSelection, Qt::IntersectClip);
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
    if (annotationCanTransform(annotation) && qAbs(annotation.rotation) > 0.001) {
        const QPointF center = annotationLocalBounds(annotation).center();
        p.translate(center);
        p.rotate(annotation.rotation);
        p.translate(-center);
    }

    switch (annotation.type) {
    case Annotation::Type::Rectangle:
        p.drawRect(annotation.rect);
        break;
    case Annotation::Type::Ellipse:
        p.drawEllipse(annotation.rect);
        break;
    case Annotation::Type::Line: {
        const qreal stroke = width * qMax<qreal>(0.2, annotation.scaleFactor);
        p.setPen(QPen(color, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(annotation.p1, annotation.p2);
        break;
    }
    case Annotation::Type::Arrow: {
        const qreal stroke = width * qMax<qreal>(0.2, annotation.scaleFactor);
        if (annotation.dashed) {
            QPen dashPen(color, stroke, Qt::CustomDashLine, Qt::RoundCap, Qt::RoundJoin);
            dashPen.setDashPattern({ 3.0, 2.4 });
            p.setPen(dashPen);
        } else {
            p.setPen(QPen(color, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        }
        QLineF line(annotation.p1, annotation.p2);
        if (line.length() < 0.01) break;
        const qreal ux = line.dx() / line.length();
        const qreal uy = line.dy() / line.length();
        const qreal headLength = 9.0 + stroke * 2.2;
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
        const qreal stroke = width * qMax<qreal>(0.2, annotation.scaleFactor);
        p.setPen(QPen(color, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QVector<QPointF> &points = annotation.points;
        if (points.isEmpty()) break;
        if (points.size() == 1) {
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawEllipse(points.first(), stroke / 2.0, stroke / 2.0);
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
        const QImage sourceImage = longShotEditorActive_ ? longShotEditorSource_ : desktop_;
        if (sourceImage.isNull()) break;
        QRectF bounds = annotation.rect.normalized();
        const QVector<QPointF> &points = annotation.points;
        if (annotation.mosaicShape == MosaicShape::Smudge && !points.isEmpty()) {
            const QRectF pointBounds = pointListBounds(points);
            const qreal radius = kMosaicBrushSize / 2.0;
            bounds = pointBounds.adjusted(-radius, -radius, radius, radius);
        }
        bounds = bounds.intersected(QRectF(selection_));
        if (bounds.width() < 1 || bounds.height() < 1) break;

        const qreal mapScaleX = longShotEditorActive_
            ? 1.0 / qMax<qreal>(0.0001, longShotEditorScale_)
            : qMax<qreal>(1.0, pixelScaleX_);
        const qreal mapScaleY = longShotEditorActive_
            ? 1.0 / qMax<qreal>(0.0001, longShotEditorScale_)
            : qMax<qreal>(1.0, pixelScaleY_);
        const qreal mapScale = qMax(mapScaleX, mapScaleY);
        const QPointF mapOrigin = longShotEditorActive_
            ? longShotEditorViewport_.topLeft() : QPointF();
        const QRect source = QRectF((bounds.left() - mapOrigin.x()) * mapScaleX,
                                    (bounds.top() - mapOrigin.y()) * mapScaleY,
                                    bounds.width() * mapScaleX,
                                    bounds.height() * mapScaleY)
            .toAlignedRect().intersected(sourceImage.rect());
        if (source.isEmpty()) break;

        const QImage effect = mosaickedImage(
            sourceImage.copy(source), static_cast<int>(annotation.mosaicEffect), mapScale);
        if (effect.isNull()) break;

        QPainterPath clip;
        if (annotation.mosaicShape == MosaicShape::Rectangle) {
            clip.addRect(annotation.rect.normalized());
        } else if (annotation.mosaicShape == MosaicShape::Ellipse) {
            clip.addEllipse(annotation.rect.normalized());
        } else if (points.size() == 1) {
            const qreal radius = kMosaicBrushSize / 2.0;
            clip.addEllipse(points.constFirst(), radius, radius);
        } else if (!points.isEmpty()) {
            QPainterPath brush;
            brush.moveTo(points.constFirst());
            if (points.size() == 2) {
                brush.lineTo(points.constLast());
            } else {
                for (int i = 1; i < points.size() - 1; ++i) {
                    const QPointF middle = (points.at(i) + points.at(i + 1)) / 2.0;
                    brush.quadTo(points.at(i), middle);
                }
                brush.lineTo(points.constLast());
            }
            QPainterPathStroker stroker;
            stroker.setWidth(kMosaicBrushSize);
            stroker.setCapStyle(Qt::RoundCap);
            stroker.setJoinStyle(Qt::RoundJoin);
            clip = stroker.createStroke(brush);
        }
        if (clip.isEmpty()) break;

        const QRectF target(source.x() / mapScaleX + mapOrigin.x(),
                            source.y() / mapScaleY + mapOrigin.y(),
                            source.width() / mapScaleX, source.height() / mapScaleY);
        p.save();
        p.setClipPath(clip, Qt::IntersectClip);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(target, effect);
        p.restore();
        break;
    }
    case Annotation::Type::Sticker: {
        if (annotation.stickerImage.isNull()) break;
        const QRectF rect = annotation.rect.normalized();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(rect, annotation.stickerImage);
        break;
    }
    case Annotation::Type::Text: {
        QFont font = p.font();
        font.setPixelSize(qMax(6, qRound(annotationFontSize(annotation.widthIndex)
                                         * qMax<qreal>(0.2, annotation.scaleFactor))));
        p.setFont(font);
        p.setPen(color);
        p.setBrush(Qt::NoBrush);
        const QFontMetricsF metrics(font);
        const QPointF anchor = annotation.rect.topLeft();
        p.save();
        p.translate(anchor);
        p.scale(qMax<qreal>(0.05, annotation.stretchX),
                qMax<qreal>(0.05, annotation.stretchY));
        p.translate(-anchor);
        p.drawText(QPointF(annotation.rect.left(),
                           annotation.rect.top() + metrics.ascent() + 2),
                   annotation.text);
        p.restore();
        break;
    }
    }
    p.restore();
}

void ScreenshotOverlay::drawMagnifier(QPainter &p) const
{
    if (!mouseInside_ || textEditor_ || desktop_.isNull() || longShotEditorActive_) return;
    if (hasSelection() && operation_ != Operation::CreateSelection) return;

    constexpr qreal diameter = 104.0;
    constexpr qreal zoom = 3.0;
    QRectF target(mousePosition_.x() + 20, mousePosition_.y() + 20, diameter, diameter);
    if (target.right() > width() - 5) target.moveRight(mousePosition_.x() - 20);
    if (target.bottom() > height() - 5) target.moveBottom(mousePosition_.y() - 20);
    target.moveLeft(qBound(5.0, target.left(), qMax(5.0, width() - diameter - 5)));
    target.moveTop(qBound(5.0, target.top(), qMax(5.0, height() - diameter - 5)));

    const qreal logicalSourceSize = diameter / zoom;
    const QRectF source(
        (mousePosition_.x() - logicalSourceSize / 2.0) * pixelScaleX_,
        (mousePosition_.y() - logicalSourceSize / 2.0) * pixelScaleY_,
        logicalSourceSize * pixelScaleX_, logicalSourceSize * pixelScaleY_);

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
    if (longShotEditorActive_ && !longShotEditorSource_.isNull()) {
        // 窗口启用了 WA_OpaquePaintEvent，Qt 不会在重绘前清空后备缓冲。
        // 缩放后视口会改变，必须用 Source 模式写入不透明底色覆盖整张旧画面，
        // 否则上一次放大时留在视口外的像素会变成虚影。
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), embeddedEditor_ ? QColor(20, 24, 31) : QColor(7, 12, 22));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.save();
        p.setClipRect(QRectF(rect()));
        p.drawImage(longShotEditorViewport_, longShotEditorSource_,
                    QRectF(longShotEditorSource_.rect()));
        p.restore();
    } else {
        p.drawImage(QRectF(rect()), desktop_, QRectF(desktop_.rect()));

        // 先整体压暗，再把选区内的原始桌面位图绘制回来。
        p.fillRect(rect(), QColor(7, 12, 22, 128));
        if (!selection_.isNull() && selection_.isValid()) {
            const QRectF source(selection_.left() * pixelScaleX_,
                                selection_.top() * pixelScaleY_,
                                selection_.width() * pixelScaleX_,
                                selection_.height() * pixelScaleY_);
            p.drawImage(QRectF(selection_), desktop_, source);
        }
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
        const qreal dimensionScaleX = longShotEditorActive_
            ? 1.0 / qMax<qreal>(0.0001, longShotEditorScale_) : pixelScaleX_;
        const qreal dimensionScaleY = longShotEditorActive_
            ? 1.0 / qMax<qreal>(0.0001, longShotEditorScale_) : pixelScaleY_;
        const QString sizeText = autoWindowSelection_
            ? tr("%1 × %2    点击确认 · 拖动自定义选区")
                .arg(qRound(selection_.width() * dimensionScaleX))
                .arg(qRound(selection_.height() * dimensionScaleY))
            : operation_ == Operation::CreateSelection
            ? tr("%1 × %2    Shift 正方形")
                .arg(qRound(selection_.width() * dimensionScaleX))
                .arg(qRound(selection_.height() * dimensionScaleY))
            : tr("%1 × %2    双击 / Enter 完成")
                .arg(qRound(selection_.width() * dimensionScaleX))
                .arg(qRound(selection_.height() * dimensionScaleY));
        const QFontMetricsF metrics(labelFont);
        const QRectF label(0, 0, metrics.horizontalAdvance(sizeText) + 18, 25);
        qreal labelX = qBound(4.0, qreal(selection_.left()),
                              qMax(4.0, width() - label.width() - 4));
        qreal labelY = selection_.top() - label.height() - 7;
        if (longShotEditorActive_ || labelY < 4) labelY = selection_.top() + 7;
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

    if (!autoWindowSelection_ && tool_ == Tool::Select
        && selectedStickerIndex_ >= 0 && selectedStickerIndex_ < annotations_.size()
        && annotationCanTransform(annotations_.at(selectedStickerIndex_))) {
        const Annotation &annotation = annotations_.at(selectedStickerIndex_);
        const QVector<QPointF> corners = stickerCorners(annotation);
        if (corners.size() == 4) {
            QPolygonF outline;
            for (const QPointF &corner : corners) outline << corner;
            p.save();
            p.setPen(QPen(Accent::strong(), 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(outline);
            const QPointF top = stickerTopCenter(annotation);
            const QPointF rotate = stickerRotationHandle(annotation);
            p.drawLine(top, rotate);
            p.setPen(QPen(Accent::strong(), 1.5));
            p.setBrush(Qt::white);
            p.drawEllipse(rotate, 6.0, 6.0);
            p.setPen(QPen(Accent::strong(), 1.3));
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(rotate.x() - 3.2, rotate.y() - 3.2, 6.4, 6.4),
                      35 * 16, 250 * 16);
            for (const QPointF &corner : corners) {
                p.setPen(QPen(Accent::strong(), 1.5));
                p.setBrush(Qt::white);
                p.drawRect(QRectF(corner.x() - 5, corner.y() - 5, 10, 10));
            }
            const QPointF edges[] = {
                (corners.at(0) + corners.at(1)) / 2.0,
                (corners.at(1) + corners.at(2)) / 2.0,
                (corners.at(2) + corners.at(3)) / 2.0,
                (corners.at(3) + corners.at(0)) / 2.0
            };
            for (const QPointF &edge : edges) {
                p.setPen(QPen(Accent::strong(), 1.4));
                p.setBrush(Qt::white);
                p.drawEllipse(edge, 4.3, 4.3);
            }
            p.restore();
        }
    }

    if (hasSelection() && !autoWindowSelection_ && tool_ == Tool::Select
        && selectedStickerIndex_ < 0) {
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
    if (operation_ != Operation::None || hasDraft_) finishPointerOperation(true);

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
        const int stickerHandle = stickerTransformHandleAt(pos);
        if (stickerHandle > 0 && selectedStickerIndex_ >= 0
            && selectedStickerIndex_ < annotations_.size()) {
            const Annotation &annotation = annotations_.at(selectedStickerIndex_);
            transformStartAnnotation_ = annotation;
            stickerTransformIndex_ = selectedStickerIndex_;
            stickerStartRect_ = annotationLocalBounds(annotation);
            stickerStartRotation_ = annotation.rotation;
            const QPointF delta = pos - stickerStartRect_.center();
            const qreal currentAngle =
                qRadiansToDegrees(qAtan2(delta.y(), delta.x()));
            stickerRotationOffset_ = stickerStartRotation_ - currentAngle;
            stickerStartDistance_ = qMax<qreal>(
                1.0, QLineF(stickerStartRect_.center(), pos).length());
            stickerResizeHandle_ = stickerHandle >= 2 ? stickerHandle - 2 : -1;
            operation_ = stickerHandle == 1
                ? Operation::RotateSticker : Operation::ResizeSticker;
            redoAnnotations_.clear();
            updateUndoRedo();
            setCursor(annotationTransformCursor(pos, stickerHandle));
            update();
            return;
        }

        const int textHit = textAnnotationAt(pos);
        if (textHit >= 0) {
            selectedStickerIndex_ = textHit;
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
        if (longShotEditorActive_) {
            pressPoint_ = pos;
            pressSelection_ = selection_;
            const int cropHandle = handleAt(pos);
            if (cropHandle >= 0) {
                selectedStickerIndex_ = -1;
                operation_ = Operation::ResizeSelection;
                activeHandle_ = cropHandle;
            } else {
                const int hit = annotationAt(pos);
                if (hit >= 0) {
                    selectedStickerIndex_ = annotationCanTransform(annotations_.at(hit))
                        ? hit : -1;
                    operation_ = Operation::MoveAnnotation;
                    movingAnnotationIndex_ = hit;
                    annotationPressPoint_ = pos;
                    annotationBeforeMove_ = annotations_.at(hit);
                    setCursor(Qt::ClosedHandCursor);
                } else {
                    selectedStickerIndex_ = -1;
                    operation_ = Operation::PanLongShot;
                    longShotEditorPanning_ = true;
                    longShotEditorPanStart_ = longShotEditorPan_;
                    setCursor(Qt::ClosedHandCursor);
                }
            }
            update();
            return;
        }
        const int handle = handleAt(pos);
        pressPoint_ = pos;
        pressSelection_ = selection_;
        if (handle >= 0) {
            selectedStickerIndex_ = -1;
            operation_ = Operation::ResizeSelection;
            activeHandle_ = handle;
        } else if (QRectF(selection_).contains(pos)) {
            const int hit = annotationAt(pos);
            if (hit >= 0) {
                // 拖动已绘制的图形标注（矩形 / 椭圆 / 箭头 / 画笔 / 马赛克 / 贴纸）
                selectedStickerIndex_ = annotationCanTransform(annotations_.at(hit))
                    ? hit : -1;
                operation_ = Operation::MoveAnnotation;
                movingAnnotationIndex_ = hit;
                annotationPressPoint_ = pos;
                annotationBeforeMove_ = annotations_.at(hit);
                redoAnnotations_.clear();
                updateUndoRedo();
                setCursor(Qt::ClosedHandCursor);
            } else {
                selectedStickerIndex_ = -1;
                operation_ = Operation::MoveSelection;
                annotationsBeforeMove_ = annotations_;
                redoAnnotations_.clear();
                updateUndoRedo();
                setCursor(Qt::ClosedHandCursor);
            }
        } else {
            selectedStickerIndex_ = -1;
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
    // 涂抹工具不在按下时命中已有笔迹，避免被“拖动 / 放置”逻辑截走。
    const bool drawingSmudge = tool_ == Tool::Mosaic
        && mosaicShape_ == MosaicShape::Smudge;
    if (!drawingSmudge) {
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
    }
    operation_ = drawingSmudge ? Operation::DrawSmudge : Operation::DrawAnnotation;
    pressPoint_ = clampToSelection(pos);
    draft_ = Annotation();
    draft_.color = color_;
    draft_.widthIndex = widthIndex_;
    switch (tool_) {
    case Tool::Rectangle: draft_.type = Annotation::Type::Rectangle; break;
    case Tool::Ellipse: draft_.type = Annotation::Type::Ellipse; break;
    case Tool::Arrow: draft_.type = Annotation::Type::Arrow; break;
    case Tool::Line: draft_.type = Annotation::Type::Line; break;
    case Tool::DashedArrow:
        draft_.type = Annotation::Type::Arrow;
        draft_.dashed = true;
        break;
    case Tool::Pen: draft_.type = Annotation::Type::Pen; break;
    case Tool::Mosaic:
        draft_.type = Annotation::Type::Mosaic;
        draft_.mosaicShape = mosaicShape_;
        draft_.mosaicEffect = mosaicEffect_;
        break;
    case Tool::Select:
    case Tool::Text: break;
    }
    draft_.p1 = pressPoint_;
    draft_.p2 = pressPoint_;
    draft_.rect = QRectF(pressPoint_, QSizeF(0, 0));
    if (draft_.type == Annotation::Type::Pen) draft_.points.append(pressPoint_);
    if (draft_.type == Annotation::Type::Mosaic
        && draft_.mosaicShape == MosaicShape::Smudge) {
        draft_.points.append(pressPoint_);
        const qreal radius = kMosaicBrushSize / 2.0;
        draft_.rect = QRectF(pressPoint_, QSizeF(0, 0))
                          .adjusted(-radius, -radius, radius, radius);
    }
    hasDraft_ = true;
    if (drawingSmudge) {
        smudgeDragging_ = true;
        if (smudgeTimer_) {
            smudgeTimer_->stop();
            smudgeTimer_->deleteLater();
        }
        smudgeTimer_ = new QTimer(this);
        smudgeTimer_->setInterval(10);
        connect(smudgeTimer_, &QTimer::timeout, this, [this]{
            if (smudgeDragging_) {
                appendSmudgePoint(qtLogicalRectToLocal(
                    QRect(QCursor::pos(), QSize(1, 1))).topLeft());
                update();
            }
        });
        smudgeTimer_->start();
    }
    update();
}

void ScreenshotOverlay::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = event->position();
    mousePosition_ = pos.toPoint();
    mouseInside_ = true;

    if (smudgeDragging_) {
        appendSmudgePoint(pos);
        update();
        return;
    }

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
    case Operation::DrawSmudge:
        appendSmudgePoint(pos);
        break;
    case Operation::MoveText:
        updateMovingText(pos);
        break;
    case Operation::MoveAnnotation:
        updateMovingAnnotation(pos);
        break;
    case Operation::RotateSticker:
    case Operation::ResizeSticker:
        updateStickerTransform(pos);
        break;
    case Operation::PanLongShot:
        longShotEditorPan_ = longShotEditorPanStart_ + (pos - pressPoint_);
        updateLongShotEditorView();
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
            const int stickerHandle = stickerTransformHandleAt(pos);
            if (stickerHandle > 0) {
                setCursor(annotationTransformCursor(pos, stickerHandle));
                break;
            }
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
        || operation_ == Operation::ResizeSelection
        || operation_ == Operation::PanLongShot) {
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

    if (smudgeDragging_) {
        appendSmudgePoint(event->position());
        smudgeDragging_ = false;
        if (smudgeTimer_) {
            smudgeTimer_->stop();
            smudgeTimer_->deleteLater();
            smudgeTimer_ = nullptr;
        }
        commitDraft();
        operation_ = Operation::None;
        updateToolbars();
        update();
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
    case Operation::DrawSmudge:
        appendSmudgePoint(event->position());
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
    case Operation::RotateSticker:
    case Operation::ResizeSticker:
        updateStickerTransform(event->position());
        operation_ = Operation::None;
        stickerTransformIndex_ = -1;
        stickerResizeHandle_ = -1;
        break;
    case Operation::PanLongShot:
        longShotEditorPanning_ = false;
        operation_ = Operation::None;
        setCursor(Qt::OpenHandCursor);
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
        const int graphHit = annotationAt(event->position());
        if (graphHit >= 0 && annotationCanTransform(annotations_.at(graphHit))) {
            selectedStickerIndex_ = graphHit;
            update();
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
    if (longShotEditorActive_) {
        if (event->key() == Qt::Key_0) {
            longShotEditorZoom_ = 1.0;
            longShotEditorPan_ = QPointF();
            updateLongShotEditorView();
            updateToolbars();
            update();
            return;
        }
        if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
            zoomLongShotEditor(longShotEditorArea_.center(), 1.15);
            return;
        }
        if (event->key() == Qt::Key_Minus) {
            zoomLongShotEditor(longShotEditorArea_.center(), 1.0 / 1.15);
            return;
        }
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
    case Qt::Key_L: setTool(Tool::Line); return;
    case Qt::Key_D: setTool(Tool::DashedArrow); return;
    case Qt::Key_F: setTool(Tool::Pen); return;
    case Qt::Key_M: setTool(Tool::Mosaic); return;
    case Qt::Key_T: setTool(Tool::Text); return;
    default: break;
    }
    QWidget::keyPressEvent(event);
}

void ScreenshotOverlay::wheelEvent(QWheelEvent *event)
{
    if (longShotEditorActive_) {
        const int delta = event->angleDelta().y();
        if (delta != 0) {
            zoomLongShotEditor(event->position(),
                               delta > 0 ? 1.15 : (1.0 / 1.15));
            event->accept();
            return;
        }
    }
    if (tool_ != Tool::Select || !hasSelection()
        || !QRectF(selection_).contains(event->position())) {
        QWidget::wheelEvent(event);
        return;
    }
    int index = selectedStickerIndex_;
    const int hit = annotationAt(event->position());
    if (hit >= 0 && annotationCanTransform(annotations_.at(hit)))
        index = hit;
    if (index < 0 || index >= annotations_.size()
        || !annotationCanTransform(annotations_.at(index))) {
        QWidget::wheelEvent(event);
        return;
    }
    const int delta = event->angleDelta().y();
    if (delta == 0) {
        QWidget::wheelEvent(event);
        return;
    }

    Annotation &annotation = annotations_[index];
    if (event->modifiers().testFlag(Qt::ShiftModifier)) {
        annotation.rotation += delta > 0 ? 5.0 : -5.0;
        while (annotation.rotation > 180.0) annotation.rotation -= 360.0;
        while (annotation.rotation <= -180.0) annotation.rotation += 360.0;
    } else {
        const Annotation start = annotation;
        const QRectF rect = annotationLocalBounds(start);
        const QPointF center = rect.center();
        qreal factor = delta > 0 ? 1.08 : 0.92;
        const qreal radians = qDegreesToRadians(start.rotation);
        const qreal c = qAbs(qCos(radians));
        const qreal s = qAbs(qSin(radians));
        const qreal extentX = c * rect.width() / 2.0 + s * rect.height() / 2.0;
        const qreal extentY = s * rect.width() / 2.0 + c * rect.height() / 2.0;
        const qreal maxHalfX = qMax<qreal>(0.0,
            qMin(center.x() - selection_.left(), selection_.right() - center.x()));
        const qreal maxHalfY = qMax<qreal>(0.0,
            qMin(center.y() - selection_.top(), selection_.bottom() - center.y()));
        const qreal fit = qMin(extentX > 0.01 ? maxHalfX / extentX : 12.0,
                               extentY > 0.01 ? maxHalfY / extentY : 12.0);
        const qreal minFactor = qMax<qreal>(0.12,
            qMax(24.0 / qMax<qreal>(1.0, rect.width()),
                 24.0 / qMax<qreal>(1.0, rect.height())));
        factor = qBound(qMin(fit, minFactor), factor, fit);
        scaleAnnotationFrom(annotation, start, factor, center);
    }
    selectedStickerIndex_ = index;
    redoAnnotations_.clear();
    updateUndoRedo();
    update();
    event->accept();
}

bool ScreenshotOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this
        && (event->type() == QEvent::WindowDeactivate
            || event->type() == QEvent::ApplicationDeactivate)
        && operation_ != Operation::None) {
        // 失焦时释放事件可能不会回到本窗口；提交已画出的部分并释放手势，
        // 防止全局快捷键再次激活窗口后笔迹继续跟随鼠标。
        finishPointerOperation(true);
    }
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
    if (embeddedEditor_ && longShotEditorActive_) updateEmbeddedLayout();
    setFocus(Qt::ActiveWindowFocusReason);
    if (embeddedEditor_) updateToolbars();
    updateAutoWindow();   // 启动即识别光标下的窗口
}

void ScreenshotOverlay::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (longShotEditorActive_) {
        if (embeddedEditor_) updateEmbeddedLayout();
        else updateLongShotEditorView();
    }
    updateToolbars();
}

void ScreenshotOverlay::closeEvent(QCloseEvent *event)
{
    if (longShotWheel_) longShotWheel_->stop();
    if (longShotAutoTimer_) longShotAutoTimer_->stop();
    if (longShotWheelTimer_) longShotWheelTimer_->stop();
    smudgeDragging_ = false;
    if (smudgeTimer_) {
        smudgeTimer_->stop();
        smudgeTimer_->deleteLater();
        smudgeTimer_ = nullptr;
    }
    if (operation_ != Operation::None || hasDraft_) finishPointerOperation(false);
    if (longShotEditorBar_) {
        longShotEditorBar_->hide();
        longShotEditorBar_->deleteLater();
        longShotEditorBar_ = nullptr;
    }
    cancelTextEditor();
    QWidget::closeEvent(event);
    if (embeddedEditor_) emit editorClosed();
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
    QString path = AppDialog::getSaveFileName(this, tr("保存截图"),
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
    const qreal pinScale = longShotEditorActive_
        ? 1.0 / qMax<qreal>(0.0001, longShotEditorScale_) : pixelScale_;
    auto *pin = new ShotPinWindow(image, pinScale);
    pin->show();
    pin->raise();
    pin->activateWindow();
    close();
}

void ScreenshotOverlay::openStickerPicker()
{
    if (!hasSelection()) return;
    StickerDialog dialog(this);
    dialog.adjustSize();
    const QPoint globalCenter = localPointToQtLogical(QPointF(selection_.center())).toPoint();
    QScreen *screen = QGuiApplication::screenAt(globalCenter);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (screen) {
        const QRect available = screen->availableGeometry();
        const int x = qBound(available.left(),
                             globalCenter.x() - dialog.width() / 2,
                             qMax(available.left(),
                                  available.right() - dialog.width() + 1));
        const int y = qBound(available.top(),
                             globalCenter.y() - dialog.height() / 2,
                             qMax(available.top(),
                                  available.bottom() - dialog.height() + 1));
        dialog.move(x, y);
    }
    if (dialog.exec() != QDialog::Accepted) return;
    placeStickersAutomatically(dialog.chosenImages());
}

void ScreenshotOverlay::placeStickersAutomatically(const QVector<QImage> &images)
{
    if (!hasSelection() || images.isEmpty()) return;
    const int count = images.size();
    const int columns = qMax(1, int(qCeil(qSqrt(qreal(count)))));
    const int rows = qMax(1, (count + columns - 1) / columns);
    const qreal stepX = qMin<qreal>(28.0, selection_.width() * 0.18 / columns);
    const qreal stepY = qMin<qreal>(28.0, selection_.height() * 0.18 / rows);
    int placed = 0;
    for (int i = 0; i < images.size(); ++i) {
        if (images.at(i).isNull()) continue;
        const int col = i % columns;
        const int row = i / columns;
        const QPointF center = selection_.center()
            + QPointF((col - (columns - 1) / 2.0) * stepX,
                      (row - (rows - 1) / 2.0) * stepY);
        const QRectF target = stickerPlacementRect(images.at(i), selection_, center);
        if (target.width() < 2 || target.height() < 2) continue;
        Annotation annotation;
        annotation.type = Annotation::Type::Sticker;
        annotation.rect = target;
        annotation.stickerImage = images.at(i);
        pushAnnotation(annotation);
        ++placed;
    }
    if (placed == 0) return;
    setTool(Tool::Select);
    selectedStickerIndex_ = annotations_.size() - 1;
    setCursor(Qt::OpenHandCursor);
    updateUndoRedo();
    update();
}

// ---------------------------------------------------------------------
//  长截图与文字识别
// ---------------------------------------------------------------------

namespace {

constexpr int kLongShotMaxExtent = 30000;   // 任一方向的上限，避免内存失控

QPoint longShotDirectionVector(int direction)
{
    using Bridge = Win32::WheelBridge;
    switch (direction) {
    case Bridge::Down: return QPoint(0, 1);
    case Bridge::Right: return QPoint(1, 0);
    case Bridge::Up: return QPoint(0, -1);
    case Bridge::Left: return QPoint(-1, 0);
    default: return QPoint();
    }
}

bool longShotMotionMatchesDirection(const QPoint &delta, int direction)
{
    using Bridge = Win32::WheelBridge;
    return (direction == Bridge::Down && delta.y() > 0)
        || (direction == Bridge::Up && delta.y() < 0)
        || (direction == Bridge::Right && delta.x() > 0)
        || (direction == Bridge::Left && delta.x() < 0);
}

int longShotOppositeDirection(int direction)
{
    using Bridge = Win32::WheelBridge;
    switch (direction) {
    case Bridge::Down: return Bridge::Up;
    case Bridge::Right: return Bridge::Left;
    case Bridge::Up: return Bridge::Down;
    case Bridge::Left: return Bridge::Right;
    default: return -1;
    }
}

int longShotLastHorizontalMethod()
{
    return static_cast<int>(Win32::WheelBridge::HorizontalMethod::HorizontalScroll);
}

int longShotMinOverlap(int extent)
{
    return qMax(24, qRound(extent * 0.08));
}

QVector<int> longShotOffsets(int range, int step)
{
    if (range <= 0) return { 0 };
    step = qMax(1, step);
    QVector<int> values;
    for (int value = -range; value <= range; value += step)
        values.append(value);
    if (!values.contains(0)) values.append(0);
    if (values.constLast() != range) values.append(range);
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());
    return values;
}

double longShotSampleCost(const QImage &frame, const QImage &buffer,
                          const QRect &valid, const QPoint &frameTopLeft,
                          bool fine)
{
    if (frame.isNull() || buffer.isNull() || valid.isEmpty()) return 1e9;
    const QSize frameSize = frame.size();
    const QRect overlap = QRect(frameTopLeft, frameSize).intersected(valid);
    if (overlap.width() < longShotMinOverlap(frameSize.width())
        || overlap.height() < longShotMinOverlap(frameSize.height())) {
        return 1e9;
    }

    // 采样网格做确定性抖动，避免恰好与表格线 / 图标间距形成周期混叠。
    const int cols = fine
        ? qBound(18, overlap.width() / 5, 40)
        : qBound(16, overlap.width() / 7, 30);
    const int rows = fine
        ? qBound(14, overlap.height() / 5, 30)
        : qBound(12, overlap.height() / 7, 24);
    double sum = 0.0;
    int count = 0;
    for (int rowIndex = 0; rowIndex < rows; ++rowIndex) {
        int bufferY = overlap.top()
            + int((qint64(2 * rowIndex + 1) * overlap.height()) / (2 * rows));
        bufferY = qBound(overlap.top(), bufferY + ((rowIndex * 5) % 7) - 3,
                         overlap.top() + overlap.height() - 1);
        const int frameY = bufferY - frameTopLeft.y();
        if (bufferY < 0 || bufferY >= buffer.height()
            || frameY < 0 || frameY >= frame.height()) continue;
        const uchar *bufferLine = buffer.constScanLine(bufferY);
        const uchar *frameLine = frame.constScanLine(frameY);
        for (int colIndex = 0; colIndex < cols; ++colIndex) {
            int bufferX = overlap.left()
                + int((qint64(2 * colIndex + 1) * overlap.width()) / (2 * cols));
            bufferX = qBound(overlap.left(),
                             bufferX + ((rowIndex * 11 + colIndex * 7) % 9) - 4,
                             overlap.left() + overlap.width() - 1);
            const int frameX = bufferX - frameTopLeft.x();
            if (bufferX < 0 || bufferX >= buffer.width()
                || frameX < 0 || frameX >= frame.width()) continue;
            const uchar *bufferPixel = bufferLine + bufferX * 4;
            const uchar *framePixel = frameLine + frameX * 4;
            const int bufferGray = qGray(bufferPixel[2], bufferPixel[1], bufferPixel[0]);
            const int frameGray = qGray(framePixel[2], framePixel[1], framePixel[0]);
            sum += qAbs(bufferGray - frameGray);
            ++count;
        }
    }
    return count > 0 ? sum / count : 1e9;
}

struct LongShotCandidate {
    QPoint delta;
    double cost = 1e9;
    double rank = 1e9;
};

struct LongShotMotion {
    QPoint delta;
    double cost = 1e9;
    double confidence = 0.0;
    bool valid = false;
};

[[maybe_unused]] LongShotMotion findLongShotMotion(
    const QImage &frame, const QImage &buffer,
    const QRect &valid, const QPoint &previousOrigin,
    const QPoint &lastShift, LongShotDirection direction)
{
    LongShotMotion result;
    if (frame.isNull() || buffer.isNull() || valid.isEmpty()) return result;
    const int width = frame.width();
    const int height = frame.height();
    const int rangeX = direction == LongShotDirection::Vertical
        ? 0 : width - longShotMinOverlap(width);
    const int rangeY = direction == LongShotDirection::Horizontal
        ? 0 : height - longShotMinOverlap(height);
    const bool twoAxis = rangeX > 0 && rangeY > 0;
    const qreal coarseDivisor = twoAxis ? 70.0 : 40.0;
    const int stepX = rangeX > 0
        ? qMax(2, qRound(qMax(width, height) / coarseDivisor)) : 1;
    const int stepY = rangeY > 0
        ? qMax(2, qRound(qMax(width, height) / coarseDivisor)) : 1;

    auto ranked = [&](int dx, int dy, double cost, bool fine) {
        if (cost > 1e8) return 1e9;
        double motion = 0.0;
        if (rangeX > 0)
            motion += qAbs(dx - lastShift.x()) / qreal(qMax(1, width));
        if (rangeY > 0)
            motion += qAbs(dy - lastShift.y()) / qreal(qMax(1, height));
        return cost + qMin(1.8, motion * (fine ? 1.2 : 1.5));
    };
    auto evaluate = [&](int dx, int dy, bool fine, LongShotCandidate *out) {
        const double cost = longShotSampleCost(
            frame, buffer, valid, previousOrigin + QPoint(dx, dy), fine);
        const double rank = ranked(dx, dy, cost, fine);
        if (out) {
            out->delta = QPoint(dx, dy);
            out->cost = cost;
            out->rank = rank;
        }
        return rank;
    };

    QVector<LongShotCandidate> coarse;
    const QVector<int> xValues = longShotOffsets(rangeX, stepX);
    const QVector<int> yValues = longShotOffsets(rangeY, stepY);
    coarse.reserve(xValues.size() * yValues.size());
    for (int dy : yValues) {
        for (int dx : xValues) {
            LongShotCandidate candidate;
            evaluate(dx, dy, false, &candidate);
            if (candidate.cost < 1e8) coarse.append(candidate);
        }
    }
    if (coarse.isEmpty()) return result;
    std::sort(coarse.begin(), coarse.end(), [](const LongShotCandidate &a,
                                               const LongShotCandidate &b) {
        if (qAbs(a.rank - b.rank) > 1e-9) return a.rank < b.rank;
        return a.cost < b.cost;
    });

    const int coarseRadius = qMax(stepX, stepY);
    const int middleStep = qMax(1, coarseRadius / 3);
    QVector<LongShotCandidate> seeds;
    const int seedSeparation = qMax(1, coarseRadius / 2);
    for (const LongShotCandidate &candidate : coarse) {
        bool distinct = true;
        for (const LongShotCandidate &seed : seeds) {
            if (qAbs(candidate.delta.x() - seed.delta.x()) <= seedSeparation
                && qAbs(candidate.delta.y() - seed.delta.y()) <= seedSeparation) {
                distinct = false;
                break;
            }
        }
        if (distinct) seeds.append(candidate);
        if (seeds.size() >= 24) break;
    }

    LongShotCandidate best{ seeds.constFirst().delta, 1e9, 1e9 };
    for (const LongShotCandidate &seed : seeds) {
        LongShotCandidate center = seed;
        for (int stage = 0; stage < 2; ++stage) {
            const int radius = stage == 0 ? coarseRadius : middleStep;
            const int step = stage == 0 ? middleStep : 1;
            LongShotCandidate stageBest{ center.delta, 1e9, 1e9 };
            QVector<int> yCandidates;
            QVector<int> xCandidates;
            if (rangeY == 0) {
                yCandidates.append(0);
            } else {
                for (int dy = center.delta.y() - radius;
                     dy <= center.delta.y() + radius; dy += step) {
                    yCandidates.append(dy);
                }
            }
            if (rangeX == 0) {
                xCandidates.append(0);
            } else {
                for (int dx = center.delta.x() - radius;
                     dx <= center.delta.x() + radius; dx += step) {
                    xCandidates.append(dx);
                }
            }
            for (int dy : yCandidates) {
                if (qAbs(dy) > rangeY) continue;
                for (int dx : xCandidates) {
                    if (qAbs(dx) > rangeX) continue;
                    LongShotCandidate candidate;
                    evaluate(dx, dy, true, &candidate);
                    if (candidate.rank < stageBest.rank) stageBest = candidate;
                }
            }
            center = stageBest;
        }
        if (center.cost < best.cost) best = center;
    }

    if (best.cost > 22.0) return result;
    double secondCost = 1e9;
    const int separationX = rangeX > 0 ? qMax(2, stepX * 2) : 1;
    const int separationY = rangeY > 0 ? qMax(2, stepY * 2) : 1;
    for (const LongShotCandidate &candidate : coarse) {
        if (qAbs(candidate.delta.x() - best.delta.x()) > separationX
            || qAbs(candidate.delta.y() - best.delta.y()) > separationY) {
            secondCost = candidate.cost;
            break;
        }
    }

    const bool nearExact = best.cost <= 4.5;
    const bool distinct = secondCost > 1e8
        || (secondCost - best.cost >= 3.0
            && secondCost >= best.cost * 1.18);
    if (!nearExact && !distinct) return result;

    result.delta = best.delta;
    result.cost = best.cost;
    result.confidence = secondCost > 1e8 ? 1.0
        : qMax<qreal>(0.0, (secondCost - best.cost)
                             / qMax<qreal>(1.0, secondCost));
    result.valid = true;
    return result;
}

// 轻量变化检测：只比较缩放后的灰度图，画面没动时直接跳过昂贵匹配
[[maybe_unused]] bool framesDiffer(const QImage &a, const QImage &b)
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

QImage ScreenshotOverlay::grabRegion(const QRect &localRect) const
{
    if (localRect.isEmpty()) return QImage();

    // 归一化物理布局：选区在物理画布中的像素矩形与首帧完全一致，
    // 再按每块屏幕的物理位置逐屏抓取并拼接，避免混合 DPI 下的坐标空隙 / 错位。
    if (!screenLayouts_.isEmpty()) {
        const int selLeft = qRound(localRect.left() * pixelScaleX_);
        const int selTop = qRound(localRect.top() * pixelScaleY_);
        const int selRight = qRound((localRect.left() + localRect.width()) * pixelScaleX_);
        const int selBottom = qRound((localRect.top() + localRect.height()) * pixelScaleY_);
        const QRect physSel(selLeft, selTop,
                            qMax(1, selRight - selLeft), qMax(1, selBottom - selTop));
        QImage result(physSel.size(), QImage::Format_ARGB32_Premultiplied);
        result.fill(Qt::black);
        QPainter painter(&result);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        for (const ScreenLayout &layout : screenLayouts_) {
            if (!layout.screen) continue;
            const QRect screenPhys = layout.physical.translated(-physicalDesktop_.topLeft());
            const QRect inter = screenPhys.intersected(physSel);
            if (inter.isEmpty()) continue;
            const QPixmap pixmap = layout.screen->grabWindow(0);
            if (pixmap.isNull()) return QImage();
            const QImage image = pixmap.toImage();
            const QRect src = inter.translated(-screenPhys.topLeft());
            const qreal ratioX = image.width() / qreal(qMax(1, screenPhys.width()));
            const qreal ratioY = image.height() / qreal(qMax(1, screenPhys.height()));
            const qreal sx = src.left() * ratioX;
            const qreal sy = src.top() * ratioY;
            const QRectF source(sx, sy,
                                qMax<qreal>(1.0, qMin<qreal>(src.width() * ratioX,
                                                            image.width() - sx)),
                                qMax<qreal>(1.0, qMin<qreal>(src.height() * ratioY,
                                                            image.height() - sy)));
            const QRectF target(inter.translated(-physSel.topLeft()));
            painter.drawImage(target, image, source);
        }
        return result;
    }

    // 回退：按窗口逻辑坐标线性换算（无屏幕布局信息时）
    const QRect globalLogical = localRectToQtLogical(localRect);
    const auto physX = [this](qreal logicalX) {
        return qRound((logicalX - virtualGeometry_.left()) * pixelScaleX_);
    };
    const auto physY = [this](qreal logicalY) {
        return qRound((logicalY - virtualGeometry_.top()) * pixelScaleY_);
    };
    const int globalLeft = physX(globalLogical.left());
    const int globalRight = physX(globalLogical.left() + globalLogical.width());
    const int globalTop = physY(globalLogical.top());
    const int globalBottom = physY(globalLogical.top() + globalLogical.height());
    QImage result(qMax(1, globalRight - globalLeft),
                  qMax(1, globalBottom - globalTop),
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
        if (pixmap.isNull()) return QImage();
        const QImage image = pixmap.toImage();
        const qreal ratioX = geometry.width() > 0
            ? qreal(image.width()) / geometry.width()
            : qMax<qreal>(1.0, screen->devicePixelRatio());
        const qreal ratioY = geometry.height() > 0
            ? qreal(image.height()) / geometry.height()
            : qMax<qreal>(1.0, screen->devicePixelRatio());
        const int interRight = inter.left() + inter.width();
        const int interBottom = inter.top() + inter.height();
        const QRectF target(physX(inter.left()) - globalLeft,
                            physY(inter.top()) - globalTop,
                            physX(interRight) - physX(inter.left()),
                            physY(interBottom) - physY(inter.top()));
        // 与首帧一致，按物理像素端点裁剪，避免 125%/150% 缩放每帧重新插值。
        const int sx = qRound((inter.left() - geometry.left()) * ratioX);
        const int sy = qRound((inter.top() - geometry.top()) * ratioY);
        const QRectF source(sx, sy, qRound((interRight - geometry.left()) * ratioX) - sx,
                            qRound((interBottom - geometry.top()) * ratioY) - sy);
        painter.drawImage(target, image, source);
    }
    return result;
}

void ScreenshotOverlay::buildLongShotBar()
{
    if (longShotBar_) return;

    longShotBar_ = new QWidget(nullptr,
        Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
            | Qt::WindowDoesNotAcceptFocus);
    longShotBar_->setAttribute(Qt::WA_StyledBackground, true);
    longShotBar_->setStyleSheet(QStringLiteral(
        "QWidget{background:#FCFDFF;border:1px solid #D8DEE8;border-radius:9px;}"
        "QLabel{font-size:13px;color:#33405A;border:none;}"
        "QPushButton{background:#FFFFFF;border:1px solid #DCE2EC;border-radius:7px;"
        "padding:4px 14px;color:#33405A;font-size:13px;}"
        "QPushButton:hover{border-color:#BFC9DA;}"));
    longShotBar_->setFocusPolicy(Qt::NoFocus);
    longShotBar_->installEventFilter(this);

    auto *layout = new QHBoxLayout(longShotBar_);
    layout->setContentsMargins(14, 8, 12, 8);
    layout->setSpacing(10);

    QString directionName;
    switch (longShotDirection_) {
    case LongShotDirection::Vertical: directionName = tr("纵向"); break;
    case LongShotDirection::Horizontal: directionName = tr("横向"); break;
    case LongShotDirection::Omnidirectional: directionName = tr("全向"); break;
    }
    longShotStatus_ = new QLabel(
        tr("%1长截图：请滚动窗口，或点击「自动滚动」").arg(directionName),
        longShotBar_);
    layout->addWidget(longShotStatus_);

    longShotAutoButton_ = new QPushButton(tr("自动滚动"), longShotBar_);
    longShotAutoButton_->setFocusPolicy(Qt::NoFocus);
    longShotAutoButton_->setCursor(Qt::PointingHandCursor);
    longShotAutoButton_->setCheckable(true);
    layout->addWidget(longShotAutoButton_);

    auto *doneBtn = new QPushButton(tr("完成"), longShotBar_);
    doneBtn->setFocusPolicy(Qt::NoFocus);
    doneBtn->setCursor(Qt::PointingHandCursor);
    auto *cancelBtn = new QPushButton(tr("取消"), longShotBar_);
    cancelBtn->setFocusPolicy(Qt::NoFocus);
    cancelBtn->setCursor(Qt::PointingHandCursor);
    layout->addWidget(doneBtn);
    layout->addWidget(cancelBtn);

    longShotAutoTimer_ = new QTimer(longShotBar_);
    longShotAutoTimer_->setInterval(80);
    connect(longShotAutoTimer_, &QTimer::timeout,
            this, &ScreenshotOverlay::stepLongShotAutoScroll);
    connect(longShotAutoButton_, &QAbstractButton::clicked, this, [this]{
        setLongShotAutoScroll(!longShotAutoScroll_);
    });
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
    if (longShotStitcher_ && longShotStitcher_->isValid()) {
        QRect previewBounds = longShotStitcher_->bounds();
        if (longShotOmniTargetValid_) {
            previewBounds = longShotOmniTarget_
                .translated(longShotStitcher_->canvasShift())
                .intersected(longShotStitcher_->canvas().rect());
        }
        preview->setPreview(longShotStitcher_->canvas(), previewBounds);
    } else {
        preview->setPreview(QImage(), QRect());
    }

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
    if (longShotActive_ || longShotEditorActive_ || !hasSelection()) return;
    commitTextEditor();

    longShotGlobal_ = localRectToQtLogical(selection_);
    // 首帧取打开截图时抓到的原始画面（不含蒙层与标注）。
    // 与 grabRegion 使用同一套线性映射，保证首帧与后续抓帧尺寸完全一致。
    const int firstLeft = qRound(selection_.left() * pixelScaleX_);
    const int firstTop = qRound(selection_.top() * pixelScaleY_);
    const int firstRight = qRound((selection_.left() + selection_.width()) * pixelScaleX_);
    const int firstBottom = qRound((selection_.top() + selection_.height()) * pixelScaleY_);
    const QRect firstRect(firstLeft, firstTop,
                          qMax(1, firstRight - firstLeft),
                          qMax(1, firstBottom - firstTop));
    const QImage firstFrame = desktop_.copy(firstRect);
    if (firstFrame.isNull()) return;
    const ScrollStitchAxis stitchAxis =
        longShotDirection_ == LongShotDirection::Vertical
        ? ScrollStitchAxis::Vertical
        : longShotDirection_ == LongShotDirection::Horizontal
            ? ScrollStitchAxis::Horizontal
            : ScrollStitchAxis::Omnidirectional;
    longShotStitcher_ = std::make_unique<ScrollStitcher>(
        firstFrame, stitchAxis, kLongShotMaxExtent, 64000000);
    if (!longShotStitcher_->isValid()) return;

    longShotClock_.start();
    longShotLastFrame_ = QImage();
    longShotRejectedFrame_ = QImage();
    longShotRejectedAt_ = -1;
    longShotFrameChangedAt_ = 0;
    longShotWarningShown_ = false;
    longShotAutoScroll_ = false;
    longShotAutoAwaiting_ = false;
    longShotAutoSawMotion_ = false;
    longShotAutoSawUnmatched_ = false;
    longShotAutoRecovering_ = false;
    longShotAutoRecoveryDirection_ = -1;
    longShotAutoRecoveryCount_ = 0;
    longShotAutoLastMotionAt_ = 0;
    longShotAutoSentAt_ = 0;
    longShotAutoNextAt_ = 0;
    longShotAutoNoProgress_ = 0;
    longShotAutoDirection_ = Win32::WheelBridge::Down;
    longShotOmniVerticalDirection_ = Win32::WheelBridge::Down;
    longShotOmniMovingSideways_ = false;
    longShotOmniHorizontalDiscovery_ = false;
    longShotColumnAdvance_ = 0;
    longShotHorizontalMethod_ =
        static_cast<int>(Win32::WheelBridge::HorizontalMethod::NativeWheel);
    longShotHorizontalVerified_ = false;
    longShotWheelAwaiting_ = false;
    longShotWheelSawMotion_ = false;
    longShotWheelLastMotionAt_ = 0;
    longShotWheelSentAt_ = 0;
    longShotWheelLastDirection_ = -1;
    longShotWheelLastMethod_ = -1;
    longShotManualInputSerial_ = 0;
    longShotOmniTarget_ = QRect();
    longShotOmniTargetValid_ = false;

    longShotActive_ = true;
    hide();                    // 隐藏蒙层，后续抓帧才能拿到真实画面

    // 蒙层隐藏后单独显示取景框，让用户仍能看见正在截取的范围
    longShotFrame_ = new LongShotFrameWindow(longShotGlobal_);
    longShotFrame_->show();
    longShotFrame_->raise();

    buildLongShotBar();
    longShotBar_->show();
    longShotBar_->raise();

    // 实时预览只保存缩小后的预览图，不能持有长图画布的共享引用，
    // 否则画布每次追加都会触发整张 QImage 写时复制。
    longShotPreview_ = new LongShotPreviewWindow();
    updateLongShotPreview();
    longShotBar_->raise();

    longShotWheel_ = std::make_unique<Win32::WheelBridge>();
    QList<qintptr> ignoredWindows;
    for (QWidget *window : { longShotFrame_, longShotBar_, longShotPreview_ }) {
        if (window) ignoredWindows.append(qintptr(window->winId()));
    }
    const Win32::WheelBridge::Axis wheelAxis =
        longShotDirection_ == LongShotDirection::Vertical
        ? Win32::WheelBridge::Axis::Vertical
        : longShotDirection_ == LongShotDirection::Horizontal
            ? Win32::WheelBridge::Axis::Horizontal
            : Win32::WheelBridge::Axis::Omnidirectional;
    const bool wheelStarted =
        longShotWheel_->start(longShotGlobal_, ignoredWindows, wheelAxis);
    // 纵向 / 全向手动模式直接透传真实滚轮，避免人为排队造成卡顿；
    // 横向模式保留拦截，以便把普通纵向滚轮统一映射为横向步进。
    if (wheelStarted) {
        longShotWheel_->setManualIntercept(
            wheelAxis == Win32::WheelBridge::Axis::Horizontal);
        longShotManualInputSerial_ = longShotWheel_->manualInputSerial();
    }
    if (longShotAutoButton_) longShotAutoButton_->setEnabled(wheelStarted);
    if (!wheelStarted && longShotStatus_) {
        longShotStatus_->setText(
            tr("未识别到可滚动目标，仍可手动滚动并用「完成」拼接"));
    }

    longShotTimer_ = new QTimer(this);
    connect(longShotTimer_, &QTimer::timeout, this, &ScreenshotOverlay::appendLongShotFrame);
    longShotTimer_->start(45);

    longShotWheelTimer_ = new QTimer(this);
    longShotWheelTimer_->setInterval(50);
    connect(longShotWheelTimer_, &QTimer::timeout,
            this, &ScreenshotOverlay::stepLongShotManualWheel);
    longShotWheelTimer_->start();
}

double ScreenshotOverlay::longShotOmniCoverage() const
{
    if (!longShotStitcher_ || !longShotOmniTargetValid_
        || longShotOmniTarget_.isEmpty()) {
        return 0.0;
    }
    const QRegion missing = QRegion(longShotOmniTarget_)
        .subtracted(longShotStitcher_->coveredInContent());
    const qint64 total = qint64(longShotOmniTarget_.width())
        * qint64(longShotOmniTarget_.height());
    if (total <= 0) return 0.0;
    qint64 missingArea = 0;
    const auto rects = missing.rects();
    for (const QRect &rect : rects)
        missingArea += qint64(rect.width()) * qint64(rect.height());
    return qBound(0.0, 1.0 - double(missingArea) / double(total), 1.0);
}

void ScreenshotOverlay::completeLongShotAutoScroll()
{
    if (!longShotActive_) return;
    if (longShotAutoScroll_) stopLongShotAutoScroll();
    longShotWarningShown_ = false;
    if (longShotStatus_) {
        longShotStatus_->setText(tr("全向拼接已完成，点击「完成」生成长图"));
    }
}

void ScreenshotOverlay::appendLongShotFrame()
{
    if (!longShotActive_ || !longShotStitcher_) return;

    // 控制条若与选区重叠会被拍进画面，抓帧前临时隐藏
    bool hidBar = false;
    if (longShotBar_ && longShotBar_->isVisible()
        && longShotBar_->frameGeometry().intersects(longShotGlobal_)) {
        longShotBar_->hide();
        hidBar = true;
    }
    const QImage frame = grabRegion(selection_);
    if (hidBar) longShotBar_->show();
    if (frame.isNull() || frame.size() != longShotStitcher_->frameSize()) return;
    const qint64 now = longShotClock_.elapsed();
    if (frame == longShotLastFrame_) return;
    longShotLastFrame_ = frame;
    longShotFrameChangedAt_ = now;

    // 同一张已经拒绝的画面不反复跑完整搜索，直到下一帧真正发生变化。
    if (frame == longShotRejectedFrame_) return;

    const bool autoAwaiting = longShotAutoScroll_ && longShotAutoAwaiting_;
    const bool manualAwaiting = !longShotAutoScroll_ && longShotWheelAwaiting_;
    int activeDirection = -1;
    if (autoAwaiting) {
        activeDirection = longShotAutoRecovering_
            ? longShotAutoRecoveryDirection_ : longShotAutoDirection_;
    } else if (manualAwaiting) {
        activeDirection = longShotWheelLastDirection_;
    }
    const QPoint hint = longShotDirectionVector(activeDirection);
    const auto motion = longShotStitcher_->findMotion(frame, hint);
    if (!motion.valid && !motion.unchanged) {
        longShotRejectedFrame_ = frame;
        if (longShotRejectedAt_ < 0) longShotRejectedAt_ = now;
        if (autoAwaiting) longShotAutoSawUnmatched_ = true;
        return;
    }
    if (motion.unchanged) return;

    bool addedNewContent = false;
    if (!longShotStitcher_->addFrame(motion.delta, &addedNewContent)) {
        if (longShotStitcher_->limitReached()) {
            if (longShotStatus_)
                longShotStatus_->setText(tr("长截图已达到尺寸上限，正在生成结果…"));
            QMetaObject::invokeMethod(this, [this]{ finishLongShot(); },
                                      Qt::QueuedConnection);
        }
        return;
    }
    longShotRejectedFrame_ = QImage();
    longShotRejectedAt_ = -1;
    if (longShotWarningShown_) updateLongShotStatus();
    longShotWarningShown_ = false;
    if (!longShotAutoScroll_ && longShotWheel_
        && longShotDirection_ == LongShotDirection::Horizontal
        && !longShotWheelAwaiting_) {
        // 手动横向模式曾因无法配准临时放行原始滚轮；成功找回重叠区后
        // 恢复普通滚轮 → 横向滚轮的映射。
        longShotWheel_->setManualIntercept(true);
    }
    bool clearedOmniTarget = false;
    if (!longShotAutoScroll_ && longShotWheel_
        && longShotDirection_ == LongShotDirection::Omnidirectional
        && longShotOmniTargetValid_) {
        const quint64 serial = longShotWheel_->manualInputSerial();
        if (serial != longShotManualInputSerial_) {
            longShotManualInputSerial_ = serial;
            longShotOmniTargetValid_ = false;
            clearedOmniTarget = true;
        }
    }
    const int dx = motion.delta.x();
    const bool expectedMotion =
        longShotMotionMatchesDirection(motion.delta, activeDirection);
    const bool horizontalDirection =
        activeDirection == Win32::WheelBridge::Right
        || activeDirection == Win32::WheelBridge::Left;
    if ((autoAwaiting || manualAwaiting) && expectedMotion && horizontalDirection) {
        if (!longShotAutoScroll_) longShotHorizontalMethod_ = longShotWheelLastMethod_;
        longShotHorizontalVerified_ = true;
        if (longShotWheel_) {
            longShotWheel_->setHorizontalMethod(
                static_cast<Win32::WheelBridge::HorizontalMethod>(longShotHorizontalMethod_));
        }
    }
    if (longShotAutoScroll_) {
        if (autoAwaiting && expectedMotion) {
            if (longShotAutoRecovering_) {
                longShotAutoRecovering_ = false;
                longShotAutoAwaiting_ = false;
                longShotAutoSawMotion_ = false;
                longShotAutoSawUnmatched_ = false;
                longShotAutoNextAt_ = now + 70;
            } else {
                longShotAutoSawMotion_ = true;
                longShotAutoSawUnmatched_ = false;
                longShotAutoLastMotionAt_ = now;
                longShotAutoNoProgress_ = 0;
                if (addedNewContent) longShotAutoRecoveryCount_ = 0;
                if (longShotOmniMovingSideways_
                    && activeDirection == Win32::WheelBridge::Right) {
                    longShotColumnAdvance_ += dx;
                }
            }
        } else if (autoAwaiting) {
            // 例如目标把 Shift+滚轮当成纵滚。不要反复发送错误方向的输入。
            stopLongShotAutoScroll();
        }
    } else if (manualAwaiting) {
        if (expectedMotion) {
            longShotWheelSawMotion_ = true;
            longShotWheelLastMotionAt_ = now;
        } else {
            longShotWheelAwaiting_ = false;
            longShotWheelSawMotion_ = false;
        }
    } else {
        longShotWheelAwaiting_ = false;
        longShotWheelSawMotion_ = false;
        longShotWheelLastDirection_ = -1;
        longShotWheelLastMethod_ = -1;
    }
    if (addedNewContent || clearedOmniTarget) updateLongShotPreview();
    updateLongShotStatus();
    if (longShotAutoScroll_
        && longShotDirection_ == LongShotDirection::Omnidirectional
        && longShotOmniTargetValid_
        && longShotOmniCoverage() >= 1.0 - 1e-9) {
        completeLongShotAutoScroll();
    }
}

void ScreenshotOverlay::updateLongShotStatus()
{
    if (longShotStatus_) {
        const QRect bounds = longShotOmniTargetValid_
            ? longShotOmniTarget_ : longShotStitcher_->bounds();
        const double coverage = longShotOmniTargetValid_
            ? longShotOmniCoverage() : longShotStitcher_->coverage();
        const int coveragePercent = coverage >= 1.0 - 1e-9
            ? 100 : qBound(0, int(coverage * 100.0), 99);
        QString detail;
        if (longShotAutoScroll_) {
            detail = tr("自动滚动中");
        } else if (longShotDirection_ == LongShotDirection::Omnidirectional) {
            detail = tr("覆盖率 %1%")
                .arg(coveragePercent);
        } else if (longShotWheel_ && longShotWheel_->pendingSteps() > 0) {
            detail = tr("分步滚动中 · 剩余 %1 步")
                .arg(longShotWheel_->pendingSteps());
        } else {
            detail = tr("可继续滚动");
        }
        if (longShotAutoScroll_
            && longShotDirection_ == LongShotDirection::Omnidirectional) {
            detail += tr(" · 覆盖率 %1%")
                .arg(coveragePercent);
        }
        longShotStatus_->setText(
            tr("已拼接 %1 × %2 像素 · %3")
                .arg(bounds.width()).arg(bounds.height()).arg(detail));
    }
}

void ScreenshotOverlay::setLongShotAutoScroll(bool enabled)
{
    if (!longShotActive_) return;
    if (longShotAutoScroll_ == enabled) return;
    if (enabled
        && longShotDirection_ == LongShotDirection::Omnidirectional
        && longShotStitcher_) {
        longShotOmniTarget_ = longShotStitcher_->contentBounds();
        longShotOmniTargetValid_ = true;
        if (longShotOmniCoverage() >= 1.0 - 1e-9) {
            if (longShotAutoButton_) {
                const bool blocked = longShotAutoButton_->blockSignals(true);
                longShotAutoButton_->setChecked(false);
                longShotAutoButton_->blockSignals(blocked);
                longShotAutoButton_->setText(tr("自动滚动"));
            }
            completeLongShotAutoScroll();
            return;
        }
    }
    longShotAutoScroll_ = enabled;
    if (longShotAutoButton_) {
        const bool blocked = longShotAutoButton_->blockSignals(true);
        longShotAutoButton_->setChecked(enabled);
        longShotAutoButton_->blockSignals(blocked);
        longShotAutoButton_->setText(enabled ? tr("暂停滚动") : tr("自动滚动"));
    }

    if (enabled) {
        if (longShotWarningShown_) {
            longShotWarningShown_ = false;
        }
        if (longShotWheel_) {
            longShotWheel_->clearQueuedSteps();
            longShotWheel_->setManualIntercept(false);
            longShotManualInputSerial_ = longShotWheel_->manualInputSerial();
        }
        longShotWheelAwaiting_ = false;
        longShotWheelSawMotion_ = false;
        longShotWheelLastMotionAt_ = 0;
        longShotWheelLastDirection_ = -1;
        longShotWheelLastMethod_ = -1;
        longShotAutoAwaiting_ = false;
        longShotAutoSawMotion_ = false;
        longShotAutoSawUnmatched_ = false;
        longShotAutoRecovering_ = false;
        longShotAutoRecoveryDirection_ = -1;
        longShotAutoRecoveryCount_ = 0;
        longShotAutoLastMotionAt_ = 0;
        longShotAutoNoProgress_ = 0;
        longShotAutoNextAt_ = longShotClock_.elapsed() + 60;
        // 全向先定位左上角，再逐列蛇形扫描，不再重复遍历起始列。
        longShotOmniVerticalDirection_ = Win32::WheelBridge::Up;
        longShotOmniMovingSideways_ = false;
        longShotColumnAdvance_ = 0;
        longShotOmniHorizontalDiscovery_ = longShotDirection_ == LongShotDirection::Omnidirectional;
        if (!longShotHorizontalVerified_) longShotHorizontalMethod_ = 0;
        if (longShotDirection_ == LongShotDirection::Vertical) {
            longShotAutoDirection_ = Win32::WheelBridge::Down;
        } else if (longShotDirection_ == LongShotDirection::Horizontal) {
            longShotAutoDirection_ = Win32::WheelBridge::Right;
        } else {
            longShotAutoDirection_ = Win32::WheelBridge::Up;
        }
        if (longShotRejectedAt_ >= 0) {
            // 若用户是在一次未配准的移动后重新开启自动滚动，先反向退回
            // 已知重叠区，而不是继续向无重叠的方向推进。
            longShotAutoRecovering_ = true;
            longShotAutoRecoveryDirection_ =
                longShotOppositeDirection(longShotAutoDirection_);
            longShotAutoRecoveryCount_ = 1;
        }
        if (longShotAutoTimer_) longShotAutoTimer_->start();
        if (longShotStatus_ && (!longShotWheel_ || longShotWheel_->isActive())) {
            longShotStatus_->setText(
                longShotDirection_ == LongShotDirection::Omnidirectional
                ? tr("全向自动滚动中…将逐列往返补齐，请保持目标窗口位于前台")
                : tr("自动滚动中…可继续操作鼠标，请保持目标窗口位于前台"));
        }
    } else {
        longShotAutoAwaiting_ = false;
        longShotAutoSawMotion_ = false;
        longShotAutoSawUnmatched_ = false;
        longShotAutoRecovering_ = false;
        longShotAutoRecoveryDirection_ = -1;
        if (longShotAutoTimer_) longShotAutoTimer_->stop();
        if (longShotWheel_) {
            longShotWheel_->clearQueuedSteps();
            longShotWheel_->setManualIntercept(
                longShotDirection_ == LongShotDirection::Horizontal);
            longShotManualInputSerial_ = longShotWheel_->manualInputSerial();
        }
        longShotWheelAwaiting_ = false;
        longShotWheelSawMotion_ = false;
        if (longShotStatus_ && longShotStitcher_) {
            const QRect bounds = longShotOmniTargetValid_
                ? longShotOmniTarget_ : longShotStitcher_->bounds();
            QString text = tr("已拼接 %1 × %2 像素")
                .arg(bounds.width()).arg(bounds.height());
            if (longShotDirection_ == LongShotDirection::Omnidirectional) {
                const double coverage = longShotOmniTargetValid_
                    ? longShotOmniCoverage() : longShotStitcher_->coverage();
                const int coveragePercent = coverage >= 1.0 - 1e-9
                    ? 100 : qBound(0, int(coverage * 100.0), 99);
                text += tr(" · 覆盖率 %1%")
                    .arg(coveragePercent);
            }
            longShotStatus_->setText(
                text + tr(" · 可继续滚动或点击「完成」"));
        }
    }
}

void ScreenshotOverlay::stopLongShotAutoScroll()
{
    if (longShotAutoScroll_)
        setLongShotAutoScroll(false);
}

void ScreenshotOverlay::stepLongShotAutoScroll()
{
    if (!longShotActive_ || !longShotAutoScroll_ || !longShotWheel_) return;
    // 用户正在点击或拖动时不抢输入；松开后自动滚动继续。
    if (Win32::asyncKeyDown(0x01) || Win32::asyncKeyDown(0x02)) return;
    const qint64 now = longShotClock_.elapsed();
    using Bridge = Win32::WheelBridge;
    const bool omni = longShotDirection_ == LongShotDirection::Omnidirectional;
    const int lastHorizontalMethod = longShotLastHorizontalMethod();
    if (omni && longShotOmniTargetValid_
        && longShotOmniCoverage() >= 1.0 - 1e-9) {
        completeLongShotAutoScroll();
        return;
    }
    auto pauseForAlignment = [this] {
        stopLongShotAutoScroll();
        longShotWarningShown_ = true;
        if (longShotStatus_) {
            longShotStatus_->setText(
                tr("已保留拼接结果，请小幅回滚或手动滚动继续"));
        }
    };
    if (longShotAutoAwaiting_) {
        const qint64 elapsed = now - longShotAutoSentAt_;
        if (longShotAutoRecovering_) {
            if (elapsed >= 450) {
                longShotAutoAwaiting_ = false;
                longShotAutoSawMotion_ = false;
                longShotAutoSawUnmatched_ = false;
                pauseForAlignment();
            }
            return;
        }
        if (longShotAutoSawMotion_) {
            if (now - longShotAutoLastMotionAt_ >= 90 && elapsed >= 120) {
                longShotAutoAwaiting_ = false;
                longShotAutoSawMotion_ = false;
                longShotAutoSawUnmatched_ = false;
                longShotAutoNextAt_ = now + 25;
                return;
            }
            if (elapsed < 850) return;
            longShotAutoAwaiting_ = false;
            longShotAutoSawMotion_ = false;
            longShotAutoSawUnmatched_ = false;
            longShotAutoNextAt_ = now + 25;
            return;
        }
        if (longShotAutoSawUnmatched_) {
            // 页面仍在平滑滚动 / 动画时先等它稳定；稳定后仍无法配准则
            // 自动反向退回一步找回重叠区，而不是永久卡死或一路滚出重叠范围。
            if (elapsed < 850 && now - longShotFrameChangedAt_ < 120) return;
            longShotAutoAwaiting_ = false;
            longShotAutoSawMotion_ = false;
            longShotAutoSawUnmatched_ = false;
            if (longShotAutoRecoveryCount_ < 2) {
                ++longShotAutoRecoveryCount_;
                longShotAutoRecovering_ = true;
                longShotAutoRecoveryDirection_ = longShotOppositeDirection(
                    longShotAutoDirection_);
                longShotAutoNextAt_ = now;
                return;
            }
            pauseForAlignment();
            return;
        }
        if (elapsed < 360) return;
        longShotAutoAwaiting_ = false;
        longShotAutoNextAt_ = now + 35;
        const bool horizontal =
            longShotAutoDirection_ == Bridge::Right
            || longShotAutoDirection_ == Bridge::Left;
        if (horizontal && !longShotHorizontalVerified_
            && longShotHorizontalMethod_ < lastHorizontalMethod) {
            ++longShotHorizontalMethod_;
            return;
        }
        if (++longShotAutoNoProgress_ < 2) return;
        longShotAutoNoProgress_ = 0;
        stopLongShotAutoScroll();
        if (longShotStatus_) {
            if (horizontal && !longShotHorizontalVerified_)
                longShotStatus_->setText(tr("未检测到横移，可拖动横向滚动条或点击「完成」"));
            else if (omni && (!longShotOmniTargetValid_
                              || longShotOmniCoverage() < 1.0 - 1e-9))
                longShotStatus_->setText(tr("还有空缺，请手动滚动补齐"));
            else
                longShotStatus_->setText(tr("已到达末尾，点击「完成」生成长图"));
        }
        return;
    }
    if (now < longShotAutoNextAt_) return;

    if (omni && longShotOmniTargetValid_ && !longShotAutoRecovering_) {
        const QPoint current = longShotStitcher_->positionInContent();
        const QSize frameSize = longShotStitcher_->frameSize();
        const QRect target = longShotOmniTarget_;
        if (!longShotOmniMovingSideways_) {
            const bool atEdge =
                longShotOmniVerticalDirection_ == Bridge::Up
                ? current.y() <= target.top()
                : current.y() + frameSize.height() >= target.bottom();
            if (atEdge) {
                longShotOmniMovingSideways_ = true;
                longShotColumnAdvance_ = 0;
                longShotAutoDirection_ = longShotOmniHorizontalDiscovery_
                    ? Bridge::Left : Bridge::Right;
            }
        }
        if (longShotOmniMovingSideways_) {
            if (longShotOmniHorizontalDiscovery_) {
                if (current.x() <= target.left()) {
                    longShotOmniHorizontalDiscovery_ = false;
                    longShotOmniMovingSideways_ = false;
                    longShotOmniVerticalDirection_ = Bridge::Down;
                    longShotAutoDirection_ = Bridge::Down;
                    longShotColumnAdvance_ = 0;
                }
            } else {
                const bool atRight =
                    current.x() + frameSize.width() >= target.right();
                const bool movedEnough =
                    longShotColumnAdvance_ * 2 >= frameSize.width();
                if (atRight || movedEnough) {
                    if (atRight && longShotColumnAdvance_ == 0) {
                        stopLongShotAutoScroll();
                        if (longShotStatus_) {
                            longShotStatus_->setText(
                                tr("还有空缺，请手动滚动补齐"));
                        }
                        return;
                    }
                    longShotOmniMovingSideways_ = false;
                    longShotColumnAdvance_ = 0;
                    longShotOmniVerticalDirection_ =
                        longShotOmniVerticalDirection_ == Bridge::Up
                        ? Bridge::Down : Bridge::Up;
                    longShotAutoDirection_ = longShotOmniVerticalDirection_;
                }
            }
        }
    }

    const int direction = longShotAutoRecovering_
        ? longShotAutoRecoveryDirection_ : longShotAutoDirection_;
    const bool horizontal = direction == Win32::WheelBridge::Right
        || direction == Win32::WheelBridge::Left;
    int methodValue = horizontal ? longShotHorizontalMethod_ : 0;
    bool sent = false;
    while (!sent) {
        const auto method = static_cast<Win32::WheelBridge::HorizontalMethod>(
            methodValue);
        sent = longShotWheel_->sendStep(direction, method);
        if (sent || !horizontal || longShotHorizontalVerified_
            || methodValue >= lastHorizontalMethod) {
            break;
        }
        ++methodValue;
        longShotHorizontalMethod_ = methodValue;
    }
    if (!sent) {
        stopLongShotAutoScroll();
        if (longShotStatus_)
            longShotStatus_->setText(tr("无法发送自动滚动输入，请手动滚动"));
        return;
    }
    longShotAutoAwaiting_ = true;
    longShotAutoSentAt_ = now;
    longShotAutoSawMotion_ = false;
    longShotAutoSawUnmatched_ = false;
}

void ScreenshotOverlay::stepLongShotManualWheel()
{
    if (!longShotActive_ || longShotAutoScroll_ || !longShotWheel_) return;
    if (longShotDirection_ == LongShotDirection::Omnidirectional
        && longShotOmniTargetValid_) {
        const quint64 serial = longShotWheel_->manualInputSerial();
        if (serial != longShotManualInputSerial_) {
            // 自动补齐结束或暂停后，用户又真实滚动了窗口：手动轨迹已变化，
            // 后续应重新以新的覆盖包围盒为目标，而不是继续裁剪旧目标。
            longShotManualInputSerial_ = serial;
            longShotOmniTargetValid_ = false;
        }
    }
    if (Win32::asyncKeyDown(0x01) || Win32::asyncKeyDown(0x02)) return;
    const qint64 now = longShotClock_.elapsed();
    if (longShotRejectedAt_ >= 0 && !longShotWarningShown_
        && now - longShotRejectedAt_ >= 900
        && now - longShotFrameChangedAt_ >= 120) {
        longShotWheel_->clearQueuedSteps();
        longShotWheelAwaiting_ = false;
        longShotWheelSawMotion_ = false;
        longShotWheel_->setManualIntercept(false);
        longShotWarningShown_ = true;
        if (longShotStatus_) {
            longShotStatus_->setText(
                tr("已保留拼接结果，请小幅回滚或手动滚动继续"));
        }
    }
    const int lastHorizontalMethod = longShotLastHorizontalMethod();
    int direction = 0;
    int method = 0;
    bool retry = false;
    if (longShotWheelAwaiting_) {
        const qint64 elapsed = now - longShotWheelSentAt_;
        if (longShotWheelSawMotion_) {
            if (now - longShotWheelLastMotionAt_ < 90 || elapsed < 115) return;
            longShotWheelAwaiting_ = false;
            longShotWheelSawMotion_ = false;
        } else {
            if (elapsed < 420) return;
            longShotWheelAwaiting_ = false;
        }
        const bool horizontal =
            longShotWheelLastDirection_ == Win32::WheelBridge::Right
            || longShotWheelLastDirection_ == Win32::WheelBridge::Left;
        if (horizontal && !longShotHorizontalVerified_
            && longShotWheelLastMethod_ < lastHorizontalMethod
            && longShotRejectedAt_ < 0) {
            retry = true;
            direction = longShotWheelLastDirection_;
            method = longShotWheelLastMethod_ + 1;
        } else {
            if (horizontal && !longShotHorizontalVerified_) {
                longShotWheel_->clearQueuedSteps();
                longShotWheel_->setManualIntercept(false);
            }
            if (!longShotWarningShown_) updateLongShotStatus();
            return;
        }
    }
    if (!retry && !longShotWheel_->takeStep(&direction, &method)) return;
    const bool horizontal = direction == Win32::WheelBridge::Right
        || direction == Win32::WheelBridge::Left;
    bool sent = false;
    while (!sent) {
        sent = longShotWheel_->sendStep(
            direction, static_cast<Win32::WheelBridge::HorizontalMethod>(method));
        if (sent || !horizontal || longShotHorizontalVerified_
            || method >= lastHorizontalMethod) {
            break;
        }
        ++method;
    }
    if (!sent) {
        longShotWheel_->setManualIntercept(false);
        if (longShotStatus_)
            longShotStatus_->setText(tr("无法向目标窗口发送滚轮，请手动滚动"));
        return;
    }
    longShotWheelAwaiting_ = true;
    longShotWheelSawMotion_ = false;
    longShotWheelSentAt_ = now;
    longShotWheelLastDirection_ = direction;
    longShotWheelLastMethod_ = method;
}

void ScreenshotOverlay::finishLongShot()
{
    if (!longShotActive_) return;
    appendLongShotFrame();
    stopLongShotAutoScroll();
    if (longShotWheel_) {
        longShotWheel_->clearQueuedSteps();
        longShotWheel_->stop();
    }
    longShotActive_ = false;

    if (longShotTimer_) {
        longShotTimer_->stop();
        longShotTimer_->deleteLater();
        longShotTimer_ = nullptr;
    }
    if (longShotWheelTimer_) {
        longShotWheelTimer_->stop();
        longShotWheelTimer_->deleteLater();
        longShotWheelTimer_ = nullptr;
    }
    if (longShotBar_) {
        longShotBar_->removeEventFilter(this);
        longShotBar_->hide();
        longShotBar_->deleteLater();
        longShotBar_ = nullptr;
    }
    longShotAutoTimer_ = nullptr;
    longShotAutoButton_ = nullptr;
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
    longShotWheelAwaiting_ = false;
    longShotWheelSawMotion_ = false;
    longShotAutoAwaiting_ = false;
    longShotAutoRecovering_ = false;
    longShotManualInputSerial_ = 0;
    longShotLastFrame_ = QImage();
    longShotRejectedFrame_ = QImage();

    QImage result;
    if (longShotStitcher_ && longShotStitcher_->isValid()) {
        QRect output = longShotStitcher_->bounds();
        if (longShotOmniTargetValid_) {
            const QRect targetCanvas = longShotOmniTarget_
                .translated(longShotStitcher_->canvasShift());
            const QRect clipped = targetCanvas.intersected(
                QRect(QPoint(0, 0), longShotStitcher_->canvas().size()));
            if (!clipped.isEmpty()) output = clipped;
        }
        result = longShotStitcher_->canvas().copy(output);
    }
    longShotOmniTarget_ = QRect();
    longShotOmniTargetValid_ = false;
    longShotStitcher_.reset();
    longShotWheel_.reset();
    if (result.isNull()) {
        close();
        return;
    }
    enterLongShotEditor(result);
}

void ScreenshotOverlay::updateLongShotEditorView()
{
    if (!longShotEditorActive_ || longShotEditorSource_.isNull()
        || longShotEditorArea_.isEmpty()) return;
    const qreal scale = longShotEditorFitScale_ * longShotEditorZoom_;
    const QSizeF shownSize(longShotEditorSource_.width() * scale,
                           longShotEditorSource_.height() * scale);

    const qreal maxPanX = qMax<qreal>(
        0.0, (shownSize.width() - longShotEditorArea_.width()) / 2.0);
    const qreal maxPanY = qMax<qreal>(
        0.0, (shownSize.height() - longShotEditorArea_.height()) / 2.0);
    longShotEditorPan_.setX(qBound(-maxPanX, longShotEditorPan_.x(), maxPanX));
    longShotEditorPan_.setY(qBound(-maxPanY, longShotEditorPan_.y(), maxPanY));

    const QPointF topLeft = longShotEditorArea_.center() + longShotEditorPan_
        - QPointF(shownSize.width() / 2.0, shownSize.height() / 2.0);
    longShotEditorViewport_ = QRectF(topLeft, shownSize);
    longShotEditorScale_ = scale;
    if (!longShotEditorCropEdited_) {
        longShotEditorCrop_ = QRectF(longShotEditorSource_.rect());
        selection_ = longShotEditorViewport_.toAlignedRect();
    } else {
        const QRectF crop = longShotEditorCrop_.intersected(
            QRectF(longShotEditorSource_.rect()));
        const QPointF cropTopLeft = longShotEditorViewport_.topLeft()
            + QPointF(crop.left(), crop.top()) * scale;
        selection_ = QRectF(cropTopLeft,
                            QSizeF(crop.width(), crop.height()) * scale)
                         .toAlignedRect();
    }
}

void ScreenshotOverlay::zoomLongShotEditor(const QPointF &anchor, qreal factor)
{
    if (!longShotEditorActive_ || longShotEditorSource_.isNull()) return;
    const qreal oldScale = longShotEditorScale_;
    const qreal nextZoom = qBound<qreal>(1.0, longShotEditorZoom_ * factor, 12.0);
    if (qAbs(nextZoom - longShotEditorZoom_) < 0.0001) return;

    const QPointF contentPoint =
        (anchor - longShotEditorViewport_.topLeft()) / qMax<qreal>(0.0001, oldScale);
    const qreal newScale = longShotEditorFitScale_ * nextZoom;
    const QSizeF shownSize(longShotEditorSource_.width() * newScale,
                           longShotEditorSource_.height() * newScale);
    const QPointF desiredTopLeft = anchor - contentPoint * newScale;
    const QPointF desiredCenter = desiredTopLeft
        + QPointF(shownSize.width() / 2.0, shownSize.height() / 2.0);
    longShotEditorZoom_ = nextZoom;
    longShotEditorPan_ = desiredCenter - longShotEditorArea_.center();
    updateLongShotEditorView();
    updateToolbars();
    update();
}

void ScreenshotOverlay::enterLongShotEditor(const QImage &image)
{
    if (image.isNull()) return;
    annotations_.clear();
    redoAnnotations_.clear();
    annotationsBeforeMove_.clear();
    draft_ = Annotation();
    hasDraft_ = false;
    selection_ = QRect();
    pressSelection_ = QRect();
    operation_ = Operation::None;
    activeHandle_ = -1;
    autoWindowSelection_ = false;
    selectedStickerIndex_ = -1;
    stickerTransformIndex_ = -1;
    stickerResizeHandle_ = -1;
    movingTextIndex_ = -1;
    movingAnnotationIndex_ = -1;
    tool_ = Tool::Select;
    if (toolGroup_) {
        if (QAbstractButton *button =
            toolGroup_->button(static_cast<int>(Tool::Select))) {
            button->setChecked(true);
        }
    }
    hasDraft_ = false;
    mouseInside_ = false;
    longShotEditorActive_ = true;
    longShotEditorSource_ = image;
    longShotStitcher_.reset();

    QRect screenArea = QRect(QPoint(0, 0), virtualGeometry_.size());
    if (!embeddedEditor_) {
        if (QScreen *screen = QGuiApplication::screenAt(longShotGlobal_.center()))
            screenArea = qtLogicalRectToLocal(screen->availableGeometry());
    }
    longShotEditorZoom_ = 1.0;
    longShotEditorPan_ = QPointF();
    longShotEditorPanning_ = false;
    longShotEditorCropEdited_ = false;
    longShotEditorCrop_ = QRectF(image.rect());
    longShotEditorViewport_ = QRectF();
    if (embeddedEditor_) {
        updateEmbeddedLayout();
    } else {
        longShotEditorArea_ = QRectF(screenArea).adjusted(24, 58, -24, -78);
        longShotEditorFitScale_ = qMax<qreal>(0.01, qMin<qreal>(1.0,
            qMin(longShotEditorArea_.width() / qMax(1, image.width()),
                 longShotEditorArea_.height() / qMax(1, image.height()))));
        longShotEditorScale_ = longShotEditorFitScale_;
        updateLongShotEditorView();
    }
    selection_ = longShotEditorViewport_.toAlignedRect();

    if (!embeddedEditor_) {
    longShotEditorBar_ = new QWidget(this);
    longShotEditorBar_->setObjectName(QStringLiteral("longShotEditorBar"));
    longShotEditorBar_->setAttribute(Qt::WA_StyledBackground, true);
    longShotEditorBar_->setGeometry(screenArea.left(), screenArea.top(),
                                    screenArea.width(), 44);
    longShotEditorBar_->setStyleSheet(QStringLiteral(
        "QWidget#longShotEditorBar{background:%1;border:0;border-bottom:1px solid %2;}"
        "QLabel{background:transparent;color:%3;font-size:14px;font-weight:650;}"
        "QLabel#longShotEditorTitle{font-size:16px;font-weight:750;}"
        "QPushButton{background:transparent;border:0;border-radius:14px;color:%4;"
        "font-size:20px;font-weight:500;padding:0;}"
        "QPushButton:hover{background:#E5484D;color:#FFFFFF;}"
        "QPushButton:pressed{background:#D83E44;color:#FFFFFF;}")
        .arg(UiMode::pick("#F8FAFD", "#252C38"),
             UiMode::pick("#DCE4EF", "#3B4658"),
             UiMode::pick("#263247", "#E7EEF9"),
             UiMode::pick("#728096", "#9BA9BC")));
    auto *editorHead = new QHBoxLayout(longShotEditorBar_);
    editorHead->setContentsMargins(12, 4, 12, 4);
    editorHead->setSpacing(0);
    auto *leftWrap = new QWidget(longShotEditorBar_);
    leftWrap->setFixedWidth(120);
    auto *leftLayout = new QHBoxLayout(leftWrap);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    const QString editorTitleText = imageEditMode_ ? tr("图片编辑") : tr("长截图编辑");
    const QString editorHintText = imageEditMode_
        ? tr("图片编辑 · 拖动选区边缘可裁剪，完成后双击选区或按 Enter")
        : tr("长截图编辑 · 拖动选区边缘可裁剪，完成后双击选区或按 Enter");
    setWindowTitle(editorTitleText);
    auto *editorTitle = new QLabel(editorTitleText, leftWrap);
    editorTitle->setObjectName(QStringLiteral("longShotEditorTitle"));
    editorTitle->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    leftLayout->addWidget(editorTitle);
    editorHead->addWidget(leftWrap);

    auto *editorHint = new QLabel(editorHintText, longShotEditorBar_);
    editorHint->setAlignment(Qt::AlignCenter);
    editorHint->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    editorHead->addWidget(editorHint, 1);

    auto *rightWrap = new QWidget(longShotEditorBar_);
    rightWrap->setFixedWidth(120);
    auto *rightLayout = new QHBoxLayout(rightWrap);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addStretch(1);
    auto *editorClose = new QPushButton(QStringLiteral("×"), longShotEditorBar_);
    editorClose->setFixedSize(28, 28);
    editorClose->setCursor(Qt::PointingHandCursor);
    editorClose->setFocusPolicy(Qt::NoFocus);
    editorClose->setToolTip(tr("关闭"));
    connect(editorClose, &QPushButton::clicked, this, &QWidget::close);
    rightLayout->addWidget(editorClose);
    editorHead->addWidget(rightWrap);
    }

    capturedEmitted_ = false;
    setCursor(Qt::CrossCursor);
    updateUndoRedo();
    updateToolbars();
    if (!embeddedEditor_) {
        show();
        raise();
        activateWindow();
    }
    setFocus();
    if (longShotEditorBar_) longShotEditorBar_->raise();
    update();
}

void ScreenshotOverlay::updateEmbeddedLayout()
{
    if (!embeddedEditor_ || longShotEditorSource_.isNull()) return;
    virtualGeometry_ = QRect(mapToGlobal(QPoint(0, 0)), size());
    const qreal bottomReserve = 108.0;
    longShotEditorArea_ = QRectF(rect()).adjusted(12, 10, -12, -bottomReserve);
    longShotEditorFitScale_ = qMax<qreal>(0.01, qMin<qreal>(1.0,
        qMin(longShotEditorArea_.width() / qMax(1, longShotEditorSource_.width()),
             longShotEditorArea_.height() / qMax(1, longShotEditorSource_.height()))));
    longShotEditorScale_ = longShotEditorFitScale_ * longShotEditorZoom_;
    updateLongShotEditorView();
    updateToolbars();
}

void ScreenshotOverlay::cancelLongShot()
{
    if (!longShotActive_) return;
    stopLongShotAutoScroll();
    if (longShotWheel_) {
        longShotWheel_->clearQueuedSteps();
        longShotWheel_->stop();
    }
    longShotActive_ = false;

    if (longShotTimer_) {
        longShotTimer_->stop();
        longShotTimer_->deleteLater();
        longShotTimer_ = nullptr;
    }
    if (longShotWheelTimer_) {
        longShotWheelTimer_->stop();
        longShotWheelTimer_->deleteLater();
        longShotWheelTimer_ = nullptr;
    }
    if (longShotBar_) {
        longShotBar_->removeEventFilter(this);
        longShotBar_->hide();
        longShotBar_->deleteLater();
        longShotBar_ = nullptr;
    }
    longShotAutoTimer_ = nullptr;
    longShotAutoButton_ = nullptr;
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
    longShotWheelAwaiting_ = false;
    longShotWheelSawMotion_ = false;
    longShotAutoAwaiting_ = false;
    longShotAutoRecovering_ = false;
    longShotManualInputSerial_ = 0;
    longShotLastFrame_ = QImage();
    longShotRejectedFrame_ = QImage();
    longShotOmniTarget_ = QRect();
    longShotOmniTargetValid_ = false;
    longShotStitcher_.reset();
    longShotWheel_.reset();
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
    textTools_->showNear(localRectToQtLogical(selection_));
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
    textTools_->showNear(localRectToQtLogical(selection_));
}
