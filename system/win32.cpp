#include "win32.h"

#include <QGuiApplication>
#include <QCursor>
#include <QKeySequence>
#include <QScreen>
#include <QVector>
#include <QWidget>
#include <QWindow>
#include <QDir>

#include <windows.h>
#include <shellscalingapi.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <uiautomationclient.h>
#include <utility>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "comptr.h"

// =====================================================================
//  显示器（基于 Qt QScreen 逻辑坐标，跨 DPI 更省心）
// =====================================================================
namespace {
inline QRect toRect(const QScreen *s) {
    if (!s) return QRect();
    return QRect(s->geometry().topLeft(), s->geometry().size());
}
inline QRect toWork(const QScreen *s) {
    if (!s) return QRect();
    return QRect(s->availableGeometry().topLeft(), s->availableGeometry().size());
}
inline Win32::Display fromScreen(QScreen *s) {
    Win32::Display d;
    d.deviceName = s->name();
    d.bounds = toRect(s);
    d.workArea = toWork(s);
    d.primary = (s == QGuiApplication::primaryScreen());
    d.scale = s->devicePixelRatio();
    return d;
}
HWND hwndOf(QWindow *w) { return w ? reinterpret_cast<HWND>(w->winId()) : nullptr; }
}

namespace Win32 {

QList<Display> screens()
{
    QList<Display> out;
    const auto list = QGuiApplication::screens();
    for (QScreen *s : list) out.append(fromScreen(s));
    return out;
}

Display screenAt(const QPoint &cursor)
{
    QScreen *s = QGuiApplication::screenAt(cursor);
    if (s) return fromScreen(s);
    return primaryScreen();
}

Display screenByName(const QString &deviceName)
{
    const auto list = QGuiApplication::screens();
    for (QScreen *s : list)
        if (s->name().compare(deviceName, Qt::CaseInsensitive) == 0)
            return fromScreen(s);
    return primaryScreen();
}

Display primaryScreen()
{
    return fromScreen(QGuiApplication::primaryScreen());
}

QPoint cursorPos()
{
    // 返回 Qt 逻辑坐标：高分屏下与窗口几何、QScreen 保持一致
    return QCursor::pos();
}

bool asyncKeyDown(int key)
{
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

bool sendWheel(const QPoint &globalLogical, int delta, bool horizontal,
               bool shiftFallback)
{
    Q_UNUSED(globalLogical)

    INPUT inputs[3]{};
    UINT count = 0;
    if (horizontal && shiftFallback) {
        inputs[count].type = INPUT_KEYBOARD;
        inputs[count].ki.wVk = VK_SHIFT;
        ++count;
    }

    INPUT &mouse = inputs[count++];
    mouse.type = INPUT_MOUSE;
    if (horizontal && !shiftFallback) {
        mouse.mi.dwFlags = MOUSEEVENTF_HWHEEL;
        mouse.mi.mouseData = static_cast<DWORD>(delta);
    } else {
        mouse.mi.dwFlags = MOUSEEVENTF_WHEEL;
        // 横向滚轮不可用时，用 Shift + 纵向滚轮作为回退。
        mouse.mi.mouseData = static_cast<DWORD>(
            horizontal ? -delta : delta);
    }

    if (horizontal && shiftFallback) {
        inputs[count].type = INPUT_KEYBOARD;
        inputs[count].ki.wVk = VK_SHIFT;
        inputs[count].ki.dwFlags = KEYEVENTF_KEYUP;
        ++count;
    }
    return SendInput(count, inputs, sizeof(INPUT)) == count;
}

namespace {

constexpr int kMouseWheelMessage = 0x020A;   // WM_MOUSEWHEEL
constexpr int kMouseHWheelMessage = 0x020E;  // WM_MOUSEHWHEEL
constexpr int kWheelDetent = 120;
constexpr int kMaxQueuedWheels = 6;

struct Win32WheelStep {
    int direction = 0;
    int method = 0;
    POINT point{};
};

struct MonitorEntry {
    QString device;
    QRect rect;
};

BOOL CALLBACK collectMonitorProc(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    auto *list = reinterpret_cast<QVector<MonitorEntry> *>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, reinterpret_cast<MONITORINFO *>(&info))) return TRUE;
    list->append({ QString::fromWCharArray(info.szDevice),
                   QRect(info.rcMonitor.left, info.rcMonitor.top,
                         info.rcMonitor.right - info.rcMonitor.left,
                         info.rcMonitor.bottom - info.rcMonitor.top) });
    return TRUE;
}

QVector<MonitorEntry> enumerateMonitors()
{
    QVector<MonitorEntry> list;
    EnumDisplayMonitors(nullptr, nullptr, collectMonitorProc,
                        reinterpret_cast<LPARAM>(&list));
    return list;
}

} // namespace

