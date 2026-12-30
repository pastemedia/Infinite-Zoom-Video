#include "alignment.h"
#include <algorithm>
#include <array>

namespace oz {
Project isolatedScene(const Project &source, int index) {
    Project p = source;
    check(index >= 0 && index < p.steps().size(), "No scene at this position");
    auto id = p.steps()[index].scene;
    Step single;
    single.scene = id;
    p.scenes = {{id, p.scenes.value(id)}};
    p.routes = {{p.active, {single}}};
    p.secondRoute.clear();
    p.mode = "Forward";
    p.captions.clear();
    p.audio = {};
    p.backing = {};
    p.clips.clear();
    p.shutter = 0;
    return p;
}
Step Alignment::placement(const Step &before) const {
    check(accepted, "No reliable alignment");
    Step result = before;
    result.quad.clear();
    result.seam = {};
    result.x = x;
    result.y = y;
    result.r = scale;
    return result;
}

namespace {
// A summed-area table makes the search independent of the original asset resolution.
// Resize both rendered canvases to the same square so all geometry is normalized.
struct Field {
    int n, stride;
    std::vector<int> sum;
    Field(const QImage &im, int side) : n(side), stride(side + 1), sum(stride * stride) {
        auto image = im.scaled(n, n, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                         .convertToFormat(QImage::Format_RGB32);
        check(!image.isNull(), "Cannot build alignment preview");
        for (int y = 0; y < n; ++y) {
            auto line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            int row = 0;
            for (int x = 0; x < n; ++x) {
                row += qGray(line[x]);
                sum[(y + 1) * stride + x + 1] = sum[y * stride + x + 1] + row;
            }
        }
    }
    double box(int x, int y, int w, int h) const {
        auto p = sum.data() + y * stride + x;
        return double(p[0] - p[w] - p[h * stride] + p[h * stride + w]) / (w * h);
    }
};
struct Fit {
    int x, y, w;
    double score;
};
bool distinct(const Fit &a, const Fit &b) {
    double d = .12 * qMin(a.w, b.w);
    return std::abs(a.x - b.x) > d || std::abs(a.y - b.y) > d || std::abs(a.w - b.w) > d;
}
struct Pattern {
    int count;
    std::vector<double> cells;
    double norm = 0;
    Pattern(const Field &child, int side) : count(side) {
        double mean = 0;
        for (int y = 0; y < count; ++y)
            for (int x = 0; x < count; ++x) {
                int s = child.n / count;
                cells.push_back(child.box(x * s, y * s, s, s));
                mean += cells.back();
            }
        mean /= cells.size();
        for (auto &v : cells) {
            v -= mean;
            norm += v * v;
        }
    }
    double score(const Field &parent, int x, int y, int w) const {
        int edge[33];
        for (int i = 0; i <= count; i++)
            edge[i] = (i * w + count / 2) / count;
        double sum = 0, square = 0, dot = 0;
        int j = 0;
        for (int row = 0; row < count; row++) {
            for (int col = 0; col < count; col++) {
                auto v = parent.box(x + edge[col], y + edge[row], edge[col + 1] - edge[col],
                                    edge[row + 1] - edge[row]);
                sum += v;
                square += v * v;
                dot += cells[j++] * v;
            }
        }
        double variance = square - sum * sum / j;
        return variance < 9 * j || norm < 9 * j ? -1 : dot / std::sqrt(norm * variance);
    }
};
// Keep spatially separate hypotheses. Repeated artwork must survive to the ambiguity test.
void retain(std::vector<Fit> &best, Fit candidate) {
    if (candidate.score < .3 || (best.size() == 16 && candidate.score <= best.back().score))
        return;
    for (auto i = best.begin(); i != best.end(); ++i)
        if (!distinct(*i, candidate)) {
            if (i->score >= candidate.score)
                return;
            best.erase(i);
            break;
        }
    auto pos = std::lower_bound(best.begin(), best.end(), candidate,
                                [](Fit a, Fit b) { return a.score > b.score; });
    best.insert(pos, candidate);
    if (best.size() > 16)
        best.pop_back();
}

// Check independently shifted textured patches against the global estimate.
// Residuals are measured on the 960-square analysis grid.
void support(const Field &parent, const Field &child, const Fit &fit, Alignment &out) {
    bool occupied[4] = {};
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            int stride = child.n / 32;
            double vals[16], mean = 0, norm = 0;
            for (int i = 0; i < 16; i++) {
                vals[i] = child.box((4 * x + i % 4) * stride, (4 * y + i / 4) * stride, stride, stride);
                mean += vals[i] / 16;
            }
            for (auto &v : vals) {
                v -= mean;
                norm += v * v;
            }
            if (norm < 16 * 36)
                continue;
            out.samples++;
            double peak = -1, center = 0;
            for (int dy = -4; dy <= 4; dy++)
                for (int dx = -4; dx <= 4; dx++) {
                    int left = fit.x + dx, top = fit.y + dy;
                    if (left + x * fit.w / 8 < 0 || top + y * fit.w / 8 < 0 ||
                        left + ((x + 1) * fit.w + 7) / 8 > parent.n ||
                        top + ((y + 1) * fit.w + 7) / 8 > parent.n)
                        continue;
                    double dot = 0, sum = 0, sq = 0;
                    for (int i = 0; i < 16; i++) {
                        int u = 4 * x + i % 4, v = 4 * y + i / 4;
                        auto edge = [&](int k) { return (k * fit.w + 16) / 32; };
                        double a = parent.box(left + edge(u), top + edge(v), edge(u + 1) - edge(u),
                                              edge(v + 1) - edge(v));
                        sum += a;
                        sq += a * a;
                        dot += a * vals[i];
                    }
                    double corr = dot / std::sqrt(norm * qMax(1., sq - sum * sum / 16));
                    if (!dx && !dy)
                        center = corr;
                    peak = qMax(peak, corr);
                }
            if (center > .80 && peak - center <= .025) {
                out.inliers++;
                occupied[(x >= 4) + 2 * (y >= 4)] = true;
            }
        }
    out.quadrants = int(std::count(std::begin(occupied), std::end(occupied), true));
}
} // namespace

Alignment matchPortal(const QImage &parent, const QImage &child, const std::atomic_bool &cancel) {
    Alignment out;
    auto reject = [&](QString why) {
        out.reason = why;
        return out;
    };
    check(!parent.isNull() && !child.isNull(), "No artwork to align");
    Field small(parent, 192), target(child, 960);
    Pattern rough(target, 12);
    if (rough.norm < 144 * 36)
        return reject("Too little contrast to identify a unique crop.");
    std::vector<Fit> best;
    for (int w = 16; w <= 182; w = qMin(183, w + qMax(1, w / 20))) {
        if (cancel)
            return reject("Cancelled");
        int step = qMax(1, w / 22);
        for (int y = 0; y < small.n - w + step; y += step)
            for (int x = 0; x < small.n - w + step; x += step) {
                int a = qMin(x, small.n - w), b = qMin(y, small.n - w);
                retain(best, {a, b, w, rough.score(small, a, b, w)});
            }
    }
    if (best.empty())
        return reject("No shared detail found.");
    Field full(parent, 960);
    Pattern fine(target, 32);
    std::vector<Fit> refined;
    for (auto seed : best) {
        Fit f{5 * seed.x, 5 * seed.y, 5 * seed.w, -1};
        for (int step : {16, 8, 4, 2, 1}) {
            if (cancel)
                return reject("Cancelled");
            Fit at = f;
            for (int dw = -2; dw <= 2; dw++)
                for (int dy = -2; dy <= 2; dy++)
                    for (int dx = -2; dx <= 2; dx++) {
                        int w = at.w + step * dw;
                        if (w < 77 || w > 912)
                            continue;
                        int x = qBound(0, at.x + step * dx, full.n - w),
                            y = qBound(0, at.y + step * dy, full.n - w);
                        double score = fine.score(full, x, y, w);
                        if (score > f.score)
                            f = {x, y, w, score};
                    }
        }
        retain(refined, f);
    }
    if (refined.empty())
        return reject("The images do not share enough detail.");
    auto f = refined.front();
    out.correlation = f.score;
    if (f.score < .82)
        return reject("The best crop is too different from the next scene.");
    for (auto other : refined)
        if (distinct(other, f) && f.score - other.score < .045)
            return reject("Multiple locations match. Choose the portal manually.");
    support(full, target, f, out);
    if (out.inliers < 20 || out.inliers * 100 < out.samples * 35 || out.quadrants < 3)
        return reject("Matching detail is too sparse or concentrated in one area.");
    out.accepted = true;
    out.x = double(f.x) / full.n;
    out.y = double(f.y) / full.n;
    out.scale = double(f.w) / full.n;
    return out;
}
namespace {
struct Landmark {
    QPointF src, dst;
};
// Work on the parent rectified into child coordinates. This keeps the local
// search radius independent of the size of the opening in the parent.
std::vector<Landmark> features(const QImage &parent, const QImage &child, const Step &seed, int n,
                               int radius, const std::atomic_bool &cancel) {
    QImage warped(n + 2 * radius, n + 2 * radius, QImage::Format_RGB32);
    warped.fill(Qt::black);
    auto h = placement(seed, {1, 1});
    {
        QPainter p(&warped);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setTransform(QTransform::fromScale(1. / parent.width(), 1. / parent.height()) * h.inverted() *
                       QTransform::fromScale(n, n) * QTransform::fromTranslate(radius, radius));
        p.drawImage(0, 0, parent);
    }
    auto gray = [](QImage image) {
        image = image.convertToFormat(QImage::Format_Grayscale8);
        return image;
    };
    auto a = gray(warped),
         b = gray(child.scaled(n, n, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    std::vector<Landmark> pairs;
    // Pick a corner with strong gradients in two directions per grid cell.
    for (int row = 0; row < 10; row++)
        for (int col = 0; col < 10; col++) {
            if (cancel)
                return {};
            double best = 1500;
            int x = 0, y = 0;
            for (int v = 8 + (n - 16) * row / 10; v < 8 + (n - 16) * (row + 1) / 10; v += 2)
                for (int u = 8 + (n - 16) * col / 10; u < 8 + (n - 16) * (col + 1) / 10; u += 2) {
                    double xx = 0, yy = 0, xy = 0;
                    for (int j = v - 3; j <= v + 3; j++)
                        for (int i = u - 3; i <= u + 3; i++) {
                            double dx = b.constScanLine(j)[i + 1] - b.constScanLine(j)[i - 1];
                            double dy = b.constScanLine(j + 1)[i] - b.constScanLine(j - 1)[i];
                            xx += dx * dx;
                            yy += dy * dy;
                            xy += dx * dy;
                        }
                    double score = (xx * yy - xy * xy) / (xx + yy + 1);
                    if (score > best) {
                        best = score;
                        x = u;
                        y = v;
                    }
                }
            if (!x)
                continue;
            double patch[121], mean = 0, norm = 0;
            for (int i = 0; i < 121; i++) {
                patch[i] = b.constScanLine(y + i / 11 - 5)[x + i % 11 - 5];
                mean += patch[i] / 121;
            }
            for (double &v : patch) {
                v -= mean;
                norm += v * v;
            }
            if (norm < 121 * 36)
                continue;
            int stride = 2 * radius + 1;
            std::vector<double> scores(stride * stride);
            double peak = -1;
            int px = 0, py = 0;
            for (int j = 0; j < stride; j++)
                for (int i = 0; i < stride; i++) {
                    double dot = 0, sum = 0, sq = 0;
                    for (int l = 0; l < 11; l++) {
                        auto line = a.constScanLine(y + j + l - 5) + x + i - 5;
                        for (int k = 0; k < 11; k++) {
                            int t = line[k];
                            dot += patch[l * 11 + k] * t;
                            sum += t;
                            sq += t * t;
                        }
                    }
                    double score = dot / std::sqrt(norm * qMax(1., sq - sum * sum / 121));
                    scores[j * stride + i] = score;
                    if (score > peak) {
                        peak = score;
                        px = i;
                        py = j;
                    }
                }
            if (peak < .78)
                continue;
            bool unique = true;
            for (int j = 0; j < stride; j++)
                for (int i = 0; i < stride; i++)
                    if ((std::abs(i - px) > 3 || std::abs(j - py) > 3) &&
                        scores[j * stride + i] > peak - .045)
                        unique = false;
            if (!unique)
                continue;
            auto src = QPointF(x + .5, y + .5) / n;
            auto dst = src + QPointF(px - radius, py - radius) / n;
            if (QRectF(0, 0, 1, 1).contains(h.map(dst)))
                pairs.push_back({src, dst});
        }
    return pairs;
}
// Least squares fit in normalized coordinates with the last coefficient fixed at one.
bool fitWarp(const std::vector<Landmark> &points, QTransform &h) {
    double normal[8][9] = {};
    for (auto p : points) {
        double x = p.src.x(), y = p.src.y(), u = p.dst.x(), v = p.dst.y();
        double rows[2][9] = {{x, y, 1, 0, 0, 0, -u * x, -u * y, u},
                             {0, 0, 0, x, y, 1, -v * x, -v * y, v}};
        for (auto &row : rows)
            for (int i = 0; i < 8; i++)
                for (int j = 0; j < 9; j++)
                    normal[i][j] += row[i] * row[j];
    }
    for (int k = 0; k < 8; k++) {
        int pivot = k;
        for (int i = k + 1; i < 8; i++)
            if (std::abs(normal[i][k]) > std::abs(normal[pivot][k]))
                pivot = i;
        if (std::abs(normal[pivot][k]) < 1e-10)
            return false;
        if (pivot != k)
            std::swap(normal[pivot], normal[k]);
        double divisor = normal[k][k];
        for (auto &v : normal[k])
            v /= divisor;
        for (int i = 0; i < 8; i++)
            if (i != k) {
                double f = normal[i][k];
                for (int j = k; j < 9; j++)
                    normal[i][j] -= f * normal[k][j];
            }
    }
    h = QTransform(normal[0][8], normal[3][8], normal[6][8], normal[1][8], normal[4][8], normal[7][8],
                   normal[2][8], normal[5][8], 1);
    return h.isInvertible();
}
} // namespace
Registration registerPortal(const QImage &parent, const QImage &child, Step seed,
                            const std::atomic_bool &cancel) {
    Registration result;
    auto reject = [](QString reason) {
        Registration r;
        r.reason = reason;
        return r;
    };
    if (cancel)
        return reject("Cancelled");
    if (seed.quad.isEmpty()) {
        auto crop = matchPortal(parent, child, cancel);
        if (crop.accepted)
            seed = crop.placement(seed);
    }
    for (int n : {192, 384}) {
        auto points = features(parent, child, seed, n, n == 192 ? 22 : 6, cancel);
        if (cancel)
            return reject("Cancelled");
        std::vector<Landmark> best;
        QRandomGenerator rng(150);
        for (int k = 0; k < 384 && points.size() >= 12; k++) {
            std::vector<Landmark> subset;
            for (int i = 0; i < 4; i++)
                subset.push_back(points[rng.bounded(int(points.size()))]);
            QTransform h;
            if (!fitWarp(subset, h))
                continue;
            std::vector<Landmark> inliers;
            for (auto pt : points)
                if (QLineF(h.map(pt.src), pt.dst).length() * n < 2.2)
                    inliers.push_back(pt);
            if (inliers.size() > best.size())
                best = std::move(inliers);
        }
        QTransform h;
        if (best.size() < 12 || best.size() * 2 < points.size() || !fitWarp(best, h))
            return reject("Too few consistent matches. Set approximate corners and reopen.");
        auto map = placement(seed, {1, 1});
        result = {};
        int regions = 0;
        for (auto pt : best) {
            regions |= 1 << ((pt.src.x() > .5) + 2 * (pt.src.y() > .5));
            result.child << pt.src;
            result.parent << map.map(pt.dst);
            result.error += QLineF(h.map(pt.src), pt.dst).length() * n;
        }
        result.error /= best.size();
        if (regions != 15 || result.error > 1.25)
            return reject("Matches are uneven or imprecise. Adjust manually.");
        QPolygonF unit{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        try {
            result.quad = solvePortal(unit, (h * map).map(unit));
        } catch (const std::exception &e) {
            return reject(e.what());
        }
        seed.quad = result.quad;
    }
    return result;
}
} // namespace oz
