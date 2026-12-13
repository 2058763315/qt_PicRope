#pragma once
// =====================================================================
//  core/recorder.h — 录屏（DXGI 桌面复制采集 + Media Foundation H.264/MP4）
//
//  性能要点（参考 wcap / ShareX 等实现）：
//   * 画面来自合成器（Desktop Duplication），CPU 占用极低，不读像素不阻塞桌面；
//   * 区域裁剪在 GPU 上完成（CopySubresourceRegion），CPU 只搬最终画面；
//   * 只用 Media Foundation SinkWriter，优先走显卡硬件编码（NVENC/QSV/AMF），
//     没有硬件编码时自动退回系统软件 H.264；
//   * 只编码“画面真的变了”的帧，帧率只做上限；编码器跟不上时自然丢帧而不是排队。
// =====================================================================

#include <QThread>
#include <QString>
#include <QRect>
#include <QAtomicInt>

struct RecordOptions {
    QString outputPath;      // 输出 mp4 路径
    QString screenName;      // QScreen::name()
    QRect   physicalRect;    // 虚拟桌面物理像素（与 GetCursorPos 同坐标系）
    int     fps = 30;        // 帧率上限
    int     quality = 1;     // 画质：0 标准 / 1 高清 / 2 超清
    bool    drawCursor = true;
    bool    systemAudio = true;   // 录制系统声音（扬声器回环）
    QString microphoneDeviceId;   // 麦克风设备 ID（空 = 不录；default = 系统默认）
};

class Recorder : public QThread
{
    Q_OBJECT
public:
    explicit Recorder(const RecordOptions &options, QObject *parent = nullptr);
    ~Recorder() override;

    void requestStop();              // 异步停止，完成后发出 finished
    void setPaused(bool paused);
    bool isPaused() const { return pauseRequested_.loadAcquire() != 0; }
    QString outputPath() const { return options_.outputPath; }

signals:
    void started();                  // 编码器就绪，开始写第一帧
    void warning(const QString &message);   // 音频设备不可用等非致命问题
    void finished(const QString &path, qint64 durationMs, const QString &error);

protected:
    void run() override;

private:
    bool runInternal(qint64 *durationMs, QString *error);

    RecordOptions options_;
    QAtomicInt stopRequested_{0};
    QAtomicInt pauseRequested_{0};
};
