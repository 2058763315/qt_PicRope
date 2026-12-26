#include "app.h"

#include <QClipboard>
#include <QColor>
#include <QApplication>
#include <QFont>
#include <QGuiApplication>
#include <QScreen>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QDir>
#include <QProcess>
#include <QTimer>
#include <QStringList>

#include "state.h"
#include "gallery.h"
#include "texts.h"
#include "capture.h"
#include "recorder.h"
#include "shelf.h"
#include "sidedock.h"
#include "launchdock.h"
#include "panels.h"
#include "record.h"
#include "settings.h"
#include "screenshot.h"
#include "viewer.h"
#include "colorpicker.h"
#include "tray.h"
#include "updater.h"
#include "win32.h"
#include "clipboard.h"
#include "dialog.h"

AppController::AppController(StateStore *store, QObject *parent)
    : QObject(parent), store_(store)
{
    gallery_ = new Gallery(store_, this);
    texts_ = new TextCollection(store_, this);
    capture_ = new CapturePipeline(gallery_, Win32::screenshotsFolder(), this);
    shelf_ = new ShelfWindow(gallery_, store_);
    sideDock_ = new SideDock(store_);
    launchDock_ = new LaunchDock(store_);
    tray_ = new TrayController(store_, this);
    events_ = new SystemEvents(this);

    connectAll();
}

AppController::~AppController()
{
    stop();
}

bool AppController::start()
{
    if (running_) return true;

    // 收集管线
    capture_->start();

    // 托盘
    tray_->show();

    // 绳子：固定屏幕或跟随鼠标所在屏，滑入
    QRect shelfGeom = Win32::screenAt(Win32::cursorPos()).bounds;
    if (!store_->state.displayDevice.isEmpty())
        shelfGeom = Win32::screenByName(store_->state.displayDevice).bounds;
    shelf_->setScreenGeom(shelfGeom);
    shelf_->setHangImagesEnabled(store_->state.shelfEnabled);   // 关闭时不挂图，挂绳本身仍可唤醒
    shelf_->setEdgePopupEnabled(store_->state.edgePopup);       // 沿用上次的顶部自动弹出设置
    shelf_->slideIn(3500);

    // 启动后空闲时预热面板（图片篮子 / 文字笔记），首次打开不再卡顿
    QTimer::singleShot(400, this, [this]{ ensurePanels(); });

    // 自动检查更新：静默请求 GitHub 最新发行版，有新版则下载安装包并拉起安装
    if (store_->state.autoCheckUpdate) {
        QTimer::singleShot(4000, this, [this]{
            if (updater_) return;
            updater_ = new UpdateChecker(this);

            connect(updater_, &UpdateChecker::updateAvailable, this,
                    [this](const QString &version, const QUrl &setupUrl, const QUrl &pageUrl){
                if (setupUrl.isEmpty()) {
                    if (!pageUrl.isEmpty()) QDesktopServices::openUrl(pageUrl);
                    return;
                }

                // 先询问用户，同意后才下载并安装
                QMessageBox box(QMessageBox::Question, tr("发现新版本"),
                                tr("检测到新版本 %1，是否下载并自动安装？").arg(version),
                                QMessageBox::Yes | QMessageBox::No);
                box.setWindowFlag(Qt::WindowStaysOnTopHint, true);
                box.setDefaultButton(QMessageBox::Yes);
                box.setInformativeText(
                    tr("下载完成后会自动启动安装程序，安装期间本软件将退出。"));
                if (box.exec() != QMessageBox::Yes) {
                    store_->logError(QStringLiteral("自动更新：用户取消下载"));
                    return;
                }

                store_->logError(QStringLiteral("自动更新：开始下载安装包"));
                updater_->download(setupUrl);
            });
            connect(updater_, &UpdateChecker::downloadFinished, this,
                    [this](const QString &path){
                store_->logError(QStringLiteral("自动更新：下载完成，启动安装程序"));
                if (!QProcess::startDetached(path)) {
                    store_->logError(QStringLiteral("自动更新：安装程序启动失败 ") + path);
                    return;
                }
                stop();
                QCoreApplication::quit();
            });
            connect(updater_, &UpdateChecker::failed, this, [this](const QString &msg){
                store_->logError(QStringLiteral("自动更新：") + msg);
            });
            updater_->checkLatest();
        });
    }

    // 全局热键：等事件循环启动后再注册（更稳），并记录 Windows 错误码
    QTimer::singleShot(0, this, [this]{
        const QString toggle = store_->state.toggleHotkey.trimmed();
        if (toggle.isEmpty()) activeHotkey_.clear();
        else if (!events_->registerToggleHotkey(toggle))
            store_->logError(QStringLiteral("%1 热键注册失败（错误码 %2），可能已被其它程序占用")
                             .arg(toggle).arg(events_->lastError()));
        else activeHotkey_ = toggle;

        const QString capture = store_->state.captureHotkey.trimmed();
        if (capture.isEmpty()) activeCaptureHotkey_.clear();
        else if (!events_->registerCaptureHotkey(capture))
            store_->logError(QStringLiteral("%1 截图热键注册失败（错误码 %2），可能已被其它程序占用")
                             .arg(capture).arg(events_->lastError()));
        else activeCaptureHotkey_ = capture;

        const QString record = store_->state.recordHotkey.trimmed();
        if (record.isEmpty()) activeRecordHotkey_.clear();
        else if (!events_->registerRecordHotkey(record))
            store_->logError(QStringLiteral("%1 录屏热键注册失败（错误码 %2），可能已被其它程序占用")
                             .arg(record).arg(events_->lastError()));
        else activeRecordHotkey_ = record;

        const QString picker = store_->state.pickerHotkey.trimmed();
        if (picker.isEmpty()) activePickerHotkey_.clear();
        else if (!events_->registerPickerHotkey(picker))
            store_->logError(QStringLiteral("%1 取色器热键注册失败（错误码 %2），可能已被其它程序占用")
                             .arg(picker).arg(events_->lastError()));
        else activePickerHotkey_ = picker;
    });

    // 启动后低优先级预热贴画，首次打开贴图选择界面时直接命中缓存。
    QTimer::singleShot(0, this, []{ warmUpStickerAssets(); });

    running_ = true;
    return true;
}

