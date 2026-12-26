#pragma once
// =====================================================================
//  app.h — 桌面控制器（对应原 PicRope 的 App.cs DesktopController）
//  装配所有模块、处理动作、监听剪贴板与托盘/快捷键
// =====================================================================

#include <QObject>
#include <QRect>
#include <QVector>
#include <QStringList>

class StateStore;
class Gallery;
class TextCollection;
class CapturePipeline;
class ShelfWindow;
class TrayController;
class SystemEvents;
class BasketWindow;
class TextsWindow;
class RecordingsWindow;
class ColorHistoryWindow;
class SettingsDialog;
class UpdateChecker;
class ImageViewer;
class SideDock;
class LaunchDock;
class CollageWindow;
class PanelWindow;
class CaptureItem;
class ScreenshotOverlay;
class Recorder;
class RecordOverlay;
class RecordBar;
class RecordFrame;
class ColorPickerOverlay;
class ColorPickerResult;

class AppController : public QObject
{
    Q_OBJECT
public:
    explicit AppController(StateStore *store, QObject *parent = nullptr);
    ~AppController() override;

    bool start();
    void stop();
    void applyTextRendering();   // 按 state.textRendering 应用字体 hinting / 抗锯齿（立即生效）
    void applyHangImages(bool on);        // 挂绳是否悬挂图片（挂绳本身仍可唤醒）
    void applyAppearanceMode(int mode);   // 明暗主题切换：立即刷新，不重启进程

private:
    void connectAll();
    void onClipboardChanged();

    void onCopy(CaptureItem *item);
    void onOpen(CaptureItem *item);
    void onEdit(CaptureItem *item);
    void onTrash(CaptureItem *item);
    void onCopyPaths(const QStringList &paths);   // 篮子右键：复制图片到剪贴板
    void onEditPaths(const QStringList &paths);   // 篮子右键：用系统编辑器打开
    void onSave(CaptureItem *item);
    void onLocate(CaptureItem *item);
    void onBasket();
    void onTexts();
    void onRecordings();
    void onColorHistory();
    void onCollage();
    void onColorPicker();
    void onSettings();
    ImageViewer *ensureViewer();
    void applyTheme(const QString &id);
    void ensurePanels();
    void showPanelBesideDock(PanelWindow *panel);
    void syncShelfHold();
    void onCaptureShortcut();
    void onRecordShortcut();                       // 录屏热键 / 托盘菜单：录制中再按一次即停止
    void startRecording(const QRect &globalLogical, const QString &screenName);
    void cleanupRecording();                       // 关闭控制条与边框，回收录制线程
    void enforceLimits();          // 自动清理：图片上限按挂绳 + 篮子合计，文字按条目数

    StateStore *store_;
    Gallery *gallery_ = nullptr;
    TextCollection *texts_ = nullptr;
    CapturePipeline *capture_ = nullptr;
    ShelfWindow *shelf_ = nullptr;
    TrayController *tray_ = nullptr;
    SystemEvents *events_ = nullptr;
    BasketWindow *basket_ = nullptr;
    TextsWindow *textsWin_ = nullptr;
    RecordingsWindow *recordingsWin_ = nullptr;
    ColorHistoryWindow *colorHistoryWin_ = nullptr;
    CollageWindow *collageWin_ = nullptr;
    SideDock *sideDock_ = nullptr;
    LaunchDock *launchDock_ = nullptr;
    SettingsDialog *settings_ = nullptr;
    UpdateChecker *updater_ = nullptr;
    ImageViewer *viewer_ = nullptr;
    ColorPickerOverlay *colorPicker_ = nullptr;
    ColorPickerResult *colorResult_ = nullptr;
    QString activeHotkey_;      // 当前已成功注册的显示/收起热键（注册失败时用于回滚）
    QString activeCaptureHotkey_; // 当前已成功注册的区域截图热键
    QString activeRecordHotkey_;  // 当前已成功注册的录屏热键
    QString activePickerHotkey_;  // 当前已成功注册的取色器热键
    ScreenshotOverlay *screenshot_ = nullptr;
    Recorder *recorder_ = nullptr;
    RecordOverlay *recordOverlay_ = nullptr;
    RecordBar *recordBar_ = nullptr;
    RecordFrame *recordFrame_ = nullptr;
    QRect recordRegion_;        // 正在录制/刚录制的区域（全局逻辑坐标）
    bool recordCancelled_ = false;  // 用户在控制条点「取消」：停止后丢弃文件
    bool resumeColorResult_ = false; // 重新取色时临时隐藏结果卡，取消后恢复
    bool running_ = false;
    bool trimming_ = false;     // 自动清理进行中，避免 changed 信号递归
};
