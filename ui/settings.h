#pragma once
// =====================================================================
//  ui/settings.h — 设置界面（目前仅含外观与关于）
//  只从托盘右键菜单打开，窗口显示在屏幕正中间
// =====================================================================

#include <QUrl>
#include <QColor>
#include <QVector>

#include "panels.h"

class StateStore;
class UpdateChecker;
class QButtonGroup;
class QAbstractButton;
class QCheckBox;
class QComboBox;
class QFrame;
class QHBoxLayout;
class QLabel;
class QKeySequenceEdit;
class QLineEdit;
class QProgressBar;
class QProcess;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTimer;
class QVBoxLayout;

class SettingsDialog : public PanelWindow
{
    Q_OBJECT
public:
    explicit SettingsDialog(StateStore *store, QWidget *parent = nullptr);

    void showCentered();
    void syncFromState();          // 按最新状态刷新控件（托盘可能在设置打开时改动过）
    int  scrollValue() const;      // 当前页滚动位置：主题切换原地重建时保留
    void setScrollValue(int v);
    int  currentPage() const;      // 当前设置分区
    void setCurrentPage(int index);

signals:
    void appearanceModeChanged(int mode);      // 界面明暗主题变更（已保存，立即应用）
    void themeSelected(const QString &id);
    void edgePopupChanged(bool enabled);   // 鼠标到屏幕顶部自动弹出挂绳
    void shelfEnabledChanged(bool on);     // 挂绳悬挂图片总开关
    void hoverPreviewChanged(bool on);     // 鼠标指向挂绳图片时显示大图预览
    void collectClipboardChanged(bool on); // 剪贴板收集 · 图片
    void collectTextClipboardChanged(bool on); // 剪贴板收集 · 文字
    void autoHangChanged(bool on);         // 新图片自动上绳
    void ropeMenuChanged();                // 快捷菜单显示项变更
    void sideDockShowDelayChanged(int ms); // 快捷菜单显示延迟
    void sideDockHideDelayChanged(int ms); // 快捷菜单收起延迟
    void sideDockSideChanged(int side);    // 快捷菜单位置：0 左 / 1 右 / 2 左右 / 3 关闭
    void launchDockSideChanged(int side);  // 启动菜单位置：0 左 / 1 右 / 2 左右 / 3 关闭
    void launchDockShowDelayChanged(int ms); // 启动菜单显示延迟
    void launchDockHideDelayChanged(int ms); // 启动菜单收起延迟
    void launchDockIconSizeChanged(int level); // 启动菜单图标大小：0 小 / 1 中 / 2 大 / 3 超大
    void launchShortcutsChanged();         // 启动菜单快捷方式被一键移除
    void cardSizeChanged(int level);       // 卡片尺寸：0 小 / 1 中 / 2 大
    void shelfOpacityChanged(int pct);     // 挂绳不透明度（20~100）
    void hideDelayChanged(int ms);         // 自动收起延迟
    void showDelayChanged(int ms);         // 鼠标碰顶边后的显示延迟
    void toggleHotkeyChanged(const QString &seq);  // 显示/收起挂绳的全局热键
    void captureHotkeyChanged(const QString &seq); // 区域截图的全局热键
    void recordHotkeyChanged(const QString &seq);  // 录屏的全局热键
    void pickerHotkeyChanged(const QString &seq);  // 取色器的全局热键
    void cleanupRequested();                       // 自动清理：用户确认立即按上限裁剪
    void clearImagesRequested();                   // 清空挂绳与图片篮子的全部图片
    void clearTextsRequested();                    // 清空全部文字笔记
    void clearColorHistoryRequested();             // 清空全部取色记录
    void recordingsChanged();                      // 录屏文件被清理 / 清空后通知刷新
    void textRenderingChanged();                   // 文字渲染方式变更（已保存，需立即应用）
    void accentChanged();                          // 主题色变更（已保存，立即应用）

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;   // 可修改快捷键：点击聚焦后提示“请按下组合键”

private:
    void buildFeatures(QVBoxLayout *root);
    void buildRecord(QVBoxLayout *root);      // 录屏：帧率 / 画质 / 指针 / 保存位置
    void refreshRecordPathLabel();            // 按当前宽度对录像路径做中间省略
    void rebuildMicDevices();                 // 枚举麦克风并在二级设置里列出（单选）
    QVBoxLayout *addSectionCard(QVBoxLayout *root);   // 设置分区：带底色圆角容器，内部统一行距
    QWidget *buildNav();                              // 左侧分区导航
    void buildShortcuts(QVBoxLayout *root);
    void buildTextTools(QVBoxLayout *root);   // 文字识别与翻译
    void applyHotkeyPlaceholder(QKeySequenceEdit *edit); // 为指定编辑器显示独立的居中等待提示
    void applyLimitChange(int kind);   // 0 图片 / 1 文字 / 2 录屏 / 3 取色记录
    void updateShelfDependentRows();      // 挂绳关闭时禁用依赖项（自动上绳 / 悬停预览）
    void buildAppearance(QVBoxLayout *root);
    void applyAccentColor(const QColor &color);    // 主题色：保存、同步行内面板并通知全局刷新
    void updateAccentFromSliders();                // 行内滑块实时调整主题色
    void updateAccentPreview();                    // 右侧色块、数值与滑块渐变
    void refreshAccentStyles();                    // 仅更新主题色控件，不重设窗口样式

