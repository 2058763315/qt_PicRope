#pragma once
// =====================================================================
//  core/state.h — 状态持久化（对应原 PicRope 的 SavedState + StateStore）
//  数据按类别拆分保存在程序旁 data/ 目录：
//  config.json / texts.json / image_paths.json / recording_paths.json / color_history.json
// =====================================================================

#include <QString>
#include <QStringList>
#include <QDateTime>
#include <QVector>

class QColor;

// 一条文字收藏
struct TextItem {
    QString id;
    QString content;
    QDateTime createdUtc;
    bool    favorite = false;  // 是否已收藏
    bool    marked = false;   // 是否被勾选（仅内存态，不持久化）
};

// 一条取色记录：相同 HEX 合并，保留首次与最近取色时间
struct ColorRecord {
    QString   hex;               // #RRGGBB（大写）
    QDateTime firstPickedUtc;
    QDateTime lastPickedUtc;
    bool      favorite = false;
};

// 百度翻译开放平台内置默认账号：开箱即用；用户替换后以 config.json 中保存的值为准。
inline QString builtinTranslateAppId() { return QStringLiteral("20261212002731717"); }
inline QString builtinTranslateKey() { return QStringLiteral("dIYrgqcVILs3PtY465TG"); }

// 全部可持久化状态
struct SavedState {
    bool   shelfEnabled          = true;   // 挂绳悬挂图片：关闭后只不挂图，挂绳本身仍可唤醒
    bool   collectClipboard      = true;
    bool   collectTextClipboard  = true;
    bool   autoHang              = true;
    bool   searchClearKeepSelection = false; // 清空搜索后：false 回到顶部 / true 保持选中
    bool   autoCheckUpdate       = true;   // 设置界面：自动检查更新
    bool   edgePopup             = true;   // 鼠标移到屏幕顶部自动弹出挂绳
    QString language             = QStringLiteral("system");   // 界面语言：system 跟随系统 / zh_CN / en
    int    textRendering          = 2;        // 文字渲染：2 平滑（默认，无 hinting + 灰度抗锯齿）/ 1 清晰（全 hinting）
    bool   hoverPreview          = true;
    QString theme                = QStringLiteral("classic");
    int    appearanceMode         = 0;        // 界面主题：0 跟随系统 / 1 浅色 / 2 深色（重启生效）
    int    cardSize               = 1;     // 卡片尺寸：0 小 / 1 中 / 2 大
    int    shelfOpacity           = 100;   // 挂绳不透明度（20~100%）
    int    hideDelayMs            = 800;   // 鼠标离开后自动收起延迟（毫秒，0 立即 / -1 从不）
    int    showDelayMs            = 300;   // 鼠标碰到顶边后多久展开挂绳（毫秒，0 立即）
    int    sideDockShowDelayMs    = 300;   // 快捷菜单：鼠标碰边后多久滑出（毫秒，0 立即）
    int    sideDockHideDelayMs    = 800;   // 快捷菜单：鼠标离开后多久收起（毫秒，0 立即 / -1 从不）
    int    sideDockSide           = 1;     // 快捷菜单位置：0 屏幕左侧 / 1 屏幕右侧 / 2 左右两侧 / 3 关闭
    int    launchDockSide         = 0;     // 启动菜单位置：0 屏幕左侧 / 1 屏幕右侧 / 2 左右两侧 / 3 关闭
    int    launchDockShowDelayMs  = 300;   // 启动菜单：鼠标碰边后多久滑出（毫秒，0 立即）
    int    launchDockHideDelayMs  = 800;   // 启动菜单：鼠标离开后多久收起（毫秒，0 立即 / -1 从不）
    int    launchDockIconSize     = 1;     // 启动菜单图标大小：0 小 / 1 中（默认）/ 2 大 / 3 超大
    QStringList launchDockOrder;           // 启动菜单快捷方式显示顺序（文件名）
    QString toggleHotkey          = QStringLiteral("Ctrl+Alt+T");  // 显示/收起挂绳的全局热键
    QString captureHotkey         = QStringLiteral("Ctrl+Alt+S");  // 区域截图的全局热键
    QString recordHotkey          = QStringLiteral("Ctrl+Alt+R");  // 录屏的全局热键
    QString pickerHotkey          = QStringLiteral("Ctrl+Alt+1");  // 取色器的全局热键
    int     recordFps             = 30;       // 录屏帧率上限：15 / 24 / 30 / 60
    int     recordQuality         = 1;        // 录屏画质：0 标准 / 1 高清 / 2 超清
    bool    recordCursor          = true;     // 录屏时绘制鼠标指针
    bool    recordSystemAudio     = true;     // 录制系统声音（扬声器回环）
    bool    recordMicEnabled      = true;     // 是否录制麦克风（设备由 recordMicDeviceId 指定）
    QString recordMicDeviceId;                // 麦克风设备 ID（空 = 自动用系统默认）
    QString recordFolder;                     // 录像保存目录（空 = data/Recordings）
    int    ocrLanguage            = 0;        // 文字识别语言：0 自动（跟随系统）/ 1 中文 / 2 英文
    QString translateProvider     = QStringLiteral("baidu");  // 翻译服务：baidu 百度 / deepl DeepL
    QString translateAppId        = builtinTranslateAppId();  // 百度翻译开放平台 appid（默认内置）
    QString translateKey          = builtinTranslateKey();    // 百度翻译密钥（默认内置）
    QString translateDeeplKey;                                // DeepL API Key（用户自行填写）
    bool   autoClean              = false;  // 自动清理：超出上限时移除最早的图片 / 文字
    int    imageLimit             = 200;    // 图片上限（挂绳 + 篮子合计）
    int    textLimit              = 500;    // 文字笔记上限
    int    recordLimit            = 100;    // 录屏胶卷上限
    QString accentColor           = QStringLiteral("#2F6BFF");  // 主题色（强调色）
    QString displayDevice;                 // 空 = 跟随鼠标
    QString lastUpdateNotification;
    // 快捷菜单（屏幕左右侧边滑出）显示哪些项：默认全选，可在「设置 → 功能」自定义
    bool   ropeShowBasket          = true;
    bool   ropeShowTexts           = true;
    bool   ropeShowRecordings      = true;
    bool   ropeShowColorHistory    = true;
    bool   ropeShowCollage         = true;
    bool   ropeShowCapture         = true;
    bool   ropeShowRecord          = true;
    bool   ropeShowColorPicker     = true;
    bool   ropeShowSettings        = true;
    QStringList images;                    // 挂绳的图片路径（最近 50）
    QStringList collection;                // 已收集的全部图片路径
    QStringList favoriteImages;            // 已收藏的图片路径
    QStringList recordingFavorites;        // 已收藏的录屏路径
    QVector<TextItem> texts;
    QVector<ColorRecord> colorHistory;     // 最近使用的不同颜色，新记录在前
    int    colorHistoryLimit       = 500;
};

class QJsonObject;

class StateStore
{
public:
    // root = 程序目录下 data
    explicit StateStore(const QString &root);

    const QString root;      // data 目录
    const QString inbox;     // data/Captures
    const QString shortcuts; // data/LaunchShortcuts（启动菜单快捷方式目录）
    SavedState state;

    bool load();             // 读取拆分文件；旧 state.json 会自动迁移
    bool save();             // 原子写入全部拆分文件
    bool addColorRecord(const QColor &color);   // 合并同色并移到顶部，随后保存
    bool pruneColorHistory(bool saveNow = true); // 自动清理时按上限移除
    void logError(const QString &message);

private:
    QString configFile_;
    QString textsFile_;
    QString imagesFile_;
    QString recordingsFile_;
    QString colorsFile_;
    QString legacyFile_;
};

// 解析 / 序列化（供内部使用）
namespace StateJson {
QJsonObject toJson(const SavedState &s);
bool        fromJson(const QJsonObject &o, SavedState &s);
}
