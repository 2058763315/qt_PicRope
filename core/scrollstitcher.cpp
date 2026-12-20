#include "scrollstitcher.h"

#include <QHash>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

constexpr int kMaxArea = 64000000;

ScrollStitcher::ScrollStitcher(const QImage &firstFrame, ScrollStitchAxis axis,
                               int maxExtent, qint64 maxPixels)
    : maxExtent_(maxExtent), maxPixels_(qMin<qint64>(maxPixels, kMaxArea)), axis_(axis)
{
    if (firstFrame.isNull() || firstFrame.width() < 16 || firstFrame.height() < 16)
        return;
    width_ = firstFrame.width();
    height_ = firstFrame.height();
    if (width_ > maxExtent_ || height_ > maxExtent_
        || qint64(width_) * height_ > maxPixels_) {
        limitReached_ = true;
        return;
    }

    candidateImage_ = firstFrame.convertToFormat(QImage::Format_ARGB32);
    candidateImage_.setDevicePixelRatio(1.0);
    canvas_ = QImage(width_, height_, QImage::Format_ARGB32_Premultiplied);
    if (candidateImage_.isNull() || canvas_.isNull()) return;
    canvas_.setDevicePixelRatio(1.0);
    canvas_.fill(Qt::black);
    {
        QPainter painter(&canvas_);
        painter.drawImage(0, 0, candidateImage_);
    }
    loadPixels(candidateImage_, &before_);
    covered_ = QRegion(QRect(0, 0, width_, height_));
    position_ = QPoint();
    valid_ = true;
}

int ScrollStitcher::colorDistance(QRgb a, QRgb b)
{
    return qAbs(qRed(a) - qRed(b))
        + qAbs(qGreen(a) - qGreen(b))
        + qAbs(qBlue(a) - qBlue(b));
}

int ScrollStitcher::energy(int distance)
{
    return distance < 22 ? 0 : (distance > 320 ? 298 : distance - 22);
}

int ScrollStitcher::sum3(QRgb a, QRgb b, QRgb c, int shift)
{
    return int((a >> shift) & 255u)
        + int((b >> shift) & 255u)
        + int((c >> shift) & 255u);
}

quint32 ScrollStitcher::signature(const QVector<QRgb> &pixels, int pos, int stride)
{
    const auto mix = [](quint32 hash, QRgb color) {
        return hash * 16777619u ^ ((quint32(color) & 0x00f0f0f0u) >> 4);
    };
    int p = pos;
    quint32 value = mix(37u, pixels[p]);
    value = mix(value, pixels[p - 1]);
    value = mix(value, pixels[p + 1]);
    value = mix(value, pixels[p - stride]);
    value = mix(value, pixels[p + stride]);
    value = mix(value, pixels[p - 3 * stride - 3]);
    value = mix(value, pixels[p - 3 * stride + 3]);
    value = mix(value, pixels[p + 3 * stride - 3]);
    value = mix(value, pixels[p + 3 * stride + 3]);
    value = mix(value, pixels[p - 6 * stride + 1]);
    value = mix(value, pixels[p + 6 * stride - 1]);
    value = mix(value, pixels[p + stride - 6]);
    value = mix(value, pixels[p - stride + 6]);
    return value ^ (value >> 16);
}

void ScrollStitcher::loadPixels(const QImage &image, QVector<QRgb> *pixels) const
{
    const QImage rgb = image.convertToFormat(QImage::Format_ARGB32);
    pixels->resize(width_ * height_);
    for (int y = 0; y < height_; ++y) {
        std::memcpy(pixels->data() + y * width_,
                    rgb.constScanLine(y),
                    size_t(width_) * sizeof(QRgb));
    }
}