void AppController::stop()
{
    if (!running_) return;
    running_ = false;
    if (shelf_) shelf_->forceHidden();
    if (sideDock_) { sideDock_->forceHidden(); sideDock_->deleteLater(); sideDock_ = nullptr; }
    if (launchDock_) { launchDock_->forceHidden(); launchDock_->deleteLater(); launchDock_ = nullptr; }
    events_->unregisterToggleHotkey();
    events_->unregisterCaptureHotkey();
    events_->unregisterRecordHotkey();
    events_->unregisterPickerHotkey();
    if (recorder_) {
        recorder_->requestStop();
        recorder_->wait(5000);
    }
    cleanupRecording();
    if (recordOverlay_) { recordOverlay_->close(); recordOverlay_ = nullptr; }
    if (colorPicker_) { colorPicker_->close(); colorPicker_->deleteLater(); colorPicker_ = nullptr; }
    if (colorResult_) { colorResult_->close(); colorResult_->deleteLater(); colorResult_ = nullptr; }
    if (screenshot_) { screenshot_->close(); screenshot_ = nullptr; }
    if (basket_) { basket_->hide(); basket_->deleteLater(); basket_ = nullptr; }
    if (textsWin_) { textsWin_->hide(); textsWin_->deleteLater(); textsWin_ = nullptr; }
    if (recordingsWin_) { recordingsWin_->hide(); recordingsWin_->deleteLater(); recordingsWin_ = nullptr; }
    if (collageWin_) { collageWin_->hide(); collageWin_->deleteLater(); collageWin_ = nullptr; }
    if (settings_) { settings_->hide(); settings_->deleteLater(); settings_ = nullptr; }
    if (viewer_) { viewer_->hide(); viewer_->deleteLater(); viewer_ = nullptr; }
}

void AppController::connectAll()
{
    // 剪贴板监听（图片 + 文字）
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged,
            this, &AppController::onClipboardChanged);

    // 收集到新图 → 刷新绳子
    connect(gallery_, &Gallery::changed, this, [this]{
        if (shelf_) shelf_->rebuild();
    });
    connect(texts_, &TextCollection::changed, this, [this]{
        if (shelf_) shelf_->refreshBadges();
    });
    // 收集变化后按「自动清理」上限裁剪（超出时移除最早的内容）
    connect(gallery_, &Gallery::changed, this, &AppController::enforceLimits);
    connect(texts_, &TextCollection::changed, this, &AppController::enforceLimits);
    connect(capture_, &CapturePipeline::arrived, this, [this](const QString &, bool){
        if (shelf_ && store_->state.shelfEnabled) shelf_->slideIn(2200);
    });

    // 侧边快捷菜单：所有快捷入口集中在这里
    if (sideDock_) {
        connect(sideDock_, &SideDock::basketRequested, this, &AppController::onBasket);
        connect(sideDock_, &SideDock::textsRequested, this, &AppController::onTexts);
        connect(sideDock_, &SideDock::recordingsRequested, this, &AppController::onRecordings);
        connect(sideDock_, &SideDock::colorHistoryRequested, this, &AppController::onColorHistory);
        connect(sideDock_, &SideDock::collageRequested, this, &AppController::onCollage);
        connect(sideDock_, &SideDock::settingsRequested, this, &AppController::onSettings);
        connect(sideDock_, &SideDock::captureRequested, this, &AppController::onCaptureShortcut);
        connect(sideDock_, &SideDock::recordRequested, this, &AppController::onRecordShortcut);
        connect(sideDock_, &SideDock::colorPickerRequested, this, &AppController::onColorPicker);
    }

    // 卡片动作
    connect(shelf_, &ShelfWindow::copyRequested, this, &AppController::onCopy);
    connect(shelf_, &ShelfWindow::openRequested, this, &AppController::onOpen);
    connect(shelf_, &ShelfWindow::editRequested, this, &AppController::onEdit);
    connect(shelf_, &ShelfWindow::trashRequested, this, &AppController::onTrash);
    connect(shelf_, &ShelfWindow::saveRequested, this, &AppController::onSave);
    connect(shelf_, &ShelfWindow::locateRequested, this, &AppController::onLocate);
    connect(shelf_, &ShelfWindow::basketRequested, this, &AppController::onBasket);
    connect(shelf_, &ShelfWindow::textsRequested, this, &AppController::onTexts);
    connect(shelf_, &ShelfWindow::recordingsRequested, this, &AppController::onRecordings);
    connect(shelf_, &ShelfWindow::colorHistoryRequested, this, &AppController::onColorHistory);
    connect(shelf_, &ShelfWindow::captureRequested, this, &AppController::onCaptureShortcut);
    connect(shelf_, &ShelfWindow::recordRequested, this, &AppController::onRecordShortcut);
    connect(shelf_, &ShelfWindow::colorPickerRequested, this, &AppController::onColorPicker);
    connect(shelf_, &ShelfWindow::settingsRequested, this, &AppController::onSettings);
    // 快捷键
    connect(events_, &SystemEvents::toggleRequested, this, [this]{
        if (shelf_) shelf_->toggleShelf();
    });
    connect(events_, &SystemEvents::captureRequested,
            this, &AppController::onCaptureShortcut);
    connect(events_, &SystemEvents::recordRequested,
            this, &AppController::onRecordShortcut);
    connect(events_, &SystemEvents::pickerRequested, this, &AppController::onColorPicker);

    // 托盘
    connect(tray_, &TrayController::toggleRequested, this, [this]{
        if (shelf_) shelf_->toggleShelf();
    });
    connect(tray_, &TrayController::basketRequested, this, &AppController::onBasket);
    connect(tray_, &TrayController::textsRequested, this, &AppController::onTexts);
    connect(tray_, &TrayController::recordingsRequested, this, &AppController::onRecordings);
    connect(tray_, &TrayController::colorHistoryRequested, this, &AppController::onColorHistory);
    connect(tray_, &TrayController::edgePopupChanged, this, [this](bool enabled){
        if (shelf_) shelf_->setEdgePopupEnabled(enabled);
        store_->state.edgePopup = enabled;
        store_->save();
        tray_->refresh();
        // 设置界面正开着时同步勾选状态，避免两边显示不一致
        if (settings_) settings_->syncFromState();
    });
    connect(tray_, &TrayController::collectClipboardChanged, this, [this](bool on){
        capture_->setCollectClipboard(on);
        if (settings_) settings_->syncFromState();
    });
    connect(tray_, &TrayController::collectTextClipboardChanged, this, [this](bool on){
        texts_->setCollectClipboard(on);
        if (settings_) settings_->syncFromState();
    });
    connect(tray_, &TrayController::autoHangChanged, this, [this](bool on){
        capture_->setAutoHang(on);
        if (settings_) settings_->syncFromState();
    });
    connect(tray_, &TrayController::settingsRequested, this, &AppController::onSettings);
    connect(tray_, &TrayController::captureRequested, this, &AppController::onCaptureShortcut);
    connect(tray_, &TrayController::recordRequested, this, &AppController::onRecordShortcut);
    connect(tray_, &TrayController::colorPickerRequested, this, &AppController::onColorPicker);
    connect(tray_, &TrayController::collageRequested, this, &AppController::onCollage);
    connect(tray_, &TrayController::openFolderRequested, this, [this]{
        QDir().mkpath(store_->inbox);
        QDesktopServices::openUrl(QUrl::fromLocalFile(store_->inbox));
    });
    connect(tray_, &TrayController::clearShelfRequested, this, [this]{
        gallery_->clear();   // 仅取下，保留文件
    });
    connect(tray_, &TrayController::exitRequested, this, [this]{
        stop();
        QCoreApplication::quit();
    });
}

