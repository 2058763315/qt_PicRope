#include "launchdock.h"

#include <QApplication>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

#include "state.h"
#include "themes.h"
#include "dialog.h"

namespace {

constexpr int kDockMargin = 8;
constexpr int kButtonSpacing = 4;

// 图标大小档位：小 / 中（默认）/ 大 / 超大；按钮格子随图标同步缩放
struct DockMetrics {
    int button = 40;
    int icon = 20;
};

DockMetrics dockMetrics(int level)
{
    switch (qBound(0, level, 3)) {
    case 0: return {32, 16};
    case 2: return {48, 26};
    case 3: return {56, 32};
    default: return {40, 20};
    }
}

QString buttonStyle()
{
    return QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:10px;}");
}

QIcon plusIcon(int iconSize)
{
    const QColor ink = UiMode::color("#3C4654", "#C9D2E2");
    const qreal dpr = 2.0;
    const qreal logical = qMax(8, iconSize);
    QPixmap pm(qRound(logical * dpr), qRound(logical * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal k = logical / 20.0;
    p.scale(k, k);
    p.setPen(QPen(ink, 3.4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(10, 4.5), QPointF(10, 15.5));
    p.drawLine(QPointF(4.5, 10), QPointF(15.5, 10));
    return QIcon(pm);
}

// 启动菜单按钮：自行绘制悬停/按下背景，避免窗口滑出到光标下方时漏掉悬停态；
// 支持长按后拖动（用于调整快捷方式顺序）。
class LaunchDockButton : public QToolButton
{
public:
    explicit LaunchDockButton(QWidget *parent = nullptr) : QToolButton(parent)
    {
        longPressTimer_ = new QTimer(this);
        longPressTimer_->setSingleShot(true);
        longPressTimer_->setInterval(420);
        connect(longPressTimer_, &QTimer::timeout, this, [this]{
            if (!pressed_ || longPressActive_) return;
            longPressActive_ = true;
            setDown(false);
            QToolTip::hideText();
            if (onLongPress) onLongPress(this);
        });
    }

    std::function<void(LaunchDockButton *)> onLongPress;
    std::function<void(LaunchDockButton *, const QPoint &)> onDragMove;
    std::function<void(LaunchDockButton *)> onDragEnd;

    void setHovered(bool on)
    {
        if (hovered_ == on) return;
        hovered_ = on;
        update();
    }

    void setDragging(bool on)
    {
        if (dragging_ == on) return;
        dragging_ = on;
        setCursor(on ? Qt::ClosedHandCursor : Qt::PointingHandCursor);
        update();
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        hovered_ = true;
        update();
        QToolButton::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        hovered_ = false;
        update();
        QToolButton::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            pressed_ = true;
            longPressActive_ = false;
            pressGlobal_ = event->globalPosition().toPoint();
            if (onLongPress) longPressTimer_->start();
        }
        QToolButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (longPressActive_) {
            if (onDragMove) onDragMove(this, event->globalPosition().toPoint());
            event->accept();
            return;
        }
        if (pressed_ && longPressTimer_->isActive()
            && (event->globalPosition().toPoint() - pressGlobal_).manhattanLength()
                   > QApplication::startDragDistance()) {
            longPressTimer_->stop();
        }
        QToolButton::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        pressed_ = false;
        longPressTimer_->stop();
        if (longPressActive_) {
            longPressActive_ = false;
            setDown(false);
            if (onDragEnd) onDragEnd(this);
            event->accept();
            return;   // 长按拖动结束后不再触发点击启动
        }
        QToolButton::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent *event) override
    {
        if (dragging_) {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(Accent::strong(), 1.6));
            p.setBrush(Accent::soft());
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        } else if (hovered_ || isDown()) {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(127, 127, 127, isDown() ? 76 : 46));
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        }
        QToolButton::paintEvent(event);
    }

private:
    QTimer *longPressTimer_ = nullptr;
    QPoint pressGlobal_;
    bool pressed_ = false;
    bool longPressActive_ = false;
    bool dragging_ = false;
    bool hovered_ = false;
};