void ScrollStitcher::prepareSamples()
{
    samples_.clear();
    unchanged_ = false;
    const int step = qMax(1, int(std::ceil(
        std::sqrt(double(width_) * height_ / 160000.0))));
    const int marginX = qMin(21, qMax(7, width_ / 26));
    const int marginY = qMin(21, qMax(7, height_ / 26));
    const int centreX = width_ / 8;
    const int centreY = height_ / 8;
    x0_ = width_;
    y0_ = height_;
    x1_ = 0;
    y1_ = 0;
    int left = width_, right = 0, top = height_, bottom = 0;

    for (int y = marginY; y < height_ - marginY; y += step) {
        const int start = marginX + ((y / step * 53) % step);
        int p = y * width_ + start;
        for (int x = start; x < width_ - marginX; x += step, p += step) {
            if (colorDistance(before_[p], after_[p]) < 19)
                continue;
            left = qMin(left, x);
            right = qMax(right, x + 1);
            top = qMin(top, y);
            bottom = qMax(bottom, y + 1);
            if (y >= centreY && y < height_ - centreY) {
                x0_ = qMin(x0_, x);
                x1_ = qMax(x1_, x + 1);
            }
            if (x >= centreX && x < width_ - centreX) {
                y0_ = qMin(y0_, y);
                y1_ = qMax(y1_, y + 1);
            }
            samples_.append(p);
        }
    }

    const int limit = qMax(7, int(double(width_) * height_
                                   / (double(step) * step * 18000.0)));
    // 小范围悬停、光标闪烁不应触发大位移搜索，也不更新参考帧。
    unchanged_ = samples_.size() < limit
        || ((right - left) * 4 <= width_ && (bottom - top) * 4 <= height_);
    if (unchanged_) return;

    if (x1_ <= x0_ || width_ < 160) {
        const int edge = width_ < 160 ? 2 : marginX;
        x0_ = edge;
        x1_ = width_ - edge;
    }
    if (y1_ <= y0_ || height_ < 160) {
        const int edge = height_ < 160 ? 2 : marginY;
        y0_ = edge;
        y1_ = height_ - edge;
    }
    x0_ = qMin(x0_, width_ / 3);
    y0_ = qMin(y0_, height_ / 3);
    x1_ = qMax(x1_, width_ - width_ / 3);
    y1_ = qMax(y1_, height_ - height_ / 3);
}

bool ScrollStitcher::hasEdge(const QVector<QRgb> &pixels, int pos, int stride) const
{
    const QRgb centre = pixels[pos];
    return colorDistance(centre, pixels[pos - stride]) > 45
        || colorDistance(centre, pixels[pos + stride]) > 45
        || colorDistance(centre, pixels[pos - stride * 3]) > 65
        || colorDistance(centre, pixels[pos + stride * 3]) > 65;
}

bool ScrollStitcher::compatible(const QVector<QRgb> &first, int p,
                                const QVector<QRgb> &second, int q,
                                int stride, int cross) const
{
    if (colorDistance(first[p], second[q]) > 96) return false;
    int error = colorDistance(first[p - stride], second[q - stride])
        + colorDistance(first[p + stride], second[q + stride]);
    if (error > 205) return false;
    error += colorDistance(first[p - 3 * stride], second[q - 3 * stride])
        + colorDistance(first[p + 3 * stride], second[q + 3 * stride]);
    if (error > 310) return false;
    return error + colorDistance(first[p - cross], second[q - cross])
        + colorDistance(first[p + cross], second[q + cross]) <= 375;
}

void ScrollStitcher::addCandidate(const QPoint &delta, int strength)
{
    if (strength <= 0 || delta.isNull()
        || qAbs(delta.x()) >= width_ || qAbs(delta.y()) >= height_)
        return;
    for (Candidate &candidate : candidates_) {
        if (candidate.delta == delta) {
            candidate.strength = qMax(candidate.strength, strength);
            return;
        }
    }
    candidates_.append({ delta, strength, 1.0 });
}

void ScrollStitcher::axisCandidates(bool vertical, int drift)
{
    const int length = vertical ? height_ : width_;
    const int stride = vertical ? width_ : 1;
    const int cross = vertical ? 1 : width_;
    const int range = length - qMax(18, length / 11);
    if (range <= 1) return;

    votes_.fill(0, 2 * length + 1);
    const int budget = drift == 0
        ? qMin(144, qMax(58, 150000 / qMax(1, length)))
        : 58;

    for (int reverse = 0; reverse < 2; ++reverse) {
        const QVector<QRgb> &first = reverse == 0 ? before_ : after_;
        const QVector<QRgb> &second = reverse == 0 ? after_ : before_;
        int eligible = 0;
        for (int p : samples_) {
            if (hasEdge(first, p, stride)) ++eligible;
        }
        if (eligible == 0) continue;

        int accumulator = eligible / 2;
        const int shift = (reverse == 0 ? -drift : drift) * cross;
        for (int p : samples_) {
            if (!hasEdge(first, p, stride)) continue;
            accumulator += budget;
            if (accumulator < eligible) continue;
            accumulator -= eligible;

            const int coordinate = vertical ? p / width_ : p % width_;
            const int low = qMax(coordinate - range, 4);
            const int high = qMin(length - 4, coordinate + range);
            matches_.clear();
            for (int k = low; k <= high; ++k) {
                if (k == coordinate) continue;
                const int q = p + stride * (k - coordinate) + shift;
                if (!compatible(first, p, second, q, stride, cross))
                    continue;
                matches_.append(reverse == 0 ? coordinate - k : k - coordinate);
            }
            if (matches_.isEmpty()) continue;
            const int value = 256 / matches_.size();
            for (int delta : matches_) {
                const int index = length + delta;
                if (index >= 0 && index < votes_.size())
                    votes_[index] += value;
            }
        }
    }

    QVector<Candidate> best;
    for (int delta = -range; delta <= range; ++delta) {
        if (delta == 0) continue;
        const int value = votes_.value(length + delta);
        if (value < 16) continue;
        const double balance = std::sqrt(double(length)
                                         / qMax(1, length - qAbs(delta)));
        const Candidate candidate{
            vertical ? QPoint(drift, delta) : QPoint(delta, drift),
            int(std::lround(value * balance)),
            1.0
        };
        auto it = best.begin();
        while (it != best.end() && it->strength >= candidate.strength) ++it;
        best.insert(it, candidate);
        if (best.size() > 24) best.removeLast();
    }
    for (const Candidate &candidate : best)
        addCandidate(candidate.delta, candidate.strength);
}