QRect monitorPhysicalRect(QScreen *screen)
{
    if (!screen) return QRect();
    const QRect geometry = screen->geometry();
    const qreal ratio = qMax<qreal>(1.0, screen->devicePixelRatio());
    const QVector<MonitorEntry> monitors = enumerateMonitors();

    // 1) 设备名精确匹配
    for (const MonitorEntry &entry : monitors) {
        if (entry.device.compare(screen->name(), Qt::CaseInsensitive) == 0)
            return entry.rect;
    }
    // 2) 部分屏幕的 QScreen::name() 返回的是显示器友好名称（如 "RTK QHD HDR"），
    //    此时用 Qt 逻辑几何的左上角与显示器物理原点匹配（Qt 6 Windows 下两者一致）。
    for (const MonitorEntry &entry : monitors) {
        if (entry.rect.left() == geometry.left() && entry.rect.top() == geometry.top())
            return entry.rect;
    }
    // 3) 尺寸 + 原点最接近的显示器（兼容原点按缩放比换算的坐标约定）
    const MonitorEntry *best = nullptr;
    qreal bestScore = 1e30;
    for (const MonitorEntry &entry : monitors) {
        const qreal sizeDiff = qAbs(entry.rect.width() / ratio - geometry.width())
            + qAbs(entry.rect.height() / ratio - geometry.height());
        const qreal origin1 = qAbs(entry.rect.left() - geometry.left())
            + qAbs(entry.rect.top() - geometry.top());
        const qreal origin2 = qAbs(entry.rect.left() - qRound(geometry.left() * ratio))
            + qAbs(entry.rect.top() - qRound(geometry.top() * ratio));
        const qreal score = sizeDiff + qMin(origin1, origin2) * 0.01;
        if (score < bestScore) { bestScore = score; best = &entry; }
    }
    if (best) return best->rect;

    // 最终回退：Qt 逻辑原点即物理原点，尺寸按缩放比放大
    return QRect(geometry.left(), geometry.top(),
                 qRound(geometry.width() * ratio),
                 qRound(geometry.height() * ratio));
}

namespace {

QRect logicalRectToPhysical(QScreen *screen, const QRect &logical)
{
    if (!screen || logical.isEmpty()) return QRect();
    const QRect geometry = screen->geometry();
    const QRect monitor = monitorPhysicalRect(screen);
    if (geometry.width() <= 0 || geometry.height() <= 0
        || monitor.width() <= 0 || monitor.height() <= 0) {
        return QRect();
    }
    const qreal ratioX = qreal(monitor.width()) / geometry.width();
    const qreal ratioY = qreal(monitor.height()) / geometry.height();
    const qreal left = (logical.left() - geometry.left()) * ratioX;
    const qreal right = (logical.left() + logical.width() - geometry.left()) * ratioX;
    const qreal top = (logical.top() - geometry.top()) * ratioY;
    const qreal bottom = (logical.top() + logical.height() - geometry.top()) * ratioY;
    return QRect(monitor.left() + qRound(left),
                 monitor.top() + qRound(top),
                 qMax(1, qRound(right) - qRound(left)),
                 qMax(1, qRound(bottom) - qRound(top)));
}

POINT logicalPointToPhysical(const QPoint &logical)
{
    QScreen *screen = QGuiApplication::screenAt(logical);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return POINT{ logical.x(), logical.y() };
    const QRect geometry = screen->geometry();
    const QRect monitor = monitorPhysicalRect(screen);
    if (geometry.width() <= 0 || geometry.height() <= 0
        || monitor.width() <= 0 || monitor.height() <= 0) {
        return POINT{ logical.x(), logical.y() };
    }
    const qreal ratioX = qreal(monitor.width()) / geometry.width();
    const qreal ratioY = qreal(monitor.height()) / geometry.height();
    return POINT{
        monitor.left() + qRound((logical.x() - geometry.left()) * ratioX),
        monitor.top() + qRound((logical.y() - geometry.top()) * ratioY)
    };
}

bool automationScroll(const QVector<POINT> &points, int direction, DWORD targetPid)
{
    if (points.isEmpty() || direction < WheelBridge::Down
        || direction > WheelBridge::Left) {
        return false;
    }
    ComPtr<IUIAutomation> automation;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr,
                                CLSCTX_INPROC_SERVER, IID_IUIAutomation,
                                reinterpret_cast<void **>(&automation)))) {
        return false;
    }
    ComPtr<IUIAutomationTreeWalker> walker;
    if (FAILED(automation->get_ControlViewWalker(&walker)) || !walker)
        return false;

    const bool horizontal =
        direction == WheelBridge::Right || direction == WheelBridge::Left;
    const ScrollAmount amount = horizontal
        ? (direction == WheelBridge::Right
               ? ScrollAmount_SmallIncrement : ScrollAmount_SmallDecrement)
        : (direction == WheelBridge::Down
               ? ScrollAmount_SmallIncrement : ScrollAmount_SmallDecrement);

    for (const POINT &point : points) {
        ComPtr<IUIAutomationElement> element;
        if (FAILED(automation->ElementFromPoint(point, &element)) || !element)
            continue;
        for (int depth = 0; depth < 10 && element; ++depth) {
            int pid = 0;
            if (FAILED(element->get_CurrentProcessId(&pid))
                || (targetPid != 0 && DWORD(pid) != targetPid)) {
                break;
            }
            ComPtr<IUIAutomationScrollPattern> pattern;
            if (SUCCEEDED(element->GetCurrentPatternAs(
                    UIA_ScrollPatternId, IID_IUIAutomationScrollPattern,
                    reinterpret_cast<void **>(&pattern)))
                && pattern) {
                WINBOOL scrollable = FALSE;
                const HRESULT state = horizontal
                    ? pattern->get_CurrentHorizontallyScrollable(&scrollable)
                    : pattern->get_CurrentVerticallyScrollable(&scrollable);
                if (SUCCEEDED(state) && scrollable) {
                    const HRESULT scrolled = horizontal
                        ? pattern->Scroll(amount, ScrollAmount_NoAmount)
                        : pattern->Scroll(ScrollAmount_NoAmount, amount);
                    if (SUCCEEDED(scrolled)) return true;
                }
            }
            ComPtr<IUIAutomationElement> parent;
            if (FAILED(walker->GetParentElement(element, &parent)) || !parent)
                break;
            element = std::move(parent);
        }
    }
    return false;
}

// WH_MOUSE_LL 在安装钩子的线程中回调，各桥之间不能共享目标指针。
thread_local Win32::WheelBridgeImpl *currentWheelBridge = nullptr;

} // namespace

