#pragma once
// =====================================================================
//  ui/launchdock.h — 屏幕左右边缘呼出的启动菜单
//  鼠标移到屏幕边缘时滑出，按网格排列 data/LaunchShortcuts 中的程序快捷方式；
//  底部「+」可点击选择，也可把快捷方式直接拖进来添加；右键可移除单项。
// =====================================================================

#include <QWidget>
#include <QRect>
#include <QStringList>
#include <QVector>

class QTimer;
class QPropertyAnimation;
class QGridLayout;
class QFileSystemWatcher;
class QToolButton;
class StateStore;
class QPaintEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDragLeaveEvent;
class QDropEvent;

class LaunchDock : public QWidget
{
    Q_OBJECT
public:
    explicit LaunchDock(StateStore *store, QWidget *parent = nullptr);

    bool isShownNow() const { return shown_; }
    QRect dockRect() const;
    void forceHidden();
    void refreshUiMode();
    void refreshShortcuts();

protected:
    void paintEvent(QPaintEvent *) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void tick();
    void showOnSide(bool left);
    void hideDock();
    void updateDockSize();
    void chooseShortcuts();
    void addFiles(const QStringList &sources);
    void removeShortcut(const QString &path);
    void showItemMenu(QToolButton *button, const QString &path, const QPoint &globalPos);
    void beginReorder(QToolButton *button);
    void updateReorder(const QPoint &globalPos);
    void finishReorder();
    void saveOrder();
    QString shortcutsDir() const;

    StateStore *store_;
    QTimer *timer_ = nullptr;
    QTimer *watchTimer_ = nullptr;
    QPropertyAnimation *anim_ = nullptr;
    QWidget *gridHost_ = nullptr;
    QGridLayout *grid_ = nullptr;
    QToolButton *addButton_ = nullptr;
    QVector<QToolButton *> itemButtons_;
    QFileSystemWatcher *watcher_ = nullptr;
    QStringList orderedPaths_;      // 当前显示顺序：保持已有序，新添加的追加在末尾
    QString lastSignature_;         // 上次重建列表时的文件签名，避免重复重建
    QToolButton *reorderButton_ = nullptr;
    int reorderIndex_ = -1;
    int buttonSize_ = 40;
    int rowsPerColumn_ = 1;
    int desiredWidth_ = 56;
    int desiredHeight_ = 56;
    bool shown_ = false;
    bool leftSide_ = false;
    bool holdOpen_ = false;
    qint64 awaySince_ = -1;
    qint64 edgeSince_ = -1;
    bool edgeLeft_ = false;
    QRect screenGeom_;
    bool dragActive_ = false;
};