void ScrollStitcher::diagonalCandidates()
{
    QHash<quint32, QVector<int>> anchors;
    const int skip = qMax(1, (samples_.size() + 6399) / 6400);
    for (int i = 0; i < samples_.size(); i += skip) {
        const int p = samples_[i];
        if (!hasEdge(before_, p, 1) || !hasEdge(before_, p, width_))
            continue;
        const quint32 key = signature(before_, p, width_);
        QVector<int> &list = anchors[key];
        if (list.size() >= 14) continue;
        list.append(p);
    }
    if (anchors.isEmpty()) return;

    QHash<quint64, int> bins;
    for (int y = 7; y < height_ - 7; ++y) {
        int p = y * width_ + 7;
        for (int x = 7; x < width_ - 7; ++x, ++p) {
            if (after_[p] == before_[p]
                || !hasEdge(after_, p, 1) || !hasEdge(after_, p, width_))
                continue;
            const auto it = anchors.constFind(signature(after_, p, width_));
            if (it == anchors.constEnd() || it->size() >= 14) continue;
            for (int q : *it) {
                const int dx = q % width_ - x;
                const int dy = q / width_ - y;
                if (dx == 0 || dy == 0
                    || qAbs(dy) > height_ * 6 / 7
                    || qAbs(dx) > width_ * 6 / 7)
                    continue;
                const quint64 key = (quint64(quint32(dy + height_)) << 32)
                    | quint32(dx + width_);
                const auto found = bins.constFind(key);
                if (found == bins.constEnd() && bins.size() > 64000)
                    continue;
                bins[key] = found == bins.constEnd() ? 1 : found.value() + 1;
            }
        }
    }

    QVector<Candidate> best;
    for (auto it = bins.constBegin(); it != bins.constEnd(); ++it) {
        if (it.value() < 3) continue;
        const int dx = int(it.key() & 0xffffffffu) - width_;
        const int dy = int(it.key() >> 32) - height_;
        const Candidate candidate{ QPoint(dx, dy), it.value(), 1.0 };
        auto pos = best.begin();
        while (pos != best.end() && pos->strength >= candidate.strength) ++pos;
        best.insert(pos, candidate);
        if (best.size() > 10) best.removeLast();
    }
    for (const Candidate &candidate : best)
        addCandidate(candidate.delta, candidate.strength);
}