struct WheelBridgeImpl {
    QVector<QRect> physicalAreas;
    QVector<POINT> candidatePoints;
    std::vector<HWND> ignoredRoots;
    HWND root = nullptr;
    DWORD targetPid = 0;
    DWORD targetThread = 0;

    std::atomic<int> axis{ static_cast<int>(WheelBridge::Axis::Vertical) };
    std::atomic<int> horizontalMethod{ -1 };
    std::atomic<bool> manualIntercept{ true };
    std::atomic<bool> active{ false };
    std::atomic<bool> stopping{ false };
    std::atomic<bool> replayDenied{ false };
    std::atomic<quint64> physicalWheelSerial{ 0 };

    std::thread worker;
    std::mutex readyMutex;
    std::condition_variable readyCv;
    bool hookReady = false;
    bool hookInstalled = false;
    DWORD workerThread = 0;
    bool comInitialized = false;
    DWORD comThread = 0;

    std::mutex queueMutex;
    std::deque<Win32WheelStep> queue;
    struct Accumulator {
        int fraction = 0;
        int direction = -1;
        DWORD time = 0;
    } verticalInput, horizontalInput;
    Win32WheelStep manualStep{-1, 0, {}};

    void resetQueueLocked()
    {
        queue.clear();
        verticalInput = {};
        horizontalInput = {};
        manualStep.direction = -1;
    }

    bool ignored(HWND window) const
    {
        if (!window) return false;
        const HWND top = GetAncestor(window, GA_ROOT);
        return std::find(ignoredRoots.cbegin(), ignoredRoots.cend(), top)
            != ignoredRoots.cend();
    }

    bool sameTarget(HWND window) const
    {
        if (!root || !window) return false;
        const HWND top = GetAncestor(window, GA_ROOT);
        if (top != root || ignored(window)) return false;
        DWORD pid = 0;
        return GetWindowThreadProcessId(root, &pid) == targetThread
            && pid == targetPid
            && IsWindowVisible(root) && IsWindowEnabled(root)
            && !IsIconic(root);
    }

    bool pointInArea(const POINT &point) const
    {
        for (const QRect &area : physicalAreas) {
            if (area.contains(point.x, point.y)) return true;
        }
        return false;
    }