QStringList localFiles(const QList<QUrl> &urls)
{
    QStringList files;
    for (const QUrl &url : urls) {
        if (!url.isLocalFile()) continue;
        const QString path = url.toLocalFile();
        const QFileInfo fi(path);
        if (fi.exists() && fi.isFile()) files.append(fi.absoluteFilePath());
    }
    return files;
}

// 快捷方式图标缓存：按路径 + 修改时间缓存，避免每次刷新都重新向系统取图标
QHash<QString, QIcon> &fileIconCache()
{
    static QHash<QString, QIcon> cache;
    return cache;
}

int maxDockHeight()
{
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) screen = QGuiApplication::primaryScreen();
    const int availHeight = screen ? screen->availableGeometry().height() : 900;
    return qMax(120, availHeight - 24);
}

} // namespace

LaunchDock::LaunchDock(StateStore *store, QWidget *parent)
    : QWidget(parent), store_(store)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setAcceptDrops(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(kDockMargin, kDockMargin, kDockMargin, kDockMargin);
    layout->setSpacing(kButtonSpacing);

    // 快捷方式网格：直接铺在窗口底色上，不再使用滚动区，避免背景色不一致
    gridHost_ = new QWidget(this);
    gridHost_->setObjectName(QStringLiteral("launchGrid"));
    gridHost_->setStyleSheet(QStringLiteral("QWidget#launchGrid{background:transparent;}"));
    grid_ = new QGridLayout(gridHost_);
    grid_->setContentsMargins(0, 0, 0, 0);
    grid_->setSpacing(kButtonSpacing);
    layout->addWidget(gridHost_);

    const DockMetrics initialMetrics = dockMetrics(store_ ? store_->state.launchDockIconSize : 1);
    addButton_ = new LaunchDockButton(this);
    addButton_->setAutoRaise(true);
    addButton_->setIconSize(QSize(initialMetrics.icon, initialMetrics.icon));
    addButton_->setFixedSize(initialMetrics.button, initialMetrics.button);
    addButton_->setCursor(Qt::PointingHandCursor);
    addButton_->setFocusPolicy(Qt::NoFocus);
    addButton_->setIcon(plusIcon(initialMetrics.icon));
    addButton_->setToolTip(tr("添加程序或快捷方式"));
    addButton_->setStyleSheet(buttonStyle());
    connect(addButton_, &QToolButton::clicked, this, &LaunchDock::chooseShortcuts);

    // 添加按钮固定在底部居中
    auto *addRow = new QHBoxLayout;
    addRow->setContentsMargins(0, 0, 0, 0);
    addRow->setSpacing(0);
    addRow->addWidget(addButton_, 0, Qt::AlignHCenter | Qt::AlignVCenter);
    layout->addLayout(addRow);

    watcher_ = new QFileSystemWatcher(this);
    watchTimer_ = new QTimer(this);
    watchTimer_->setSingleShot(true);
    watchTimer_->setInterval(120);
    connect(watchTimer_, &QTimer::timeout, this, &LaunchDock::refreshShortcuts);
    const QString dir = shortcutsDir();
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        watcher_->addPath(dir);
        connect(watcher_, &QFileSystemWatcher::directoryChanged, this,
                [this](const QString &){ if (watchTimer_) watchTimer_->start(); });
    }

    refreshShortcuts();

    anim_ = new QPropertyAnimation(this, "pos", this);
    anim_->setDuration(180);
    anim_->setEasingCurve(QEasingCurve::OutCubic);

    timer_ = new QTimer(this);
    timer_->setInterval(50);
    connect(timer_, &QTimer::timeout, this, &LaunchDock::tick);
    timer_->start();
}

QString LaunchDock::shortcutsDir() const
{
    return store_ ? store_->shortcuts : QString();
}

QRect LaunchDock::dockRect() const
{
    if (!shown_) return QRect();
    return QRect(mapToGlobal(QPoint(0, 0)), size());
}