void AppController::onClipboardChanged()
{
    capture_->clipboardChanged();
    if (!texts_->collectClipboard()) return;
    if (Clip::hasOwnFormat()) return;
    if (Clip::isImageContent()) return;      // 交给图片收集
    const QString text = Clip::readText();
    if (!text.trimmed().isEmpty()) texts_->add(text);
}

void AppController::onCopy(CaptureItem *item)
{
    QImage full(item->path);
    if (full.isNull() && !item->image.thumbnail.isNull())
        full = item->image.thumbnail.toImage();
    if (!full.isNull()) Clip::writeImage(item->path, full);
}

void AppController::onOpen(CaptureItem *item)
{
    // 内置查看器：同目录图片可左右切换；首次使用时创建，之后复用
    ensureViewer()->openFile(item->path);
}

ImageViewer *AppController::ensureViewer()
{
    if (!viewer_) {
        viewer_ = new ImageViewer(store_);
        connect(viewer_, &ImageViewer::imageModified, this, [this](const QString &path){
            Gallery::ItemPtr ptr = gallery_->byPath(path);
            if (!ptr) return;
            gallery_->refresh(ptr.data());
            gallery_->notifyChanged();
        });
    }
    return viewer_;
}

void AppController::onEdit(CaptureItem *item)
{
    // 内置图片编辑器：后续迭代提供，当前先交给系统默认编辑器
    QDesktopServices::openUrl(QUrl::fromLocalFile(item->path));
}

void AppController::onCopyPaths(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    const QString path = paths.first();
    QImage full(path);
    if (full.isNull()) {
        Gallery::ItemPtr ptr = gallery_->byPath(path);
        if (ptr && !ptr->image.thumbnail.isNull())
            full = ptr->image.thumbnail.toImage();
    }
    if (!full.isNull()) Clip::writeImage(path, full);
}

void AppController::onEditPaths(const QStringList &paths)
{
    for (const QString &p : paths)
        if (!p.isEmpty())
            QDesktopServices::openUrl(QUrl::fromLocalFile(p));
}

void AppController::onTrash(CaptureItem *item)
{
    if (!item) return;
    const QString path = item->path;
    // 收件夹里的副本才移入回收站；外部截图只移除记录，保留原文件
    const bool ownCopy = QFileInfo(path).absoluteDir().absolutePath().compare(
        QDir(store_->inbox).absolutePath(), Qt::CaseInsensitive) == 0;
    gallery_->forget(item);
    if (ownCopy) QFile::moveToTrash(path);
}

void AppController::enforceLimits()
{
    if (!store_->state.autoClean || trimming_) return;
    trimming_ = true;

    auto isOwnCopy = [this](const QString &path){
        return QFileInfo(path).absoluteDir().absolutePath().compare(
            QDir(store_->inbox).absolutePath(), Qt::CaseInsensitive) == 0;
    };

    // 图片：上限统计挂绳与篮子的全部图片。超出时优先删除最早的未收藏图片，
    // 收藏内容作为最后删除项（只有全部都是收藏时才从最早的收藏开始删）
    auto pickImageVictim = [this]() -> Gallery::ItemPtr {
        Gallery::ItemPtr favoriteFallback;
        for (const Gallery::ItemPtr &item : gallery_->collected) {
            if (!gallery_->isFavorite(item->path)) return item;
            if (!favoriteFallback) favoriteFallback = item;
        }
        return favoriteFallback;
    };
    while (gallery_->collected.size() > store_->state.imageLimit) {
        const Gallery::ItemPtr victim = pickImageVictim();
        if (!victim) break;
        const QString path = victim->path;
        gallery_->forget(victim.data());   // 同时会清理该图片的收藏记录
        if (isOwnCopy(path)) QFile::moveToTrash(path);
    }

    // 文字：新条目插入头部，末尾最旧；同样先删最旧的未收藏，收藏最后才删
    auto pickTextVictim = [this]() -> TextItem * {
        QVector<TextItem> &items = texts_->items();
        TextItem *favoriteFallback = nullptr;
        for (int i = items.size() - 1; i >= 0; --i) {
            if (!items.at(i).favorite) return &items[i];
            if (!favoriteFallback) favoriteFallback = &items[i];
        }
        return favoriteFallback;
    };
    while (texts_->items().size() > store_->state.textLimit) {
        TextItem *victim = pickTextVictim();
        if (!victim) break;
        texts_->remove(victim);
    }

    // 取色记录：新颜色在顶部，末尾最旧；先删未收藏，收藏项最后删。
    const int colorsBefore = store_->state.colorHistory.size();
    store_->pruneColorHistory(false);
    if (store_->state.colorHistory.size() != colorsBefore) {
        store_->save();
        if (colorHistoryWin_ && colorHistoryWin_->isVisible())
            colorHistoryWin_->refresh();
        if (shelf_) shelf_->refreshBadges();
    }

    // 录屏胶卷：按修改时间从旧到新，先删未收藏的，收藏的最后删
    {
        QString folder = store_->state.recordFolder;
        if (folder.isEmpty()) folder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
        QDir dir(folder);
        QStringList names = dir.entryList(QStringList() << QStringLiteral("*.mp4"),
                                          QDir::Files, QDir::Time | QDir::Reversed);
        bool favoritesChanged = false;
        bool removedAny = false;
        while (names.size() > store_->state.recordLimit) {
            int pick = -1;
            for (int i = 0; i < names.size(); ++i) {
                const QString path = dir.absoluteFilePath(names.at(i));
                if (!store_->state.recordingFavorites.contains(path)) { pick = i; break; }
            }
            if (pick < 0) pick = 0;   // 全部已收藏时删最旧的收藏项
            const QString path = dir.absoluteFilePath(names.takeAt(pick));
            QFile::moveToTrash(path);
            if (store_->state.recordingFavorites.removeAll(path) > 0) favoritesChanged = true;
            removedAny = true;
        }
        if (favoritesChanged) store_->save();
        if (removedAny) {
            if (recordingsWin_) recordingsWin_->refresh();
            if (shelf_) shelf_->refreshBadges();
        }
    }

    trimming_ = false;
}