    bool handleWheel(WPARAM message, const MSLLHOOKSTRUCT *data)
    {
        if (!active.load(std::memory_order_acquire)
            || stopping.load(std::memory_order_acquire)
            || !data) {
            return false;
        }
        if ((data->flags & (LLMHF_INJECTED | LLMHF_LOWER_IL_INJECTED)) != 0)
            return false;
        if (!pointInArea(data->pt)) return false;
        if (!sameTarget(WindowFromPoint(data->pt))) return false;

        const auto down = [](int key) {
            return (GetAsyncKeyState(key) & 0x8000) != 0;
        };
        if (down(VK_CONTROL) || down(VK_MENU) || down(VK_LWIN) || down(VK_RWIN))
            return false;

        const int rawDelta = int(qint16(HIWORD(data->mouseData)));
        if (rawDelta == 0) return false;
        physicalWheelSerial.fetch_add(1, std::memory_order_relaxed);
        if (replayDenied.load(std::memory_order_acquire)
            || !manualIntercept.load(std::memory_order_acquire)) {
            return false;
        }
        const bool sideWheel = message == kMouseHWheelMessage;
        const bool shift = down(VK_SHIFT);
        const WheelBridge::Axis currentAxis =
            static_cast<WheelBridge::Axis>(axis.load(std::memory_order_relaxed));

        int direction = -1;
        int method = static_cast<int>(WheelBridge::HorizontalMethod::NativeWheel);
        if (currentAxis == WheelBridge::Axis::Vertical) {
            if (sideWheel || shift) return false;
            direction = rawDelta < 0 ? WheelBridge::Down : WheelBridge::Up;
        } else if (currentAxis == WheelBridge::Axis::Horizontal) {
            direction = (sideWheel ? rawDelta > 0 : rawDelta < 0)
                ? WheelBridge::Right : WheelBridge::Left;
            if (sideWheel) {
                method = static_cast<int>(WheelBridge::HorizontalMethod::NativeWheel);
            } else if (shift) {
                method = static_cast<int>(WheelBridge::HorizontalMethod::ShiftWheel);
            }
        } else {
            if (sideWheel) {
                direction = rawDelta > 0 ? WheelBridge::Right : WheelBridge::Left;
                method = static_cast<int>(WheelBridge::HorizontalMethod::NativeWheel);
            } else if (shift) {
                direction = rawDelta < 0 ? WheelBridge::Right : WheelBridge::Left;
                method = static_cast<int>(WheelBridge::HorizontalMethod::ShiftWheel);
            } else {
                direction = rawDelta < 0 ? WheelBridge::Down : WheelBridge::Up;
            }
        }
        if (direction < 0) return false;

        const DWORD time = data->time;
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            if (!manualIntercept.load() || replayDenied.load()
                || axis.load() != static_cast<int>(currentAxis)) return false;
            // 触控板斜向滚动交错上报两轴增量，不能互相清零。
            auto &input = direction == WheelBridge::Left || direction == WheelBridge::Right
                ? horizontalInput : verticalInput;
            if (input.direction != direction || DWORD(time - input.time) > 800)
                input.fraction = 0;
            input.direction = direction;
            input.time = time;
            input.fraction += qAbs(rawDelta);
            const int steps = input.fraction / kWheelDetent;
            input.fraction %= kWheelDetent;
            // 回滚时立即取消同轴积压的反向步进，保留触控板另一轴的输入。
            if (steps > 0) {
                queue.erase(std::remove_if(queue.begin(), queue.end(), [direction](const auto &step) {
                    return step.direction == (direction + 2) % 4;
                }), queue.end());
            }
            for (int i = 0; i < steps && queue.size() < kMaxQueuedWheels; ++i)
                queue.push_back({ direction, method, data->pt });
        }
        // 即使当前只累计了半个滚轮档位，也会拦下原始事件，避免页面先跳走。
        return true;
    }

    HWND scrollOwner(HWND hit, HWND *control) const
    {
        *control = nullptr;
        HWND candidate = hit;
        for (int depth = 0; depth < 32 && candidate; ++depth) {
            const LONG_PTR style = GetWindowLongPtrW(candidate, GWL_STYLE);
            if ((style & WS_HSCROLL) != 0) return candidate;
            if (candidate == root) break;
            wchar_t className[64]{};
            GetClassNameW(candidate, className, 64);
            if ((style & WS_CHILD) != 0 && !(style & (SBS_VERT | SBS_SIZEBOX | SBS_SIZEGRIP))
                && QString::fromWCharArray(className)
                       .compare(QStringLiteral("ScrollBar"), Qt::CaseInsensitive) == 0) {
                *control = candidate;
                return GetParent(candidate);
            }
            candidate = GetParent(candidate);
        }
        // 某些自绘控件实现 WM_HSCROLL 但未设置 WS_HSCROLL。
        return hit;
    }

    bool postStep(int direction, WheelBridge::HorizontalMethod method)
    {
        if (!root || !active.load(std::memory_order_acquire) || replayDenied.load()
            || direction < WheelBridge::Down || direction > WheelBridge::Left) return false;
        POINT point{};
        HWND hit = nullptr;
        // 手动重放及同一步的横向重试沿用原始命中点，避免滚动另一栏。
        bool manual = false;
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            manual = manualStep.direction == direction;
            if (manual) point = manualStep.point;
        }
        if (manual) {
            hit = WindowFromPoint(point);
            if (!sameTarget(hit) || !IsWindowEnabled(hit) || IsHungAppWindow(hit)) return false;
        }
        for (const POINT &candidate : candidatePoints) {
            if (hit) break;
            const HWND found = WindowFromPoint(candidate);
            if (sameTarget(found) && IsWindowEnabled(found)
                && !IsHungAppWindow(found)) {
                point = candidate;
                hit = found;
                break;
            }
        }
        if (!hit) return false;

        const bool horizontal =
            direction == WheelBridge::Right || direction == WheelBridge::Left;
        if (horizontal && method == WheelBridge::HorizontalMethod::Automation) {
            QVector<POINT> points;
            if (manual) points.append(point);
            for (const POINT &candidate : candidatePoints) {
                bool exists = false;
                for (const POINT &existing : points) {
                    if (existing.x == candidate.x && existing.y == candidate.y) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) points.append(candidate);
            }
            return automationScroll(points, direction, targetPid);
        }
        const int sign =
            (direction == WheelBridge::Down || direction == WheelBridge::Right)
            ? 1 : -1;
        UINT message = WM_MOUSEWHEEL;
        WPARAM wParam = 0;
        HWND destination = hit;
        LPARAM lParam = MAKELPARAM(static_cast<WORD>(point.x),
                                   static_cast<WORD>(point.y));

        const auto word = [](int value) {
            return static_cast<WORD>(static_cast<qint16>(value));
        };
        if (horizontal) {
            if (method == WheelBridge::HorizontalMethod::HorizontalScroll) {
                HWND control = nullptr;
                destination = scrollOwner(hit, &control);
                message = WM_HSCROLL;
                wParam = MAKEWPARAM(
                    sign > 0 ? SB_LINERIGHT : SB_LINELEFT, 0);
                lParam = reinterpret_cast<LPARAM>(control);
            } else if (method == WheelBridge::HorizontalMethod::ShiftWheel) {
                message = WM_MOUSEWHEEL;
                wParam = MAKEWPARAM(MK_SHIFT, word(-sign * kWheelDetent));
            } else {
                message = WM_MOUSEHWHEEL;
                wParam = MAKEWPARAM(0, word(sign * kWheelDetent));
            }
        } else {
            message = WM_MOUSEWHEEL;
            wParam = MAKEWPARAM(0, word(sign > 0
                ? -kWheelDetent : kWheelDetent));
        }

        if (!sameTarget(destination) || !IsWindowEnabled(destination)
            || IsHungAppWindow(destination)) {
            return false;
        }
        if (PostMessageW(destination, message, wParam, lParam)) return true;
        if (GetLastError() == ERROR_ACCESS_DENIED) {
            // 目标进程权限更高时不能再拦截原始滚轮，否则用户会完全滚不动。
            replayDenied.store(true, std::memory_order_release);
            std::lock_guard<std::mutex> lock(queueMutex);
            resetQueueLocked();
        }
        return false;
    }

    void workerMain()
    {
        MSG message{};
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
        {
            std::lock_guard<std::mutex> lock(readyMutex);
            workerThread = GetCurrentThreadId();
        }
        readyCv.notify_all();

        currentWheelBridge = this;
        HHOOK hook = SetWindowsHookExW(
            WH_MOUSE_LL,
            [](int code, WPARAM wParam, LPARAM lParam) -> LRESULT {
                if (code == HC_ACTION
                    && (wParam == kMouseWheelMessage
                        || wParam == kMouseHWheelMessage)) {
                    Win32::WheelBridgeImpl *impl = currentWheelBridge;
                    if (impl && impl->handleWheel(
                            wParam,
                            reinterpret_cast<const MSLLHOOKSTRUCT *>(lParam))) {
                        return 1;
                    }
                }
                return CallNextHookEx(nullptr, code, wParam, lParam);
            },
            GetModuleHandleW(nullptr), 0);

        {
            std::lock_guard<std::mutex> lock(readyMutex);
            hookInstalled = hook != nullptr;
            hookReady = true;
        }
        readyCv.notify_all();

        if (hook) {
            while (!stopping.load(std::memory_order_acquire)) {
                const BOOL result = GetMessageW(&message, nullptr, 0, 0);
                if (result <= 0) break;
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            UnhookWindowsHookEx(hook);
        }
        currentWheelBridge = nullptr;
    }
};

