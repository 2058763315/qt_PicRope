#pragma once
// =====================================================================
//  ui/texttools.h — 截图文字识别与翻译结果窗口
//  只识别文字时仅显示原文；识别并翻译时左右两栏（原文 / 译文）。
// =====================================================================

#include "panels.h"

#include <QImage>
#include <QRect>
#include <QString>

class StateStore;
class OcrRunner;
class Translator;
class QLabel;
class QPushButton;
class QPlainTextEdit;
class QKeyEvent;

class TextToolsWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit TextToolsWindow(StateStore *store, QWidget *parent = nullptr);

    void beginOcr(const QImage &image, int languageMode);           // 只识别
    void beginOcrAndTranslate(const QImage &image, int languageMode); // 识别后自动翻译
    void showNear(const QRect &globalRect);

signals:
    void ocrFinished(const QString &text);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void runOcr(const QImage &image, int languageMode);
    void startTranslate();
    void setTranslateMode(bool on);
    void relayout();
    void setBusy(bool busy, const QString &message);
    void updateButtons();
    void copySource();
    void copyTranslated();

    StateStore *store_ = nullptr;
    OcrRunner *ocr_ = nullptr;
    Translator *translator_ = nullptr;

    QWidget *rightPanel_ = nullptr;
    QPlainTextEdit *source_ = nullptr;
    QPlainTextEdit *translated_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *copyBtn_ = nullptr;
    QPushButton *copyTranslatedBtn_ = nullptr;
    QPushButton *translateBtn_ = nullptr;

    QString translatedText_;
    QRect anchor_;
    bool translateMode_ = false;
    bool autoTranslate_ = false;
    bool busy_ = false;
};
