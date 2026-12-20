#pragma once
// =====================================================================
//  core/scrollstitcher.h — 长截图增量拼接器
//  以已接受画面为参考做平移配准，维护真实覆盖区域与可扩容画布。
// =====================================================================

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QRegion>
#include <QSize>
#include <QVector>

enum class ScrollStitchAxis {
    Vertical = 0,
    Horizontal,
    Omnidirectional
};

class ScrollStitcher
{
public:
    struct Motion {
        QPoint delta;
        double cost = 1.0;
        double confidence = 0.0;
        bool valid = false;
        bool unchanged = false;
        bool ambiguous = false;
    };

    ScrollStitcher(const QImage &firstFrame, ScrollStitchAxis axis,
                   int maxExtent = 30000, qint64 maxPixels = 64000000);

    bool isValid() const { return valid_; }
    QSize frameSize() const { return QSize(width_, height_); }
    QPoint position() const { return position_; }
    QRect bounds() const { return covered_.boundingRect(); }
    // 内容坐标系的坐标不随可扩容画布的搬运而变化，适合保存用户手动
    // 划出的目标范围，并在自动补齐过程中判断该范围是否已经 100% 覆盖。
    QPoint canvasShift() const { return canvasShift_; }
    QPoint positionInContent() const { return position_ - canvasShift_; }
    QRect contentBounds() const { return covered_.boundingRect().translated(-canvasShift_); }
    QRegion coveredInContent() const { return covered_.translated(-canvasShift_); }
    QRegion missingRegion() const;
    double coverage() const;
    bool limitReached() const { return limitReached_; }

    const QImage &canvas() const { return canvas_; }

    // 将 frame 与上一张已接受画面配准；结果中的 delta 是当前帧相对上一帧
    // 左上角的位移。画面没变化时 unchanged=true。expectedDirection 非零时
    // 用作消歧先验，避免重复内容把滚动方向判反；方向由调用方按实际滚轮给出。
    Motion findMotion(const QImage &frame,
                      const QPoint &expectedDirection = QPoint());

    // 接受 findMotion 得到的位移并写入画布。addedNewContent 表示本次是否
    // 覆盖了此前未采集过的像素（来回滚过已有区域时可以为 false）。
    bool addFrame(const QPoint &delta, bool *addedNewContent = nullptr);

private:
    struct Candidate {
        QPoint delta;
        int strength = 0;
        double error = 1.0;
    };

    enum class ChooseResult {
        None,
        Found,
        Ambiguous
    };

    void loadPixels(const QImage &image, QVector<QRgb> *pixels) const;
    void prepareSamples();
    void axisCandidates(bool vertical, int drift);
    void diagonalCandidates();
    void gridCandidates();
    ChooseResult chooseMotion(Motion *motion, double maxScore = 0.24);
    void addCandidate(const QPoint &delta, int strength);

    double probe(const QPoint &delta) const;
    double validate(const QPoint &delta) const;
    int edgeError(int beforePos, int afterPos, int step) const;
    bool expandCanvas(QRect *frameRect);
    int fixedEdgeDepth(const QPoint &delta) const;

    static int colorDistance(QRgb a, QRgb b);
    static int energy(int distance);
    static int sum3(QRgb a, QRgb b, QRgb c, int shift);
    static quint32 signature(const QVector<QRgb> &pixels, int pos, int stride);

    bool hasEdge(const QVector<QRgb> &pixels, int pos, int stride) const;
    bool compatible(const QVector<QRgb> &first, int p,
                    const QVector<QRgb> &second, int q,
                    int stride, int cross) const;

    int width_ = 0;
    int height_ = 0;
    int maxExtent_ = 30000;
    qint64 maxPixels_ = 64000000;
    ScrollStitchAxis axis_ = ScrollStitchAxis::Vertical;
    bool valid_ = false;
    bool limitReached_ = false;
    bool unchanged_ = false;
    QPoint preparedDelta_;
    QPoint expectedDirection_;

    QImage canvas_;
    QImage candidateImage_;
    QRegion covered_;
    QPoint position_;
    QPoint lastShift_;
    QPoint canvasShift_;

    QVector<QRgb> before_;
    QVector<QRgb> after_;
    QVector<int> samples_;
    QVector<int> matches_;
    QVector<int> votes_;
    QVector<Candidate> candidates_;

    int x0_ = 0;
    int y0_ = 0;
    int x1_ = 0;
    int y1_ = 0;
};