WheelBridge::WheelBridge()
    : impl_(std::make_unique<WheelBridgeImpl>())
{
}

WheelBridge::~WheelBridge()
{
    stop();
}

bool WheelBridge::start(const QRect &globalLogicalArea,
                        const QList<qintptr> &ignoredWindows, Axis axis)
{
    stop();
    impl_->physicalAreas.clear();
    impl_->candidatePoints.clear();
    impl_->ignoredRoots.clear();
    impl_->root = nullptr;
    impl_->targetPid = 0;
    impl_->targetThread = 0;
    impl_->axis.store(static_cast<int>(axis), std::memory_order_relaxed);
    impl_->horizontalMethod.store(-1, std::memory_order_relaxed);
    impl_->manualIntercept.store(true, std::memory_order_relaxed);
    impl_->replayDenied.store(false, std::memory_order_relaxed);
    impl_->physicalWheelSerial.store(0, std::memory_order_relaxed);
    impl_->comInitialized = false;
    impl_->comThread = 0;
    {
        const HRESULT result = CoInitializeEx(
            nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (SUCCEEDED(result)) {
            impl_->comInitialized = true;
            impl_->comThread = GetCurrentThreadId();
        }
    }
    {
        std::lock_guard<std::mutex> lock(impl_->queueMutex);
        impl_->resetQueueLocked();
    }
    {
        std::lock_guard<std::mutex> lock(impl_->readyMutex);
        impl_->hookReady = false;
        impl_->hookInstalled = false;
        impl_->workerThread = 0;
    }
    impl_->stopping.store(false, std::memory_order_release);

    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        if (!screen) continue;
        const QRect inter = screen->geometry().intersected(globalLogicalArea);
        const QRect physical = logicalRectToPhysical(screen, inter);
        if (!physical.isEmpty()) impl_->physicalAreas.append(physical);
    }
    if (impl_->physicalAreas.isEmpty()) {
        QScreen *screen = QGuiApplication::screenAt(globalLogicalArea.center());
        if (!screen) screen = QGuiApplication::primaryScreen();
        const QRect physical = logicalRectToPhysical(screen, globalLogicalArea);
        if (!physical.isEmpty()) impl_->physicalAreas.append(physical);
    }

    for (qintptr raw : ignoredWindows) {
        const HWND window = reinterpret_cast<HWND>(raw);
        const HWND top = window ? GetAncestor(window, GA_ROOT) : nullptr;
        if (top && std::find(impl_->ignoredRoots.cbegin(),
                             impl_->ignoredRoots.cend(), top)
                       == impl_->ignoredRoots.cend()) {
            impl_->ignoredRoots.push_back(top);
        }
    }

    static constexpr int kGridOrder[9] = { 4, 0, 1, 2, 3, 5, 6, 7, 8 };
    QVector<POINT> gridPoints;
    for (int index : kGridOrder) {
        const int col = index % 3;
        const int row = index / 3;
        const QPoint logical(
            globalLogicalArea.left()
                + globalLogicalArea.width() * (col + 1) / 4,
            globalLogicalArea.top()
                + globalLogicalArea.height() * (row + 1) / 4);
        gridPoints.append(logicalPointToPhysical(logical));
    }

    for (const POINT &point : gridPoints) {
        const HWND hit = WindowFromPoint(point);
        if (!hit || impl_->ignored(hit)) continue;
        const HWND top = GetAncestor(hit, GA_ROOT);
        if (!top || !IsWindowVisible(top) || !IsWindowEnabled(top)
            || IsIconic(top)) {
            continue;
        }
        DWORD pid = 0;
        const DWORD thread = GetWindowThreadProcessId(top, &pid);
        if (!thread || !pid) continue;
        impl_->root = top;
        impl_->targetPid = pid;
        impl_->targetThread = thread;
        impl_->candidatePoints = gridPoints;
        break;
    }
    if (!impl_->root) return false;

    // 去掉不属于目标窗口的候选点，后续重放只在同一顶层窗口内选点。
    QVector<POINT> validPoints;
    for (const POINT &point : gridPoints) {
        if (impl_->sameTarget(WindowFromPoint(point)))
            validPoints.append(point);
    }
    if (validPoints.isEmpty()) {
        impl_->root = nullptr;
        return false;
    }
    impl_->candidatePoints = validPoints;

    impl_->worker = std::thread([this] { impl_->workerMain(); });
    {
        std::unique_lock<std::mutex> lock(impl_->readyMutex);
        if (!impl_->readyCv.wait_for(lock, std::chrono::milliseconds(800),
                                     [this] { return impl_->hookReady; })
            || !impl_->hookInstalled) {
            lock.unlock();
            stop();
            return false;
        }
    }
    impl_->active.store(true, std::memory_order_release);
    return true;
}

void WheelBridge::stop()
{
    if (!impl_) return;
    impl_->active.store(false, std::memory_order_release);
    if (!impl_->worker.joinable()) return;
    impl_->stopping.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(impl_->readyMutex);
        if (impl_->workerThread != 0)
            PostThreadMessageW(impl_->workerThread, WM_QUIT, 0, 0);
    }
    impl_->worker.join();
    {
        std::lock_guard<std::mutex> lock(impl_->queueMutex);
        impl_->resetQueueLocked();
    }
    if (impl_->comInitialized && impl_->comThread == GetCurrentThreadId()) {
        CoUninitialize();
        impl_->comInitialized = false;
        impl_->comThread = 0;
    }
}

