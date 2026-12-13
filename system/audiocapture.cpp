#include "audiocapture.h"

#include "comptr.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <propsys.h>
#include <propvarutil.h>

#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif

namespace {

// PKEY_Device_FriendlyName（避免依赖 functiondiscoverykeys 头文件）
const PROPERTYKEY kPkeyDeviceFriendlyName = {
    { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } },
    14
};

constexpr int kRate = 48000;
constexpr int kChannels = 2;
// 8 秒缓冲：编码线程偶尔被画面抓取拖慢时也不会丢音频
constexpr int kCapacitySamples = kRate * kChannels * 8;

QString hrText(HRESULT hr)
{
    return QStringLiteral("0x%1").arg(quint32(hr), 8, 16, QLatin1Char('0'));
}

} // namespace

AudioCapture::AudioCapture(bool loopback, const QString &deviceId, QObject *parent)
    : QThread(parent), loopback_(loopback), deviceId_(deviceId)
{
    ring_.assign(size_t(kCapacitySamples), 0.0f);
}

AudioCapture::~AudioCapture()
{
    requestStop();
    wait(3000);
}

void AudioCapture::requestStop()
{
    stop_.store(true);
}

QString AudioCapture::errorText() const
{
    QMutexLocker lock(&mutex_);
    return error_;
}

bool AudioCapture::waitReady(int timeoutMs)
{
    QMutexLocker lock(&mutex_);
    while (readyState_.load() == 0 && !stop_.load()) {
        if (!readyCondition_.wait(&mutex_, timeoutMs)) break;
    }
    return readyState_.load() == 1;
}

void AudioCapture::append(const float *samples, int count)
{
    if (count <= 0) return;
    QMutexLocker lock(&mutex_);
    const size_t capacity = ring_.size();
    for (int i = 0; i < count; ++i) {
        if (size_ == capacity) {          // 满：丢最旧的，保持时间线连续
            head_ = (head_ + 1) % capacity;
            --size_;
        }
        ring_[(head_ + size_) % capacity] = samples[i];
        ++size_;
    }
}

int AudioCapture::read(float *dest, int maxSamples)
{
    if (!dest || maxSamples <= 0) return 0;
    QMutexLocker lock(&mutex_);
    const int count = int(qMin<size_t>(size_t(maxSamples), size_));
    const size_t capacity = ring_.size();
    for (int i = 0; i < count; ++i)
        dest[i] = ring_[(head_ + size_t(i)) % capacity];
    head_ = (head_ + size_t(count)) % capacity;
    size_ -= size_t(count);
    return count;
}