void LaunchDock::forceHidden()
{
    if (anim_) anim_->stop();
    shown_ = false;
    awaySince_ = -1;
    dragActive_ = false;
    hide();
}

void LaunchDock::refreshUiMode()
{
    const DockMetrics m = dockMetrics(store_ ? store_->state.launchDockIconSize : 1);
    if (addButton_) {
        addButton_->setIconSize(QSize(m.icon, m.icon));
        addButton_->setFixedSize(m.button, m.button);
        addButton_->setIcon(plusIcon(m.icon));
        addButton_->setStyleSheet(buttonStyle());
    }
    for (QToolButton *btn : itemButtons_) {
        if (btn) btn->setStyleSheet(buttonStyle());
    }
    update();
}

void LaunchDock::refreshShortcuts()
{
    if (!store_ || !grid_ || !gridHost_ || !watcher_) return;
    if (reorderButton_) {
        saveOrder();
        if (auto *dockBtn = static_cast<LaunchDockButton *>(reorderButton_))
            dockBtn->setDragging(false);
        reorderButton_ = nullptr;
        reorderIndex_ = -1;
        holdOpen_ = false;
    }
    const QString dir = shortcutsDir();
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        if (!watcher_->directories().contains(dir)) watcher_->addPath(dir);
    }

    const QFileInfoList entries = QDir(dir).entryInfoList(
        QDir::Files | QDir::Readable, QDir::NoSort);
    QSet<QString> present;
    QHash<QString, QFileInfo> infoByPath;
    for (const QFileInfo &fi : entries) {
        const QString path = QDir::cleanPath(fi.absoluteFilePath());
        present.insert(path);
        infoByPath.insert(path, fi);
    }

    // 保留已有顺序；首次加载按上次保存的顺序恢复；新出现的文件按时间先后追加到末尾
    const QStringList oldOrdered = orderedPaths_;
    QStringList ordered;
    if (orderedPaths_.isEmpty() && !store_->state.launchDockOrder.isEmpty()) {
        QHash<QString, QString> byName;
        for (const QString &path : present)
            byName.insert(QFileInfo(path).fileName(), path);
        for (const QString &name : store_->state.launchDockOrder) {
            const QString path = byName.take(name);
            if (!path.isEmpty() && !ordered.contains(path)) ordered.append(path);
        }
    } else {
        for (const QString &path : orderedPaths_) {
            if (present.contains(path)) ordered.append(path);
        }
    }
    QStringList newcomers;
    for (const QString &path : present) {
        if (!ordered.contains(path)) newcomers.append(path);
    }
    std::sort(newcomers.begin(), newcomers.end(), [&](const QString &a, const QString &b){
        const QFileInfo &ia = infoByPath.value(a);
        const QFileInfo &ib = infoByPath.value(b);
        const QDateTime ta = ia.lastModified();
        const QDateTime tb = ib.lastModified();
        if (ta != tb) return ta < tb;
        return QString::compare(ia.fileName(), ib.fileName(), Qt::CaseInsensitive) < 0;
    });
    ordered.append(newcomers);
    orderedPaths_ = ordered;
    if (orderedPaths_ != oldOrdered) saveOrder();

    const DockMetrics m = dockMetrics(store_->state.launchDockIconSize);
    if (addButton_) {
        addButton_->setIconSize(QSize(m.icon, m.icon));
        addButton_->setFixedSize(m.button, m.button);
        addButton_->setIcon(plusIcon(m.icon));
    }

    // 内容未变化时跳过重建，避免拖放文件 / 目录监听重复刷新导致卡顿
    QString signature = QString::number(store_->state.launchDockIconSize);
    for (const QString &path : orderedPaths_) {
        const QFileInfo fi = infoByPath.value(path);
        signature += QLatin1Char('|') + fi.fileName() + QLatin1Char('@')
            + QString::number(fi.lastModified().toMSecsSinceEpoch());
    }
    if (signature == lastSignature_ && itemButtons_.size() == orderedPaths_.size()) {
        updateDockSize();
        return;
    }
    lastSignature_ = signature;

    // 按屏幕可用高度计算每列最多放几个；一列放不下就向右扩充新列
    const int maxHeight = maxDockHeight();
    const int itemAreaMax = maxHeight - 2 * kDockMargin - m.button - kButtonSpacing;
    const int maxRows = qMax(1, (itemAreaMax + kButtonSpacing) / (m.button + kButtonSpacing));
    buttonSize_ = m.button;
    rowsPerColumn_ = maxRows;
    const int count = orderedPaths_.size();
    const int rows = count > 0 ? qMin(count, maxRows) : 0;
    const int cols = count > 0 ? (count + maxRows - 1) / maxRows : 1;

    for (QToolButton *btn : itemButtons_) {
        if (!btn) continue;
        grid_->removeWidget(btn);
        delete btn;
    }
    itemButtons_.clear();

    QFileIconProvider iconProvider;
    QHash<QString, QIcon> &iconCache = fileIconCache();
    if (iconCache.size() > 512) iconCache.clear();
    for (int i = 0; i < count; ++i) {
        const QString &path = orderedPaths_.at(i);
        const QFileInfo fi(path);
        auto *btn = new LaunchDockButton(gridHost_);
        btn->setAutoRaise(true);
        btn->setIconSize(QSize(m.icon, m.icon));
        btn->setFixedSize(m.button, m.button);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        const QString iconKey = path + QLatin1Char('|')
            + QString::number(fi.lastModified().toMSecsSinceEpoch());
        QIcon icon = iconCache.value(iconKey);
        if (icon.isNull()) {
            icon = iconProvider.icon(fi);
            if (icon.isNull()) icon = style()->standardIcon(QStyle::SP_FileIcon);
            iconCache.insert(iconKey, icon);
        }
        btn->setIcon(icon);
        const QString name = fi.completeBaseName().isEmpty()
            ? fi.fileName() : fi.completeBaseName();
        btn->setToolTip(name);
        btn->setStyleSheet(buttonStyle());
        connect(btn, &QToolButton::clicked, this, [this, path]{
            hideDock();
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });
        btn->onLongPress = [this, btn](LaunchDockButton *){ beginReorder(btn); };
        btn->onDragMove = [this](LaunchDockButton *, const QPoint &globalPos){
            updateReorder(globalPos);
        };
        btn->onDragEnd = [this](LaunchDockButton *){ finishReorder(); };
        btn->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(btn, &QWidget::customContextMenuRequested, this,
                [this, btn, path](const QPoint &pos){
            showItemMenu(btn, path, btn->mapToGlobal(pos));
        });
        const int row = i % maxRows;
        const int col = i / maxRows;
        grid_->addWidget(btn, row, col, Qt::AlignCenter);
        itemButtons_.append(btn);
    }
    gridHost_->setVisible(count > 0);

    desiredWidth_ = 2 * kDockMargin + cols * m.button + (cols - 1) * kButtonSpacing;
    const int gridHeight = rows > 0 ? rows * m.button + (rows - 1) * kButtonSpacing : 0;
    desiredHeight_ = 2 * kDockMargin + gridHeight
        + (rows > 0 ? kButtonSpacing : 0) + m.button;
    updateDockSize();
    // 添加 / 移除导致尺寸变化时，若菜单正在显示则重新贴边并保持垂直居中
    if (shown_ && anim_ && anim_->state() != QAbstractAnimation::Running
        && !screenGeom_.isEmpty()) {
        const int y = screenGeom_.top() + (screenGeom_.height() - height()) / 2;
        const int x = leftSide_ ? screenGeom_.left() : screenGeom_.right() - width() + 1;
        move(x, y);
    }
    update();
}