bool WheelBridge::isActive() const
{
    return impl_ && impl_->active.load(std::memory_order_acquire);
}

void WheelBridge::setAxis(Axis axis)
{
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->queueMutex);
    if (impl_->axis.exchange(static_cast<int>(axis)) != static_cast<int>(axis))
        impl_->resetQueueLocked();
}

void WheelBridge::setHorizontalMethod(HorizontalMethod method)
{
    if (impl_) {
        impl_->horizontalMethod.store(
            static_cast<int>(method), std::memory_order_relaxed);
    }
}

void WheelBridge::setManualIntercept(bool enabled)
{
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->queueMutex);
    impl_->manualIntercept.store(enabled);
    if (!enabled) impl_->resetQueueLocked();
}

quint64 WheelBridge::manualInputSerial() const
{
    return impl_ ? impl_->physicalWheelSerial.load(std::memory_order_relaxed) : 0;
}

int WheelBridge::pendingSteps() const
{
    if (!impl_) return 0;
    std::lock_guard<std::mutex> lock(impl_->queueMutex);
    return int(impl_->queue.size());
}

void WheelBridge::clearQueuedSteps()
{
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->queueMutex);
    impl_->resetQueueLocked();
}

bool WheelBridge::takeStep(int *direction, int *horizontalMethod)
{
    if (!impl_) return false;
    std::lock_guard<std::mutex> lock(impl_->queueMutex);
    if (impl_->queue.empty()) return false;
    const Win32WheelStep step = impl_->queue.front();
    impl_->queue.pop_front();
    impl_->manualStep = step;
    if (direction) *direction = step.direction;
    if (horizontalMethod) {
        const int preferred = impl_->horizontalMethod.load();
        const bool horizontal = step.direction == Left || step.direction == Right;
        *horizontalMethod = horizontal && preferred >= 0 ? preferred : step.method;
    }
    return true;
}

bool WheelBridge::sendStep(int direction, HorizontalMethod horizontalMethod)
{
    return impl_ && impl_->postStep(direction, horizontalMethod);
}

QString screenshotsFolder()
{
    PWSTR path = nullptr;
    const GUID id = { 0xb7bede81, 0xdf94, 0x4682, { 0xa7, 0xd8, 0x57, 0xa5, 0x26, 0x20, 0xb8, 0x6f } };
    if (SHGetKnownFolderPath(id, 0, nullptr, &path) == S_OK && path) {
        QString result = QString::fromWCharArray(path);
        CoTaskMemFree(path);
        return result;
    }
    if (path) CoTaskMemFree(path);
    return QDir::homePath() + "/Pictures/Screenshots";
}

void prepareOverlay(QWindow *w)
{
    HWND h = hwndOf(w);
    if (!h) return;
    SetPropW(h, L"NonRudeHWND", reinterpret_cast<HANDLE>(1));
    LONG_PTR style = GetWindowLongPtrW(h, GWL_EXSTYLE);
    SetWindowLongPtrW(h, GWL_EXSTYLE, style | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
}

void setMousePassthrough(QWindow *w, bool pass)
{
    HWND h = hwndOf(w);
    if (!h) return;
    LONG_PTR style = GetWindowLongPtrW(h, GWL_EXSTYLE);
    LONG_PTR next = pass ? (style | WS_EX_TRANSPARENT) : (style & ~WS_EX_TRANSPARENT);
    if (next != style) SetWindowLongPtrW(h, GWL_EXSTYLE, next);
}

// ---- 检测前台窗口是否铺满某块屏幕 ----
bool foregroundFullscreen(QWindow *overlay)
{
    HWND overlayHwnd = hwndOf(overlay);
    HWND fg = GetForegroundWindow();
    if (!fg || fg == overlayHwnd || fg == GetShellWindow()) return false;

    WCHAR cls[128];
    GetClassNameW(fg, cls, 127);
    QString type = QString::fromWCharArray(cls);
    if (type == "WorkerW" || type == "Progman" || type.startsWith("Shell_")) return false;

    RECT r;
    if (!GetWindowRect(fg, &r)) return false;

    // 用窗口所在显示器的物理矩形比较，避免高分屏下逻辑/物理坐标混用
    HMONITOR monitor = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(monitor, &mi)) return false;
    const RECT &mb = mi.rcMonitor;
    return r.left <= mb.left && r.top <= mb.top && r.right >= mb.right && r.bottom >= mb.bottom;
}

