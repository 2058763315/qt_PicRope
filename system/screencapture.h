#pragma once
// =====================================================================
//  system/screencapture.h — DXGI Desktop Duplication 采集
//  只负责把指定屏幕的指定区域抓成 BGRA（GPU 复制 → 暂存纹理 → CPU 内存），
//  编码交给 core/recorder。相比 GDI BitBlt，采集开销几乎为零且不触发变卡。
// =====================================================================

#include <QString>
#include <QRect>
#include <QSize>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct IDXGIOutput1;
struct IDXGIOutputDuplication;

class DesktopDuplicator
{
public:
    DesktopDuplicator();
    ~DesktopDuplicator();

    // screenName：QScreen::name()（形如 \\.\DISPLAY1）
    // physicalRect：虚拟桌面物理像素坐标（与 GetCursorPos 同一坐标系）
    bool open(const QString &screenName, const QRect &physicalRect, QString *error);
    void close();

    int width() const { return width_; }
    int height() const { return height_; }
    // 实际采集区域（虚拟桌面物理像素），用于把光标位置换算到画面内
    QRect captureRect() const { return physicalCrop_; }

    enum Result { Frame, Timeout, AccessLost, Error };

    // 抓取一帧并复制到 dest（BGRA，stride = width()*4）；dest 为空时只取帧不复制。
    // desktopChanged：桌面内容是否真的变了（仅鼠标移动时返回 false）
    Result grab(int timeoutMs, uchar *dest, bool *desktopChanged, QString *error);

private:
    bool createDevice(QString *error);
    bool createDuplication(QString *error);
    bool createStaging(QString *error);

    QString screenName_;
    QRect   physicalRect_;
    QRect   crop_;          // 相对输出原点的物理像素区域
    QRect   physicalCrop_;  // 虚拟桌面物理像素坐标下的采集区域
    QSize   outputSize_;    // 输出整屏物理尺寸
    int     width_ = 0;
    int     height_ = 0;

    ID3D11Device            *device_ = nullptr;
    ID3D11DeviceContext     *context_ = nullptr;
    ID3D11Texture2D         *staging_ = nullptr;
    IDXGIOutput1            *output1_ = nullptr;
    IDXGIOutputDuplication  *duplication_ = nullptr;
};