void ScrollStitcher::gridCandidates()
{
    const int rangeX = axis_ == ScrollStitchAxis::Vertical
        ? 0 : width_ - qMax(24, qRound(width_ * 0.08));
    const int rangeY = axis_ == ScrollStitchAxis::Horizontal
        ? 0 : height_ - qMax(24, qRound(height_ * 0.08));
    const int stepX = rangeX > 0
        ? qMax(4, qRound(width_ / (axis_ == ScrollStitchAxis::Omnidirectional ? 24.0 : 48.0)))
        : 1;
    const int stepY = rangeY > 0
        ? qMax(4, qRound(height_ / (axis_ == ScrollStitchAxis::Omnidirectional ? 24.0 : 48.0)))
        : 1;

    QVector<Candidate> best;
    const auto consider = [&](int dx, int dy) {
        if (dx == 0 && dy == 0) return;
        const QPoint delta(dx, dy);
        const double error = probe(delta);
        if (error > 1.15) return;
        const Candidate candidate{ delta, int((1.15 - error) * 10000.0), error };
        auto pos = best.begin();
        while (pos != best.end() && pos->error <= candidate.error) ++pos;
        best.insert(pos, candidate);
        if (best.size() > 32) best.removeLast();
    };

    if (rangeX == 0) {
        for (int dy = -rangeY; dy <= rangeY; dy += stepY)
            consider(0, dy);
        consider(0, rangeY);
    } else if (rangeY == 0) {
        for (int dx = -rangeX; dx <= rangeX; dx += stepX)
            consider(dx, 0);
        consider(rangeX, 0);
    } else {
        for (int dy = -rangeY; dy <= rangeY; dy += stepY) {
            for (int dx = -rangeX; dx <= rangeX; dx += stepX)
                consider(dx, dy);
        }
        consider(rangeX, rangeY);
        consider(-rangeX, -rangeY);
    }
    if (!lastShift_.isNull()) consider(lastShift_.x(), lastShift_.y());

    // 粗网格只负责找到谷底附近；逐级缩小整个邻域窗口，避免细节纹理
    // 的 1~2px 局部极小值让单步爬坡停错位置。
    const int seedCount = qMin(16, best.size());
    for (int seedIndex = 0; seedIndex < seedCount; ++seedIndex) {
        const Candidate seed = best.at(seedIndex);
        QPoint center = seed.delta;
        double centerError = probe(center);
        int radius = qMax(stepX, stepY);
        while (radius > 0) {
            const int stageStep = qMax(1, radius / 3);
            QPoint stageBest = center;
            double stageError = centerError;
            QVector<int> xOffsets;
            QVector<int> yOffsets;
            if (rangeX == 0 || stepX == 1) xOffsets.append(0);
            else {
                for (int ox = -radius; ox <= radius; ox += stageStep)
                    xOffsets.append(ox);
            }
            if (rangeY == 0 || stepY == 1) yOffsets.append(0);
            else {
                for (int oy = -radius; oy <= radius; oy += stageStep)
                    yOffsets.append(oy);
            }
            for (int oy : yOffsets) {
                for (int ox : xOffsets) {
                    const QPoint next(center.x() + ox, center.y() + oy);
                    if (next.isNull() || qAbs(next.x()) > rangeX
                        || qAbs(next.y()) > rangeY) {
                        continue;
                    }
                    const double error = probe(next);
                    if (error + 1e-9 < stageError) {
                        stageError = error;
                        stageBest = next;
                    }
                }
            }
            center = stageBest;
            centerError = stageError;
            if (stageStep == 1) break;
            radius = stageStep;
        }
        addCandidate(center, qMax(seed.strength, 64));
        addCandidate(seed.delta, seed.strength);
    }
}

double ScrollStitcher::probe(const QPoint &delta) const
{
    if (qAbs(delta.x()) >= width_ || qAbs(delta.y()) >= height_)
        return 2.0;
    const int stride = delta.y() * width_ + delta.x();
    const int startX = qMax(3, 3 - delta.x());
    const int endX = qMin(width_ - 3, width_ - 3 - delta.x());
    const int startY = qMax(3, 3 - delta.y());
    const int endY = qMin(height_ - 3, height_ - 3 - delta.y());
    double signal = 0.0;
    int count = 0;
    QVector<double> losses;
    losses.reserve(qMin(2400, qMax(32, samples_.size() / qMax(1, samples_.size() / 1800))));
    const int skip = qMax(1, samples_.size() / 1800);
    for (int i = skip / 2; i < samples_.size(); i += skip) {
        const int p = samples_[i];
        const int x = p % width_;
        const int y = p / width_;
        const int change = energy(colorDistance(before_[p], after_[p]));
        if (change == 0) continue;

        const int shiftedX = x + delta.x();
        const int shiftedY = y + delta.y();
        if (x >= startX && x < endX && y >= startY && y < endY
            && shiftedX >= 0 && shiftedX < width_
            && shiftedY >= 0 && shiftedY < height_) {
            const int q = p + stride;
            const int gradient = qMax(
                colorDistance(before_[q], before_[q - 1])
                    + colorDistance(before_[q], before_[q + 1]),
                colorDistance(before_[q], before_[q - width_])
                    + colorDistance(before_[q], before_[q + width_]));
            if (gradient < 28) continue;
            const int mismatch = qMin(180,
                colorDistance(before_[q], after_[p]));
            const double weight = qMin(1.0, change / 120.0);
            losses.append(qMin(1.0, mismatch / 165.0));
            signal += weight;
            ++count;
        }

        const int reverseX = x - delta.x();
        const int reverseY = y - delta.y();
        if (reverseX >= startX && reverseX < endX
            && reverseY >= startY && reverseY < endY) {
            const int q = p - stride;
            const int gradient = qMax(
                colorDistance(before_[p], before_[p - 1])
                    + colorDistance(before_[p], before_[p + 1]),
                colorDistance(before_[p], before_[p - width_])
                    + colorDistance(before_[p], before_[p + width_]));
            if (gradient < 28) continue;
            const int mismatch = qMin(180,
                colorDistance(before_[p], after_[q]));
            const double weight = qMin(1.0, change / 120.0);
            losses.append(qMin(1.0, mismatch / 165.0));
            signal += weight;
            ++count;
        }
    }
    if (signal < 1.2 || count < 8) return 2.0;
    double full = 0.0;
    for (double loss : losses) full += loss;
    full /= qMax(1, losses.size());
    const int trimCount = qMax(1, losses.size() * 3 / 4);
    std::nth_element(losses.begin(), losses.begin() + trimCount - 1, losses.end());
    double trimmed = 0.0;
    for (int i = 0; i < trimCount; ++i) trimmed += losses.at(i);
    // 主分数裁掉少量悬停 / 动画离群点；未裁剪残差只占较小权重，
    // 用于让相差 1~2px 的候选通过边缘细节分出高下。
    return trimmed / trimCount + 0.12 * full;
}

