#pragma once
// =====================================================================
//  system/clipboard.h — 剪贴板读写（图片 / 文本 / 文件引用）
//  对应原 PicRope 的 WindowsClipboard.cs + ClipboardRules.cs
// =====================================================================

#include <QString>
#include <QImage>

namespace Clip {

// 是否包含“图绳自己写入”的标记（用于跳过自身写入的回显）
bool hasOwnFormat();

// 剪贴板是否应作为“图片”收集（纯图片，或单个图片文件）
bool isImageContent();
// 若剪贴板含单个图片文件，返回其路径；否则空
QString imageFileFromUrls();

// 读取图片（若存在），失败返回空 QImage
QImage readImage();

// 读取纯文本（若剪贴板不含图片/文件），否则返回空
QString readText();

// 写入：图片 + 文件引用 + PNG 字节 + 自有标记（用于“复制图片”）
void writeImage(const QString &filePath, const QImage &img);

// 同上，但复用已经编码好的 PNG 字节，避免重复编码
void writeImageWithPng(const QString &filePath, const QImage &img, const QByteArray &png);

// 仅写入图片数据并带自有标记：避免被本软件剪贴板收集再次解码 / 指纹计算
void writeImageRaw(const QImage &img);

// 写入纯文本并带上自有标记，供取色器等内部功能避免被剪贴板收集再次收录
void writeText(const QString &text);

// 清空剪贴板上的自有标记
void resetOwnState();

}
