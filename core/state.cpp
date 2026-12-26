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

// 运行期间统一使用绝对路径；只有写入拆分 JSON 时把 data/ 内部路径转为相对路径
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

constexpr const char *kConfigFile = "config.json";
constexpr const char *kTextsFile = "texts.json";
constexpr const char *kImagesFile = "image_paths.json";
constexpr const char *kRecordingsFile = "recording_paths.json";
constexpr const char *kColorsFile = "color_history.json";
constexpr const char *kLegacyFile = "state.json";

bool readJsonObject(const QString &path, QJsonObject *object, QString *error)
{
    QFile file(path);
    if (!file.exists()) {
        *object = QJsonObject();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取 ") + path;
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("%1 解析失败：%2")
                .arg(QFileInfo(path).fileName(), parseError.errorString());
        }
        return false;
    }
    *object = doc.object();
    return true;
}

bool writeJsonObject(const QString &path, const QJsonObject &object)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
    return file.commit();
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

QJsonObject colorToJson(const ColorRecord &c)
{
    QJsonObject o;
    o["hex"] = c.hex;
    o["firstPickedUtc"] = c.firstPickedUtc.toString(Qt::ISODate);
    o["lastPickedUtc"] = c.lastPickedUtc.toString(Qt::ISODate);
    o["favorite"] = c.favorite;
    return o;
}

