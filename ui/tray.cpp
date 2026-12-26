#include "tray.h"

#include <QMenu>
#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QStyleFactory>

#include "state.h"
#include "themes.h"

namespace {
// 托盘菜单配色：不显示勾选图标，打开的功能用蓝色文字表示（深色用更醒目的亮蓝），
// indicator 宽度归零，所有菜单文字统一靠左对齐
QString menuStyle()
{
    const QString accent = Accent::strongHex();
    return QStringLiteral("QMenu{background:") + UiMode::pick("#FFFFFF", "#262B36")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F") + ";padding:6px;}"
        + "QMenu::item{padding:6px 14px 6px 12px;border-radius:6px;text-align:left;font-size:14px;color:"
        + UiMode::pick("#2A303A", "#DDE3EE") + ";}"
        + "QMenu::item:selected{background:" + Accent::softHex()
        + ";color:" + Accent::softTextHex() + ";}"
        + "QMenu::item:checked{color:" + accent + ";}"
        + "QMenu::item:selected:checked{background:" + Accent::softHex()
        + ";color:" + accent + ";}"
        + "QMenu::separator{height:1px;background:" + UiMode::pick("#EDF0F5", "#3A414F") + ";margin:5px 10px;}"
        + "QMenu::indicator{width:0;height:0;}";
}
}

TrayController::TrayController(StateStore *store, QObject *parent)
    : QObject(parent), store_(store)
{
    icon_ = new QSystemTrayIcon(this);
    icon_->setIcon(QIcon(QStringLiteral(":/app.ico")));
    icon_->setToolTip(tr("图绳 PicRope"));
    buildMenu();
    icon_->setContextMenu(menu_);
    connect(icon_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason r) {
                if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick)
                    emit toggleRequested();
            });
}

TrayController::~TrayController()
{
    icon_->hide();
}

void TrayController::show()
{
    icon_->show();
}

void TrayController::buildMenu()
{
    menu_ = new QMenu;
    // windows11 风格会忽略菜单 QSS 背景，换 Fusion 让深色配色真正生效
    menu_->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    menu_->setStyleSheet(menuStyle());
    actToggle_ = menu_->addAction(tr("显示/收起"), this, &TrayController::toggleRequested);

    menu_->addAction(tr("图片篮子…"), this, &TrayController::basketRequested);
    menu_->addAction(tr("文字笔记…"), this, &TrayController::textsRequested);
    menu_->addAction(tr("录屏胶卷…"), this, &TrayController::recordingsRequested);
    menu_->addAction(tr("取色记录…"), this, &TrayController::colorHistoryRequested);
    menu_->addSeparator();
    // 勾选 = 已开启“鼠标移到屏幕顶部自动弹出挂绳”，与设置界面同一份状态并持久化
    actEdge_ = menu_->addAction(tr("自动弹出挂绳"));
    actEdge_->setCheckable(true);
    connect(actEdge_, &QAction::toggled, this, [this](bool on){
        emit edgePopupChanged(on);
    });

    actClip_ = menu_->addAction(tr("剪贴板收集 · 图片"));
    actClip_->setCheckable(true);
    connect(actClip_, &QAction::toggled, this, &TrayController::collectClipboardChanged);

    actText_ = menu_->addAction(tr("剪贴板收集 · 文字"));
    actText_->setCheckable(true);
    connect(actText_, &QAction::toggled, this, &TrayController::collectTextClipboardChanged);

    actHang_ = menu_->addAction(tr("新图片自动上绳"));
    actHang_->setCheckable(true);
    connect(actHang_, &QAction::toggled, this, &TrayController::autoHangChanged);

    menu_->addSeparator();
    menu_->addAction(tr("设置…"), this, &TrayController::settingsRequested);

    QMenu *more = menu_->addMenu(tr("更多"));
    more->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    more->setStyleSheet(menuStyle());
    actCapture_ = more->addAction(tr("区域截图…"), this, &TrayController::captureRequested);
    actRecord_ = more->addAction(tr("开始录屏…"), this, &TrayController::recordRequested);
    more->addAction(tr("打开收集文件夹"), this, &TrayController::openFolderRequested);
    more->addAction(tr("全部取下（保留文件）"), this, &TrayController::clearShelfRequested);

    QMenu *tools = menu_->addMenu(tr("工具栏"));
    tools->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    tools->setStyleSheet(menuStyle());
    tools->addAction(tr("拼图"), this, &TrayController::collageRequested);
    tools->addAction(tr("取色器"), this, &TrayController::colorPickerRequested);

    menu_->addSeparator();
    menu_->addAction(tr("退出图绳"), this, &TrayController::exitRequested);

    refresh();
}

void TrayController::setRecording(bool recording)
{
    recording_ = recording;
    if (!actRecord_) return;
    actRecord_->setText(recording_ ? tr("停止录屏") : tr("开始录屏…"));
}

void TrayController::notify(const QString &title, const QString &message)
{
    if (!icon_) return;
    icon_->showMessage(title, message, QSystemTrayIcon::Information, 4000);
}

void TrayController::refreshUiMode()
{
    if (!menu_) return;
    menu_->setStyleSheet(menuStyle());
    const QList<QMenu *> subs = menu_->findChildren<QMenu *>();
    for (QMenu *m : subs) m->setStyleSheet(menuStyle());
}

void TrayController::refresh()
{
    if (!menu_) return;
    // 刷新时阻断信号，避免勾选状态回写触发 edgePopupChanged 形成回环
    const QSignalBlocker blockEdge(actEdge_);
    actClip_->setChecked(store_->state.collectClipboard);
    actText_->setChecked(store_->state.collectTextClipboard);
    actHang_->setChecked(store_->state.autoHang);
    actEdge_->setChecked(store_->state.edgePopup);   // 勾选 = 已开启自动弹出

    // 挂绳不挂图时，「新图片自动上绳」不可用；挂绳本身的显示/收起与顶部弹出不受影响
    if (actHang_) actHang_->setEnabled(store_->state.shelfEnabled);
}