// ---- 光标是否悬停在最大化窗口右上角（系统标题按钮区），避免绳子遮挡 ----
bool overCaptionButtons(QWindow *overlay)
{
    POINT pt;
    if (!GetCursorPos(&pt)) return false;

    HMONITOR monitor = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(monitor, &mi)) return false;
    const RECT mb = mi.rcMonitor;

    double scale = 1.0;
    UINT dpiX = 96, dpiY = 96;
    if (SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)) && dpiX > 0)
        scale = dpiX / 96.0;
    const int bandW = qRound(150 * scale);
    const int bandH = qRound(40 * scale);

    if (pt.x < mb.right - bandW || pt.y < mb.top || pt.y >= mb.top + bandH) return false;

    const HWND overlayHwnd = hwndOf(overlay);
    struct Ctx { HWND overlay; POINT cursor; HWND hit; };
    Ctx ctx{ overlayHwnd, pt, nullptr };
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto *ctx = reinterpret_cast<Ctx *>(lp);
        if (h == ctx->overlay || h == GetShellWindow() || !IsWindowVisible(h) || IsIconic(h)) return TRUE;
        LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if ((ex & WS_EX_TRANSPARENT) != 0) return TRUE;
        int cloaked = 0;
        if (DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)) == S_OK && cloaked != 0) return TRUE;
        RECT r;
        if (!GetWindowRect(h, &r)) return TRUE;
        WCHAR cls[128];
        GetClassNameW(h, cls, 127);
        QString type = QString::fromWCharArray(cls);
        if (type == "WorkerW" || type == "Progman" || type.startsWith("Shell_")) return TRUE;
        // 只看光标正下方的顶层窗口（EnumWindows 按 Z 序返回）
        if (ctx->cursor.x < r.left || ctx->cursor.x >= r.right
            || ctx->cursor.y < r.top || ctx->cursor.y >= r.bottom) return TRUE;
        ctx->hit = h;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.hit) return false;

    RECT r;
    if (!GetWindowRect(ctx.hit, &r)) return false;
    // 只有最大化（覆盖整块屏幕）的窗口，右上角才是系统标题按钮
    if (r.left > mb.left || r.top > mb.top || r.right < mb.right || r.bottom < mb.bottom) return false;
    if (r.right - r.left < 280 || r.bottom - r.top < 80) return false;

    const int right = qMin<LONG>(r.right, mb.right);
    const int top = qMax<LONG>(r.top, mb.top);
    return pt.x >= right - bandW && pt.x < right
        && pt.y >= top && pt.y < top + bandH;
}

// ---- 原生窗口拖动（物理像素坐标，避免 Qt 逻辑坐标跨屏空隙） ----
QPoint nativeWindowDragOffset(QWidget *window)
{
    if (!window) return QPoint();
    POINT cursor{};
    if (!GetCursorPos(&cursor)) return QPoint();
    RECT r{};
    if (!GetWindowRect(reinterpret_cast<HWND>(window->winId()), &r)) return QPoint();
    return QPoint(cursor.x - r.left, cursor.y - r.top);
}

void moveWindowToCursor(QWidget *window, const QPoint &offset)
{
    if (!window) return;
    POINT cursor{};
    if (!GetCursorPos(&cursor)) return;
    SetWindowPos(reinterpret_cast<HWND>(window->winId()), nullptr,
                 cursor.x - offset.x(), cursor.y - offset.y(),
                 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// ---- 光标所在顶层窗口的全局逻辑矩形（供截图自动识别窗口） ----
QRect topLevelWindowAt(QWindow *overlay)
{
    const HWND overlayHwnd = hwndOf(overlay);

    POINT cursor{};
    if (!GetCursorPos(&cursor)) return QRect();

    struct Ctx { HWND overlay; POINT cursor; HWND hit; } ctx{ overlayHwnd, cursor, nullptr };
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto *ctx = reinterpret_cast<Ctx *>(lp);
        if (h == ctx->overlay || h == GetShellWindow() || !IsWindowVisible(h) || IsIconic(h)) return TRUE;
        LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if ((ex & WS_EX_TRANSPARENT) != 0) return TRUE;
        int cloaked = 0;
        if (DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)) == S_OK && cloaked != 0) return TRUE;
        RECT r;
        if (!GetWindowRect(h, &r)) return TRUE;
        // 过滤桌面与壳窗口
        WCHAR cls[128];
        GetClassNameW(h, cls, 127);
        QString type = QString::fromWCharArray(cls);
        if (type == "WorkerW" || type == "Progman" || type.startsWith("Shell_")) return TRUE;
        // 过滤太小的窗口（工具提示、浮层等）
        if (r.right - r.left < 20 || r.bottom - r.top < 20) return TRUE;
        if (ctx->cursor.x < r.left || ctx->cursor.x >= r.right
            || ctx->cursor.y < r.top || ctx->cursor.y >= r.bottom) return TRUE;
        ctx->hit = h;
        return FALSE;   // EnumWindows 按 Z 序返回，命中最上层即停
    }, reinterpret_cast<LPARAM>(&ctx));

    if (!ctx.hit) return QRect();

    RECT r;
    if (!GetWindowRect(ctx.hit, &r)) return QRect();

    // GetWindowRect 返回物理像素；截图蒙层的选区用全局逻辑坐标（与 QScreen 几何一致），需换算。
    // 注意：PhysicalToLogicalPointForPerMonitorDPI 在 PER_MONITOR_V1 下是空操作（返回物理坐标不变
    // 且“成功”），会让换算失效，故不能依赖。改用光标所在显示器的物理 rcMonitor 原点对齐到 Qt
    // 逻辑几何原点，再按该屏 dpr 缩放 —— 这与 QScreen::geometry() 完全吻合。
    const Display d = screenAt(cursorPos());
    const double scale = d.scale > 0 ? d.scale : 1.0;
    HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(mon, &mi)) {
        const QPointF physOrigin(mi.rcMonitor.left, mi.rcMonitor.top);
        const QPointF logOrigin(d.bounds.left(), d.bounds.top());
        const QPointF tl = logOrigin + (QPointF(r.left, r.top) - physOrigin) / scale;
        // GetWindowRect 的 right / bottom 是开区间；若直接当成 QRect 的第二个角点，
        // QRect 会把终点也计入宽高，导致全屏窗口变成 2561×1601。这里改为传宽高。
        const QSize logicalSize(
            qMax(0, qRound((r.right - r.left) / scale)),
            qMax(0, qRound((r.bottom - r.top) / scale)));
        return QRect(tl.toPoint(), logicalSize);
    }
    // 最终回退：仅按缩放比折算（主屏原点为 0,0 时正确）
    return QRect(qRound(r.left / scale), qRound(r.top / scale),
                 qRound((r.right - r.left) / scale),
                 qRound((r.bottom - r.top) / scale));
}