    QWidget *accentPanel_ = nullptr;               // 行内 色相/饱和度/亮度 面板
    QPushButton *accentCustomBtn_ = nullptr;
    QFrame *accentSwatch_ = nullptr;
    QVector<QAbstractButton*> accentDots_;
    QSlider *accentH_ = nullptr;
    QSlider *accentS_ = nullptr;
    QSlider *accentV_ = nullptr;
    QLabel *accentVals_[3] = {nullptr, nullptr, nullptr};
    void buildData(QVBoxLayout *root);
    void startStorageScan();          // 存储空间：异步统计 data 目录占用
    void refreshStorageDetail();      // 按缓存结果刷新明细（上限仅在勾选自动清理时显示）
    QString formatBytes(qint64 bytes) const;
    void buildOther(QVBoxLayout *root);
    void buildAbout(QVBoxLayout *root);
    void startManualCheck();
    void beginDownload(const QUrl &url);
    void launchInstaller(const QString &filePath);
    void resetUpdateUi();

    StateStore *store_;
    QStackedWidget *pages_ = nullptr;         // 各设置分区的独立页面
    QButtonGroup *navGroup_ = nullptr;       // 左侧分区导航按钮
    int standardRowHeight_ = 0;              // 各设置页共用的自然平铺选项行高
    QButtonGroup *themeGroup_ = nullptr;
    QCheckBox *shelfCheck_ = nullptr;    // 挂绳悬挂图片（总开关）
    QCheckBox *hoverCheck_ = nullptr;    // 鼠标指向图片时预览
    QCheckBox *edgeCheck_ = nullptr;
    QCheckBox *startCheck_ = nullptr;
    QCheckBox *clipCheck_ = nullptr;     // 剪贴板收集 · 图片
    QCheckBox *textCheck_ = nullptr;     // 剪贴板收集 · 文字
    QCheckBox *hangCheck_ = nullptr;     // 新图片自动上绳
    QButtonGroup *ropeMenuGroup_ = nullptr;    // 快捷菜单一级：默认显示 / 自定义 / 全部隐藏
    QCheckBox *ropeBasketCheck_ = nullptr;     // 细项：图片篮子
    QCheckBox *ropeTextsCheck_ = nullptr;      // 细项：文字笔记
    QCheckBox *ropeRecordingsCheck_ = nullptr; // 细项：录屏胶卷
    QCheckBox *ropeColorHistoryCheck_ = nullptr; // 细项：取色记录
    QCheckBox *ropeCollageCheck_ = nullptr;    // 细项：拼图
    QCheckBox *ropeCaptureCheck_ = nullptr;    // 细项：区域截图
    QCheckBox *ropeRecordCheck_ = nullptr;     // 细项：录屏
    QCheckBox *ropeColorPickerCheck_ = nullptr; // 细项：取色器
    QCheckBox *ropeSettingsCheck_ = nullptr;   // 细项：设置
    bool ropeMenuCustomSelected_ = false;       // 一级当前为「自定义」
    void updateRopeMenuGroupState();           // 按细项同步一级分段选择
    QButtonGroup *sideDockSideGroup_ = nullptr; // 快捷菜单位置
    QButtonGroup *launchDockSideGroup_ = nullptr; // 启动菜单位置
    QButtonGroup *launchDockShowDelayGroup_ = nullptr; // 启动菜单显示延迟
    QButtonGroup *launchDockHideDelayGroup_ = nullptr; // 启动菜单收起延迟
    QButtonGroup *launchDockIconSizeGroup_ = nullptr; // 启动菜单图标大小
    QButtonGroup *sideDockShowDelayGroup_ = nullptr;
    QButtonGroup *sideDockHideDelayGroup_ = nullptr;
    QCheckBox *cleanCheck_ = nullptr;    // 自动清理
    QWidget *limitBox_ = nullptr;        // 上限设置容器（勾选自动清理后显示）
    QLineEdit *imageLimitEdit_ = nullptr; // 图片上限（挂绳 + 篮子合计）
    QLineEdit *textLimitEdit_ = nullptr;  // 文字笔记上限
    QLineEdit *recordLimitEdit_ = nullptr; // 录屏胶卷上限
    QLineEdit *colorLimitEdit_ = nullptr; // 取色记录上限
    bool limitPrompting_ = false;        // 上限确认弹窗进行中，防止重复弹出
    QButtonGroup *sizeGroup_ = nullptr;    // 卡片尺寸（分段选择）
    QButtonGroup *opacityGroup_ = nullptr; // 挂绳不透明度
    QButtonGroup *delayGroup_ = nullptr;   // 自动收起延迟
    QButtonGroup *showDelayGroup_ = nullptr; // 显示延迟（鼠标碰顶边后）
    QButtonGroup *renderGroup_ = nullptr;  // 文字渲染
    QKeySequenceEdit *hotkeyEdit_ = nullptr;  // 显示/收起挂绳热键
    QLineEdit *hotkeyLine_ = nullptr;         // hotkeyEdit_ 内部的输入框，用于显示按键
    QLabel *hotkeyHint_ = nullptr;            // 挂绳热键独立的“请按下快捷键”提示层
    QKeySequenceEdit *captureHotkeyEdit_ = nullptr; // 区域截图热键
    QLineEdit *captureHotkeyLine_ = nullptr;        // 截图热键编辑器内部的输入框
    QLabel *captureHotkeyHint_ = nullptr;           // 截图热键独立的等待提示层
    QKeySequenceEdit *recordHotkeyEdit_ = nullptr;  // 录屏热键
    QLineEdit *recordHotkeyLine_ = nullptr;         // 录屏热键编辑器内部的输入框
    QLabel *recordHotkeyHint_ = nullptr;            // 录屏热键独立的等待提示层
    QKeySequenceEdit *pickerHotkeyEdit_ = nullptr;  // 取色器热键
    QLineEdit *pickerHotkeyLine_ = nullptr;         // 取色器热键编辑器内部的输入框
    QLabel *pickerHotkeyHint_ = nullptr;            // 取色器热键独立的提示层
    QLabel *recordPathLabel_ = nullptr;             // 录像保存目录（二级设置行）
    QString recordPathFull_;                        // 未省略的完整路径
    QWidget *micDeviceBox_ = nullptr;               // 麦克风设备列表（二级设置）
    QVBoxLayout *micDeviceLayout_ = nullptr;
    QButtonGroup *micDeviceGroup_ = nullptr;
    QButtonGroup *ocrLangGroup_ = nullptr;          // 文字识别语言
    QButtonGroup *translateGroup_ = nullptr;        // 翻译服务：百度 / DeepL
    QWidget *translateBaiduBox_ = nullptr;
    QWidget *translateDeeplBox_ = nullptr;
    QLineEdit *translateAppIdEdit_ = nullptr;
    QLineEdit *translateKeyEdit_ = nullptr;
    QLineEdit *translateDeeplKeyEdit_ = nullptr;
    void updateTranslateFieldsEnabled();            // 按服务显示对应二级设置
    QPushButton *checkBtn_ = nullptr;
    QProgressBar *progress_ = nullptr;
    QLabel *percent_ = nullptr;
    QLabel *status_ = nullptr;
    QHBoxLayout *updateRow_ = nullptr;   // 版本号所在行，用于切换弹簧/进度条的拉伸
    int updateSpacerIndex_ = -1;         // 行内弹簧的索引
    UpdateChecker *updater_ = nullptr;
    bool downloading_ = false;