void AppController::onSave(CaptureItem *item)
{
    const QString dest = AppDialog::getSaveFileName(
        nullptr, tr("保存图片副本"),
        QFileInfo(item->path).fileName(),
        tr("图片 (*.png *.jpg *.jpeg *.bmp);;所有文件 (*)"));
    if (dest.isEmpty()) return;
    QFile::copy(item->path, dest);
}

void AppController::onLocate(CaptureItem *item)
{
    QProcess::startDetached(QStringLiteral("explorer.exe"),
                            { QStringLiteral("/select,"),
                              QDir::toNativeSeparators(QFileInfo(item->path).absoluteFilePath()) });
}

void AppController::onBasket()
{
    ensurePanels();
    basket_->refresh();
    showPanelBesideDock(basket_);
}

void AppController::onTexts()
{
    ensurePanels();
    textsWin_->refresh();
    showPanelBesideDock(textsWin_);
}

void AppController::onRecordings()
{
    ensurePanels();
    recordingsWin_->refresh();
    showPanelBesideDock(recordingsWin_);
}

void AppController::onColorHistory()
{
    ensurePanels();
    colorHistoryWin_->refresh();
    showPanelBesideDock(colorHistoryWin_);
}

void AppController::onCollage()
{
    ensurePanels();
    collageWin_->refresh();
    showPanelBesideDock(collageWin_);
}

void AppController::onColorPicker()
{
    if (colorPicker_ && colorPicker_->isVisible()) return;
    resumeColorResult_ = colorResult_ && colorResult_->isVisible();
    if (resumeColorResult_) colorResult_->hide();
    if (!colorPicker_) {
        colorPicker_ = new ColorPickerOverlay;
        connect(colorPicker_, &ColorPickerOverlay::colorPicked, this,
                [this](const QColor &color, const QPoint &globalPos){
            resumeColorResult_ = false;
            store_->addColorRecord(color);
            if (colorHistoryWin_ && colorHistoryWin_->isVisible())
                colorHistoryWin_->refresh();
            if (shelf_) shelf_->refreshBadges();
            if (!colorResult_) {
                colorResult_ = new ColorPickerResult;
                connect(colorResult_, &ColorPickerResult::closed, this, [this]{
                    if (shelf_) shelf_->slideIn(600);
                });
                connect(colorResult_, &ColorPickerResult::valueCopied,
                        this, [this](const QString &value){
                    if (texts_) texts_->add(value);
                });
            }
            colorResult_->showColor(color, globalPos);
        });
        connect(colorPicker_, &ColorPickerOverlay::cancelled, this, [this]{
            if (resumeColorResult_ && colorResult_) colorResult_->reopen();
            resumeColorResult_ = false;
            if (shelf_) shelf_->slideIn(600);
        });
    }
    if (shelf_) shelf_->forceHidden();
    QTimer::singleShot(80, this, [this]{
        if (colorPicker_) colorPicker_->start();
    });
}