ColorRecord colorFromJson(const QJsonObject &o)
{
    ColorRecord c;
    const QColor parsed(o["hex"].toString());
    c.hex = parsed.isValid()
        ? parsed.name(QColor::HexRgb).toUpper() : QString();
    c.firstPickedUtc = QDateTime::fromString(
        o["firstPickedUtc"].toString(), Qt::ISODate);
    c.lastPickedUtc = QDateTime::fromString(
        o["lastPickedUtc"].toString(), Qt::ISODate);
    if (!c.lastPickedUtc.isValid()) c.lastPickedUtc = QDateTime::currentDateTimeUtc();
    if (!c.firstPickedUtc.isValid()) c.firstPickedUtc = c.lastPickedUtc;
    c.favorite = o["favorite"].toBool(false);
    return c;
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
    o["SideDockShowDelayMs"] = s.sideDockShowDelayMs;
    o["SideDockHideDelayMs"] = s.sideDockHideDelayMs;
    o["SideDockSide"] = s.sideDockSide;
    o["LaunchDockSide"] = s.launchDockSide;
    o["LaunchDockShowDelayMs"] = s.launchDockShowDelayMs;
    o["LaunchDockHideDelayMs"] = s.launchDockHideDelayMs;
    o["LaunchDockIconSize"] = s.launchDockIconSize;
    {
        QJsonArray launchOrder;
        for (const QString &name : s.launchDockOrder) launchOrder.append(name);
        o["LaunchDockOrder"] = launchOrder;
    }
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
    o["ColorHistoryLimit"] = s.colorHistoryLimit;
    o["AccentColor"] = s.accentColor;
    o["DisplayDevice"] = s.displayDevice;
    o["LastUpdateNotification"] = s.lastUpdateNotification;
    o["RopeShowBasket"] = s.ropeShowBasket;
    o["RopeShowTexts"] = s.ropeShowTexts;
    o["RopeShowRecordings"] = s.ropeShowRecordings;
    o["RopeShowColorHistory"] = s.ropeShowColorHistory;
    o["RopeShowCollage"] = s.ropeShowCollage;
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

    QJsonArray colors;
    for (const ColorRecord &c : s.colorHistory) colors.append(colorToJson(c));
    o["ColorHistory"] = colors;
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
    if (!s.shelfEnabled) {
        // 挂绳关闭时，自动上绳与悬停预览保持关闭
        s.autoHang = false;
        s.hoverPreview = false;
    }
    s.theme = o["Theme"].toString(QStringLiteral("classic"));
    s.appearanceMode = qBound(0, o["AppearanceMode"].toInt(0), 2);
    s.cardSize = qBound(0, o["CardSize"].toInt(1), 2);
    // 不透明度档位为 20/40/60/80/100，旧配置里的其它值就近归到档位上
    s.shelfOpacity = qBound(20, ((o["ShelfOpacity"].toInt(100) + 10) / 20) * 20, 100);
    s.hideDelayMs = o["HideDelayMs"].toInt(800);
    s.showDelayMs = qBound(0, o["ShowDelayMs"].toInt(300), 5000);
    // 旧默认值迁移：挂绳收起 1.2s → 0.8s，快捷菜单显示 0.2s → 0.3s
    if (s.hideDelayMs == 1200) s.hideDelayMs = 800;
    s.sideDockShowDelayMs = qBound(0, o["SideDockShowDelayMs"].toInt(300), 5000);
    if (s.sideDockShowDelayMs == 200) s.sideDockShowDelayMs = 300;
    s.sideDockHideDelayMs = o.contains("SideDockHideDelayMs")
        ? o["SideDockHideDelayMs"].toInt(800) : 800;
    {
        const bool hasSideDockSide = o.contains("SideDockSide");
        const bool hasLaunchDockSide = o.contains("LaunchDockSide");
        s.sideDockSide = qBound(0, o["SideDockSide"].toInt(1), 3);
        s.launchDockSide = qBound(0, o["LaunchDockSide"].toInt(0), 3);
        s.launchDockShowDelayMs = qBound(0, o["LaunchDockShowDelayMs"].toInt(300), 5000);
        s.launchDockHideDelayMs = o.contains("LaunchDockHideDelayMs")
            ? o["LaunchDockHideDelayMs"].toInt(800) : 800;
        s.launchDockIconSize = qBound(0, o["LaunchDockIconSize"].toInt(1), 3);
        s.launchDockOrder.clear();
        for (const QJsonValue &v : o["LaunchDockOrder"].toArray())
            s.launchDockOrder.append(v.toString());
        if (!hasLaunchDockSide) {
            // 升级旧配置：采用新默认布局（启动菜单在左、快捷菜单在右）；
            // 旧快捷菜单若在左侧或左右两侧，迁移到右侧，避免与启动菜单冲突
            if (!hasSideDockSide || s.sideDockSide == 0 || s.sideDockSide == 2)
                s.sideDockSide = 1;
            s.launchDockSide = 0;
        }
        // 配置被手工修改等情况下也保证两个菜单不会占用同一侧：优先保留快捷菜单
        const auto overlaps = [](int a, int b) {
            if (a == 3 || b == 3) return false;
            if (a == 2 || b == 2) return true;
            return a == b;
        };
        if (overlaps(s.sideDockSide, s.launchDockSide)) s.launchDockSide = 3;
    }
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
    s.colorHistoryLimit = qBound(1, o["ColorHistoryLimit"].toInt(500), 99999);
    {
        const QString a = o["AccentColor"].toString(QStringLiteral("#2F6BFF"));
        s.accentColor = QColor(a).isValid() ? QColor(a).name() : QStringLiteral("#2F6BFF");
    }
    s.displayDevice = o["DisplayDevice"].toString();
    s.lastUpdateNotification = o["LastUpdateNotification"].toString();
    // 旧版挂绳菜单配置升级到快捷菜单：首次读取新配置时默认全选
    const bool legacyQuickMenu = !o.contains("SideDockSide");
    s.ropeShowBasket = legacyQuickMenu ? true : o["RopeShowBasket"].toBool(true);
    s.ropeShowTexts = legacyQuickMenu ? true : o["RopeShowTexts"].toBool(true);
    s.ropeShowRecordings = legacyQuickMenu ? true : o["RopeShowRecordings"].toBool(true);
    s.ropeShowColorHistory = legacyQuickMenu ? true : o["RopeShowColorHistory"].toBool(true);
    s.ropeShowCollage = legacyQuickMenu ? true : o["RopeShowCollage"].toBool(true);
    s.ropeShowSettings = legacyQuickMenu ? true : o["RopeShowSettings"].toBool(true);
    s.ropeShowCapture = legacyQuickMenu ? true : o["RopeShowCapture"].toBool(true);
    s.ropeShowRecord = legacyQuickMenu ? true : o["RopeShowRecord"].toBool(true);
    s.ropeShowColorPicker = legacyQuickMenu ? true : o["RopeShowColorPicker"].toBool(true);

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

    s.colorHistory.clear();
    for (const QJsonValue &v : o["ColorHistory"].toArray()) {
        if (!v.isObject()) continue;
        const ColorRecord record = colorFromJson(v.toObject());
        if (!record.hex.isEmpty()) s.colorHistory.append(record);
    }
    return true;
}

QJsonObject configToJson(const SavedState &s)
{
    QJsonObject o = toJson(s);
    o["ConfigVersion"] = 1;
    o.remove("Images");
    o.remove("Collection");
    o.remove("FavoriteImages");
    o.remove("RecordingFavorites");
    o.remove("Texts");
    o.remove("ColorHistory");
    return o;
}

