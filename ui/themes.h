#pragma once
// =====================================================================
//  ui/themes.h — 五套外观（对应原 PicRope 的 LineTheme.cs）
// =====================================================================

#include <QString>
#include <QColor>
#include <QVector>

struct LineTheme
{
    QString id;
    QString name;
    QString description;
    QColor  ropeColor;
    QColor  ropeHighlight;
    double  ropeWidth;
    QVector<QColor> clipColors;   // 夹子颜色（可多色循环）

    static QVector<LineTheme> all();
    static LineTheme byId(const QString &id);
};

// 界面明暗模式：跟随系统 / 浅色 / 深色（重启后生效）
namespace UiMode {
enum Mode { System = 0, Light = 1, Dark = 2 };
void setMode(int mode);            // 启动时调用；System 读 Windows「应用模式」
bool isDark();                     // 当前生效的是否深色
QString pick(const QString &light, const QString &dark);   // QSS 颜色二选一
QColor  color(const char *light, const char *dark);        // 自绘颜色二选一
QString messageBoxStyle();       // 深色返回 QMessageBox 的 QSS，浅色返回空串
}

// 主题色（强调色）：按钮、选中底色、导航选中、托盘开启状态等统一从这里取
namespace Accent {
void    set(const QColor &c);
QColor  base();                  // 当前主题色
QString hex();
QColor  strong();                // 强调文字 / 描边（深色自动提亮）
QColor  soft();                  // 选中底色（浅：淡色底；深：深色底混主题色）
QColor  softText();              // 选中底色上的文字
QString strongHex();
QString softHex();
QString softTextHex();
}
