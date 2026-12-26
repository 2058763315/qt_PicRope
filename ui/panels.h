#pragma once
// =====================================================================
//  ui/panels.h — 图片篮子 / 文字笔记
//  对应原 PicRope 的 BasketWindow 与 TextsWindow：
//  篮子用于暂存与批量挂图，笔记用于搜索、查看与复制文字。
// =====================================================================

#include <QWidget>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QByteArray>
#include <QPointF>
#include <QSize>
#include <QVector>
#include "image.h"

class QLabel;
class QToolButton;
#include <QPoint>
#include <QRect>
#include <QStringList>

class QVBoxLayout;
class QHBoxLayout;
class QPushButton;
class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QPlainTextEdit;
class QLabel;
class QSlider;
class QButtonGroup;
class QDragEnterEvent;
class QDropEvent;
class QTimer;
class QHideEvent;
class Gallery;
class TextCollection;
class StateStore;

// 圆角面板基类：无系统边框、投影、可拖动标题区
class PanelWindow : public QWidget
{
    Q_OBJECT
public:
    explicit PanelWindow(const QString &title, QWidget *parent = nullptr);

    // anchor 为工具托板（三个按钮）的屏幕矩形：面板贴在它左侧显示
    void showPanel(const QRect &anchor);

    // 标题栏区域铺一层底色，让顶部与内容区形成层次（不传则保持整窗白色）
    void setHeaderTint(const QColor &color, int height = 74);

    // 调整标题行高度、标题字号与关闭按钮尺寸（默认不调用，保持原样式）
    void configureHeader(int height, int titlePx, int closeSize);

    // 明暗主题切换后刷新公共样式与自绘背景（无需重启）
    void refreshUiMode();

signals:
    void hidden();

protected:
    QVBoxLayout *contentLayout() const { return content_; }
    QHBoxLayout *headerLayout() const { return header_; }

    void paintEvent(QPaintEvent *) override;
    void hideEvent(QHideEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    QVBoxLayout *content_ = nullptr;
    QHBoxLayout *header_ = nullptr;
    QPoint dragOffset_;
    bool dragging_ = false;
    QColor headerTint_;          // 标题栏底色，无效则不绘制
    int headerTintHeight_ = 0;
    QLabel *titleLabel_ = nullptr;
    QToolButton *closeBtn_ = nullptr;
};

// 图片篮子：待挂 / 全部，两种视图，多选后挂上绳子；支持按文件名搜索与右键重命名
class BasketWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit BasketWindow(Gallery *gallery, StateStore *store, QWidget *parent = nullptr);

    void refresh();

signals:
    void openRequested(const QStringList &paths);   // 双击用内置查看器预览
    void hangRequested(const QStringList &paths);
    void unhangRequested(const QStringList &paths);
    void deleteRequested(const QStringList &paths);
    void copyRequested(const QStringList &paths);   // 右键复制到剪贴板
    void editRequested(const QStringList &paths);   // 右键用系统默认编辑器打开
    void openFolderRequested();          // 打开篮子图片所在文件夹

private:
    void setTab(int tab);
    void toggleFavorites();
    void updateSummary();
    void updateTip();
    void renameItem(QListWidgetItem *item);
    void showListMenu(const QPoint &pos);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

    Gallery *gallery_;
    StateStore *store_;
    QLineEdit *search_ = nullptr;
    QPushButton *pendingTab_ = nullptr;
    QPushButton *allTab_ = nullptr;
    QListWidget *list_ = nullptr;
    QLabel *summary_ = nullptr;
    QLabel *tip_ = nullptr;
    QPushButton *locateBtn_ = nullptr;
    QPushButton *favoriteBtn_ = nullptr;
    QPushButton *hangBtn_ = nullptr;
    QPushButton *deleteBtn_ = nullptr;
    int tab_ = 0;
    bool favoritesOnly_ = false;
    QString lastQuery_;          // 上一次的搜索词，用于识别“清空搜索框”
    bool refreshing_ = false;
};

// 文字笔记：搜索、查看全文、复制与删除
class TextsWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit TextsWindow(TextCollection *texts, StateStore *store, QWidget *parent = nullptr);

    void refresh();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updatePreview();
    void toggleFavorites();
    void showListMenu(const QPoint &pos);
    void copySelected();
    void deleteSelected();
    void flashStatus(const QString &text);

    TextCollection *texts_;
    StateStore *store_;
    QLineEdit *search_ = nullptr;
    QListWidget *list_ = nullptr;
    QPlainTextEdit *preview_ = nullptr;
    QLabel *status_ = nullptr;
    QLabel *hint_ = nullptr;
    QPushButton *copyBtn_ = nullptr;
    QPushButton *deleteBtn_ = nullptr;
    QPushButton *favoriteBtn_ = nullptr;
    bool favoritesOnly_ = false;
    QString lastQuery_;          // 上一次的搜索词，用于识别“清空搜索框”
    bool refreshing_ = false;
};

