
#include "ocr.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

namespace {

// 系统 OCR：在 PowerShell 5.1 里通过 WinRT 投影调用 Windows.Media.Ocr。
// 图片先落盘，再由 StorageFile 读取解码为 SoftwareBitmap 交给识别引擎。
const char *kOcrScript = R"PS($ErrorActionPreference = 'Stop'
try {
    [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding $false

    Add-Type -AssemblyName System.Runtime.WindowsRuntime | Out-Null

    $asTaskGeneric = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
    })[0]

    function Await($operation, $resultType) {
        $asTask = $asTaskGeneric.MakeGenericMethod($resultType)
        $task = $asTask.Invoke($null, @($operation))
        $task.Wait(-1) | Out-Null
        $task.Result
    }

    [Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime] | Out-Null
    [Windows.Storage.Streams.IRandomAccessStream, Windows.Storage.Streams, ContentType = WindowsRuntime] | Out-Null
    [Windows.Graphics.Imaging.BitmapDecoder, Windows.Graphics.Imaging, ContentType = WindowsRuntime] | Out-Null
    [Windows.Graphics.Imaging.SoftwareBitmap, Windows.Graphics.Imaging, ContentType = WindowsRuntime] | Out-Null
    [Windows.Media.Ocr.OcrEngine, Windows.Foundation, ContentType = WindowsRuntime] | Out-Null
    [Windows.Media.Ocr.OcrResult, Windows.Foundation, ContentType = WindowsRuntime] | Out-Null
    [Windows.Globalization.Language, Windows.Globalization, ContentType = WindowsRuntime] | Out-Null

    $file = Await ([Windows.Storage.StorageFile]::GetFileFromPathAsync($env:PICROPE_OCR_IMAGE)) ([Windows.Storage.StorageFile])
    $stream = Await ($file.OpenAsync([Windows.Storage.FileAccessMode]::Read)) ([Windows.Storage.Streams.IRandomAccessStream])
    $decoder = Await ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($stream)) ([Windows.Graphics.Imaging.BitmapDecoder])
    $bitmap = Await ($decoder.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap])

    $engine = $null
    if ($env:PICROPE_OCR_LANG) {
        try {
            $language = [Windows.Globalization.Language]::new($env:PICROPE_OCR_LANG)
            $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage($language)
        } catch { }
    }
    if (-not $engine) {
        $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromUserProfileLanguages()
    }
    if (-not $engine) {
        [Console]::Error.WriteLine('NO_ENGINE')
        exit 3
    }

    $result = Await ($engine.RecognizeAsync($bitmap)) ([Windows.Media.Ocr.OcrResult])
    $lines = @()
    foreach ($line in $result.Lines) {
        # 引擎在中文里按字切词并插入空格，这里去掉中日韩字符之间的空白
        $t = [regex]::Replace($line.Text, '(?<=[\u3400-\u9fff\uf900-\ufaff])\s+(?=[\u3400-\u9fff\uf900-\ufaff])', '')
        $lines += $t
    }
    [Console]::Out.Write(($lines -join "`r`n"))
}
catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 4
}
)PS";

QString encodedCommand(const QString &script)
{
    // -EncodedCommand 要求 UTF-16LE 小端字节序的 Base64
    const char *raw = reinterpret_cast<const char *>(script.utf16());
    const QByteArray utf16(raw, script.size() * 2);
    return QString::fromLatin1(utf16.toBase64());
}

QString languageTagFor(int languageMode)
{
    switch (languageMode) {
    case 1: return QStringLiteral("zh-Hans-CN");
    case 2: return QStringLiteral("en-US");
    default: return QStringLiteral("zh-Hans-CN");
    }
}

// 结果里是否有足够的中文：用于自动模式判断该用中文还是英文引擎。
// 只看「有没有汉字」不可靠——中文引擎识别英文时常混进个别乱码汉字，
// 因此按汉字占比判断：占比达到 15% 才认为是中文内容。
bool containsCjk(const QString &text)
{
    int cjk = 0;
    int total = 0;
    for (const QChar ch : text) {
        if (ch.isSpace()) continue;
        ++total;
        const ushort u = ch.unicode();
        if ((u >= 0x3400 && u <= 0x9FFF) || (u >= 0xF900 && u <= 0xFAFF))
            ++cjk;
    }
    if (cjk < 2 || total == 0) return false;
    return cjk * 100 >= total * 15;
}

} // namespace

OcrRunner::OcrRunner(QObject *parent)
    : QObject(parent)
{
}

