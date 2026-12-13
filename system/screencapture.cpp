#include "screencapture.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>

#include <QStringList>
#include <cstring>

namespace {

QString hrText(HRESULT hr)
{
    return QStringLiteral("0x%1").arg(quint32(hr), 8, 16, QLatin1Char('0'));
}

// 选出与目标屏幕（优先按设备名）匹配、且与采集区域相交的 DXGI 输出
struct OutputPick {
    IDXGIAdapter1 *adapter = nullptr;
    IDXGIOutput   *output = nullptr;
    RECT           desktop = {};
};

bool intersects(const RECT &r, const QRect &q)
{
    return r.left < q.right() && r.right > q.left()
        && r.top < q.bottom() && r.bottom > q.top();
}

OutputPick pickOutput(IDXGIFactory1 *factory, const QString &screenName,
                      const QRect &physicalRect)
{
    OutputPick pick;
    auto find = [&](int mode) -> bool {   // 0 名称+区域 / 1 名称 / 2 区域 / 3 任意
        for (UINT ai = 0;; ++ai) {
            IDXGIAdapter1 *adapter = nullptr;
            if (factory->EnumAdapters1(ai, &adapter) == DXGI_ERROR_NOT_FOUND) break;
            bool matched = false;
            for (UINT oi = 0;; ++oi) {
                IDXGIOutput *output = nullptr;
                if (adapter->EnumOutputs(oi, &output) == DXGI_ERROR_NOT_FOUND) break;

                DXGI_OUTPUT_DESC desc{};
                if (FAILED(output->GetDesc(&desc))) {
                    output->Release();
                    continue;
                }
                const bool nameOk = QString::fromWCharArray(desc.DeviceName)
                    .compare(screenName, Qt::CaseInsensitive) == 0;
                const bool rectOk = intersects(desc.DesktopCoordinates, physicalRect);
                const bool accept = mode == 0 ? (nameOk && rectOk)
                                  : mode == 1 ? nameOk
                                  : mode == 2 ? rectOk : true;
                if (accept) {
                    pick.adapter = adapter;
                    pick.output = output;
                    pick.desktop = desc.DesktopCoordinates;
                    matched = true;
                    break;
                }
                output->Release();
            }
            if (matched) return true;
            adapter->Release();
        }
        return false;
    };

    for (int mode = 0; mode <= 3; ++mode)
        if (find(mode)) break;
    return pick;
}

} // namespace

DesktopDuplicator::DesktopDuplicator() = default;

DesktopDuplicator::~DesktopDuplicator()
{
    close();
}

bool DesktopDuplicator::open(const QString &screenName, const QRect &physicalRect,
                             QString *error)
{
    close();
    screenName_ = screenName;
    physicalRect_ = physicalRect;

    if (!createDevice(error)) { close(); return false; }
    if (!createDuplication(error)) { close(); return false; }
    if (!createStaging(error)) { close(); return false; }
    return true;
}

void DesktopDuplicator::close()
{
    if (duplication_) { duplication_->Release(); duplication_ = nullptr; }
    if (staging_) { staging_->Release(); staging_ = nullptr; }
    if (output1_) { output1_->Release(); output1_ = nullptr; }
    if (context_) { context_->Release(); context_ = nullptr; }
    if (device_) { device_->Release(); device_ = nullptr; }
    width_ = height_ = 0;
}

bool DesktopDuplicator::createDevice(QString *error)
{
    IDXGIFactory1 *factory = nullptr;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1),
                                    reinterpret_cast<void **>(&factory));
    if (FAILED(hr) || !factory) {
        if (error) *error = QStringLiteral("无法创建 DXGI 工厂（%1）").arg(hrText(hr));
        return false;
    }

    const OutputPick pick = pickOutput(factory, screenName_, physicalRect_);
    factory->Release();
    if (!pick.output) {
        if (error) *error = QStringLiteral("没有找到可采集的显示器");
        return false;
    }

    // 目标区域的物理矩形换算到输出内的坐标，并保证宽高为偶数（H.264 4:2:0 要求）
    crop_ = QRect(QPoint(physicalRect_.left() - pick.desktop.left,
                         physicalRect_.top() - pick.desktop.top),
                  physicalRect_.size());
    const QRect bounds(0, 0, pick.desktop.right - pick.desktop.left,
                       pick.desktop.bottom - pick.desktop.top);
    crop_ = crop_.intersected(bounds);
    if (crop_.width() < 2 || crop_.height() < 2) crop_ = bounds;
    width_ = crop_.width() & ~1;
    height_ = crop_.height() & ~1;
    if (width_ < 2 || height_ < 2) {
        pick.output->Release();
        pick.adapter->Release();
        if (error) *error = QStringLiteral("采集区域太小");
        return false;
    }
    outputSize_ = bounds.size();
    physicalCrop_ = QRect(pick.desktop.left + crop_.left(),
                          pick.desktop.top + crop_.top(), width_, height_);

    static const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    hr = D3D11CreateDevice(pick.adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                           D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                           UINT(sizeof(levels) / sizeof(levels[0])),
                           D3D11_SDK_VERSION, &device_, nullptr, &context_);
    if (FAILED(hr) || !device_) {
        pick.output->Release();
        pick.adapter->Release();
        if (error) *error = QStringLiteral("无法创建采集设备（%1）").arg(hrText(hr));
        return false;
    }

    // 保留 IDXGIOutput1 用于桌面复制；输出对象本身交给 duplication 使用后即可释放
    const bool ok = SUCCEEDED(pick.output->QueryInterface(
        __uuidof(IDXGIOutput1), reinterpret_cast<void **>(&output1_)));
    pick.output->Release();
    pick.adapter->Release();
    if (!ok || !output1_) {
        if (error) *error = QStringLiteral("当前系统不支持桌面复制采集");
        return false;
    }
    return true;
}

