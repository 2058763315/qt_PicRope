#pragma once
// =====================================================================
//  ui/sidedock.h — 屏幕左右边缘呼出的快捷菜单
//  鼠标移到屏幕左 / 右边缘时滑出，包含全部快捷功能入口。
// =====================================================================

#include <QWidget>
#include <QRect>
#include <QVector>

class QTimer;
class QPropertyAnimation;
class QToolButton;
class StateStore;
class QPaintEvent;

class SideDock : public QWidget
{
    Q_OBJECT
public:
    explicit SideDock(StateStore *store, QWidget *parent = nullptr);

    void setHoldOpen(bool hold);
    bool isShownNow() const { return shown_; }
    QRect dockRect() const;
    void forceHidden();
    void refreshUiMode();
    void refreshMenuButtons();

signals:
    void basketRequested();
    void textsRequested();
    void recordingsRequested();
    void colorHistoryRequested();
    void collageRequested();
    void settingsRequested();
    void captureRequested();
    void recordRequested();
    void colorPickerRequested();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void tick();
    void showOnSide(bool left);
    void hideDock();

    StateStore *store_;
    QTimer *timer_ = nullptr;
    QPropertyAnimation *anim_ = nullptr;
    QVector<QToolButton *> buttons_;
    bool shown_ = false;
    bool leftSide_ = false;
    bool holdOpen_ = false;
    qint64 awaySince_ = -1;
    qint64 edgeSince_ = -1;
    bool edgeLeft_ = false;
    QRect screenGeom_;
};
