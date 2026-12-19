#include "state.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QStandardPaths>
#include <QCoreApplication>

namespace {

// 运行期间统一使用绝对路径；只有写入 state.json 时把 data/ 内部路径转为相对路径
QString resolveImagePath(const QString &stored, const QString &root)
{
    if (stored.isEmpty()) return stored;
    const QString portable = QDir::fromNativeSeparators(stored);
    if (QDir::isRelativePath(portable))
        return QDir::cleanPath(QDir(root).absoluteFilePath(portable));

    const QString absolute = QDir::cleanPath(portable);
    const QString wrapped = QStringLiteral("/") + absolute;
    int pos = wrapped.lastIndexOf(QStringLiteral("/data/"), -1, Qt::CaseInsensitive);
    QString relative;
    if (pos >= 0) {
        relative = wrapped.mid(pos + 6);
    } else {
        // 兼容数据目录曾被重命名的备份，至少能恢复 Captures 内的图片
        pos = wrapped.lastIndexOf(QStringLiteral("/Captures/"), -1, Qt::CaseInsensitive);
        if (pos >= 0) relative = QStringLiteral("Captures/") + wrapped.mid(pos + 10);
    }
    if (!relative.isEmpty()) {
        const QString candidate = QDir::cleanPath(QDir(root).absoluteFilePath(relative));
        // 即使旧设备路径在本机仍存在，也优先使用当前数据目录里已导入的副本
        if (QFileInfo::exists(candidate)) return candidate;
    }
    return absolute;
}

QString imagePathForSave(const QString &path, const QString &root)
{
    if (path.isEmpty()) return path;
    const QString portable = QDir::fromNativeSeparators(path);
    if (QDir::isRelativePath(portable)) return QDir::cleanPath(portable);

    const QString absolute = QDir::cleanPath(QFileInfo(portable).absoluteFilePath());
    const QString relative = QDir(root).relativeFilePath(absolute);
    if (!QDir::isAbsolutePath(relative) && relative != QStringLiteral("..")
        && !relative.startsWith(QStringLiteral("../")))
        return QDir::fromNativeSeparators(relative);
    return absolute;   // 外部原图不在备份中，继续保留绝对路径
}

} // namespace

