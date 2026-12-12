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
class QLineEdit;
class QMouseEvent;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QShowEvent;

class ScreenshotOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenshotOverlay(QWidget *parent = nullptr);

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

    QImage renderedImage() const;
    void drawAnnotation(QPainter &painter, const Annotation &annotation) const;
    void drawMagnifier(QPainter &painter) const;
    void finishCapture();
    void saveCapture();
    void pinCapture();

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
    QPoint mousePosition_;
    bool mouseInside_ = false;
    bool capturedEmitted_ = false;
};
