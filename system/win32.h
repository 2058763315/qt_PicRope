#pragma once
// =====================================================================
//  system/win32.h — Windows 系统能力封装（热键 / 显示器 / 窗口 / 剪贴板辅助）
//  对应原 PicRope 的 WindowsNative.cs + WindowsEvents.cs
// =====================================================================

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QList>
#include <QAbstractNativeEventFilter>

#include <memory>

class QWindow;
class QScreen;
class QWidget;

namespace Win32 {

    // 显示器的物理像素矩形（EnumDisplayMonitors 的 rcMonitor）
    QRect monitorPhysicalRect(QScreen *screen);

    // 一块显示器的几何信息（逻辑坐标）
    struct Display {
        QString deviceName;
        QRect   bounds;     // 整块屏幕边界
        QRect   workArea;   // 去掉任务栏后的工作区
        bool    primary = false;
        double  scale = 1.0;
    };

    // ---- 显示器 ----
    QList<Display> screens();
    Display screenAt(const QPoint &cursor);               // 光标所在屏
    Display screenByName(const QString &deviceName);      // 按设备名找，找不到回主屏
    Display primaryScreen();

    // ---- 输入 / 光标 ----
    QPoint cursorPos();
    bool   asyncKeyDown(int key);   // GetAsyncKeyState
    // 向光标位置所在窗口发送滚轮输入；horizontal=true 发送横向滚轮。
    bool   sendWheel(const QPoint &globalLogical, int delta, bool horizontal,
                     bool shiftFallback = false);

    // ---- 系统路径 / 剪贴板 ----
    QString screenshotsFolder();    // SHGetKnownFolderPath(Screenshots)

    // ---- 窗口工具 ----
    void prepareOverlay(QWindow *w);              // 置顶工具窗口（不抢焦点、不进任务栏）
    void setMousePassthrough(QWindow *w, bool pass); // WS_EX_TRANSPARENT

    // 原生窗口拖动：按物理像素记录光标到窗口左上角的偏移并移动窗口，
    // 避开 Qt 逻辑坐标在多屏不同缩放 / 排列下存在空隙导致的跨屏瞬移。
    QPoint nativeWindowDragOffset(QWidget *window);
    void moveWindowToCursor(QWidget *window, const QPoint &offset);

    // ---- 状态检测 ----
    bool foregroundFullscreen(QWindow *overlay);  // 前台窗口是否铺满当前屏
    bool overCaptionButtons(QWindow *overlay);    // 光标是否压在最大化窗口的标题按钮上

    // 光标所在的顶层可见窗口，返回其全局逻辑矩形（排除 overlay 自身、桌面、
    // 最小化 / cloaked / 鼠标穿透窗口）。找不到返回空矩形。
    QRect topLevelWindowAt(QWindow *overlay);

    // 全局逻辑矩形 → 虚拟桌面物理像素矩形（录屏采集用）。
    // screenName 为该区域所在屏幕；按该屏的物理/逻辑比例换算，避免高 DPI 偏移。
    QRect toPhysical(const QRect &globalLogical, const QString &screenName);
}

namespace Win32 {

struct WheelBridgeImpl;

// 长截图滚动桥：自动滚动优先选区中心，手动滚动按原始位置分档重放。
// 两者均限定在启动时锁定的同一顶层窗口内，不移动鼠标。
class WheelBridge
{
public:
    enum class Axis {
        Vertical = 0,
        Horizontal,
        Omnidirectional
    };

    enum Direction {
        Down = 0,
        Right,
        Up,
        Left
    };

    enum class HorizontalMethod {
        NativeWheel = 0,
        Automation,
        HorizontalScroll,
        ShiftWheel
    };

    WheelBridge();
    ~WheelBridge();
    WheelBridge(const WheelBridge &) = delete;
    WheelBridge &operator=(const WheelBridge &) = delete;

    bool start(const QRect &globalLogicalArea,
               const QList<qintptr> &ignoredWindows, Axis axis);
    void stop();
    bool isActive() const;

    void setAxis(Axis axis);
    // 指定后，已排队和后续的手动横向步进均在出队时使用此方案。
    void setHorizontalMethod(HorizontalMethod method);
    // 关闭会清除队列、累计增量和手动定位，切换自动滚动前调用。
    void setManualIntercept(bool enabled);
    // 目标窗口内发生的真实物理滚轮事件计数（不包含程序重放），
    // 即使当前处于透传模式也会递增。
    quint64 manualInputSerial() const;

    int pendingSteps() const;
    void clearQueuedSteps();
    bool takeStep(int *direction, int *horizontalMethod);
    bool sendStep(int direction,
                  HorizontalMethod horizontalMethod = HorizontalMethod::NativeWheel);

private:
    std::unique_ptr<WheelBridgeImpl> impl_;
};

} // namespace Win32

// =====================================================================
//  SystemEvents — 捕获全局热键（WM_HOTKEY）的 NativeEventFilter
// =====================================================================
class SystemEvents : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    explicit SystemEvents(QObject *parent = nullptr);
    ~SystemEvents() override;

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

    // 显示/收起热键（可在设置中自定义，默认 Ctrl+Alt+T）
    bool registerToggleHotkey(const QString &sequence);
    void unregisterToggleHotkey();
    bool toggleAvailable() const { return toggleOk_; }

    // 区域截图热键（可在设置中自定义，默认 Ctrl+Alt+S）
    bool registerCaptureHotkey(const QString &sequence);
    void unregisterCaptureHotkey();
    bool captureAvailable() const { return captureOk_; }

    // 录屏热键（可在设置中自定义，默认 Ctrl+Alt+R）
    bool registerRecordHotkey(const QString &sequence);
    void unregisterRecordHotkey();
    bool recordAvailable() const { return recordOk_; }

    // 取色器热键（可在设置中自定义，默认 Ctrl+Alt+1）
    bool registerPickerHotkey(const QString &sequence);
    void unregisterPickerHotkey();
    bool pickerAvailable() const { return pickerOk_; }

    // 最近一次 RegisterHotKey 失败时的 GetLastError（0 表示成功）
    unsigned lastError() const { return lastErr_; }

signals:
    void toggleRequested();
    void captureRequested();
    void recordRequested();
    void pickerRequested();
    void exitRequested();

private:
    bool registerHotkey(int id, const QString &sequence, bool &ok);

    int  toggleId_ = 1;
    int  captureId_ = 2;
    int  recordId_ = 3;
    int  pickerId_ = 4;
    bool toggleOk_ = false;
    bool captureOk_ = false;
    bool recordOk_ = false;
    bool pickerOk_ = false;
    unsigned lastErr_ = 0;
};