int ScrollStitcher::edgeError(int beforePos, int afterPos, int step) const
{
    int result = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const int a = sum3(before_[beforePos - step],
                           before_[beforePos],
                           before_[beforePos + step], shift);
        const int b = sum3(after_[afterPos - step],
                           after_[afterPos],
                           after_[afterPos + step], shift);
        result += qAbs(a - b);
    }
    return result;
}

double ScrollStitcher::validate(const QPoint &delta) const
{
    const int dx = delta.x();
    const int dy = delta.y();
    const int left = qMax(3, 3 - dx);
    const int top = qMax(3, 3 - dy);
    const int right = qMin(width_ - 3, width_ - 3 - dx);
    const int bottom = qMin(height_ - 3, height_ - 3 - dy);
    const int width = right - left;
    const int height = bottom - top;
    if (width < 16 || height < 16) return 2.0;
    if (width < qMax(16, width_ / 12)
        || height < qMax(16, height_ / 12)) {
        return 2.0;
    }

    const int step = qMax(1, int(std::sqrt(
        double(width) * height / 18000.0)));
    const int stride = dy * width_ + dx;
    double signal = 0.0;
    QVector<double> losses;
    losses.reserve(qMin(24000, qMax(64, width * height / 36)));
    int moved = 0;
    int close = 0;
    int textured = 0;
    int xMin = right;
    int xMax = left;
    int yMin = bottom;
    int yMax = top;
    int count = 0;

    for (int y = top; y < bottom; y += step) {
        const int start = left + ((y / step * 37) % step);
        int p = y * width_ + start;
        for (int x = start; x < right; x += step, p += step) {
            const int q = p + stride;
            const QRgb oldPixel = before_[p];
            const QRgb currentPixel = after_[p];
            const int change = colorDistance(oldPixel, currentPixel);
            if (change < 10) continue;

            const QRgb predicted = before_[q];
            const int mismatch = colorDistance(predicted, currentPixel);
            const int gradientX =
                colorDistance(predicted, before_[q - 1])
                + colorDistance(predicted, before_[q + 1]);
            const int gradientY =
                colorDistance(predicted, before_[q - width_])
                + colorDistance(predicted, before_[q + width_]);
            const int gradient = qMax(gradientX, gradientY);
            if (gradient < 28) continue;
            // 局部悬停、光标闪动或网页小动画只会改变很小一块画面；
            // 逐点封顶后它们只占很小权重，不会再把整帧判成未对齐。
            const double weight = qMin(1.0, change / 120.0)
                * (0.45 + 0.55 * qMin(1.0, gradient / 110.0));
            const double loss = qMin(1.0, mismatch / 165.0);
            losses.append(loss);
            signal += weight;
            ++moved;

            const bool matched = mismatch <= 42;
            if (matched) {
                ++close;
                xMin = qMin(xMin, x);
                xMax = qMax(xMax, x);
                yMin = qMin(yMin, y);
                yMax = qMax(yMax, y);
            }

            if (gradient >= 56 && change >= 28) {
                ++textured;
            }
            if (mismatch < 86) ++count;
        }
    }

    if (signal < 7.0 || moved < 24 || close < qMax(12, moved / 3)
        || count < 18 || textured < 10) {
        return 2.0;
    }
    const int spreadX = xMax - xMin;
    const int spreadY = yMax - yMin;
    if (spreadX < qMax(12, width / 16)
        && spreadY < qMax(12, height / 16)) {
        return 2.0;
    }
    // 悬停框、滚动条滑块和小动画会集中在少量样本上。截掉最差的 25%
    // 后再计算平均残差，静止 / 动态装饰就不会压过占多数的正文配准。
    std::sort(losses.begin(), losses.end());
    const int trimCount = qMax(1, losses.size() * 3 / 4);
    double trimmed = 0.0;
    for (int i = 0; i < trimCount; ++i) trimmed += losses.at(i);
    const double score = trimmed / trimCount;
    return score > 0.42 ? 2.0 : score;
}