void LaunchDock::updateDockSize()
{
    const int maxHeight = maxDockHeight();
    setFixedSize(desiredWidth_, qMin(desiredHeight_, maxHeight));
}

void LaunchDock::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF body = QRectF(rect()).adjusted(1, 1, -1, -1);
    const QColor border = dragActive_
        ? Accent::base()
        : QColor(UiMode::pick("#D8DEE8", "#3B4658"));
    p.setPen(QPen(border, dragActive_ ? 1.8 : 1.0));
    p.setBrush(UiMode::isDark() ? QColor(30, 36, 46, 240)
                                : QColor(252, 253, 255, 246));
    p.drawRoundedRect(body, 12, 12);
}

void LaunchDock::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData() && event->mimeData()->hasUrls()
        && !localFiles(event->mimeData()->urls()).isEmpty()) {
        if (!dragActive_) {
            dragActive_ = true;
            // 拖动文件悬停期间关闭按钮悬停高亮，避免高频重绘导致卡顿
            for (QToolButton *btn : itemButtons_) {
                if (auto *dockBtn = static_cast<LaunchDockButton *>(btn))
                    dockBtn->setHovered(false);
            }
            if (auto *dockBtn = static_cast<LaunchDockButton *>(addButton_))
                dockBtn->setHovered(false);
            update();
        }
        event->acceptProposedAction();
        return;
    }
    event->ignore();
}

