#pragma once
// =====================================================================
//  system/audiocapture.h — WASAPI 音频采集（系统声音回环 / 麦克风）
//  采集线程持续把设备声音转成 48 kHz 立体声 float（交错）写入环形缓冲，
//  录制线程按时间线取走并编码成 AAC，避免采集阻塞画面抓取。
// =====================================================================

#include <QThread>
#include <QMutex>
#include <QWaitCondition>
#include <QString>
#include <QList>

#include <atomic>
#include <vector>

// 一个录音设备（麦克风）
struct AudioDeviceInfo {
    QString id;            // WASAPI 端点 ID
    QString name;          // 友好名称
    bool isDefault = false;
};

// 枚举当前可用的录音设备（系统默认设备带 isDefault 标记）
QList<AudioDeviceInfo> inputDevices();

class AudioCapture : public QThread
{
public:
    // loopback = true：系统声音（默认扬声器回环）；false：麦克风
    // deviceId 为空：使用系统默认设备
    explicit AudioCapture(bool loopback, const QString &deviceId = QString(),
                          QObject *parent = nullptr);
    ~AudioCapture() override;

    void requestStop();
    bool waitReady(int timeoutMs);      // 设备是否打开成功（超时返回 false）
    QString errorText() const;

    // 取走已采集的样本（交错 float），返回实际数量
    int read(float *dest, int maxSamples);

protected:
    void run() override;

private:
    void append(const float *samples, int count);

    const bool loopback_;
    const QString deviceId_;
    std::atomic<bool> stop_{false};
    std::atomic<int> readyState_{0};    // 0 打开中 / 1 成功 / 2 失败
    QString error_;

    mutable QMutex mutex_;
    QWaitCondition readyCondition_;
    std::vector<float> ring_;
    size_t head_ = 0;
    size_t size_ = 0;
};