    // 数据导出（异步 + 进度）
    QPushButton *exportBtn_ = nullptr;
    QProgressBar *exportProgress_ = nullptr;
    QLabel *exportPercent_ = nullptr;
    QLabel *exportStatus_ = nullptr;
    QHBoxLayout *exportRow_ = nullptr;
    int exportSpacerIndex_ = -1;
    QProcess *exportProc_ = nullptr;
    QTimer *exportTimer_ = nullptr;
    QString exportPath_;
    qint64 exportTotal_ = 0;

    // 数据 → 存储空间（点击标题行展开明细）
    QWidget *storageHeader_ = nullptr;
    QWidget *storageDetail_ = nullptr;
    QLabel *storageSummary_ = nullptr;
    QPushButton *storageBtn_ = nullptr;
    QLabel *storageImg_ = nullptr;
    QLabel *storageTxt_ = nullptr;
    QLabel *storageRec_ = nullptr;
    QLabel *storageOther_ = nullptr;
    QLabel *storageTotal_ = nullptr;
    QProcess *storageProc_ = nullptr;
    bool storageExpanded_ = false;
    bool storageScanned_ = false;
    qint64 storageImgBytes_ = 0;
    qint64 storageRecBytes_ = 0;
    qint64 storageTxtBytes_ = 0;
    int storageRecCount_ = 0;
    qint64 storageTotalBytes_ = 0;

    // 数据导入（异步，无进度条）
    QPushButton *importBtn_ = nullptr;
    QLabel *importStatus_ = nullptr;
    QProcess *importProc_ = nullptr;
};