namespace StateJson {

QJsonObject textToJson(const TextItem &t)
{
    QJsonObject o;
    o["id"] = t.id;
    o["content"] = t.content;
    o["createdUtc"] = t.createdUtc.toString(Qt::ISODate);
    o["favorite"] = t.favorite;
    return o;
}

TextItem textFromJson(const QJsonObject &o)
{
    TextItem t;
    t.id = o["id"].toString();
    t.content = o["content"].toString();
    t.createdUtc = QDateTime::fromString(o["createdUtc"].toString(), Qt::ISODate);
    t.favorite = o["favorite"].toBool(false);
    if (!t.createdUtc.isValid()) t.createdUtc = QDateTime::currentDateTimeUtc();
    return t;
}

QJsonObject toJson(const SavedState &s)
{
    QJsonObject o;
    o["ShelfEnabled"] = s.shelfEnabled;
    o["CollectClipboard"] = s.collectClipboard;
    o["CollectTextClipboard"] = s.collectTextClipboard;
    o["AutoHang"] = s.autoHang;
    o["SearchClearKeepSelection"] = s.searchClearKeepSelection;
    o["AutoCheckUpdate"] = s.autoCheckUpdate;
    o["EdgePopup"] = s.edgePopup;
    o["Language"] = s.language;
    o["TextRendering"] = s.textRendering;
    o["HoverPreview"] = s.hoverPreview;
    o["Theme"] = s.theme;
    o["AppearanceMode"] = s.appearanceMode;
    o["CardSize"] = s.cardSize;
    o["ShelfOpacity"] = s.shelfOpacity;
    o["HideDelayMs"] = s.hideDelayMs;
    o["ShowDelayMs"] = s.showDelayMs;
    o["ToggleHotkey"] = s.toggleHotkey;
    o["CaptureHotkey"] = s.captureHotkey;
    o["RecordHotkey"] = s.recordHotkey;
    o["PickerHotkey"] = s.pickerHotkey;
    o["RecordFps"] = s.recordFps;
    o["RecordQuality"] = s.recordQuality;
    o["RecordCursor"] = s.recordCursor;
    o["RecordSystemAudio"] = s.recordSystemAudio;
    o["RecordMicEnabled"] = s.recordMicEnabled;
    o["RecordMicDeviceId"] = s.recordMicDeviceId;
    o["RecordFolder"] = s.recordFolder;
    o["OcrLanguage"] = s.ocrLanguage;
    o["TranslateProvider"] = s.translateProvider;
    o["TranslateAppId"] = s.translateAppId;
    o["TranslateKey"] = s.translateKey;
    o["TranslateDeeplKey"] = s.translateDeeplKey;
    o["AutoClean"] = s.autoClean;
    o["ImageLimit"] = s.imageLimit;
    o["TextLimit"] = s.textLimit;
    o["RecordLimit"] = s.recordLimit;
    o["AccentColor"] = s.accentColor;
    o["DisplayDevice"] = s.displayDevice;
    o["LastUpdateNotification"] = s.lastUpdateNotification;
    o["RopeShowBasket"] = s.ropeShowBasket;
    o["RopeShowTexts"] = s.ropeShowTexts;
    o["RopeShowRecordings"] = s.ropeShowRecordings;
    o["RopeShowSettings"] = s.ropeShowSettings;
    o["RopeShowCapture"] = s.ropeShowCapture;
    o["RopeShowRecord"] = s.ropeShowRecord;
    o["RopeShowColorPicker"] = s.ropeShowColorPicker;

    QJsonArray imgs;
    for (const QString &p : s.images) imgs.append(p);
    o["Images"] = imgs;

    QJsonArray coll;
    for (const QString &p : s.collection) coll.append(p);
    o["Collection"] = coll;

    QJsonArray favoriteImages;
    for (const QString &p : s.favoriteImages) favoriteImages.append(p);
    o["FavoriteImages"] = favoriteImages;

    QJsonArray recordingFavorites;
    for (const QString &p : s.recordingFavorites) recordingFavorites.append(p);
    o["RecordingFavorites"] = recordingFavorites;

    QJsonArray texts;
    for (const TextItem &t : s.texts) texts.append(textToJson(t));
    o["Texts"] = texts;
    return o;
}

bool fromJson(const QJsonObject &o, SavedState &s)
{
    s.shelfEnabled = o["ShelfEnabled"].toBool(true);
    s.collectClipboard = o["CollectClipboard"].toBool();
    s.collectTextClipboard = o["CollectTextClipboard"].toBool();
    s.autoHang = o["AutoHang"].toBool(true);
    s.searchClearKeepSelection = o["SearchClearKeepSelection"].toBool(false);
    s.autoCheckUpdate = o["AutoCheckUpdate"].toBool(true);
    s.edgePopup = o["EdgePopup"].toBool(true);
    s.language = o["Language"].toString(QStringLiteral("system"));
    s.textRendering = (o["TextRendering"].toInt(2) == 1) ? 1 : 2;   // 仅两档：1 清晰 / 2 平滑（默认）
    s.hoverPreview = o["HoverPreview"].toBool(true);
    s.theme = o["Theme"].toString(QStringLiteral("classic"));
    s.appearanceMode = qBound(0, o["AppearanceMode"].toInt(0), 2);
    s.cardSize = qBound(0, o["CardSize"].toInt(1), 2);
    // 不透明度档位为 20/40/60/80/100，旧配置里的其它值就近归到档位上
    s.shelfOpacity = qBound(20, ((o["ShelfOpacity"].toInt(100) + 10) / 20) * 20, 100);
    s.hideDelayMs = o["HideDelayMs"].toInt(1200);
    s.showDelayMs = qBound(0, o["ShowDelayMs"].toInt(300), 5000);
    s.toggleHotkey = o["ToggleHotkey"].toString(QStringLiteral("Ctrl+Alt+T"));
    s.captureHotkey = o["CaptureHotkey"].toString(QStringLiteral("Ctrl+Alt+S"));
    s.recordHotkey = o["RecordHotkey"].toString(QStringLiteral("Ctrl+Alt+R"));
    s.pickerHotkey = o["PickerHotkey"].toString(QStringLiteral("Ctrl+Alt+1"));
    s.recordFps = 30;
    {
        const int fps = o["RecordFps"].toInt(30);
        if (fps == 15 || fps == 24 || fps == 60) s.recordFps = fps;
    }
    s.recordQuality = qBound(0, o["RecordQuality"].toInt(1), 2);
    s.recordCursor = o["RecordCursor"].toBool(true);
    s.recordSystemAudio = o["RecordSystemAudio"].toBool(true);
    s.recordMicEnabled = o["RecordMicEnabled"].toBool(true);
    s.recordMicDeviceId = o["RecordMicDeviceId"].toString();
    // 旧版本只有「是否录麦克风」开关：开启时按系统默认设备迁移
    if (s.recordMicDeviceId.isEmpty() && o["RecordMicrophone"].toBool(false)) {
        s.recordMicEnabled = true;
        s.recordMicDeviceId = QStringLiteral("default");
    }
    s.recordFolder = o["RecordFolder"].toString();
    s.ocrLanguage = qBound(0, o["OcrLanguage"].toInt(0), 2);
    s.translateProvider = o["TranslateProvider"].toString(QStringLiteral("baidu"));
    // 旧版其余选项是占位项，升级后迁移到实际接入的 DeepL。
    if (s.translateProvider == QLatin1String("other"))
        s.translateProvider = QStringLiteral("deepl");
    if (s.translateProvider != QLatin1String("baidu")
        && s.translateProvider != QLatin1String("deepl")) {
        s.translateProvider = QStringLiteral("baidu");
    }
    // 旧配置没有填写过 appid / 密钥时使用内置默认账号；填写过则保留用户的值
    s.translateAppId = o["TranslateAppId"].toString();
    if (s.translateAppId.trimmed().isEmpty()) s.translateAppId = builtinTranslateAppId();
    s.translateKey = o["TranslateKey"].toString();
    if (s.translateKey.trimmed().isEmpty()) s.translateKey = builtinTranslateKey();
    s.translateDeeplKey = o["TranslateDeeplKey"].toString();
    s.autoClean = o["AutoClean"].toBool(false);
    s.imageLimit = qBound(1, o["ImageLimit"].toInt(200), 99999);
    s.textLimit = qBound(1, o["TextLimit"].toInt(500), 99999);
    s.recordLimit = qBound(1, o["RecordLimit"].toInt(100), 99999);
    {
        const QString a = o["AccentColor"].toString(QStringLiteral("#2F6BFF"));
        s.accentColor = QColor(a).isValid() ? QColor(a).name() : QStringLiteral("#2F6BFF");
    }
    s.displayDevice = o["DisplayDevice"].toString();
    s.lastUpdateNotification = o["LastUpdateNotification"].toString();
    s.ropeShowBasket = o["RopeShowBasket"].toBool(true);
    s.ropeShowTexts = o["RopeShowTexts"].toBool(true);
    s.ropeShowRecordings = o["RopeShowRecordings"].toBool(true);
    s.ropeShowSettings = o["RopeShowSettings"].toBool(true);
    s.ropeShowCapture = o["RopeShowCapture"].toBool(false);
    s.ropeShowRecord = o["RopeShowRecord"].toBool(false);
    s.ropeShowColorPicker = o["RopeShowColorPicker"].toBool(false);
    // 挂绳菜单最多同时显示 4 项；若异常配置超过上限，优先关闭新增快捷项。
    int ropeMenuCount = int(s.ropeShowBasket) + int(s.ropeShowTexts)
        + int(s.ropeShowRecordings) + int(s.ropeShowSettings)
        + int(s.ropeShowCapture) + int(s.ropeShowRecord) + int(s.ropeShowColorPicker);
    bool *optional[] = { &s.ropeShowColorPicker, &s.ropeShowRecord, &s.ropeShowCapture,
                         &s.ropeShowSettings, &s.ropeShowRecordings, &s.ropeShowTexts,
                         &s.ropeShowBasket };
    for (bool *flag : optional) {
        if (ropeMenuCount <= 4) break;
        if (*flag) { *flag = false; --ropeMenuCount; }
    }

    s.images.clear();
    for (const QJsonValue &v : o["Images"].toArray()) s.images.append(v.toString());
    s.collection.clear();
    for (const QJsonValue &v : o["Collection"].toArray()) s.collection.append(v.toString());
    s.favoriteImages.clear();
    for (const QJsonValue &v : o["FavoriteImages"].toArray()) s.favoriteImages.append(v.toString());
    s.recordingFavorites.clear();
    for (const QJsonValue &v : o["RecordingFavorites"].toArray()) s.recordingFavorites.append(v.toString());
    s.texts.clear();
    for (const QJsonValue &v : o["Texts"].toArray())
        if (v.isObject()) s.texts.append(textFromJson(v.toObject()));
    return true;
}

} // namespace StateJson

