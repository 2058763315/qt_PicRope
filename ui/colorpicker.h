#pragma once
// =====================================================================
//  ui/colorpicker.h — 全屏桌面取色器
//  捕获虚拟桌面且不压暗画面；左键选中后在右下角打开可拖动结果卡片。
// =====================================================================

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QRect>
#include <QWidget>

class QFrame;
class QLabel;
class QPushButton;
class QTimer;

class ColorPickerOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit ColorPickerOverlay(QWidget *parent = nullptr);

    void start();

signals:
    void colorPicked(const QColor &color, const QPoint &globalPos);
    void cancelled();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void captureScreens();
    void refreshCursor();
    QColor colorAt(const QPointF &localPos) const;
    QPoint pixelAt(const QPointF &localPos) const;
    QRectF magnifierPanelRect() const;
    void finishPick(const QColor &color, const QPoint &globalPos);
    void cancelPick();

    QImage desktop_;
    QRect virtualGeometry_;
    qreal pixelScale_ = 1.0;
    QPointF cursorLocal_;
    bool hasCursor_ = false;
    bool finished_ = false;
    QTimer *trackTimer_ = nullptr;
};

class ColorPickerResult : public QWidget
{
    Q_OBJECT
public:
    explicit ColorPickerResult(QWidget *parent = nullptr);

    void showColor(const QColor &color, const QPoint &globalAnchor);
    void reopen();
    bool hasColor() const;

signals:
    void closed();
    void valueCopied(const QString &value);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void applyStyle();
    void copyValue(const QString &value, QPushButton *button);
    void positionAtCorner(const QPoint &globalAnchor);

    QFrame *card_ = nullptr;
    QLabel *swatch_ = nullptr;
    QLabel *hexValue_ = nullptr;
    QLabel *rgbValue_ = nullptr;
    QPushButton *hexCopy_ = nullptr;
    QPushButton *rgbCopy_ = nullptr;
    QString hex_;
    QString rgb_;
    QColor lastColor_;
    QPoint lastAnchor_;
    bool dragging_ = false;
    QPoint dragOffset_;
};
