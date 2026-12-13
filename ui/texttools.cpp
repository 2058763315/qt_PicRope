
#include "texttools.h"

#include "ocr.h"
#include "state.h"
#include "themes.h"
#include "translate.h"

#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

namespace {

// 根据原文决定译入语言：中文为主译成英文，其余译成中文
QString targetLanguageFor(const QString &text)
{
    int cjk = 0;
    int total = 0;
    for (const QChar ch : text) {
        if (ch.isSpace()) continue;
        ++total;
        const ushort u = ch.unicode();
        if ((u >= 0x3400 && u <= 0x9FFF) || (u >= 0xF900 && u <= 0xFAFF)) ++cjk;
    }
    return (total > 0 && cjk * 2 >= total) ? QStringLiteral("en") : QStringLiteral("zh");
}

} // namespace

TextToolsWindow::TextToolsWindow(StateStore *store, QWidget *parent)
    : PanelWindow(tr("文字工具"), parent), store_(store)
{
    setFixedSize(560, 540);
    // 截图蒙层是置顶窗口，结果窗口也必须置顶才能盖在它上面
    setWindowFlags(windowFlags() | Qt::WindowStaysOnTopHint);
    configureHeader(40, 18, 28);

    const QString editStyle =
        QStringLiteral("QPlainTextEdit{background:%1;border:1px solid %2;border-radius:8px;"
                       "padding:6px 8px;color:%3;font-size:14px;}")
            .arg(UiMode::pick(QStringLiteral("#FFFFFF"), QStringLiteral("#2C323F")),
                 UiMode::pick(QStringLiteral("#DCE2EC"), QStringLiteral("#434B5C")),
                 UiMode::pick(QStringLiteral("#33405A"), QStringLiteral("#C9D2E2")));

    auto *root = contentLayout();
    root->setContentsMargins(14, 10, 14, 12);
    root->setSpacing(8);

    auto makeLabel = [this](const QString &text) {
        auto *label = new QLabel(text, this);
        label->setStyleSheet(QStringLiteral("QLabel{font-size:14px;font-weight:600;color:%1;}")
            .arg(UiMode::pick(QStringLiteral("#1B2330"), QStringLiteral("#E8ECF4"))));
        return label;
    };

    // 左右两栏：左原文，右译文（只识别时右栏整块隐藏）
    auto *columns = new QHBoxLayout;
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(12);

    auto *leftColumn = new QVBoxLayout;
    leftColumn->setContentsMargins(0, 0, 0, 0);
    leftColumn->setSpacing(6);
    leftColumn->addWidget(makeLabel(tr("原文")));
    source_ = new QPlainTextEdit(this);
    source_->setReadOnly(true);
    source_->setStyleSheet(editStyle);
    source_->setPlaceholderText(tr("正在识别文字…"));
    leftColumn->addWidget(source_, 1);

    rightPanel_ = new QWidget(this);
    auto *rightColumn = new QVBoxLayout(rightPanel_);
    rightColumn->setContentsMargins(0, 0, 0, 0);
    rightColumn->setSpacing(6);
    rightColumn->addWidget(makeLabel(tr("译文")));
    translated_ = new QPlainTextEdit(rightPanel_);
    translated_->setReadOnly(true);
    translated_->setStyleSheet(editStyle);
    translated_->setPlaceholderText(tr("正在翻译…"));
    rightColumn->addWidget(translated_, 1);

    columns->addLayout(leftColumn, 1);
    columns->addWidget(rightPanel_, 1);
    root->addLayout(columns, 1);

    status_ = new QLabel(this);
    status_->setStyleSheet(QStringLiteral("QLabel{font-size:12px;color:%1;}")
        .arg(UiMode::pick(QStringLiteral("#6B7788"), QStringLiteral("#9AA5B8"))));
    status_->setWordWrap(true);
    root->addWidget(status_);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(8);

    const QString buttonStyle =
        QStringLiteral("QPushButton{background:%1;border:1px solid %2;border-radius:8px;"
                       "padding:5px 14px;color:%3;font-size:13px;}"
                       "QPushButton:hover{border-color:%4;}"
                       "QPushButton:disabled{color:%5;}")
            .arg(UiMode::pick(QStringLiteral("#FFFFFF"), QStringLiteral("#2C323F")),
                 UiMode::pick(QStringLiteral("#DCE2EC"), QStringLiteral("#434B5C")),
                 UiMode::pick(QStringLiteral("#33405A"), QStringLiteral("#C9D2E2")),
                 UiMode::pick(QStringLiteral("#BFC9DA"), QStringLiteral("#556178")),
                 UiMode::pick(QStringLiteral("#B7BEC9"), QStringLiteral("#6B7484")));

    auto makeButton = [this, &buttons, &buttonStyle](const QString &text) {
        auto *button = new QPushButton(text, this);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(buttonStyle);
        button->setMinimumHeight(30);
        buttons->addWidget(button);
        return button;
    };

    copyBtn_ = makeButton(tr("复制原文"));
    copyTranslatedBtn_ = makeButton(tr("复制译文"));
    buttons->addStretch(1);
    translateBtn_ = makeButton(tr("翻译"));
    root->addLayout(buttons);

    connect(copyBtn_, &QPushButton::clicked, this, &TextToolsWindow::copySource);
    connect(copyTranslatedBtn_, &QPushButton::clicked, this, &TextToolsWindow::copyTranslated);
    connect(translateBtn_, &QPushButton::clicked, this, &TextToolsWindow::startTranslate);
    connect(source_, &QPlainTextEdit::textChanged, this, &TextToolsWindow::updateButtons);

    ocr_ = new OcrRunner(this);
    connect(ocr_, &OcrRunner::finished, this, [this](const QString &text){
        source_->setPlainText(text);
        setBusy(false, QString());
        emit ocrFinished(text);
        if (autoTranslate_) {
            autoTranslate_ = false;
            startTranslate();
        }
    });
    connect(ocr_, &OcrRunner::failed, this, [this](const QString &message){
        source_->setPlaceholderText(tr("未识别到文字"));
        setBusy(false, message);
    });

    setTranslateMode(false);
    updateButtons();
}