StateStore::StateStore(const QString &rootDir)
    : root(QDir(rootDir).absolutePath())
    , inbox(root + "/Captures")
    , file_(root + "/state.json")
{
    QDir().mkpath(root);
    QDir().mkpath(inbox);
}

bool StateStore::load()
{
    QFile f(file_);
    if (!f.exists()) return true;                 // 首次运行用默认状态
    if (!f.open(QIODevice::ReadOnly)) return false;
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    f.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        logError(QStringLiteral("state.json 解析失败：") + err.errorString());
        return false;
    }
    if (!StateJson::fromJson(doc.object(), state)) return false;

    bool needsMigration = false;
    auto resolveList = [this, &needsMigration](QStringList &paths){
        for (QString &path : paths) {
            const QString stored = QDir::fromNativeSeparators(path);
            const bool wasAbsolute = QDir::isAbsolutePath(stored);
            path = resolveImagePath(stored, root);
            if (wasAbsolute && imagePathForSave(path, root) != QDir::cleanPath(stored))
                needsMigration = true;
        }
    };
    resolveList(state.images);
    resolveList(state.collection);
    resolveList(state.favoriteImages);
    // 旧版绝对路径在首次成功加载后立即迁移为可移植的相对路径
    if (needsMigration) save();
    return true;
}

bool StateStore::save()
{
    QDir().mkpath(root);
    QSaveFile f(file_);
    if (!f.open(QIODevice::WriteOnly)) { logError(QStringLiteral("无法写入 ") + file_); return false; }
    SavedState diskState = state;
    for (QString &path : diskState.images) path = imagePathForSave(path, root);
    for (QString &path : diskState.collection) path = imagePathForSave(path, root);
    for (QString &path : diskState.favoriteImages) path = imagePathForSave(path, root);
    QJsonDocument doc(StateJson::toJson(diskState));
    f.write(doc.toJson(QJsonDocument::Compact));
    if (!f.commit()) { logError(QStringLiteral("无法提交 ") + file_); return false; }
    return true;
}

void StateStore::logError(const QString &message)
{
    QDir().mkpath(root);
    QFile f(root + "/error.log");
    if (f.open(QIODevice::Append | QIODevice::WriteOnly)) {
        f.write(QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8());
        f.write("  ");
        f.write(message.toUtf8());
        f.write("\n");
    }
}
