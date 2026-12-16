#pragma once
// =====================================================================
//  ui/screenshot.h — 多屏区域截图与悬浮标注工具栏
// =====================================================================

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QWidget>

class QAbstractButton;
class QButtonGroup;
class QCloseEvent;
class QEvent;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QMouseEvent;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QShowEvent;
class QTimer;
class StateStore;
class TextToolsWindow;

class ScreenshotOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenshotOverlay(StateStore *store, QWidget *parent = nullptr);

signals:
    void captured(const QImage &image);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    void showEvent(QShowEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void closeEvent(QCloseEvent *) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Tool {
        Select = 0,
        Rectangle,
        Ellipse,
        Arrow,
        Pen,
        Mosaic,
        Text
    };

    enum class Operation {
        None,
        CreateSelection,
        MoveSelection,
        ResizeSelection,
        DrawAnnotation,
        MoveText,
        MoveAnnotation,
        WindowClick          // 点在高亮窗口内、尚未确认：未拖动则确认窗口，拖动则转为自定义框选
    };

    struct Annotation {
        enum class Type { Rectangle, Ellipse, Arrow, Pen, Mosaic, Text };

        Type type = Type::Rectangle;
        QColor color;
        int widthIndex = 1;
        QRectF rect;                 // 矩形、椭圆、马赛克及文字起点
        QPointF p1;                  // 箭头起点
        QPointF p2;                  // 箭头终点
        QVector<QPointF> points;     // 自由画笔采样点
        QString text;
    };

    void captureScreens();
    void buildToolbars();
    void setTool(Tool tool);
    void updateToolbars();
    void updateUndoRedo();
    bool hasSelection() const;
    void updateAutoWindow();          // 自动识别光标下的窗口并高亮（未确认选区时）

    int handleAt(const QPointF &pos) const;
    QRect handleRect(int index) const;
    QPoint clampToWindow(const QPointF &pos) const;
    QPointF clampToSelection(const QPointF &pos) const;
    void clearSelection();
    void updateCreatingSelection(const QPointF &pos, bool square);
    void updateMovingSelection(const QPointF &pos);
    void updateResizingSelection(const QPointF &pos);
    void updateDraft(const QPointF &pos);
    void commitDraft();

    void pushAnnotation(const Annotation &annotation);
    void undo();
    void redo();
    static Annotation translatedAnnotation(const Annotation &annotation,
                                           const QPointF &delta);

    void createTextEditor(const QPointF &pos);
    void commitTextEditor();
    void cancelTextEditor();
    int textAnnotationAt(const QPointF &pos) const;
    QRectF textAnnotationRect(const Annotation &annotation) const;
    void editTextAnnotation(int index);
    void updateMovingText(const QPointF &pos);
    int annotationAt(const QPointF &pos, bool outlineOnly = false) const;
    bool annotationMatchesTool(const Annotation &annotation) const;
    QRectF annotationBounds(const Annotation &annotation) const;
    void updateMovingAnnotation(const QPointF &pos);

    QImage renderedImage() const;
    QImage selectionImage(bool withAnnotations) const;   // 选区画面，可选择是否包含标注
    QImage grabRegion(const QRect &globalLogical) const; // 抓取屏幕指定区域（全局逻辑坐标）
    void drawAnnotation(QPainter &painter, const Annotation &annotation) const;
    void drawMagnifier(QPainter &painter) const;
    void finishCapture();
    void saveCapture();
    void pinCapture();

    // 长截图：锁定选区后隐藏蒙层，按固定间隔抓帧并自动拼接
    void startLongShot();
    void appendLongShotFrame();
    void finishLongShot();
    void cancelLongShot();
    void buildLongShotBar();
    void updateLongShotPreview();      // 右侧实时预览已拼接的长图

    // 文字识别：识别当前选区文字并打开结果窗口
    void startOcr();
    // 识别并翻译：结果窗口左右展示原文与译文
    void startOcrAndTranslate();

    QImage desktop_;               // 虚拟桌面物理像素画布，DPR 固定为 1
    QRect virtualGeometry_;        // 所有屏幕逻辑几何的并集（全局坐标）
    qreal pixelScale_ = 1.0;       // 逻辑坐标到 desktop_ 像素的倍率

    QRect selection_;              // 以下交互坐标均为窗口内逻辑坐标
    QRect pressSelection_;
    QPointF pressPoint_;
    Operation operation_ = Operation::None;
    int activeHandle_ = -1;
    bool autoWindowSelection_ = false; // selection_ 是否为自动识别、尚未点击确认的窗口

    Tool tool_ = Tool::Select;
    QColor color_ = QColor("#EF4444");
    int widthIndex_ = 1;
    Annotation draft_;
    bool hasDraft_ = false;
    QVector<Annotation> annotations_;
    QVector<Annotation> redoAnnotations_;
    QVector<Annotation> annotationsBeforeMove_;

    QWidget *toolbar_ = nullptr;
    QWidget *optionsBar_ = nullptr;
    QButtonGroup *toolGroup_ = nullptr;
    QButtonGroup *colorGroup_ = nullptr;
    QButtonGroup *widthGroup_ = nullptr;
    QAbstractButton *undoButton_ = nullptr;
    QAbstractButton *redoButton_ = nullptr;

    QLineEdit *textEditor_ = nullptr;
    QPointF textOrigin_;
    int movingTextIndex_ = -1;
    int editingTextIndex_ = -1;
    QPointF textPressPoint_;
    Annotation textBeforeMove_;
    int movingAnnotationIndex_ = -1;
    QPointF annotationPressPoint_;
    Annotation annotationBeforeMove_;
    QPoint mousePosition_;
    bool mouseInside_ = false;
    bool capturedEmitted_ = false;

    StateStore *store_ = nullptr;
    QTimer *longShotTimer_ = nullptr;
    QWidget *longShotBar_ = nullptr;
    QWidget *longShotFrame_ = nullptr;   // 选区取景框（画在选区外侧，不遮挡抓帧）
    QWidget *longShotPreview_ = nullptr; // 右侧实时预览框
    QLabel *longShotStatus_ = nullptr;
    QImage longShotImage_;        // 已拼接的长图（物理像素）
    QImage longShotLast_;         // 上一帧，用于计算滚动量
    QRect longShotGlobal_;        // 长截图选区（全局逻辑坐标）
    bool longShotActive_ = false;
    TextToolsWindow *textTools_ = nullptr;
};