// 设置界面：仅从托盘右键菜单打开，显示在屏幕正中间
void AppController::onSettings()
{
    if (!settings_) {
        settings_ = new SettingsDialog(store_);
        connect(settings_, &SettingsDialog::appearanceModeChanged,
                this, &AppController::applyAppearanceMode);
        // 主题色：设置窗口自行局部刷新，这里只刷新其它窗口，避免拖动滑块时重建面板
        connect(settings_, &SettingsDialog::accentChanged, this, [this]{
            if (shelf_) shelf_->refreshUiMode();
            if (sideDock_) sideDock_->refreshUiMode();
            if (launchDock_) launchDock_->refreshUiMode();
            if (basket_) basket_->refreshUiMode();
            if (textsWin_) textsWin_->refreshUiMode();
            if (recordingsWin_) recordingsWin_->refreshUiMode();
            if (colorHistoryWin_) colorHistoryWin_->refreshUiMode();
            if (collageWin_) collageWin_->refreshUiMode();
            if (tray_) tray_->refreshUiMode();
        });
        connect(settings_, &SettingsDialog::themeSelected,
                this, &AppController::applyTheme);
        // 自动清理：用户确认立即清理时按上限裁剪现有内容
        connect(settings_, &SettingsDialog::cleanupRequested,
                this, &AppController::enforceLimits);
        // 清除无关视频 / 清空录屏胶卷后刷新录屏胶卷与挂绳角标
        connect(settings_, &SettingsDialog::recordingsChanged, this, [this]{
            if (recordingsWin_) recordingsWin_->refresh();
            if (shelf_) shelf_->refreshBadges();
        });
        connect(settings_, &SettingsDialog::clearImagesRequested, this, [this]{
            QStringList ownCopies;
            for (const Gallery::ItemPtr &item : gallery_->collected) {
                const QString path = item->path;
                if (QFileInfo(path).absoluteDir().absolutePath().compare(
                        QDir(store_->inbox).absolutePath(), Qt::CaseInsensitive) == 0)
                    ownCopies.append(path);
            }
            gallery_->clearAll();
            for (const QString &path : ownCopies) QFile::moveToTrash(path);
        });
        connect(settings_, &SettingsDialog::clearTextsRequested, this, [this]{
            texts_->clear();
        });
        connect(settings_, &SettingsDialog::clearColorHistoryRequested, this, [this]{
            store_->state.colorHistory.clear();
            store_->save();
            if (colorHistoryWin_ && colorHistoryWin_->isVisible())
                colorHistoryWin_->refresh();
            if (shelf_) shelf_->refreshBadges();
        });
        // 设置界面的顶部自动弹出与托盘菜单同一份状态，改动后同步两边
        connect(settings_, &SettingsDialog::shelfEnabledChanged, this, [this](bool on){
            store_->state.shelfEnabled = on;
            if (!on) {
                // 关闭挂绳时：自动上绳与悬停预览一并关闭，并取下挂绳上的全部图片
                // （图片篮子记录保留）
                store_->state.autoHang = false;
                store_->state.hoverPreview = false;
                if (capture_) capture_->setAutoHang(false);
                if (shelf_) shelf_->setHoverPreviewEnabled(false);
                if (gallery_) gallery_->clear();
            }
            store_->save();
            applyHangImages(on);
            if (basket_) basket_->refresh();   // 同步篮子「挂上/取下绳子」的可用状态
            if (tray_) tray_->refresh();
            if (settings_) settings_->syncFromState();
        });
        connect(settings_, &SettingsDialog::hoverPreviewChanged, this, [this](bool on){
            if (shelf_) shelf_->setHoverPreviewEnabled(on);
        });
        connect(settings_, &SettingsDialog::edgePopupChanged, this, [this](bool enabled){
            if (shelf_) shelf_->setEdgePopupEnabled(enabled);
            store_->state.edgePopup = enabled;
            store_->save();
            tray_->refresh();
        });
        // 设置界面的收集开关 → 收集管线/文字库，同时刷新托盘勾选状态
        connect(settings_, &SettingsDialog::collectClipboardChanged, this, [this](bool on){
            capture_->setCollectClipboard(on);
            tray_->refresh();
        });
        connect(settings_, &SettingsDialog::collectTextClipboardChanged, this, [this](bool on){
            texts_->setCollectClipboard(on);
            tray_->refresh();
        });
        connect(settings_, &SettingsDialog::autoHangChanged, this, [this](bool on){
            capture_->setAutoHang(on);
            tray_->refresh();
        });
        // 快捷菜单显示项：立即同步到侧边快捷菜单
        connect(settings_, &SettingsDialog::ropeMenuChanged, this, [this]{
            if (shelf_) shelf_->refreshMenuButtons();
            if (sideDock_) sideDock_->refreshMenuButtons();
        });
        connect(settings_, &SettingsDialog::sideDockShowDelayChanged, this, [this](int ms){
            store_->state.sideDockShowDelayMs = ms;
            store_->save();
        });
        connect(settings_, &SettingsDialog::sideDockHideDelayChanged, this, [this](int ms){
            store_->state.sideDockHideDelayMs = ms;
            store_->save();
        });
        connect(settings_, &SettingsDialog::sideDockSideChanged, this, [this](int side){
            store_->state.sideDockSide = side;
            store_->save();
        });
        connect(settings_, &SettingsDialog::launchDockSideChanged, this, [this](int side){
            store_->state.launchDockSide = side;
            store_->save();
        });
        connect(settings_, &SettingsDialog::launchDockShowDelayChanged, this, [this](int ms){
            store_->state.launchDockShowDelayMs = ms;
            store_->save();
        });
        connect(settings_, &SettingsDialog::launchDockHideDelayChanged, this, [this](int ms){
            store_->state.launchDockHideDelayMs = ms;
            store_->save();
        });
        connect(settings_, &SettingsDialog::launchDockIconSizeChanged, this, [this](int level){
            store_->state.launchDockIconSize = level;
            store_->save();
            if (launchDock_) launchDock_->refreshShortcuts();
        });
        connect(settings_, &SettingsDialog::launchShortcutsChanged, this, [this]{
            store_->state.launchDockOrder.clear();
            store_->save();
            if (launchDock_) launchDock_->refreshShortcuts();
        });
        // 文字渲染：立即把 hinting / 抗锯齿策略应用到所有已建窗口
        connect(settings_, &SettingsDialog::textRenderingChanged,
                this, &AppController::applyTextRendering);
        // 卡片尺寸 / 不透明度 / 收起延迟：持久化并立即应用到挂绳
        connect(settings_, &SettingsDialog::cardSizeChanged, this, [this](int level){
            store_->state.cardSize = level;
            store_->save();
            if (shelf_) shelf_->setCardSize(level);
        });
        connect(settings_, &SettingsDialog::shelfOpacityChanged, this, [this](int pct){
            store_->state.shelfOpacity = pct;
            store_->save();
            if (shelf_) shelf_->setOpacityPercent(pct);
        });
        connect(settings_, &SettingsDialog::hideDelayChanged, this, [this](int ms){
            store_->state.hideDelayMs = ms;
            store_->save();
            if (shelf_) shelf_->setHideDelay(ms);
        });
        connect(settings_, &SettingsDialog::showDelayChanged, this, [this](int ms){
            store_->state.showDelayMs = ms;
            store_->save();
            if (shelf_) shelf_->setShowDelay(ms);
        });
        // 显示/收起挂绳的全局热键：重新注册；失败（多半被别的程序占用）则回滚
        connect(settings_, &SettingsDialog::toggleHotkeyChanged, this, [this](const QString &seq){
            if (seq.trimmed().isEmpty()) {
                events_->unregisterToggleHotkey();
                activeHotkey_.clear();
                return;
            }
            if (events_->registerToggleHotkey(seq)) {
                activeHotkey_ = seq;
                return;
            }
            QMessageBox::warning(nullptr, tr("快捷键"),
                tr("快捷键 %1 注册失败，可能已被其它程序占用。").arg(seq));
            // 回滚到上一个可用热键，避免设置里显示成功、实际却唤不出挂绳
            store_->state.toggleHotkey = activeHotkey_;
            store_->save();
            if (activeHotkey_.isEmpty()) events_->unregisterToggleHotkey();
            else events_->registerToggleHotkey(activeHotkey_);
            if (settings_) settings_->syncFromState();
        });
        // 区域截图热键与挂绳热键独立注册，冲突或失败时恢复上一次可用值
        connect(settings_, &SettingsDialog::captureHotkeyChanged, this, [this](const QString &seq){
            if (seq.trimmed().isEmpty()) {
                events_->unregisterCaptureHotkey();
                activeCaptureHotkey_.clear();
                return;
            }
            if (events_->registerCaptureHotkey(seq)) {
                activeCaptureHotkey_ = seq;
                return;
            }
            QMessageBox::warning(nullptr, tr("快捷键"),
                tr("快捷键 %1 注册失败，可能已被其它程序占用。").arg(seq));
            store_->state.captureHotkey = activeCaptureHotkey_;
            store_->save();
            if (activeCaptureHotkey_.isEmpty()) events_->unregisterCaptureHotkey();
            else events_->registerCaptureHotkey(activeCaptureHotkey_);
            if (settings_) settings_->syncFromState();
        });
        // 录屏热键：与截图热键同一套注册 / 回滚逻辑
        connect(settings_, &SettingsDialog::recordHotkeyChanged, this, [this](const QString &seq){
            if (seq.trimmed().isEmpty()) {
                events_->unregisterRecordHotkey();
                activeRecordHotkey_.clear();
                return;
            }
            if (events_->registerRecordHotkey(seq)) {
                activeRecordHotkey_ = seq;
                return;
            }
            QMessageBox::warning(nullptr, tr("快捷键"),
                tr("快捷键 %1 注册失败，可能已被其它程序占用。").arg(seq));
            store_->state.recordHotkey = activeRecordHotkey_;
            store_->save();
            if (activeRecordHotkey_.isEmpty()) events_->unregisterRecordHotkey();
            else events_->registerRecordHotkey(activeRecordHotkey_);
            if (settings_) settings_->syncFromState();
        });
        // 取色器热键：支持清空；失败时回滚到上一个可用值
        connect(settings_, &SettingsDialog::pickerHotkeyChanged, this, [this](const QString &seq){
            if (seq.trimmed().isEmpty()) {
                events_->unregisterPickerHotkey();
                activePickerHotkey_.clear();
                return;
            }
            if (events_->registerPickerHotkey(seq)) {
                activePickerHotkey_ = seq;
                return;
            }
            QMessageBox::warning(nullptr, tr("快捷键"),
                tr("快捷键 %1 注册失败，可能已被其它程序占用。").arg(seq));
            store_->state.pickerHotkey = activePickerHotkey_;
            store_->save();
            if (activePickerHotkey_.isEmpty()) events_->unregisterPickerHotkey();
            else events_->registerPickerHotkey(activePickerHotkey_);
            if (settings_) settings_->syncFromState();
        });
    }
    settings_->showCentered();
}

