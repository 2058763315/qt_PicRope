#include "win32.h"

#include <QGuiApplication>
#include <QCursor>
#include <QKeySequence>
#include <QScreen>
#include <QWindow>
#include <QDir>

#include <windows.h>
#include <shellscalingapi.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <utility>
#include <algorithm>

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

    struct Ctx { QString name; RECT rect; bool found; } ctx{ target->name(), {}, false };
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM lp) -> BOOL {
        auto *ctx = reinterpret_cast<Ctx *>(lp);
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(monitor, reinterpret_cast<MONITORINFO *>(&info))) return TRUE;
        if (QString::fromWCharArray(info.szDevice).compare(ctx->name, Qt::CaseInsensitive) == 0) {
            ctx->rect = info.rcMonitor;
            ctx->found = true;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    const QRect logical = target->geometry();
    if (!ctx.found) {
        const double scale = target->devicePixelRatio();
        return QRect(qRound(globalLogical.x() * scale), qRound(globalLogical.y() * scale),
                     qRound(globalLogical.width() * scale),
                     qRound(globalLogical.height() * scale));
    }

    const int physicalWidth = int(ctx.rect.right - ctx.rect.left);
    const int physicalHeight = int(ctx.rect.bottom - ctx.rect.top);
    const double sx = logical.width() > 0
        ? double(physicalWidth) / logical.width() : target->devicePixelRatio();
    const double sy = logical.height() > 0
        ? double(physicalHeight) / logical.height() : target->devicePixelRatio();
    const QRect physical(
        QPoint(ctx.rect.left + qRound((globalLogical.left() - logical.left()) * sx),
               ctx.rect.top + qRound((globalLogical.top() - logical.top()) * sy)),
        QSize(qRound(globalLogical.width() * sx), qRound(globalLogical.height() * sy)));
    return physical.intersected(
        QRect(ctx.rect.left, ctx.rect.top, physicalWidth, physicalHeight));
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