bool configFromJson(const QJsonObject &o, SavedState &s)
{
    // 配置加载只覆盖设置项，不触碰拆分保存的收藏与路径集合。
    const QStringList images = s.images;
    const QStringList collection = s.collection;
    const QStringList favoriteImages = s.favoriteImages;
    const QStringList recordingFavorites = s.recordingFavorites;
    const QVector<TextItem> texts = s.texts;
    const QVector<ColorRecord> colors = s.colorHistory;
    const bool ok = fromJson(o, s);
    s.images = images;
    s.collection = collection;
    s.favoriteImages = favoriteImages;
    s.recordingFavorites = recordingFavorites;
    s.texts = texts;
    s.colorHistory = colors;
    return ok;
}

QJsonObject textsToJson(const SavedState &s)
{
    QJsonObject o;
    o["DataVersion"] = 1;
    QJsonArray items;
    for (const TextItem &t : s.texts) items.append(textToJson(t));
    o["Texts"] = items;
    return o;
}

bool textsFromJson(const QJsonObject &o, SavedState &s)
{
    s.texts.clear();
    for (const QJsonValue &v : o["Texts"].toArray())
        if (v.isObject()) s.texts.append(textFromJson(v.toObject()));
    return true;
}

QJsonObject imagesToJson(const SavedState &s)
{
    QJsonObject o;
    o["DataVersion"] = 1;
    QJsonArray images;
    for (const QString &p : s.images) images.append(p);
    o["Images"] = images;
    QJsonArray collection;
    for (const QString &p : s.collection) collection.append(p);
    o["Collection"] = collection;
    QJsonArray favorites;
    for (const QString &p : s.favoriteImages) favorites.append(p);
    o["FavoriteImages"] = favorites;
    return o;
}

bool imagesFromJson(const QJsonObject &o, SavedState &s)
{
    s.images.clear();
    for (const QJsonValue &v : o["Images"].toArray()) s.images.append(v.toString());
    s.collection.clear();
    for (const QJsonValue &v : o["Collection"].toArray()) s.collection.append(v.toString());
    s.favoriteImages.clear();
    for (const QJsonValue &v : o["FavoriteImages"].toArray())
        s.favoriteImages.append(v.toString());
    return true;
}

QJsonObject recordingsToJson(const SavedState &s)
{
    QJsonObject o;
    o["DataVersion"] = 1;
    QJsonArray favorites;
    for (const QString &p : s.recordingFavorites) favorites.append(p);
    o["RecordingFavorites"] = favorites;
    return o;
}

bool recordingsFromJson(const QJsonObject &o, SavedState &s)
{
    s.recordingFavorites.clear();
    for (const QJsonValue &v : o["RecordingFavorites"].toArray())
        s.recordingFavorites.append(v.toString());
    return true;
}

QJsonObject colorsToJson(const SavedState &s)
{
    QJsonObject o;
    o["DataVersion"] = 1;
    QJsonArray colors;
    for (const ColorRecord &c : s.colorHistory) colors.append(colorToJson(c));
    o["ColorHistory"] = colors;
    return o;
}

bool colorsFromJson(const QJsonObject &o, SavedState &s)
{
    s.colorHistory.clear();
    for (const QJsonValue &v : o["ColorHistory"].toArray()) {
        if (!v.isObject()) continue;
        const ColorRecord c = colorFromJson(v.toObject());
        if (!c.hex.isEmpty()) s.colorHistory.append(c);
    }
    return true;
}

} // namespace StateJson

StateStore::StateStore(const QString &rootDir)
    : root(QDir(rootDir).absolutePath())
    , inbox(root + "/Captures")
    , shortcuts(root + "/LaunchShortcuts")
    , configFile_(root + QLatin1Char('/') + kConfigFile)
    , textsFile_(root + QLatin1Char('/') + kTextsFile)
    , imagesFile_(root + QLatin1Char('/') + kImagesFile)
    , recordingsFile_(root + QLatin1Char('/') + kRecordingsFile)
    , colorsFile_(root + QLatin1Char('/') + kColorsFile)
    , legacyFile_(root + QLatin1Char('/') + kLegacyFile)
{
    QDir().mkpath(root);
    QDir().mkpath(inbox);
    QDir().mkpath(shortcuts);
}