void OcrRunner::cancel()
{
    if (timeout_) {
        timeout_->stop();
        timeout_->deleteLater();
        timeout_ = nullptr;
    }
    if (process_) {
        process_->disconnect(this);
        process_->kill();
        process_->deleteLater();
        process_ = nullptr;
    }
    cleanup();
    image_ = QImage();
}

void OcrRunner::finishWithFailure(const QString &message)
{
    if (timeout_) {
        timeout_->stop();
        timeout_->deleteLater();
        timeout_ = nullptr;
    }
    if (process_) {
        process_->disconnect(this);
        process_->kill();
        process_->deleteLater();
        process_ = nullptr;
    }
    cleanup();
    emit failed(message);
}

void OcrRunner::cleanup()
{
    if (!imagePath_.isEmpty()) {
        QFile::remove(imagePath_);
        imagePath_.clear();
    }
    output_.clear();
    error_.clear();
}

void OcrRunner::recognize(const QImage &image, int languageMode)
{
    cancel();
    if (image.isNull()) {
        emit failed(tr("没有可识别的图像。"));
        return;
    }

    // 很小的截图放大后识别率更稳（实测常规尺寸不需要放大，避免拖慢识别）
    image_ = image.width() < 700
        ? image.scaled(image.width() * 2, image.height() * 2,
                       Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        : image;
    mode_ = languageMode;
    stage_ = 0;

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString name = QStringLiteral("PicRope-ocr-%1.png")
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    imagePath_ = QDir(dir).filePath(name);
    if (!image_.save(imagePath_, "PNG")) {
        imagePath_.clear();
        image_ = QImage();
        emit failed(tr("无法写入临时图片，文字识别失败。"));
        return;
    }

    if (!startProcess(imagePath_, languageTagFor(mode_))) {
        cleanup();
        emit failed(tr("无法启动系统文字识别服务。"));
        return;
    }
}

bool OcrRunner::startProcess(const QString &imagePath, const QString &languageTag)
{
    process_ = new QProcess(this);
    process_->setProgram(QStringLiteral("powershell.exe"));
    process_->setArguments({
        QStringLiteral("-NoProfile"),
        QStringLiteral("-NonInteractive"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-EncodedCommand"), encodedCommand(QString::fromUtf8(kOcrScript))
    });

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PICROPE_OCR_IMAGE"), QDir::toNativeSeparators(imagePath));
    if (!languageTag.isEmpty())
        env.insert(QStringLiteral("PICROPE_OCR_LANG"), languageTag);
    process_->setProcessEnvironment(env);

    connect(process_, &QProcess::readyReadStandardOutput, this, [this]{
        output_ += QString::fromUtf8(process_ ? process_->readAllStandardOutput() : QByteArray());
    });
    connect(process_, &QProcess::readyReadStandardError, this, [this]{
        error_ += QString::fromUtf8(process_ ? process_->readAllStandardError() : QByteArray());
    });
    connect(process_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus) {
        if (timeout_) {
            timeout_->stop();
            timeout_->deleteLater();
            timeout_ = nullptr;
        }
        output_ += QString::fromUtf8(process_ ? process_->readAllStandardOutput() : QByteArray());
        error_ += QString::fromUtf8(process_ ? process_->readAllStandardError() : QByteArray());
        const bool ok = (code == 0);
        if (process_) {
            process_->deleteLater();
            process_ = nullptr;
        }
        if (!ok) {
            const QString err = error_.trimmed();
            finishWithFailure(err.isEmpty() ? tr("文字识别失败。") : err);
            return;
        }

        const QString text = output_.trimmed();
        // 自动模式先用中文引擎；结果里几乎没有中文时改用英文引擎重识别，
        // 英文引擎对英文字母的识别准确率明显高于中文引擎。
        if (mode_ == 0 && stage_ == 0 && !containsCjk(text)) {
            stage_ = 1;
            output_.clear();
            error_.clear();
            if (startProcess(imagePath_, QStringLiteral("en-US")))
                return;
        }

        cleanup();
        image_ = QImage();
        if (text.isEmpty()) {
            emit failed(tr("未识别到文字。"));
            return;
        }
        emit finished(text);
    });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        finishWithFailure(tr("无法启动系统文字识别服务。"));
    });

    process_->start();
    if (!process_->waitForStarted(5000)) {
        cleanup();
        return false;
    }

    // 识别通常 1~2 秒完成；超过 30 秒视为卡死，避免一直停留在「识别中」
    timeout_ = new QTimer(this);
    timeout_->setSingleShot(true);
    connect(timeout_, &QTimer::timeout, this, [this]{
        finishWithFailure(tr("文字识别超时。"));
    });
    timeout_->start(30000);
    return true;
}
