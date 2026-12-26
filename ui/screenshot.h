#pragma once
// =====================================================================
//  ui/screenshot.h — 多屏区域截图与悬浮标注工具栏
// =====================================================================

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QWidget>

#include <memory>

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
class QScreen;
class QShowEvent;
class QTimer;
class QWheelEvent;
class StateStore;
class TextToolsWindow;
class ScrollStitcher;

namespace Win32 {
class WheelBridge;
}

// 后台预热内置贴画及其缩略图，避免首次打开贴图界面时同步生成造成卡顿。
void warmUpStickerAssets();

enum class LongShotDirection {
    Vertical = 0,
    Horizontal,
    Omnidirectional
};

class ScreenshotOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenshotOverlay(StateStore *store, QWidget *parent = nullptr);
    // 直接以已有图片进入编辑画布（隐藏长截图，其余菜单保持一致）
    // embedded=true 时作为子控件嵌入查看器窗口，编辑工具栏固定在底部
    ScreenshotOverlay(StateStore *store, const QImage &editImage,
                      QWidget *parent = nullptr, bool embedded = false);
    ~ScreenshotOverlay() override;

signals:
    void captured(const QImage &image);
    void editorClosed();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void wheelEvent(QWheelEvent *) override;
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
        Line,
        DashedArrow,
        Pen,
        Mosaic,
        Text
    };

    enum class MosaicShape {
        Rectangle = 0,
        Ellipse,
        Smudge
    };

    enum class MosaicEffect {
        SmallGrid = 0,
        LargeGrid,
        Blur,
        Dots,
        Crystal,
        Brick,
        SolidBlack
    };

    enum class Operation {
        None,
        CreateSelection,
        MoveSelection,
        ResizeSelection,
        DrawAnnotation,
        DrawSmudge,
        MoveText,
        MoveAnnotation,
        RotateSticker,
        ResizeSticker,
        PanLongShot,
        WindowClick          // 点在高亮窗口内、尚未确认：未拖动则确认窗口，拖动则转为自定义框选
    };

    struct Annotation {
        enum class Type { Rectangle, Ellipse, Arrow, Line, Pen, Mosaic, Sticker, Text };

        Type type = Type::Rectangle;
        QColor color;
        int widthIndex = 1;
        MosaicShape mosaicShape = MosaicShape::Rectangle;
        MosaicEffect mosaicEffect = MosaicEffect::SmallGrid;
        QRectF rect;                 // 矩形、椭圆、马赛克及文字起点
        QPointF p1;                  // 箭头起点
        QPointF p2;                  // 箭头终点
        bool dashed = false;         // 箭头是否使用虚线
        QVector<QPointF> points;     // 自由画笔采样点
        QImage stickerImage;         // 贴纸图像（内嵌进标注，导出时不依赖原文件）
        qreal rotation = 0.0;        // 贴纸旋转角度（度）
        qreal scaleFactor = 1.0;     // 文字 / 箭头 / 画笔的附加缩放
        qreal stretchX = 1.0;        // 文字横向拉伸
        qreal stretchY = 1.0;        // 文字纵向拉伸
        QString text;
    };

    void initOverlay(StateStore *store, bool embedded);
    void updateEmbeddedLayout();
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
    void appendSmudgePoint(const QPointF &pos);
    int commitDraft();
    void finishPointerOperation(bool commit);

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
    bool annotationCanTransform(const Annotation &annotation) const;
    QRectF annotationLocalBounds(const Annotation &annotation) const;
    void updateMovingAnnotation(const QPointF &pos);
    QVector<QPointF> stickerCorners(const Annotation &annotation) const;
    QPointF stickerTopCenter(const Annotation &annotation) const;
    QPointF stickerRotationHandle(const Annotation &annotation) const;
    int stickerTransformHandleAt(const QPointF &pos) const;
    Qt::CursorShape annotationTransformCursor(const QPointF &pos, int handle) const;
    void updateStickerTransform(const QPointF &pos);
    Annotation resizedAnnotationFromHandle(const Annotation &start,
                                           int handle,
                                           const QPointF &pointerWorld) const;
    void scaleAnnotationFrom(Annotation &target, const Annotation &start,
                             qreal scale, const QPointF &center) const;

    QImage renderedImage() const;
    QImage selectionImage(bool withAnnotations) const;   // 选区画面，可选择是否包含标注
    QImage grabRegion(const QRect &localRect) const; // 抓取选区对应的实时屏幕画面（窗口内逻辑坐标）
    void drawAnnotation(QPainter &painter, const Annotation &annotation) const;
    void drawMagnifier(QPainter &painter) const;
    void finishCapture();
    void saveCapture();
    void pinCapture();
    void openStickerPicker();
    void placeStickersAutomatically(const QVector<QImage> &images);

    // 长截图：锁定选区后隐藏蒙层，按固定间隔抓帧并自动拼接
    void startLongShot();
    void appendLongShotFrame();
    void updateLongShotStatus();
    void finishLongShot();
    void cancelLongShot();
    void buildLongShotBar();
    void updateLongShotPreview();      // 右侧实时预览已拼接的长图
    void enterLongShotEditor(const QImage &image); // 长截图完成后进入可编辑画布
    void updateLongShotEditorView();
    void zoomLongShotEditor(const QPointF &anchor, qreal factor);
    void setLongShotAutoScroll(bool enabled);
    void stepLongShotAutoScroll();
    void stepLongShotManualWheel();
    void stopLongShotAutoScroll();
    double longShotOmniCoverage() const;
    void completeLongShotAutoScroll();

    // 文字识别：识别当前选区文字并打开结果窗口
    void startOcr();
    // 识别并翻译：结果窗口左右展示原文与译文
    void startOcrAndTranslate();

    // 每块屏幕在“物理像素桌面”与 Qt 全局逻辑坐标之间的对应关系，
    // 用于不同缩放比例的显示器上下 / 左右拼接时消除逻辑坐标空隙。
    struct ScreenLayout {
        QScreen *screen = nullptr;
        QRect qtLogical;       // Qt 全局逻辑矩形（可能带空隙/重叠）
        QRect physical;        // 物理像素矩形（真实相邻布局）
        qreal ratioX = 1.0;    // 物理宽 / Qt 逻辑宽
        qreal ratioY = 1.0;
    };
    QVector<ScreenLayout> screenLayouts_;
    QRect physicalDesktop_;        // 所有屏幕物理矩形的并集
    QPointF localPointToQtLogical(const QPointF &local) const;
    QRect localRectToQtLogical(const QRect &local) const;
    QRect qtLogicalRectToLocal(const QRect &qt) const;

    QImage desktop_;               // 虚拟桌面物理像素画布，DPR 固定为 1
    QRect virtualGeometry_;        // 覆盖窗口的逻辑几何（全局坐标；归一化布局下紧贴无空隙）
    qreal pixelScaleX_ = 1.0;      // 逻辑 X 到实际抓屏物理像素的校准倍率
    qreal pixelScaleY_ = 1.0;      // 逻辑 Y 到实际抓屏物理像素的校准倍率
    qreal pixelScale_ = 1.0;       // 墨迹 / 马赛克块尺寸使用的标量倍率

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
    QWidget *normalOptions_ = nullptr;
    QWidget *mosaicOptions_ = nullptr;
    QButtonGroup *toolGroup_ = nullptr;
    QButtonGroup *colorGroup_ = nullptr;
    QButtonGroup *widthGroup_ = nullptr;
    QButtonGroup *mosaicShapeGroup_ = nullptr;
    QButtonGroup *mosaicEffectGroup_ = nullptr;
    QAbstractButton *undoButton_ = nullptr;
    QAbstractButton *redoButton_ = nullptr;

    MosaicShape mosaicShape_ = MosaicShape::Rectangle;
    MosaicEffect mosaicEffect_ = MosaicEffect::SmallGrid;
    int selectedStickerIndex_ = -1;
    int stickerTransformIndex_ = -1;
    int stickerResizeHandle_ = -1;
    QRectF stickerStartRect_;
    qreal stickerStartRotation_ = 0.0;
    qreal stickerRotationOffset_ = 0.0;
    qreal stickerStartDistance_ = 1.0;
    Annotation transformStartAnnotation_;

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
    QTimer *smudgeTimer_ = nullptr;
    bool smudgeDragging_ = false;
    QWidget *longShotBar_ = nullptr;
    QWidget *longShotFrame_ = nullptr;   // 选区取景框（画在选区外侧，不遮挡抓帧）
    QWidget *longShotPreview_ = nullptr; // 右侧实时预览框
    QLabel *longShotStatus_ = nullptr;
    QAbstractButton *longShotAutoButton_ = nullptr;
    QAbstractButton *longShotButton_ = nullptr;
    QWidget *longShotEditorBar_ = nullptr;
    std::unique_ptr<ScrollStitcher> longShotStitcher_;
    std::unique_ptr<Win32::WheelBridge> longShotWheel_;
    QElapsedTimer longShotClock_;
    QImage longShotLastFrame_;
    QImage longShotRejectedFrame_;
    qint64 longShotRejectedAt_ = -1;
    qint64 longShotFrameChangedAt_ = 0;
    bool longShotWarningShown_ = false;
    LongShotDirection longShotDirection_ = LongShotDirection::Vertical;
    QTimer *longShotAutoTimer_ = nullptr;
    QTimer *longShotWheelTimer_ = nullptr;
    bool longShotAutoScroll_ = false;
    bool longShotAutoAwaiting_ = false;
    bool longShotAutoSawMotion_ = false;
    bool longShotAutoSawUnmatched_ = false;
    bool longShotAutoRecovering_ = false;
    int longShotAutoRecoveryDirection_ = -1;
    int longShotAutoRecoveryCount_ = 0;
    qint64 longShotAutoLastMotionAt_ = 0;
    qint64 longShotAutoSentAt_ = 0;
    qint64 longShotAutoNextAt_ = 0;
    int longShotAutoNoProgress_ = 0;
    int longShotAutoDirection_ = 0;       // Win32::WheelBridge::Direction
    int longShotOmniVerticalDirection_ = 0;
    bool longShotOmniMovingSideways_ = false;
    bool longShotOmniHorizontalDiscovery_ = false;
    int longShotColumnAdvance_ = 0;
    int longShotHorizontalMethod_ = 0;    // Win32::WheelBridge::HorizontalMethod
    bool longShotHorizontalVerified_ = false;
    bool longShotWheelAwaiting_ = false;
    bool longShotWheelSawMotion_ = false;
    qint64 longShotWheelLastMotionAt_ = 0;
    qint64 longShotWheelSentAt_ = 0;
    int longShotWheelLastDirection_ = -1;
    int longShotWheelLastMethod_ = -1;
    quint64 longShotManualInputSerial_ = 0;
    QRect longShotOmniTarget_;       // 自动补齐目标（内容坐标，不随画布搬运变化）
    bool longShotOmniTargetValid_ = false;
    QImage longShotEditorSource_; // 长截图编辑画布的原图（保持原始分辨率）
    QRectF longShotEditorViewport_; // 原图在窗口内等比适配后的显示区域
    QRectF longShotEditorArea_;     // 顶部栏与底部工具栏之间的可用查看区域
    QRectF longShotEditorCrop_;     // 裁剪范围（原图像素坐标，不随缩放累计取整误差）
    qreal longShotEditorScale_ = 1.0; // 显示逻辑像素 / 原图像素
    qreal longShotEditorFitScale_ = 1.0;
    qreal longShotEditorZoom_ = 1.0;
    QPointF longShotEditorPan_;
    QPointF longShotEditorPanStart_;
    bool longShotEditorPanning_ = false;
    bool longShotEditorCropEdited_ = false;
    bool longShotEditorActive_ = false;
    bool imageEditMode_ = false;  // 图片查看器进入的编辑画布（标题与提示文案不同）
    bool embeddedEditor_ = false; // 嵌入查看器窗口的编辑控件（无独立窗口与顶部栏）
    QRect longShotGlobal_;        // 长截图选区（全局逻辑坐标）
    bool longShotActive_ = false;
    TextToolsWindow *textTools_ = nullptr;
};
