#include "themes.h"

#include <QCoreApplication>
#include <QSettings>

namespace {
int g_mode = UiMode::Light;
}

void UiMode::setMode(int mode)
{
    if (mode == System) {
        // Windows「选择默认应用模式」：AppsUseLightTheme = 0 表示深色
        const QSettings reg(QStringLiteral(
            "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
            QSettings::NativeFormat);
        g_mode = reg.value(QStringLiteral("AppsUseLightTheme"), 1).toInt() == 0 ? Dark : Light;
    } else {
        g_mode = (mode == Dark ? Dark : Light);
    }
}

bool UiMode::isDark() { return g_mode == Dark; }

QString UiMode::pick(const QString &light, const QString &dark)
{
    return isDark() ? dark : light;
}

QColor UiMode::color(const char *light, const char *dark)
{
    return QColor(isDark() ? dark : light);
}

QString UiMode::messageBoxStyle()
{
    if (!isDark()) return QString();
    return QStringLiteral(
        "QMessageBox{background:#20242C;}"
        "QMessageBox QLabel{color:#DDE3EE;background:transparent;}"
        "QMessageBox QPushButton{background:#2C323F;border:1px solid #434B5C;"
        "border-radius:8px;padding:6px 18px;color:#C9D2E2;min-width:64px;}"
        "QMessageBox QPushButton:hover{background:#333B4A;border-color:#4B5568;}"
        "QMessageBox QPushButton:default{background:") + Accent::hex()
        + QStringLiteral(";border-color:") + Accent::hex() + QStringLiteral(";color:#FFFFFF;}");
}

namespace {
QColor g_accent(QStringLiteral("#2F6BFF"));

// t = 主题色所占比例，其余为底色
QColor mixWith(const QColor &other, double t)
{
    return QColor::fromRgbF(g_accent.redF() * t + other.redF() * (1 - t),
                            g_accent.greenF() * t + other.greenF() * (1 - t),
                            g_accent.blueF() * t + other.blueF() * (1 - t));
}
}

void Accent::set(const QColor &c) { if (c.isValid()) g_accent = c; }
QColor Accent::base() { return g_accent; }
QString Accent::hex() { return g_accent.name(); }
QColor Accent::strong()
{
    return UiMode::isDark() ? mixWith(QColor(Qt::white), 0.55) : g_accent.darker(120);
}
QColor Accent::soft()
{
    return UiMode::isDark() ? mixWith(QColor(QStringLiteral("#2C323F")), 0.32)
                            : mixWith(QColor(Qt::white), 0.12);
}
QColor Accent::softText()
{
    return UiMode::isDark() ? mixWith(QColor(Qt::white), 0.78) : g_accent.darker(180);
}
QString Accent::strongHex() { return strong().name(); }
QString Accent::softHex() { return soft().name(); }
QString Accent::softTextHex() { return softText().name(); }

QVector<LineTheme> LineTheme::all()
{
    QVector<LineTheme> out;

    { LineTheme t;
      t.id="classic"; t.name=QCoreApplication::translate("LineTheme", "经典 · 银灰");
      t.description=QCoreApplication::translate("LineTheme", "克制耐看的金属灰");
      t.ropeColor=QColor("#8A96A7"); t.ropeHighlight=QColor("#C8CFD8");
      t.ropeWidth=3.6; t.clipColors={QColor("#8A96A7"),QColor("#6C7688"),QColor("#A8B1BF")};
      out.append(t); }

    { LineTheme t;
      t.id="linen"; t.name=QCoreApplication::translate("LineTheme", "棉麻 · 木夹");
      t.description=QCoreApplication::translate("LineTheme", "木夹与麻绳的温和质感");
      t.ropeColor=QColor("#BAA58A"); t.ropeHighlight=QColor("#EBDFC9");
      t.ropeWidth=4.0; t.clipColors={QColor("#BAA58A"),QColor("#8F7C5F"),QColor("#D6C4A6")};
      out.append(t); }

    { LineTheme t;
      t.id="porcelain"; t.name=QCoreApplication::translate("LineTheme", "奶白 · 轻盈");
      t.description=QCoreApplication::translate("LineTheme", "干净通透的奶白");
      t.ropeColor=QColor("#AEB1B0"); t.ropeHighlight=QColor("#F3F0E8");
      t.ropeWidth=3.4; t.clipColors={QColor("#AEB1B0"),QColor("#C9C6BE"),QColor("#E3DFD5")};
      out.append(t); }

    { LineTheme t;
      t.id="color"; t.name=QCoreApplication::translate("LineTheme", "柔彩 · 日常");
      t.description=QCoreApplication::translate("LineTheme", "柔和的日常彩色");
      t.ropeColor=QColor("#A8ACAA"); t.ropeHighlight=QColor("#DADCD8");
      t.ropeWidth=3.4; t.clipColors={QColor("#F4A9A9"),QColor("#A9C0E8"),QColor("#B8D8B0"),QColor("#F2D08F")};
      out.append(t); }

    { LineTheme t;
      t.id="graphite"; t.name=QCoreApplication::translate("LineTheme", "石墨 · 金属");
      t.description=QCoreApplication::translate("LineTheme", "沉稳的金属石墨");
      t.ropeColor=QColor("#565D64"); t.ropeHighlight=QColor("#949BA3");
      t.ropeWidth=3.4; t.clipColors={QColor("#565D64"),QColor("#3E444A"),QColor("#7A828A")};
      out.append(t); }

    return out;
}

LineTheme LineTheme::byId(const QString &id)
{
    const auto list = all();
    for (const LineTheme &t : list)
        if (t.id == id) return t;
    return list.isEmpty() ? LineTheme() : list.first();
}