void AudioCapture::run()
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    QString error;

    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioClient> client;
        ComPtr<IAudioCaptureClient> capture;

        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                      __uuidof(IMMDeviceEnumerator),
                                      reinterpret_cast<void **>(&enumerator));
        if (FAILED(hr)) {
            error = QStringLiteral("无法初始化音频系统（%1）").arg(hrText(hr));
        } else {
            if (!deviceId_.isEmpty())
                hr = enumerator->GetDevice(reinterpret_cast<LPCWSTR>(deviceId_.utf16()),
                                           &device);
            // 指定的设备已被拔掉 / 失效时退回系统默认设备
            if (FAILED(hr) || !device)
                hr = enumerator->GetDefaultAudioEndpoint(loopback_ ? eRender : eCapture,
                                                         eConsole, &device);
            if (FAILED(hr) || !device) {
                error = loopback_ ? QStringLiteral("没有可用的播放设备")
                                  : QStringLiteral("没有可用的麦克风");
            }
        }

        if (error.isEmpty()) {
            hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                  reinterpret_cast<void **>(&client));
            if (FAILED(hr)) error = QStringLiteral("无法打开音频设备（%1）").arg(hrText(hr));
        }

        if (error.isEmpty()) {
            // 统一请求 48 kHz 立体声 float；AUTOCONVERTPCM 让系统负责重采样与混音
            WAVEFORMATEX format{};
            format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
            format.nChannels = kChannels;
            format.nSamplesPerSec = kRate;
            format.wBitsPerSample = 32;
            format.nBlockAlign = WORD(kChannels * sizeof(float));
            format.nAvgBytesPerSec = kRate * format.nBlockAlign;
            format.cbSize = 0;

            DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
                        | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
            if (loopback_) flags |= AUDCLNT_STREAMFLAGS_LOOPBACK;

            hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr);
            if (FAILED(hr))
                error = QStringLiteral("音频设备不支持录制（%1）").arg(hrText(hr));
        }

        if (error.isEmpty()) {
            hr = client->GetService(__uuidof(IAudioCaptureClient),
                                    reinterpret_cast<void **>(&capture));
            if (FAILED(hr)) error = QStringLiteral("无法读取音频数据（%1）").arg(hrText(hr));
        }

        if (error.isEmpty()) {
            hr = client->Start();
            if (FAILED(hr)) error = QStringLiteral("无法开始录音（%1）").arg(hrText(hr));
        }

        {
            QMutexLocker lock(&mutex_);
            error_ = error;
            readyState_.store(error.isEmpty() ? 1 : 2);
            readyCondition_.wakeAll();
        }

        if (!error.isEmpty()) {
            // 失败时立刻退出，让录制端决定是否继续录无声视频
            if (capture) capture.reset();
            if (client) client.reset();
            if (device) device.reset();
            if (enumerator) enumerator.reset();
            if (SUCCEEDED(com)) CoUninitialize();
            return;
        }

        while (!stop_.load()) {
            UINT32 packet = 0;
            if (FAILED(capture->GetNextPacketSize(&packet))) break;

            bool got = false;
            while (packet > 0) {
                BYTE *data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (FAILED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr)))
                    break;
                if (frames > 0) {
                    if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                        const float silence[64] = {};
                        UINT32 left = frames;
                        while (left > 0) {
                            const int chunk = int(qMin<UINT32>(left, 32));
                            append(silence, chunk * kChannels);
                            left -= UINT32(chunk);
                        }
                    } else if (data) {
                        append(reinterpret_cast<const float *>(data),
                               int(frames) * kChannels);
                    }
                }
                capture->ReleaseBuffer(frames);
                got = true;
                if (FAILED(capture->GetNextPacketSize(&packet))) { packet = 0; }
            }
            // 没有新数据时短暂等待，避免空转占满一个核心
            QThread::msleep(got ? 1 : 4);
        }

        client->Stop();
    }

    if (SUCCEEDED(com)) CoUninitialize();
}

QList<AudioDeviceInfo> inputDevices()
{
    QList<AudioDeviceInfo> result;

    // 主线程通常已初始化 COM；RPC_E_CHANGED_MODE 时沿用现有套间即可
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    ComPtr<IMMDeviceEnumerator> enumerator;
    const HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                        __uuidof(IMMDeviceEnumerator),
                                        reinterpret_cast<void **>(&enumerator));
    if (SUCCEEDED(hr) && enumerator) {
        QString defaultId;
        ComPtr<IMMDevice> defaultDevice;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eCapture, eConsole,
                                                         &defaultDevice))
            && defaultDevice) {
            LPWSTR id = nullptr;
            if (SUCCEEDED(defaultDevice->GetId(&id)) && id) {
                defaultId = QString::fromWCharArray(id);
                CoTaskMemFree(id);
            }
        }

        ComPtr<IMMDeviceCollection> collection;
        if (SUCCEEDED(enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE,
                                                     &collection)) && collection) {
            UINT count = 0;
            collection->GetCount(&count);
            for (UINT i = 0; i < count; ++i) {
                ComPtr<IMMDevice> device;
                if (FAILED(collection->Item(i, &device)) || !device) continue;

                AudioDeviceInfo info;
                LPWSTR id = nullptr;
                if (SUCCEEDED(device->GetId(&id)) && id) {
                    info.id = QString::fromWCharArray(id);
                    CoTaskMemFree(id);
                }
                if (info.id.isEmpty()) continue;

                ComPtr<IPropertyStore> props;
                if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props)) && props) {
                    PROPVARIANT var;
                    PropVariantInit(&var);
                    if (SUCCEEDED(props->GetValue(kPkeyDeviceFriendlyName, &var))
                        && var.vt == VT_LPWSTR && var.pwszVal) {
                        info.name = QString::fromWCharArray(var.pwszVal);
                    }
                    PropVariantClear(&var);
                }
                if (info.name.isEmpty())
                    info.name = QStringLiteral("麦克风 %1").arg(int(i) + 1);
                info.isDefault = !defaultId.isEmpty() && info.id == defaultId;
                result.append(info);
            }
        }
    }

    if (SUCCEEDED(com)) CoUninitialize();
    return result;
}