// 明暗主题切换：不重启进程——设置窗口原地重建（其 QSS / 调色板在构造时生成），
// 其余窗口只刷新配色；自绘颜色本来就在 paintEvent 里读 UiMode，update 即可
void AppController::applyAppearanceMode(int mode)
{
    UiMode::setMode(mode);
    qApp->setStyleSheet(UiMode::messageBoxStyle());   // 弹窗配色同步

    const bool visible = settings_ && settings_->isVisible();
    QRect geo;
    int scroll = 0;
    int page = 0;
    if (settings_) {
        geo = settings_->geometry();
        scroll = settings_->scrollValue();
        page = settings_->currentPage();
        settings_->deleteLater();
        settings_ = nullptr;
    }

    if (shelf_) shelf_->refreshUiMode();
    if (sideDock_) sideDock_->refreshUiMode();
    if (launchDock_) launchDock_->refreshUiMode();
    if (basket_) basket_->refreshUiMode();
    if (textsWin_) textsWin_->refreshUiMode();
    if (recordingsWin_) recordingsWin_->refreshUiMode();
    if (colorHistoryWin_) colorHistoryWin_->refreshUiMode();
    if (collageWin_) collageWin_->refreshUiMode();
    if (tray_) tray_->refreshUiMode();

    if (visible) {
        onSettings();                       // 按新模式重建设置窗口并显示
        settings_->setGeometry(geo);        // 回到原位置，而不是重新居中
        settings_->setCurrentPage(page);    // 保留当前设置分区
        settings_->setScrollValue(scroll);  // 保留当前页滚动位置
    }
}

// 文字渲染：2 平滑（默认，无 hinting + 灰度抗锯齿）/ 1 清晰（全 hinting，笔画对齐像素）
void AppController::applyHangImages(bool on)
{
    if (shelf_) shelf_->setHangImagesEnabled(on);
}

void AppController::applyTextRendering()
{
    const int mode = store_->state.textRendering;
    auto tune = [mode](QFont f) {
        int strategy = f.styleStrategy();
        if (mode == 1) {
            // 清晰：全 hinting，保留默认抗锯齿
            f.setHintingPreference(QFont::PreferFullHinting);
            strategy &= ~QFont::NoSubpixelAntialias;
        } else {
            // 平滑：不做 hinting，改灰度抗锯齿，笔画更饱满
            f.setHintingPreference(QFont::PreferNoHinting);
            strategy |= QFont::NoSubpixelAntialias;
        }
        f.setStyleStrategy(QFont::StyleStrategy(strategy));
        return f;
    };
    // 先改应用默认字体：重启后新建的窗口才能继承同样的渲染方式，
    // 否则只对已存在的窗口生效，新窗口又回到系统默认（清晰）
    QApplication::setFont(tune(QApplication::font()));
    const QList<QWidget *> widgets = QApplication::allWidgets();
    for (QWidget *w : widgets) {
        w->setFont(tune(w->font()));   // 保留各控件原有字号，只改渲染方式
        w->update();
    }
}

void AppController::applyTheme(const QString &id)
{
    if (!shelf_ || shelf_->theme().id == id) return;
    shelf_->setTheme(LineTheme::byId(id));
    shelf_->rebuild();
}