void LaunchDock::dragMoveEvent(QDragMoveEvent *event)
{
    if (dragActive_) event->acceptProposedAction();
    else event->ignore();
}

void LaunchDock::dragLeaveEvent(QDragLeaveEvent *event)
{
    if (dragActive_) {
        dragActive_ = false;
        update();
    }
    QWidget::dragLeaveEvent(event);
}

void LaunchDock::dropEvent(QDropEvent *event)
{
    dragActive_ = false;
    update();
    if (!event->mimeData()) return;
    const QStringList files = localFiles(event->mimeData()->urls());
    if (files.isEmpty()) return;
    event->acceptProposedAction();
    addFiles(files);
}

void LaunchDock::chooseShortcuts()
{
    if (!store_) return;
    QDir().mkpath(shortcutsDir());
    QString startDir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (startDir.isEmpty() || !QDir(startDir).exists())
        startDir = QDir::homePath();
    const QString filter = tr("快捷方式与程序 (*.lnk *.url *.exe *.bat *.cmd *.msc *.appref-ms);;所有文件 (*.*)");
    holdOpen_ = true;
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("添加快捷方式"), startDir, filter);
    holdOpen_ = false;
    awaySince_ = -1;
    if (!files.isEmpty()) addFiles(files);
}

void LaunchDock::addFiles(const QStringList &sources)
{
    if (!store_ || sources.isEmpty()) return;
    const QString dir = shortcutsDir();
    if (dir.isEmpty() || !QDir().mkpath(dir)) {
        QMessageBox::warning(this, tr("无法添加"),
            tr("无法创建启动菜单文件夹：%1").arg(dir));
        return;
    }

    QStringList failed;
    bool added = false;
    for (const QString &source : sources) {
        const QFileInfo src(source);
        if (!src.exists() || !src.isFile()) continue;
        const QString target = QDir(dir).filePath(src.fileName());
        const QString cleanTarget = QDir::cleanPath(target);
        if (QDir::cleanPath(src.absoluteFilePath()).compare(
                cleanTarget, Qt::CaseInsensitive) == 0)
            continue;
        const bool newItem = !orderedPaths_.contains(cleanTarget);
        if (QFileInfo::exists(target) && !QFile::remove(target)) {
            failed.append(src.fileName());
            continue;
        }
        if (!QFile::copy(src.absoluteFilePath(), target)) {
            failed.append(src.fileName());
            continue;
        }
        if (newItem) {
            // 统一刷新修改时间：重启后仍按添加先后排列（新添加的在下面）
            QFile copied(target);
            if (copied.open(QIODevice::ReadWrite)) {
                copied.setFileTime(QDateTime::currentDateTime(),
                                   QFileDevice::FileModificationTime);
                copied.close();
            }
        }
        added = true;
    }

    if (added) refreshShortcuts();
    if (!failed.isEmpty()) {
        QMessageBox::warning(this, tr("无法添加"),
            tr("以下文件无法添加到启动菜单：%1")
                .arg(failed.join(QStringLiteral("、"))));
    }
}