ScrollStitcher::ChooseResult ScrollStitcher::chooseMotion(
    Motion *motion, double maxScore)
{
    if (candidates_.isEmpty()) return ChooseResult::None;
    for (Candidate &candidate : candidates_) {
        candidate.error = probe(candidate.delta);
        if (!expectedDirection_.isNull()
            && candidate.delta.x() * expectedDirection_.x()
                   + candidate.delta.y() * expectedDirection_.y() < 0) {
            // 页面滚到重复段落时，反方向也可能出现几乎相同的画面。
            // 这与实际滚轮方向冲突，提高代价而不是让它抢走正确答案。
            candidate.error += 0.35;
        }
        if (!lastShift_.isNull()
            && candidate.delta.x() * lastShift_.x()
                   + candidate.delta.y() * lastShift_.y() < 0
            && candidate.error < 1.0) {
            candidate.error += 0.00008;
        }
    }
    std::stable_sort(candidates_.begin(), candidates_.end(),
                     [](const Candidate &a, const Candidate &b) {
        if (a.error != b.error) return a.error < b.error;
        return a.strength > b.strength;
    });

    double best = maxScore;
    double second = 2.0;
    QPoint bestDelta;
    int support = 0;
    int tried = 0;
    bool found = false;
    for (const Candidate &candidate : candidates_) {
        if (candidate.error > 1.10 || tried >= 12
            || (best < 0.002 && candidate.error > 0.008)) {
            break;
        }
        ++tried;
        double score = validate(candidate.delta);
        if (score < 2.0) {
            const int overlapArea =
                (width_ - qAbs(candidate.delta.x()))
                * (height_ - qAbs(candidate.delta.y()));
            const double areaFraction =
                double(overlapArea) / qMax(1, width_ * height_);
            if (axis_ == ScrollStitchAxis::Omnidirectional
                && overlapArea * 16 < width_ * height_) {
                score = 2.0;
            } else {
                // 同样可信时优先保留更大重叠区，并让像素级 probe 给
                // 相差几像素的近似解做最终排序。
                score += 0.025 * (1.0 - areaFraction)
                    + 0.04 * qMin(1.0, candidate.error);
            }
        }
        if (!expectedDirection_.isNull()
            && candidate.delta.x() * expectedDirection_.x()
                   + candidate.delta.y() * expectedDirection_.y() < 0
            && score < 2.0) {
            score += 0.35;
        }
        if (score < 0.002 && best < 0.002 && support > 0) {
            const int area = (width_ - qAbs(candidate.delta.x()))
                * (height_ - qAbs(candidate.delta.y()));
            const int strongest = (width_ - qAbs(bestDelta.x()))
                * (height_ - qAbs(bestDelta.y()));
            if (candidate.strength * 8 < support
                || (area * 3 < strongest && candidate.strength * 3 < support)) {
                continue;
            }
        }
        if (found && score < 0.003 && best < 0.003
            && !expectedDirection_.isNull()) {
            const int candidateDirection =
                candidate.delta.x() * expectedDirection_.x()
                + candidate.delta.y() * expectedDirection_.y();
            const int bestDirection =
                bestDelta.x() * expectedDirection_.x()
                + bestDelta.y() * expectedDirection_.y();
            if (candidateDirection > 0 && bestDirection > 0) {
                const int candidateDistance =
                    qAbs(candidate.delta.x()) + qAbs(candidate.delta.y());
                const int bestDistance = qAbs(bestDelta.x()) + qAbs(bestDelta.y());
                if (candidateDistance < bestDistance
                    && candidate.strength * 10 >= support) {
                    best = score;
                    bestDelta = candidate.delta;
                    support = qMax(support, candidate.strength);
                }
                // 同一方向上相隔整数个重复周期的位移属于同一组解，
                // 优先取更小的滚动步长，不要因此把整帧判成“未对齐”。
                continue;
            }
        }
        const int dx = qAbs(candidate.delta.x() - bestDelta.x());
        const int dy = qAbs(candidate.delta.y() - bestDelta.y());
        const int samePeakRadius = qBound(4, qMin(width_, height_) / 120, 12);
        if (found && dx <= samePeakRadius && dy <= samePeakRadius) {
            if (score < best) {
                best = score;
                bestDelta = candidate.delta;
                support = qMax(support, candidate.strength);
            }
            continue;
        }
        if (score < best) {
            if (found) second = qMin(second, best);
            best = score;
            bestDelta = candidate.delta;
            support = candidate.strength;
            found = true;
        } else if (score < second) {
            second = score;
        }
    }
    if (!found || best >= maxScore) return ChooseResult::None;

    const bool ambiguous = second - best
        < qMax(0.0015, best * 0.04);
    if (ambiguous) return ChooseResult::Ambiguous;

    motion->delta = bestDelta;
    if (axis_ == ScrollStitchAxis::Vertical) motion->delta.setX(0);
    if (axis_ == ScrollStitchAxis::Horizontal) motion->delta.setY(0);
    motion->cost = best;
    motion->confidence = qBound(0.0, (second - best) / qMax(1e-6, second), 1.0);
    motion->valid = true;
    preparedDelta_ = motion->delta;
    motion->unchanged = false;
    motion->ambiguous = false;
    return ChooseResult::Found;
}

