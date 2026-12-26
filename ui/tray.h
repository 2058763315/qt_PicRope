#pragma once
// =====================================================================
//  ui/tray.h — 系统托盘（对应原 PicRope 的 TrayPanel）
// =====================================================================

#include <QObject>
#include <QSystemTrayIcon>

class QMenu;
class QAction;
class QActionGroup;
class StateStore;

class TrayController : public QObject
{
    Q_OBJECT
public:
    explicit TrayController(StateStore *store, QObject *parent = nullptr);
    ~TrayController() override;

    void show();
    void refresh();                       // 依据 StateStore 刷新开关状态
    void refreshUiMode();                 // 明暗主题切换后刷新菜单配色
    void setRecording(bool recording);    // 更新「开始/停止录屏」菜单项
    void notify(const QString &title, const QString &message);   // 托盘气泡提示
    QSystemTrayIcon *icon() const { return icon_; }

signals:
    void toggleRequested();
    void basketRequested();
    void textsRequested();
    void recordingsRequested();
    void colorHistoryRequested();
    void edgePopupChanged(bool enabled);   // 顶部自动弹出的开关
    void collectClipboardChanged(bool on);
    void collectTextClipboardChanged(bool on);
    void autoHangChanged(bool on);
    void settingsRequested();
    void captureRequested();
    void recordRequested();
    void collageRequested();
    void colorPickerRequested();
    void openFolderRequested();
    void clearShelfRequested();
    void exitRequested();

private:
    void buildMenu();

    StateStore *store_;
    QSystemTrayIcon *icon_;
    QMenu *menu_;

    QAction *actToggle_ = nullptr;
    QAction *actEdge_ = nullptr;
    QAction *actClip_ = nullptr;
    QAction *actText_ = nullptr;
    QAction *actHang_ = nullptr;
    QAction *actCapture_ = nullptr;
    QAction *actRecord_ = nullptr;
    bool recording_ = false;
};
