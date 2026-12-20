#pragma once
// =====================================================================
//  ui/shelf.h — 绳子主窗口（对应原 PicRope 的 ShelfWindow）
//  置顶透明窄条：鼠标移到屏幕上沿自动展开，离开后收起；
//  在非交互区域点击会穿透到下层窗口，不遮挡标题栏。
// =====================================================================

#include <QWidget>
#include <QPoint>
#include <QRect>
#include <QVector>

#include "themes.h"
#include "gallery.h"

class QScrollArea;
class QPropertyAnimation;
class QTimer;
class QPaintEvent;
class QShowEvent;
class QHideEvent;
class QWheelEvent;
class StateStore;
class CaptureItem;
class ShotCard;
class ShelfButton;
class HoverPreviewWindow;

class ShelfWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ShelfWindow(Gallery *gallery, StateStore *store, QWidget *parent = nullptr);

    void rebuild();                     // 依 gallery 重建卡片
    void setTheme(const LineTheme &t);
    LineTheme theme() const { return theme_; }

    void setScreenGeom(const QRect &geom);
    void slideIn(int peekMs = 2200);    // 展开（peekMs 内不自动收起，0 表示不额外停留）
    void slideOut();
    bool toggleShelf();
    bool isShownNow() const { return shown_; }
    void forceHidden();                 // 托盘/退出时强制收起

    QScrollArea *scrollArea() const { return scroll_; }
    void refreshBadges() { updateBadges(); }

    QRect toolDockRect() const;         // 三个工具按钮在屏幕上的矩形
    void setHoldOpen(bool hold);        // 面板打开期间保持展开，不自动收起
    void setHangImagesEnabled(bool on); // 是否在挂绳上悬挂图片（挂绳本身仍可正常唤醒）
    void setHoverPreviewEnabled(bool on); // 鼠标指向挂绳图片时显示大图预览
    void refreshMenuButtons();          // 按设置显示 / 隐藏挂绳菜单里的各项
    void setEdgePopupEnabled(bool on);  // 鼠标移到屏幕顶部是否自动展开
    void setCardSize(int level);        // 卡片尺寸：0 小 / 1 中 / 2 大
    void setOpacityPercent(int pct);    // 挂绳不透明度（80~100）
    void setHideDelay(int ms);          // 鼠标离开后自动收起延迟
    void setShowDelay(int ms);          // 鼠标碰到顶边后多久展开挂绳
    void refreshUiMode();               // 明暗主题切换后刷新图标、按钮与自绘颜色

signals:
    void copyRequested(CaptureItem *item);
    void openRequested(CaptureItem *item);
    void editRequested(CaptureItem *item);
    void trashRequested(CaptureItem *item);
    void saveRequested(CaptureItem *item);
    void locateRequested(CaptureItem *item);
    void batchRequested(int batch);
    void basketRequested();
    void textsRequested();
    void recordingsRequested();
    void colorHistoryRequested();
    void captureRequested();
    void recordRequested();
    void colorPickerRequested();
    void settingsRequested();
    void retracted();                   // 绳子收起（手动/热键/让位），面板应一并隐藏

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    void startEdgeDetector();
    void edgeTick();
    ShotCard *makeCard(const Gallery::ItemPtr &item, int index);
    void placeOnScreen();
    void animateTo(const QPoint &dest, bool hideAfter);
    bool overInteractive() const;
    void updateBadges();
    void updateHoverPreview(ShotCard *hovered, bool mouseDown);
    void clearHoverPreview();
    QRect dockRect() const;          // 右侧工具托板矩形（只统计当前显示的按钮）
    void layoutCards();              // 手动排布卡片：图片多时交叠，保证整排不超出可视宽度

    Gallery *gallery_;
    StateStore *store_;
    LineTheme theme_;
    QRect screenGeom_;
    QRect placedGeom_;

    QWidget *container_ = nullptr;
    QScrollArea *scroll_ = nullptr;
    ShelfButton *basketBtn_ = nullptr;
    ShelfButton *textsBtn_ = nullptr;
    ShelfButton *recordingsBtn_ = nullptr;
    ShelfButton *colorHistoryBtn_ = nullptr;
    ShelfButton *captureBtn_ = nullptr;
    ShelfButton *recordBtn_ = nullptr;
    ShelfButton *pickerBtn_ = nullptr;
    ShelfButton *settingsBtn_ = nullptr;
    ShelfButton *hideBtn_ = nullptr;
    QPropertyAnimation *anim_ = nullptr;
    QTimer *edgeTimer_ = nullptr;
    QTimer *previewTimer_ = nullptr;
    HoverPreviewWindow *preview_ = nullptr;
    QVector<ShotCard *> cards_;
    ShotCard *hoveredCard_ = nullptr;
    ShotCard *previewTarget_ = nullptr;

    bool shown_ = false;
    bool pinned_ = false;            // 手动展开，保持到再次切换
    bool hideAfterAnim_ = false;
    bool passState_ = false;
    bool suppressEdge_ = false;
    bool avoidingCaption_ = false;
    bool prevDown_ = false;
    bool dragActive_ = false;        // 卡片正在拖出，暂停自动收起
    bool holdOpen_ = false;          // 面板打开期间强制保持展开
    bool edgePopup_ = true;          // 允许鼠标到顶部自动展开（托盘可临时关闭）
    bool hangImages_ = true;         // 是否在挂绳上悬挂图片
    bool hoverPreview_ = true;       // 鼠标指向卡片时显示大图预览
    qint64 edgeSince_ = -1;
    qint64 awaySince_ = -1;
    qint64 peekUntil_ = -1;
    int awayMs_ = 1200;              // 鼠标离开后多久自动收起（0 立即，负数从不）
    int edgeMs_ = 300;               // 鼠标碰到顶边后多久展开（0 立即）
    int shelfH_ = 236;               // 挂绳窗口高度，随卡片尺寸变化
};