ScrollStitcher::Motion ScrollStitcher::findMotion(
    const QImage &frame, const QPoint &expectedDirection)
{
    Motion motion;
    preparedDelta_ = QPoint();
    expectedDirection_ = expectedDirection;
    if (!valid_ || frame.isNull() || frame.size() != frameSize()) {
        motion.cost = 2.0;
        return motion;
    }
    candidateImage_ = frame.convertToFormat(QImage::Format_ARGB32);
    if (candidateImage_.isNull()) return motion;
    candidateImage_.setDevicePixelRatio(1.0);
    loadPixels(candidateImage_, &after_);
    prepareSamples();
    if (unchanged_) {
        motion.unchanged = true;
        return motion;
    }

    candidates_.clear();
    if (axis_ != ScrollStitchAxis::Horizontal)
        axisCandidates(true, 0);
    if (axis_ != ScrollStitchAxis::Vertical)
        axisCandidates(false, 0);

    ChooseResult chosen = ChooseResult::None;
    if (axis_ == ScrollStitchAxis::Omnidirectional) {
        // 全向自动滚动的每一步本来就是单轴前进。方向已知时先做便宜的
        // 一维校验，命中后无需每次扫描整个二维候选网格。
        if (!expectedDirection_.isNull()
            && (expectedDirection_.x() == 0 || expectedDirection_.y() == 0)) {
            chosen = chooseMotion(&motion, 0.04);
            if (chosen == ChooseResult::Found) return motion;
            candidates_.clear();
            axisCandidates(true, 0);
            axisCandidates(false, 0);
        }
        // 二维移动不能停在“看起来像纵向”的首个候选上：同时收集横纵、
        // 对角线与网格候选，再按整块重叠区的实际残差统一选最优。
        diagonalCandidates();
        gridCandidates();
        chosen = chooseMotion(&motion);
    } else {
        chosen = chooseMotion(&motion, 0.04);
        if (chosen == ChooseResult::Found) return motion;
        if (chosen == ChooseResult::Ambiguous) {
            motion.ambiguous = true;
            return motion;
        }
        for (int drift = 1; drift <= 3; ++drift) {
            axisCandidates(axis_ == ScrollStitchAxis::Vertical, drift);
            axisCandidates(axis_ == ScrollStitchAxis::Vertical, -drift);
        }
        chosen = chooseMotion(&motion, 0.04);
    }
    if (chosen == ChooseResult::Found) return motion;
    if (chosen == ChooseResult::Ambiguous) {
        motion.ambiguous = true;
        return motion;
    }

    // 个别页面只有平滑色块或很大的滚动步长，再用密集网格兜底。
    candidates_.clear();
    gridCandidates();
    chosen = chooseMotion(&motion);
    if (chosen == ChooseResult::Ambiguous) motion.ambiguous = true;
    return motion;
}