// 提前创建两个面板（隐藏状态），把窗口创建与列表构建的开销挪到启动后，
// 避免第一次打开面板时出现卡顿
void AppController::ensurePanels()
{
    if (!basket_) {
        basket_ = new BasketWindow(gallery_, store_);
        connect(basket_, &BasketWindow::openRequested, this, [this](const QStringList &paths){
            if (paths.isEmpty()) return;
            ensureViewer()->openFile(paths.first());
        });
        connect(basket_, &BasketWindow::copyRequested, this, &AppController::onCopyPaths);
        connect(basket_, &BasketWindow::editRequested, this, &AppController::onEditPaths);
        connect(basket_, &BasketWindow::hangRequested, this, [this](const QStringList &paths){
            for (const QString &path : paths) {
                Gallery::ItemPtr ptr = gallery_->byPath(path);
                if (ptr) capture_->hang(ptr.data());
            }
        });
        connect(basket_, &BasketWindow::unhangRequested, this, [this](const QStringList &paths){
            QVector<CaptureItem *> targets;
            for (const QString &path : paths) {
                Gallery::ItemPtr ptr = gallery_->byPath(path);
                if (ptr) targets.append(ptr.data());
            }
            if (targets.isEmpty()) return;
            gallery_->removeMany(targets);   // 仅从绳子取下，保留收集记录
        });
        connect(basket_, &BasketWindow::deleteRequested, this, [this](const QStringList &paths){
            for (const QString &path : paths) {
                Gallery::ItemPtr ptr = gallery_->byPath(path);
                if (ptr) onTrash(ptr.data());
            }
        });
        connect(basket_, &BasketWindow::openFolderRequested, this, [this]{
            QDir().mkpath(store_->inbox);
            QDesktopServices::openUrl(QUrl::fromLocalFile(store_->inbox));
        });
        connect(basket_, &PanelWindow::hidden, this, &AppController::syncShelfHold);
        basket_->winId();          // 预创建原生窗口，消除首次显示的系统开销
    }
    if (!textsWin_) {
        textsWin_ = new TextsWindow(texts_, store_);
        connect(textsWin_, &PanelWindow::hidden, this, &AppController::syncShelfHold);
        textsWin_->winId();
    }
    if (!recordingsWin_) {
        recordingsWin_ = new RecordingsWindow(store_);
        connect(recordingsWin_, &RecordingsWindow::openRequested, this, [](const QStringList &paths){
            for (const QString &path : paths)
                if (!path.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });
        connect(recordingsWin_, &RecordingsWindow::locateRequested, this, [](const QString &path){
            QProcess::startDetached(QStringLiteral("explorer.exe"),
                { QStringLiteral("/select,"), QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()) });
        });
        connect(recordingsWin_, &RecordingsWindow::openFolderRequested, this, [this]{
            const QString folder = recordingsWin_ ? recordingsWin_->folderPath()
                                                  : QDir(store_->root).filePath(QStringLiteral("Recordings"));
            QDir().mkpath(folder);
            QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
        });
        connect(recordingsWin_, &RecordingsWindow::deleteRequested, this, [this](const QStringList &paths){
            bool favoritesChanged = false;
            for (const QString &path : paths) {
                if (path.isEmpty()) continue;
                QFile::moveToTrash(path);
                if (store_->state.recordingFavorites.removeAll(path) > 0)
                    favoritesChanged = true;
            }
            if (favoritesChanged) store_->save();
            if (recordingsWin_) recordingsWin_->refresh();
            if (shelf_) shelf_->refreshBadges();
        });
        connect(recordingsWin_, &PanelWindow::hidden, this, &AppController::syncShelfHold);
        recordingsWin_->winId();
    }
    if (!colorHistoryWin_) {
        colorHistoryWin_ = new ColorHistoryWindow(store_);
        connect(colorHistoryWin_, &ColorHistoryWindow::changed, this, [this]{
            if (shelf_) shelf_->refreshBadges();
        });
        connect(colorHistoryWin_, &PanelWindow::hidden, this, &AppController::syncShelfHold);
        colorHistoryWin_->winId();
    }
    if (!collageWin_) {
        collageWin_ = new CollageWindow(gallery_);
        connect(collageWin_, &CollageWindow::collageCaptureReady, this,
            [this](const QImage &image, const QByteArray &png, const QString &path,
                   const ImageContent &content){
                capture_->acceptPreparedCapture(image, png, path, content);   // 保存并自动挂上挂绳
            });
        connect(collageWin_, &PanelWindow::hidden, this, &AppController::syncShelfHold);
        collageWin_->winId();
    }
}

void AppController::showPanelBesideDock(PanelWindow *panel)
{
    if (!panel) return;

    // 同时只显示一个面板：切换到另一个时先隐藏
    if (basket_ && basket_ != panel) basket_->hide();
    if (textsWin_ && textsWin_ != panel) textsWin_->hide();
    if (recordingsWin_ && recordingsWin_ != panel) recordingsWin_->hide();
    if (colorHistoryWin_ && colorHistoryWin_ != panel) colorHistoryWin_->hide();
    if (collageWin_ && collageWin_ != panel) collageWin_->hide();

    // 以鼠标所在屏幕为基准：绳子恰好在该屏展开时贴在工具托板旁，
    // 否则在该屏右上角兜底，保证多屏下呼出的面板落在鼠标当前所在的屏幕
    QScreen *target = QGuiApplication::screenAt(Win32::cursorPos());
    if (!target) target = QGuiApplication::primaryScreen();
    const QRect wa = target ? target->availableGeometry() : QRect(0, 0, 1280, 800);

    QRect anchor;
    if (sideDock_ && sideDock_->isShownNow()) {
        const QRect dock = sideDock_->dockRect();
        if (!dock.isEmpty() && QGuiApplication::screenAt(dock.center()) == target)
            anchor = dock;
    }
    if (anchor.isEmpty() && launchDock_ && launchDock_->isShownNow()) {
        const QRect dock = launchDock_->dockRect();
        if (!dock.isEmpty() && QGuiApplication::screenAt(dock.center()) == target)
            anchor = dock;
    }
    if (anchor.isEmpty() && shelf_ && shelf_->isShownNow()) {
        const QRect dock = shelf_->toolDockRect();
        if (!dock.isEmpty() && QGuiApplication::screenAt(dock.center()) == target)
            anchor = dock;
    }
    if (anchor.isEmpty())
        anchor = QRect(wa.right() - 72, wa.top() + 48, 40, 120);

    panel->showPanel(anchor);
    syncShelfHold();
}

void AppController::syncShelfHold()
{
    // 挂绳与快捷菜单不再因软件内面板打开而保持展开：
    // 即使面板处于打开状态，也按各自的收起延时自动收回。
    if (shelf_) shelf_->setHoldOpen(false);
    if (sideDock_) sideDock_->setHoldOpen(false);
}