void TextToolsWindow::beginOcr(const QImage &image, int languageMode)
{
    autoTranslate_ = false;
    setTranslateMode(false);
    runOcr(image, languageMode);
}

void TextToolsWindow::beginOcrAndTranslate(const QImage &image, int languageMode)
{
    autoTranslate_ = true;
    setTranslateMode(true);
    translated_->clear();
    translatedText_.clear();
    runOcr(image, languageMode);
}

void TextToolsWindow::runOcr(const QImage &image, int languageMode)
{
    source_->clear();
    source_->setPlaceholderText(tr("正在识别文字…"));
    translated_->clear();
    translatedText_.clear();
    setBusy(true, tr("正在识别文字…"));
    ocr_->recognize(image, languageMode);
}

void TextToolsWindow::setTranslateMode(bool on)
{
    translateMode_ = on;
    rightPanel_->setVisible(on);
    copyTranslatedBtn_->setVisible(on);
    translateBtn_->setVisible(!on);
    relayout();
}

void TextToolsWindow::relayout()
{
    const QSize target = translateMode_ ? QSize(1000, 560) : QSize(560, 540);
    if (size() != target) setFixedSize(target);
    if (isVisible() && !anchor_.isNull()) showNear(anchor_);
}

void TextToolsWindow::showNear(const QRect &globalRect)
{
    anchor_ = globalRect;

    QScreen *screen = QGuiApplication::screenAt(globalRect.center());
    if (!screen) screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);

    int x = globalRect.right() + 14;
    if (x + width() > avail.right()) x = globalRect.left() - width() - 14;
    if (x < avail.left()) x = avail.left() + 10;

    int y = globalRect.top();
    y = qBound(avail.top() + 10, y, qMax(avail.top() + 10, avail.bottom() - height() - 10));

    move(x, y);
    show();
    raise();
    activateWindow();
}

void TextToolsWindow::startTranslate()
{
    const QString text = source_->toPlainText().trimmed();
    if (text.isEmpty()) {
        status_->setText(tr("没有可翻译的文字。"));
        return;
    }
    if (!translator_) {
        translator_ = new Translator(store_, this);
        connect(translator_, &Translator::finished, this, [this](const QString &result){
            translatedText_ = result;
            translated_->setPlainText(result);
            setBusy(false, QString());
        });
        connect(translator_, &Translator::failed, this, [this](const QString &message){
            setBusy(false, message);
        });
    }
    if (!translator_->isConfigured()) {
        status_->setText(translator_->missingConfigHint());
        return;
    }

    setTranslateMode(true);   // 从「只识别」切换过来时展开右侧译文栏
    setBusy(true, tr("正在翻译…"));
    translator_->translate(text, targetLanguageFor(text));
}

void TextToolsWindow::setBusy(bool busy, const QString &message)
{
    busy_ = busy;
    status_->setText(message);
    updateButtons();
}

void TextToolsWindow::updateButtons()
{
    const bool hasText = !source_->toPlainText().trimmed().isEmpty();
    copyBtn_->setEnabled(hasText && !busy_);
    copyTranslatedBtn_->setEnabled(!translatedText_.isEmpty() && !busy_);
    translateBtn_->setEnabled(hasText && !busy_);
}

void TextToolsWindow::copySource()
{
    const QString text = source_->toPlainText();
    if (!text.isEmpty()) QApplication::clipboard()->setText(text);
}

void TextToolsWindow::copyTranslated()
{
    if (!translatedText_.isEmpty())
        QApplication::clipboard()->setText(translatedText_);
}

void TextToolsWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    PanelWindow::keyPressEvent(event);
}
