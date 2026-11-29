// =====================================================================
//  main.cpp — 图绳 PicRope（C++/Qt 重构版）入口
//  原 C#/WPF 项目：D:\daima\0001\PicRope
// =====================================================================

#include <QApplication>
#include <QFontDatabase>
#include <QFontInfo>
#include <QIcon>
#include <QLockFile>
#include <QLocale>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTranslator>

#include "app.h"
#include "state.h"
#include "themes.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("PicRope"));
    QApplication::setApplicationVersion(QStringLiteral("1.1.7"));
    QApplication::setApplicationDisplayName(QStringLiteral("图绳 PicRope"));
    QApplication::setOrganizationName(QStringLiteral("PicRope"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/app.ico")));

    // 统一界面字体：优先用中文界面字体，避免自绘文字在英文默认字体下走回退
    {
        const QStringList families = QFontDatabase::families();
        QFont f = QApplication::font();
        for (const QString &name : { QStringLiteral("Microsoft YaHei UI"),
                                     QStringLiteral("Microsoft YaHei"),
                                     QStringLiteral("Segoe UI") }) {
            if (families.contains(name)) { f.setFamily(name); break; }
        }
        // 全局默认字号在系统基础上 +2px；显式 setPixelSize / QSS font-size 处另行 +2
        f.setPixelSize(QFontInfo(f).pixelSize() + 2);
        QApplication::setFont(f);
    }

    // 关闭最后一个窗口时不退出：绳子本身就是隐藏的常驻窗口，退出只走托盘菜单
    QApplication::setQuitOnLastWindowClosed(false);

    // 单实例：崩溃后留下的锁文件可被清理，避免再也无法启动
    const QString lockPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
        + QStringLiteral("/picrope.lock");
    QLockFile lock(lockPath);
    if (!lock.tryLock(100)) {
        lock.removeStaleLockFile();
        if (!lock.tryLock(100)) {
            QMessageBox::information(nullptr, QObject::tr("图绳"),
                                     QObject::tr("图绳已在运行。"));
            return 0;
        }
    }

    // 状态目录：程序旁 data/
    StateStore store(QCoreApplication::applicationDirPath() + QStringLiteral("/data"));
    store.load();

    // 界面语言：根据持久化设置加载对应翻译文件（重启生效）
    // system = 跟随系统：中文区域用简体中文，其余用英文
    QString lang = store.state.language;
    if (lang.isEmpty() || lang == QLatin1String("system")) {
        lang = QLocale::system().name().startsWith(QLatin1String("zh"), Qt::CaseInsensitive)
            ? QStringLiteral("zh_CN") : QStringLiteral("en");
    }
    QTranslator translator;
    if (lang == QLatin1String("en")) {
        const QString qmPath = QCoreApplication::applicationDirPath()
            + QStringLiteral("/translations/PicRope_en.qm");
        if (translator.load(qmPath))
            app.installTranslator(&translator);
    }
    // Qt 基础模块翻译：QMessageBox 标准按钮在中文界面显示「是 / 否 / 确定」
    // Qt 6 将 QWidget / QMessageBox 翻译放在 qtbase，qt_zh_CN.qm 本身不包含这些文本
    QTranslator qtTranslator;
    if (lang == QLatin1String("zh_CN")) {
        if (qtTranslator.load(QStringLiteral("qtbase_zh_CN"),
                              QCoreApplication::applicationDirPath()
                                  + QStringLiteral("/translations")))
            app.installTranslator(&qtTranslator);
    }

    // 界面明暗：跟随系统 / 浅色 / 深色，在创建任何窗口前确定配色
    UiMode::setMode(store.state.appearanceMode);
    Accent::set(QColor(store.state.accentColor));   // 主题色：按钮 / 选中 / 导航 / 托盘

    // 深色模式下的弹窗配色（QMessageBox 用系统默认样式，需要单独覆盖）
    app.setStyleSheet(UiMode::messageBoxStyle());

    AppController controller(&store);
    if (!controller.start()) {
        QMessageBox::critical(nullptr, QObject::tr("图绳"),
                              QObject::tr("图绳启动失败，请查看 data/error.log。"));
        return 1;
    }
    controller.applyTextRendering();   // 按设置应用文字渲染方式（平滑 / 清晰）

    return app.exec();
}
