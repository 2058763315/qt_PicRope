QT += core gui widgets network

CONFIG += c++17

# 应用名与产物
TARGET = PicRope
TEMPLATE = app
VERSION = 1.2.1

DEFINES += QT_DEPRECATED_WARNINGS

# 使用 /utf-8 处理源码中的中文字符串（MSVC 需要；MinGW 默认 utf-8）
win32-msvc*: QMAKE_CXXFLAGS += /utf-8

# 目录
INCLUDEPATH += $$PWD system core ui

SOURCES += \
    main.cpp \
    app.cpp \
    system/win32.cpp \
    system/clipboard.cpp \
    system/ocr.cpp \
    system/screencapture.cpp \
    system/audiocapture.cpp \
    core/state.cpp \
    core/image.cpp \
    core/gallery.cpp \
    core/texts.cpp \
    core/capture.cpp \
    core/translate.cpp \
    core/recorder.cpp \
    core/scrollstitcher.cpp \
    core/updater.cpp \
    ui/themes.cpp \
    ui/card.cpp \
    ui/shelf.cpp \
    ui/sidedock.cpp \
    ui/launchdock.cpp \
    ui/panels.cpp \
    ui/settings.cpp \
    ui/screenshot.cpp \
    ui/record.cpp \
    ui/texttools.cpp \
    ui/viewer.cpp \
    ui/dialog.cpp \
    ui/colorpicker.cpp \
    ui/tray.cpp

HEADERS += \
    app.h \
    system/win32.h \
    system/clipboard.h \
    system/ocr.h \
    system/comptr.h \
    system/screencapture.h \
    system/audiocapture.h \
    core/state.h \
    core/image.h \
    core/gallery.h \
    core/texts.h \
    core/capture.h \
    core/translate.h \
    core/recorder.h \
    core/scrollstitcher.h \
    core/updater.h \
    ui/themes.h \
    ui/card.h \
    ui/shelf.h \
    ui/sidedock.h \
    ui/launchdock.h \
    ui/panels.h \
    ui/settings.h \
    ui/screenshot.h \
    ui/record.h \
    ui/texttools.h \
    ui/viewer.h \
    ui/dialog.h \
    ui/colorpicker.h \
    ui/tray.h

RESOURCES += resources.qrc

# Windows：把 app.ico 编入 exe（资源管理器/快捷方式/安装包显示的图标）
win32: RC_ICONS = app.ico

# Windows 平台额外链接（录屏：DXGI 桌面复制 + Media Foundation 编码）
win32: LIBS += -luser32 -lgdi32 -lshell32 -lshcore -ldwmapi -lole32 \
               -luuid -ld3d11 -ldxgi -lmfplat -lmfreadwrite -lmfuuid

# 翻译文件
TRANSLATIONS += translations/PicRope_en.ts

# 构建后把翻译文件复制到产物旁，确保运行时能加载 .qm
win32 {
    QMAKE_POST_LINK += copy /y $$shell_quote($$shell_path($$PWD/translations/PicRope_en.qm)) $$shell_quote($$shell_path($$OUT_PWD/release/translations/PicRope_en.qm))
    # Qt 基础模块中文翻译：QMessageBox 标准按钮显示「是 / 否 / 确定」
    QMAKE_POST_LINK += $$escape_expand(\\n\\t)copy /y $$shell_quote($$shell_path($$[QT_INSTALL_TRANSLATIONS]/qtbase_zh_CN.qm)) $$shell_quote($$shell_path($$OUT_PWD/release/translations/qtbase_zh_CN.qm))
}
