#pragma once
// =====================================================================
//  ui/record.h — 录屏交互界面
//   RecordOverlay：选择录制区域（全屏 / 窗口 / 自定义框选）
//   RecordBar：录制中的悬浮控制条（计时、暂停、取消、停止）
//   RecordFrame：录制区域边框（画在选区外侧，不会被录进画面）
// =====================================================================

#include <QWidget>
#include <QImage>
#include <QRect>
#include <QPointF>
#include <QElapsedTimer>

class QAbstractButton;
class QLabel;
class QTimer;
class StateStore;

class RecordOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit RecordOverlay(StateStore *store, QWidget *parent = nullptr);

signals:
    void confirmed(const QRect &globalLogical, const QString &screenName);
    void cancelled();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    enum class Operation { None, Create, Move, Resize, WindowClick };

    void captureScreens();
    void buildBar();
    void updateBarGeometry();
    void updateBarState();
    void updateAutoWindow();
    int  handleAt(const QPointF &pos) const;
    QRect handleRect(int index) const;
    QPointF clampToWindow(const QPointF &pos) const;
    bool hasSelection() const;
    void startRecording();

    QImage desktop_;
    QRect virtualGeometry_;
    qreal pixelScale_ = 1.0;

    QRect selection_;
    QRect pressSelection_;
    QPointF pressPoint_;
    Operation operation_ = Operation::None;
    int activeHandle_ = -1;
    bool autoWindow_ = false;

    QWidget *bar_ = nullptr;
    QLabel *sizeLabel_ = nullptr;
    QAbstractButton *startButton_ = nullptr;
    StateStore *store_ = nullptr;
};

// ---------------------------------------------------------------------
class RecordBar : public QWidget
{
    Q_OBJECT
public:
    explicit RecordBar(QWidget *parent = nullptr);

    void placeFor(const QRect &globalRegion);   // 放到录制区域底部（空间不足时放上方/内部）
    void startClock();
    void setPaused(bool paused);
    qint64 elapsedMs() const;

signals:
    void pausedChanged(bool paused);
    void stopRequested();
    void cancelRequested();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;

private:
    void tick();
    void updateText();

    QElapsedTimer clock_;
    qint64 pausedTotal_ = 0;
    qint64 pauseStart_ = -1;
    bool paused_ = false;
    QTimer *timer_ = nullptr;
    QLabel *timeLabel_ = nullptr;
    QAbstractButton *pauseButton_ = nullptr;
    QPoint dragOffset_;
    bool dragging_ = false;
};

// ---------------------------------------------------------------------
class RecordFrame : public QWidget
{
public:
    explicit RecordFrame(const QRect &globalRegion, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
};