void LaunchDock::removeShortcut(const QString &path)
{
    if (path.isEmpty()) return;
    if (!QFile::remove(path)) {
        QMessageBox::warning(this, tr("无法移除"),
            tr("无法移除快捷方式：%1").arg(QFileInfo(path).fileName()));
        return;
    }
    refreshShortcuts();
}

void LaunchDock::showItemMenu(QToolButton *button, const QString &path, const QPoint &globalPos)
{
    if (!button) return;
    holdOpen_ = true;
    QMenu menu(this);
    menu.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    menu.setStyleSheet(
        QStringLiteral("QMenu{background:") + UiMode::pick("#FFFFFF", "#262B36")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F") + ";border-radius:10px;padding:6px;}"
        + "QMenu::item{padding:6px 26px 6px 14px;border-radius:6px;color:" + UiMode::pick("#2A303A", "#DDE3EE") + ";}"
        + "QMenu::item:selected{background:" + UiMode::pick("#EEF3FB", "#333B4A")
        + ";color:" + UiMode::pick("#12233E", "#CFE0FF") + ";}");
    QAction *removeAct = menu.addAction(tr("移除"));
    QAction *chosen = menu.exec(globalPos);
    holdOpen_ = false;
    awaySince_ = -1;
    if (chosen == removeAct) removeShortcut(path);
}

void LaunchDock::beginReorder(QToolButton *button)
{
    const int index = itemButtons_.indexOf(button);
    if (index < 0) return;
    reorderButton_ = button;
    reorderIndex_ = index;
    holdOpen_ = true;
    awaySince_ = -1;
    for (QToolButton *btn : itemButtons_) {
        if (auto *dockBtn = static_cast<LaunchDockButton *>(btn))
            dockBtn->setHovered(btn == button);
    }
    if (auto *dockBtn = static_cast<LaunchDockButton *>(addButton_))
        dockBtn->setHovered(false);
    if (auto *dockBtn = static_cast<LaunchDockButton *>(button))
        dockBtn->setDragging(true);
    button->raise();
}

void LaunchDock::updateReorder(const QPoint &globalPos)
{
    if (!reorderButton_ || reorderIndex_ < 0 || rowsPerColumn_ <= 0) return;
    const int count = itemButtons_.size();
    if (count <= 0) return;
    const int step = buttonSize_ + kButtonSpacing;
    if (step <= 0) return;
    const QPoint gp = gridHost_->mapFromGlobal(globalPos);
    const int col = qMax(0, (gp.x() + kButtonSpacing / 2) / step);
    const int row = qBound(0, (gp.y() + kButtonSpacing / 2) / step, rowsPerColumn_ - 1);
    const int target = qBound(0, col * rowsPerColumn_ + row, count - 1);
    if (target == reorderIndex_) return;

    const int oldIndex = reorderIndex_;
    orderedPaths_.move(oldIndex, target);
    itemButtons_.move(oldIndex, target);
    reorderIndex_ = target;

    // 只重新摆放被影响的区间，避免整列重建造成卡顿
    const int lo = qMin(oldIndex, target);
    const int hi = qMax(oldIndex, target);
    for (int i = lo; i <= hi; ++i) grid_->removeWidget(itemButtons_.at(i));
    for (int i = lo; i <= hi; ++i) {
        const int r = i % rowsPerColumn_;
        const int c = i / rowsPerColumn_;
        grid_->addWidget(itemButtons_.at(i), r, c, Qt::AlignCenter);
    }
    if (reorderButton_) reorderButton_->raise();
}

void LaunchDock::finishReorder()
{
    if (reorderButton_) {
        if (auto *dockBtn = static_cast<LaunchDockButton *>(reorderButton_))
            dockBtn->setDragging(false);
        reorderButton_ = nullptr;
    }
    reorderIndex_ = -1;
    holdOpen_ = false;
    awaySince_ = -1;
    saveOrder();
}