bool ScrollStitcher::expandCanvas(QRect *frameRect)
{
    const QRect oldBounds = covered_.boundingRect();
    const QRect unionRect = oldBounds.united(*frameRect);
    const int allowedWidth = axis_ == ScrollStitchAxis::Vertical
        ? width_ : maxExtent_;
    const int allowedHeight = axis_ == ScrollStitchAxis::Horizontal
        ? height_ : maxExtent_;
    if (unionRect.width() > allowedWidth || unionRect.height() > allowedHeight
        || qint64(unionRect.width()) * unionRect.height() > maxPixels_) {
        limitReached_ = true;
        return false;
    }
    if (canvas_.rect().contains(unionRect)) return true;

    int newWidth = canvas_.width();
    int newHeight = canvas_.height();
    if (unionRect.left() < 0 || unionRect.right() >= newWidth) {
        newWidth = qMin(allowedWidth, qMax(unionRect.width() + qMin(width_, 256),
                                           canvas_.width() * 2));
    }
    if (unionRect.top() < 0 || unionRect.bottom() >= newHeight) {
        newHeight = qMin(allowedHeight, qMax(unionRect.height() + qMin(height_, 256),
                                             canvas_.height() * 2));
    }
    // 先保证已覆盖区域放得下，再把剩余像素预算分给预留空间。
    newWidth = qMin(newWidth, int(maxPixels_ / unionRect.height()));
    newHeight = qMin(newHeight, int(maxPixels_ / newWidth));

    const QPoint target((newWidth - unionRect.width()) / 2,
                        (newHeight - unionRect.height()) / 2);
    const QPoint offset = target - unionRect.topLeft();
    QImage expanded(newWidth, newHeight, QImage::Format_ARGB32_Premultiplied);
    if (expanded.isNull()) {
        limitReached_ = true;
        return false;
    }
    expanded.setDevicePixelRatio(1.0);
    expanded.fill(Qt::black);
    {
        QPainter painter(&expanded);
        painter.drawImage(offset, canvas_);
    }
    canvas_ = expanded;
    covered_ = covered_.translated(offset);
    position_ += offset;
    canvasShift_ += offset;
    frameRect->translate(offset);
    return true;
}

int ScrollStitcher::fixedEdgeDepth(const QPoint &delta) const
{
    // 仅在单轴向外扩展时处理完全静止的边栏，不改写全向扫描的交叠区。
    if (axis_ == ScrollStitchAxis::Omnidirectional) return 0;
    const bool vertical = axis_ == ScrollStitchAxis::Vertical;
    const int shift = vertical ? delta.y() : delta.x();
    const int length = vertical ? height_ : width_;
    const int span = vertical ? width_ : height_;
    const int stride = vertical ? width_ : 1;
    const int cross = vertical ? 1 : width_;
    const int limit = qMin(length / 4, length - qAbs(shift));
    for (int depth = 0; depth < limit; ++depth) {
        int p = (shift > 0 ? length - 1 - depth : depth) * stride;
        for (int i = 0; i < span; ++i, p += cross) {
            if (before_[p] != after_[p]) return depth;
        }
    }
    return limit;
}

bool ScrollStitcher::addFrame(const QPoint &delta, bool *addedNewContent)
{
    if (addedNewContent) *addedNewContent = false;
    if (!valid_ || delta.isNull() || delta != preparedDelta_) return false;
    QRect frameRect(position_ + delta, frameSize());
    if (!canvas_.rect().contains(frameRect.united(covered_.boundingRect()))
        && !expandCanvas(&frameRect)) {
        return false;
    }

    QRegion fresh = QRegion(frameRect).subtracted(covered_);
    if (!fresh.isEmpty()) {
        // 用新帧的正文覆盖原画布边缘处的固定工具栏，避免每个滚动步长重复一次。
        const int depth = fixedEdgeDepth(delta);
        if (depth > 0) {
            QRect edge = covered_.boundingRect();
            if (delta.y() > 0) edge.setTop(edge.bottom() - depth + 1);
            else if (delta.y() < 0) edge.setBottom(edge.top() + depth - 1);
            else if (delta.x() > 0) edge.setLeft(edge.right() - depth + 1);
            else edge.setRight(edge.left() + depth - 1);
            fresh += edge.intersected(frameRect);
        }
        QPainter painter(&canvas_);
        painter.setClipRegion(fresh);
        painter.drawImage(frameRect.topLeft(), candidateImage_);
        if (addedNewContent) *addedNewContent = true;
    }
    covered_ = covered_.united(QRegion(frameRect));
    position_ = frameRect.topLeft();
    lastShift_ = delta;
    before_.swap(after_);
    preparedDelta_ = QPoint();
    limitReached_ = false;
    return true;
}

QRegion ScrollStitcher::missingRegion() const
{
    if (!valid_) return QRegion();
    const QRect area = bounds();
    if (area.isEmpty()) return QRegion();
    return QRegion(area).subtracted(covered_);
}

double ScrollStitcher::coverage() const
{
    const QRect area = bounds();
    const qint64 total = qint64(area.width()) * area.height();
    if (total <= 0) return 0.0;
    qint64 missing = 0;
    const QRegion missingArea = missingRegion();
    const auto rects = missingArea.rects();
    for (const QRect &rect : rects)
        missing += qint64(rect.width()) * rect.height();
    return qBound(0.0, 1.0 - double(missing) / double(total), 1.0);
}