bool StateStore::load()
{
    state = SavedState();
    bool ok = true;
    bool legacyLoaded = false;

    // 旧版单文件先整体载入，作为拆分文件缺失时的迁移来源。
    if (QFileInfo::exists(legacyFile_)) {
        QJsonObject legacy;
        QString error;
        if (readJsonObject(legacyFile_, &legacy, &error)) {
            StateJson::fromJson(legacy, state);
            legacyLoaded = true;
        } else {
            logError(error);
            ok = false;
        }
    }

    auto loadSplit = [this, &ok](const QString &path,
                                 bool (*parser)(const QJsonObject &, SavedState &)) {
        if (!QFileInfo::exists(path)) return;
        QJsonObject object;
        QString error;
        if (readJsonObject(path, &object, &error) && parser(object, state)) return;
        logError(error.isEmpty()
                     ? QFileInfo(path).fileName() + QStringLiteral(" 解析失败") : error);
        ok = false;
    };
    if (!legacyLoaded) {
        if (QFileInfo::exists(configFile_)) {
            QJsonObject config;
            QString error;
            if (!(readJsonObject(configFile_, &config, &error)
                  && StateJson::configFromJson(config, state))) {
                logError(error.isEmpty()
                             ? QStringLiteral("config.json 解析失败") : error);
                ok = false;
            }
        }
        loadSplit(textsFile_, &StateJson::textsFromJson);
        loadSplit(imagesFile_, &StateJson::imagesFromJson);
        loadSplit(recordingsFile_, &StateJson::recordingsFromJson);
        loadSplit(colorsFile_, &StateJson::colorsFromJson);
    }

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
    resolveList(state.recordingFavorites);

    // 旧文件存在或内部路径还是绝对路径时，写出一套拆分文件后删除旧 state.json。
    if (needsMigration || legacyLoaded) {
        if (save()) {
            if (legacyLoaded && QFileInfo::exists(legacyFile_)) {
                if (!QFile::remove(legacyFile_))
                    logError(QStringLiteral("旧 state.json 迁移后无法删除"));
            }
        } else {
            ok = false;
        }
    }
    return ok;
}

bool StateStore::save()
{
    QDir().mkpath(root);
    SavedState diskState = state;
    for (QString &path : diskState.images) path = imagePathForSave(path, root);
    for (QString &path : diskState.collection) path = imagePathForSave(path, root);
    for (QString &path : diskState.favoriteImages) path = imagePathForSave(path, root);
    for (QString &path : diskState.recordingFavorites)
        path = imagePathForSave(path, root);

    const struct {
        const QString &path;
        QJsonObject object;
    } files[] = {
        { configFile_, StateJson::configToJson(diskState) },
        { textsFile_, StateJson::textsToJson(diskState) },
        { imagesFile_, StateJson::imagesToJson(diskState) },
        { recordingsFile_, StateJson::recordingsToJson(diskState) },
        { colorsFile_, StateJson::colorsToJson(diskState) }
    };
    bool ok = true;
    for (const auto &file : files) {
        if (!writeJsonObject(file.path, file.object)) {
            logError(QStringLiteral("无法写入 ") + file.path);
            ok = false;
        }
    }
    return ok;
}

bool StateStore::pruneColorHistory(bool saveNow)
{
    if (!state.autoClean) return true;
    bool changed = false;
    while (state.colorHistory.size() > state.colorHistoryLimit) {
        int victim = -1;
        for (int i = state.colorHistory.size() - 1; i >= 0; --i) {
            if (!state.colorHistory.at(i).favorite) {
                victim = i;
                break;
            }
        }
        if (victim < 0) victim = state.colorHistory.size() - 1;
        state.colorHistory.removeAt(victim);
        changed = true;
    }
    return changed && saveNow ? save() : true;
}

bool StateStore::addColorRecord(const QColor &color)
{
    if (!color.isValid()) return false;
    const QString hex = color.name(QColor::HexRgb).toUpper();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    ColorRecord record;
    for (int i = 0; i < state.colorHistory.size(); ++i) {
        if (state.colorHistory.at(i).hex.compare(hex, Qt::CaseInsensitive) == 0) {
            record = state.colorHistory.takeAt(i);
            break;
        }
    }
    if (record.hex.isEmpty()) {
        record.hex = hex;
        record.firstPickedUtc = now;
    }
    record.lastPickedUtc = now;
    state.colorHistory.prepend(record);
    pruneColorHistory(false);
    return save();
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