// 取色记录：相同 HEX 合并并置顶，支持搜索、复制、收藏与清理
class ColorHistoryWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit ColorHistoryWindow(StateStore *store, QWidget *parent = nullptr);

    void refresh();

signals:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void toggleFavorites();
    void copySelected(bool rgb);
    void deleteSelected();
    void showListMenu(const QPoint &pos);
    void flashStatus(const QString &text);
    void updateGridSize(int shown);

    StateStore *store_;
    QLineEdit *search_ = nullptr;
    QListWidget *list_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *copyHexBtn_ = nullptr;
    QPushButton *copyRgbBtn_ = nullptr;
    QPushButton *deleteBtn_ = nullptr;
    QPushButton *favoriteBtn_ = nullptr;
    bool favoritesOnly_ = false;
    QString lastQuery_;
    bool refreshing_ = false;
};

// 录屏胶卷：列出录制好的视频文件，双击播放，可定位与删除
class RecordingsWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit RecordingsWindow(StateStore *store, QWidget *parent = nullptr);

    void refresh();
    QString folderPath() const;

signals:
    void openRequested(const QStringList &paths);
    void deleteRequested(const QStringList &paths);
    void locateRequested(const QString &path);
    void openFolderRequested();

private:
    void updateSummary();
    void showListMenu(const QPoint &pos);
    void toggleFavorites();
    bool isFavorite(const QString &path) const;
    void setFavorite(const QStringList &paths, bool on);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

    StateStore *store_;
    QLineEdit *search_ = nullptr;
    QListWidget *list_ = nullptr;
    QLabel *summary_ = nullptr;
    QPushButton *deleteBtn_ = nullptr;
    QPushButton *favoriteBtn_ = nullptr;
    bool favoritesOnly_ = false;
    QString lastQuery_;          // 上一次的搜索词，用于识别“清空搜索框”
    bool refreshing_ = false;
};

// 拼图：从图片篮子中选择图片，支持竖拼 / 横拼 / 九宫格拼与缝隙实时预览
class CollageWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit CollageWindow(Gallery *gallery, QWidget *parent = nullptr);
    ~CollageWindow() override;

    void refresh();
    void addImages(const QStringList &paths);

signals:
    void collageCaptureReady(const QImage &image, const QByteArray &png,
                             const QString &path, const ImageContent &content);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Layout { Vertical = 0, Horizontal, Grid, Grid2x2, HeroLeft, HeroTop, Masonry,
                        Circle, Frame, Diagonal, Montage, Ring };
    void importImages();
    void removeSelected();
    void updatePreview();
    void updatePreviewNow();
    QImage finalCollage();
    QImage renderCollage(bool preview, QSize *fullSize = nullptr);
    Layout currentLayout() const;

    // 每张图片在相框内的拖动偏移与缩放倍率（按图片路径保存）
    struct ImageAdjust {
        QPointF offset;     // 相对相框宽高的归一化偏移
        qreal zoom = 1.0;   // 框内缩放倍率（>= 1）
    };
    int previewFrameAt(const QPointF &widgetPos) const;
    QPointF widgetToCanvas(const QPointF &widgetPos) const;
    void clampAdjustment(ImageAdjust &adj, int index) const;
    void applyPreviewZoom(int index, qreal newZoom, const QPointF &canvasPos);

    Gallery *gallery_;
    QListWidget *list_ = nullptr;
    QPushButton *layoutBtn_ = nullptr;
    int layoutValue_ = 0;            // 当前拼图方式（0 = 竖拼）
    int gapPercent_ = 8;
    QLineEdit *gapValue_ = nullptr;
    QLabel *preview_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *reorderBtn_ = nullptr;
    QPushButton *importBtn_ = nullptr;
    QPushButton *removeBtn_ = nullptr;
    QPushButton *copyBtn_ = nullptr;
    QPushButton *saveBtn_ = nullptr;
    QTimer *previewTimer_ = nullptr;
    QHash<QString, QImage> fullCache_;
    QHash<QString, QImage> previewCache_;
    QImage finalCache_;
    bool finalDirty_ = true;
    QButtonGroup *scaleGroup_ = nullptr;
    int scalePercent_ = 100;
    bool rebuilding_ = false;

    QHash<QString, ImageAdjust> adjustCache_;
    QVector<QRectF> previewRects_;       // 当前预览各图片框（画布坐标）
    QVector<qreal> previewRotations_;    // 各图片框旋转角度（度）
    QVector<qreal> previewAspects_;      // 各图片宽高比
    QVector<QString> previewPaths_;      // 与 previewRects_ 对应的图片路径
    qreal previewOutScale_ = 1.0;        // 画布坐标 → 预览图像像素比例
    QSize previewImageSize_;             // 预览图像像素尺寸
    int draggingPreviewIndex_ = -1;
    QPointF dragLastWidgetPos_;
};