void AppController::onCaptureShortcut()
{
    if (screenshot_) {
        screenshot_->raise();
        screenshot_->activateWindow();
        return;
    }
    if (shelf_) shelf_->slideOut();
    if (sideDock_) sideDock_->forceHidden();
    if (launchDock_) launchDock_->forceHidden();
    // 等托盘菜单和挂绳收起动画结束后再抓取屏幕，避免把自身界面截进去
    QTimer::singleShot(220, this, [this]{
        if (!running_ || screenshot_) return;
        screenshot_ = new ScreenshotOverlay(store_);
        connect(screenshot_, &ScreenshotOverlay::captured, this, [this](const QImage &image){
            const QString path = capture_->acceptCapture(image);
            if (path.isEmpty())
                QMessageBox::warning(nullptr, tr("区域截图"), tr("截图保存失败，请检查数据目录是否可写。"));
        });
        connect(screenshot_, &QObject::destroyed, this, [this]{ screenshot_ = nullptr; });
        screenshot_->show();
        screenshot_->raise();
        screenshot_->activateWindow();
    });
}

// =====================================================================
//  录屏
// =====================================================================
void AppController::onRecordShortcut()
{
    // 录制中再按一次 = 停止；选区界面开着 = 置顶
    if (recorder_) {
        recorder_->requestStop();
        return;
    }
    if (recordOverlay_) {
        recordOverlay_->raise();
        recordOverlay_->activateWindow();
        return;
    }
    if (shelf_) shelf_->slideOut();
    if (sideDock_) sideDock_->forceHidden();
    if (launchDock_) launchDock_->forceHidden();
    // 等挂绳收起动画结束再抓桌面，避免把自身界面画进选区预览
    QTimer::singleShot(220, this, [this]{
        if (!running_ || recorder_ || recordOverlay_) return;
        recordOverlay_ = new RecordOverlay(store_);
        connect(recordOverlay_, &RecordOverlay::confirmed,
                this, &AppController::startRecording);
        connect(recordOverlay_, &QObject::destroyed, this, [this]{ recordOverlay_ = nullptr; });
        recordOverlay_->show();
        recordOverlay_->raise();
        recordOverlay_->activateWindow();
    });
}

void AppController::startRecording(const QRect &globalLogical, const QString &screenName)
{
    if (recorder_ || globalLogical.isEmpty()) return;

    QString folder = store_->state.recordFolder;
    if (folder.isEmpty()) folder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
    if (!QDir().mkpath(folder)) {
        QMessageBox::warning(nullptr, tr("录屏"),
                             tr("无法创建录像目录：%1").arg(folder));
        return;
    }

    RecordOptions options;
    const QString stamp = QDateTime::currentDateTime()
                              .toString(QStringLiteral("yyyyMMdd_HHmmss"));
    QString path = QDir(folder).filePath(tr("录屏_%1.mp4").arg(stamp));
    const QString base = path.left(path.size() - 4);
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = QStringLiteral("%1 (%2).mp4").arg(base).arg(i);
    options.outputPath = path;
    options.screenName = screenName;
    options.physicalRect = Win32::toPhysical(globalLogical, screenName);
    options.fps = store_->state.recordFps;
    options.quality = store_->state.recordQuality;
    options.drawCursor = store_->state.recordCursor;
    options.systemAudio = store_->state.recordSystemAudio;
    options.microphoneDeviceId = store_->state.recordMicEnabled
        ? (store_->state.recordMicDeviceId.isEmpty()
               ? QStringLiteral("default") : store_->state.recordMicDeviceId)
        : QString();
    if (options.physicalRect.isEmpty()) {
        QMessageBox::warning(nullptr, tr("录屏"), tr("无法确定录制区域，请重试。"));
        return;
    }

    recordRegion_ = globalLogical;
    recordCancelled_ = false;
    recorder_ = new Recorder(options, this);

    // 控制条与边框立刻出现，编码器 / 音频设备初始化完成后才开始计时，
    // 避免按下开始后长时间没有任何反馈
    recordFrame_ = new RecordFrame(recordRegion_);
    recordFrame_->show();
    recordBar_ = new RecordBar;
    recordBar_->placeFor(recordRegion_);
    connect(recordBar_, &RecordBar::stopRequested, this, [this]{
        if (recorder_) recorder_->requestStop();
    });
    connect(recordBar_, &RecordBar::cancelRequested, this, [this]{
        recordCancelled_ = true;
        if (recorder_) recorder_->requestStop();
    });
    connect(recordBar_, &RecordBar::pausedChanged, this, [this](bool paused){
        if (recorder_) recorder_->setPaused(paused);
    });
    recordBar_->show();
    if (tray_) tray_->setRecording(true);

    connect(recorder_, &Recorder::started, this, [this]{
        if (recordBar_) recordBar_->startClock();
    });

    connect(recorder_, &Recorder::warning, this,
            [this](const QString &message) mutable {
        store_->logError(QStringLiteral("录屏：") + message);
    });

    connect(recorder_, &Recorder::finished, this,
            [this](const QString &path, qint64, const QString &error){
        const bool cancelled = recordCancelled_;
        recordCancelled_ = false;
        cleanupRecording();
        if (cancelled) {
            // 取消录制：编码线程收尾后会留下文件，这里静默删掉，不保留产物也不弹系统通知
            if (!path.isEmpty()) QFile::remove(path);
            return;
        }
        if (!error.isEmpty()) {
            QMessageBox::warning(nullptr, tr("录屏"), tr("录制失败：%1").arg(error));
            return;
        }
        // 录制完成不弹系统通知；刷新录屏胶卷与挂绳角标，并按上限自动清理即可
        if (recordingsWin_ && recordingsWin_->isVisible()) recordingsWin_->refresh();
        if (shelf_) shelf_->refreshBadges();
        enforceLimits();
    });

    recorder_->start();
}

void AppController::cleanupRecording()
{
    if (recordBar_) {
        recordBar_->hide();
        recordBar_->deleteLater();
        recordBar_ = nullptr;
    }
    if (recordFrame_) {
        recordFrame_->hide();
        recordFrame_->deleteLater();
        recordFrame_ = nullptr;
    }
    if (recorder_) {
        recorder_->wait(3000);
        recorder_->deleteLater();
        recorder_ = nullptr;
    }
    if (tray_) tray_->setRecording(false);
}