void LaunchDock::saveOrder()
{
    if (!store_) return;
    QStringList names;
    names.reserve(orderedPaths_.size());
    for (const QString &path : orderedPaths_) names.append(QFileInfo(path).fileName());
    if (store_->state.launchDockOrder == names) return;
    store_->state.launchDockOrder = names;
    store_->save();
}

void LaunchDock::tick()
{
    if (!store_) return;
    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect avail = screen->availableGeometry();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // 外部拖入文件、长按排序或滑出动画期间不做悬停同步，避免频繁重绘造成卡顿
    const bool dockVisible = shown_ && isVisible();
    const bool animating = anim_ && anim_->state() == QAbstractAnimation::Running;
    if (!dragActive_ && !reorderButton_ && !animating) {
        auto syncHover = [&](QToolButton *btn){
            if (!btn) return;
            auto *dockBtn = static_cast<LaunchDockButton *>(btn);
            const bool hover = dockVisible && btn->isVisible()
                && QRect(btn->mapToGlobal(QPoint(0, 0)), btn->size()).contains(cursor);
            dockBtn->setHovered(hover);
        };
        for (QToolButton *btn : itemButtons_) syncHover(btn);
        syncHover(addButton_);
    }

    const int sideMode = store_->state.launchDockSide;
    if (sideMode == 3) {
        edgeSince_ = -1;
        if (shown_) forceHidden();
        return;
    }
    const bool allowLeft = sideMode == 0 || sideMode == 2;
    const bool allowRight = sideMode == 1 || sideMode == 2;
    const bool nearLeft = allowLeft && cursor.x() <= avail.left() + 2;
    const bool nearRight = allowRight && cursor.x() >= avail.right() - 2;

    if (nearLeft || nearRight) {
        awaySince_ = -1;
        const bool wantLeft = nearLeft;
        if (edgeSince_ < 0 || edgeLeft_ != wantLeft) {
            edgeSince_ = now;
            edgeLeft_ = wantLeft;
        }
        const int showDelay = qMax(0, store_->state.launchDockShowDelayMs);
        if (shown_ && leftSide_ == wantLeft) return;
        if (now - edgeSince_ >= showDelay) showOnSide(wantLeft);
        return;
    }
    edgeSince_ = -1;

    if (!shown_) return;
    if (holdOpen_ || dragActive_) { awaySince_ = -1; return; }
    if (geometry().contains(cursor)) { awaySince_ = -1; return; }
    const int hideDelay = store_->state.launchDockHideDelayMs;
    if (hideDelay < 0) return;
    if (hideDelay == 0) { hideDock(); return; }
    if (awaySince_ < 0) awaySince_ = now;
    if (now - awaySince_ >= hideDelay) hideDock();
}

void LaunchDock::showOnSide(bool left)
{
    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect avail = screen->availableGeometry();
    const int maxHeight = qMax(120, avail.height() - 24);
    const int targetHeight = qMin(desiredHeight_, maxHeight);
    if (width() != desiredWidth_ || height() != targetHeight)
        setFixedSize(desiredWidth_, targetHeight);
    screenGeom_ = avail;
    leftSide_ = left;
    shown_ = true;
    const int y = avail.top() + (avail.height() - height()) / 2;
    const int targetX = left ? avail.left() : avail.right() - width() + 1;
    const int startX = left ? avail.left() - width() : avail.right() + 1;
    anim_->stop();
    move(startX, y);
    show();
    raise();
    anim_->disconnect();
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (!shown_) hide();
    });
    anim_->setStartValue(QPoint(startX, y));
    anim_->setEndValue(QPoint(targetX, y));
    anim_->start();
}

void LaunchDock::hideDock()
{
    if (!shown_) return;
    shown_ = false;
    awaySince_ = -1;
    const int targetX = leftSide_ ? screenGeom_.left() - width() : screenGeom_.right() + 1;
    anim_->stop();
    anim_->disconnect();
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (!shown_) hide();
    });
    anim_->setStartValue(pos());
    anim_->setEndValue(QPoint(targetX, y()));
    anim_->start();
}