bool DesktopDuplicator::createDuplication(QString *error)
{
    if (!output1_ || !device_) return false;
    const HRESULT hr = output1_->DuplicateOutput(device_, &duplication_);
    if (FAILED(hr) || !duplication_) {
        if (error) {
            *error = hr == E_ACCESSDENIED
                ? QStringLiteral("采集被系统拒绝（可能有其它程序正在录屏）")
                : QStringLiteral("无法启动桌面复制（%1）").arg(hrText(hr));
        }
        return false;
    }
    return true;
}

bool DesktopDuplicator::createStaging(QString *error)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = UINT(width_);
    desc.Height = UINT(height_);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    const HRESULT hr = device_->CreateTexture2D(&desc, nullptr, &staging_);
    if (FAILED(hr) || !staging_) {
        if (error) *error = QStringLiteral("无法创建采集缓冲（%1）").arg(hrText(hr));
        return false;
    }
    return true;
}

DesktopDuplicator::Result DesktopDuplicator::grab(int timeoutMs, uchar *dest,
                                                  bool *desktopChanged,
                                                  QString *error)
{
    if (!duplication_ || !staging_ || !context_) return Error;

    DXGI_OUTDUPL_FRAME_INFO info{};
    IDXGIResource *resource = nullptr;
    const HRESULT hr = duplication_->AcquireNextFrame(UINT(qMax(0, timeoutMs)),
                                                      &info, &resource);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) return Timeout;
    if (hr == DXGI_ERROR_ACCESS_LOST) return AccessLost;
    if (FAILED(hr) || !resource) {
        if (error) *error = QStringLiteral("抓取屏幕失败（%1）").arg(hrText(hr));
        return Error;
    }

    if (desktopChanged)
        *desktopChanged = info.LastPresentTime.QuadPart != 0
            || info.AccumulatedFrames > 0;

    ID3D11Texture2D *texture = nullptr;
    const HRESULT qhr = resource->QueryInterface(
        __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&texture));
    resource->Release();
    if (FAILED(qhr) || !texture) {
        duplication_->ReleaseFrame();
        if (error) *error = QStringLiteral("无法读取采集帧");
        return Error;
    }

    D3D11_TEXTURE2D_DESC td{};
    texture->GetDesc(&td);
    if (int(td.Width) != outputSize_.width() || int(td.Height) != outputSize_.height()) {
        // 分辨率 / 缩放变化：交给上层重新打开
        texture->Release();
        duplication_->ReleaseFrame();
        return AccessLost;
    }

    D3D11_BOX box{};
    box.left = UINT(crop_.left());
    box.top = UINT(crop_.top());
    box.front = 0;
    box.right = UINT(crop_.left() + width_);
    box.bottom = UINT(crop_.top() + height_);
    box.back = 1;
    context_->CopySubresourceRegion(staging_, 0, 0, 0, 0, texture, 0, &box);
    texture->Release();
    duplication_->ReleaseFrame();

    if (!dest) return Frame;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT mhr = context_->Map(staging_, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(mhr)) {
        if (error) *error = QStringLiteral("无法读取采集缓冲（%1）").arg(hrText(mhr));
        return Error;
    }
    const int bytes = width_ * 4;
    for (int y = 0; y < height_; ++y) {
        const uchar *src = static_cast<const uchar *>(mapped.pData)
            + size_t(y) * mapped.RowPitch;
        std::memcpy(dest + size_t(y) * bytes, src, size_t(bytes));
    }
    context_->Unmap(staging_, 0);
    return Frame;
}