// ---- 全局逻辑矩形 → 该屏的物理像素矩形（录屏采集） ----
QRect toPhysical(const QRect &globalLogical, const QString &screenName)
{
    QScreen *target = nullptr;
    const auto list = QGuiApplication::screens();
    for (QScreen *s : list) {
        if (s->name().compare(screenName, Qt::CaseInsensitive) == 0) { target = s; break; }
    }
    if (!target) target = QGuiApplication::screenAt(globalLogical.center());
    if (!target) target = QGuiApplication::primaryScreen();
    if (!target) return globalLogical;

    const QRect monitor = monitorPhysicalRect(target);
    const QRect logical = target->geometry();
    if (monitor.isEmpty() || logical.width() <= 0 || logical.height() <= 0) {
        const double scale = target->devicePixelRatio();
        return QRect(qRound(globalLogical.x() * scale), qRound(globalLogical.y() * scale),
                     qRound(globalLogical.width() * scale),
                     qRound(globalLogical.height() * scale));
    }

    const int physicalWidth = monitor.width();
    const int physicalHeight = monitor.height();
    const double sx = double(physicalWidth) / logical.width();
    const double sy = double(physicalHeight) / logical.height();
    const QRect physical(
        QPoint(monitor.left() + qRound((globalLogical.left() - logical.left()) * sx),
               monitor.top() + qRound((globalLogical.top() - logical.top()) * sy)),
        QSize(qRound(globalLogical.width() * sx), qRound(globalLogical.height() * sy)));
    return physical.intersected(monitor);
}

} // namespace Win32

// =====================================================================
//  SystemEvents — 全局热键
// =====================================================================
SystemEvents::SystemEvents(QObject *parent) : QObject(parent)
{
    qApp->installNativeEventFilter(this);
}

SystemEvents::~SystemEvents()
{
    unregisterToggleHotkey();
    unregisterCaptureHotkey();
    unregisterRecordHotkey();
    unregisterPickerHotkey();
    qApp->removeNativeEventFilter(this);
}

bool SystemEvents::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
    Q_UNUSED(result)
    if (eventType != "windows_generic_MSG" && eventType != "windows_dispatcher_MSG") return false;
    MSG *msg = static_cast<MSG *>(message);
    if (msg->message == WM_HOTKEY) {
        const int id = static_cast<int>(msg->wParam);
        if (id == toggleId_) { emit toggleRequested(); return true; }
        if (id == captureId_) { emit captureRequested(); return true; }
        if (id == recordId_) { emit recordRequested(); return true; }
        if (id == pickerId_) { emit pickerRequested(); return true; }
    }
    return false;
}

bool SystemEvents::registerToggleHotkey(const QString &sequence)
{
    unregisterToggleHotkey();
    return registerHotkey(toggleId_, sequence, toggleOk_);
}

void SystemEvents::unregisterToggleHotkey()
{
    if (toggleOk_) { UnregisterHotKey(nullptr, toggleId_); toggleOk_ = false; }
}

bool SystemEvents::registerCaptureHotkey(const QString &sequence)
{
    unregisterCaptureHotkey();
    return registerHotkey(captureId_, sequence, captureOk_);
}

void SystemEvents::unregisterCaptureHotkey()
{
    if (captureOk_) { UnregisterHotKey(nullptr, captureId_); captureOk_ = false; }
}

bool SystemEvents::registerRecordHotkey(const QString &sequence)
{
    unregisterRecordHotkey();
    return registerHotkey(recordId_, sequence, recordOk_);
}

void SystemEvents::unregisterRecordHotkey()
{
    if (recordOk_) { UnregisterHotKey(nullptr, recordId_); recordOk_ = false; }
}

bool SystemEvents::registerPickerHotkey(const QString &sequence)
{
    unregisterPickerHotkey();
    return registerHotkey(pickerId_, sequence, pickerOk_);
}

void SystemEvents::unregisterPickerHotkey()
{
    if (pickerOk_) { UnregisterHotKey(nullptr, pickerId_); pickerOk_ = false; }
}

bool SystemEvents::registerHotkey(int id, const QString &sequence, bool &ok)
{
    // 支持「修饰键 + 字母/数字/功能键/方向键/空格」形式的全局热键
    const QKeySequence ks(sequence);
    if (ks.isEmpty()) return false;

    const QKeyCombination kc = ks[0];
    const Qt::KeyboardModifiers qm = kc.keyboardModifiers();
    unsigned mods = 0;
    if (qm & Qt::ControlModifier) mods |= MOD_CONTROL;
    if (qm & Qt::AltModifier)     mods |= MOD_ALT;
    if (qm & Qt::ShiftModifier)   mods |= MOD_SHIFT;
    if (qm & Qt::MetaModifier)    mods |= MOD_WIN;
    if (mods == 0) return false;     // 不允许无修饰键的裸键做全局热键

    const Qt::Key key = kc.key();
    UINT vk = 0;
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        vk = UINT('A' + (key - Qt::Key_A));
    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
        vk = UINT('0' + (key - Qt::Key_0));
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        vk = VK_F1 + UINT(key - Qt::Key_F1);
    else if (key >= Qt::Key_Left && key <= Qt::Key_Down)
        vk = VK_LEFT + UINT(key - Qt::Key_Left);
    else if (key == Qt::Key_Space)
        vk = VK_SPACE;
    if (vk == 0) return false;

    ok = RegisterHotKey(nullptr, id, mods | 0x4000, vk) != FALSE;
    lastErr_ = ok ? 0 : GetLastError();
    return ok;
}
