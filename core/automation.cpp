#include "automation.h"

namespace oz {
namespace {
// Compare candidate windows using local contrast, color transitions and a
// gentle center preference to keep the camera away from accidental borders.
QPointF focus(const QImage &image) {
    auto map = image.scaled(64, 64, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double best = -1;
    QPointF center;
    for (int y = 12; y <= 52; y += 2)
        for (int x = 12; x <= 52; x += 2) {
            double score = 0;
            for (int j = y - 10; j < y + 10; j++)
                for (int i = x - 10; i < x + 10; i++) {
                    QColor a = map.pixelColor(i, j);
                    for (auto b : {map.pixelColor(i + 1, j), map.pixelColor(i, j + 1)})
                        score += std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) +
                                 std::abs(a.blue() - b.blue());
                }
            score = (score + 1) / (1 + .0008 * ((x - 32) * (x - 32) + (y - 32) * (y - 32)));
            if (score > best) {
                best = score;
                center = QPointF(x, y) / 64;
            }
        }
    return center;
}
// Nonparametric texture synthesis. Train on overlapping source patches in
// each direction. Match a known four-pixel strip, then quilt the next strip.
// Transposing the coordinate system lets the second pair of sides fill corners.
// Train a tiny nonlinear autoregressive network per direction on this image.
// Predict the next luminance residual from four gradients. Patch quilting
// supplies high-frequency detail that a point predictor would smooth out.
struct BorderNet {
    std::array<std::array<double, 4>, 8> weights{};
    std::array<double, 8> output{};
    BorderNet() {
        QRandomGenerator rng(622);
        for (auto &unit : weights)
            for (auto &v : unit)
                v = rng.generateDouble() - .5;
    }
    template <class Read> double predict(Read read, bool learn = false) {
        std::array<double, 4> x;
        for (int i = 0; i < 4; ++i)
            x[i] = std::clamp((read(i) - read(i + 1)) / 32., -1., 1.);
        std::array<double, 8> h{};
        double y = 0;
        for (int i = 0; i < 8; ++i) {
            for (int j = 0; j < 4; ++j)
                h[i] += weights[i][j] * x[j];
            h[i] = std::tanh(h[i]);
            y += h[i] * output[i];
        }
        if (learn) {
            double error = .015 * std::clamp((read(-1) - read(0)) / 32. - y, -1., 1.);
            for (int i = 0; i < 8; ++i) {
                for (int j = 0; j < 4; ++j)
                    weights[i][j] += error * output[i] * (1 - h[i] * h[i]) * x[j];
                output[i] += error * h[i];
            }
        }
        return std::clamp(y * 32., -16., 16.);
    }
};
void grow(QImage &out, QRect known, bool vertical, int direction, const std::atomic_bool &cancel,
          bool neural) {
    int width = vertical ? out.height() : out.width();
    int start = vertical ? known.left() : known.top(), end = vertical ? known.right() : known.bottom();
    int lo = vertical ? known.top() : known.left(), hi = vertical ? known.bottom() : known.right();
    auto pixel = [&](int x, int y) -> QRgb & {
        if (vertical)
            std::swap(x, y);
        return reinterpret_cast<QRgb *>(out.scanLine(y))[x];
    };
    // Fit a regularized, first-order predictor of the next luminance
    // difference. Smooth gradients carry forward, noisy borders favor patches.
    double covariance = 0, variance = 64;
    for (int y = start; y <= end; y += 3)
        for (int x = lo + 1; x < hi; x += 3) {
            auto current = qGray(pixel(x, y));
            double change = current - qGray(pixel(x - direction, y));
            covariance += change * (qGray(pixel(x + direction, y)) - current);
            variance += change * change;
        }
    BorderNet net;
    if (neural) {
        QRandomGenerator train(123);
        for (int k = 0; k < 24000; k++) {
            int x = train.bounded(lo + 5, hi - 4), y = train.bounded(start, end + 1);
            net.predict([&](int i) { return qGray(pixel(x - i * direction, y)); }, true);
        }
    }
    double gain = qBound(0., covariance / variance, .95);
    QRandomGenerator rng(1701);
    constexpr int patch = 16, overlap = 4;
    int edge = direction > 0 ? hi : lo;
    auto error = [](QRgb a, QRgb b) {
        int r = qRed(a) - qRed(b), g = qGreen(a) - qGreen(b), b0 = qBlue(a) - qBlue(b);
        return r * r + g * g + b0 * b0;
    };
    for (; edge >= 0 && edge < width; edge += direction * patch) {
        if (cancel)
            throw std::runtime_error("Cancelled");
        int depth = qMin(patch, direction > 0 ? width - 1 - edge : edge);
        if (!depth)
            break;
        for (int y = start; y <= end; y += patch) {
            int height = qMin(patch, end - y + 1);
            int bestX = 0, bestY = 0, best = INT_MAX;
            // Include nearby continuations, then sample the wider exemplar.
            for (int k = 0; k < 64; k++) {
                int sx = direction > 0 ? hi - patch : lo + patch;
                if (k >= 8)
                    sx = rng.bounded(lo + patch, hi - patch + 1);
                int sy = k == 0  ? y
                         : k < 8 ? qBound(start, y + rng.bounded(-24, 25), end - height + 1)
                                 : rng.bounded(start, end - height + 2);
                int score = 0;
                for (int j = 0; j < height && score < best; j += 2)
                    for (int i = 0; i < overlap; i++)
                        score += error(pixel(edge - i * direction, y + j),
                                       pixel(sx - i * direction, sy + j));
                if (y > start)
                    for (int i = 1; i <= depth; i += 2)
                        score +=
                            error(pixel(edge + i * direction, y - 1), pixel(sx + i * direction, sy));
                if (score < best) {
                    best = score;
                    bestX = sx;
                    bestY = sy;
                }
            }
            for (int j = 0; j < height; j++)
                for (int i = 1; i <= depth; i++) {
                    QRgb sample = pixel(bestX + i * direction, bestY + j);
                    auto prior = pixel(edge, y + j);
                    int gradient = qGray(prior) - qGray(pixel(edge - direction, y + j));
                    int delta = qBound(-24, qRound(gradient * gain * i), 24);
                    if (neural) {
                        auto predicted = net.predict(
                            [&](int offset) { return qGray(pixel(edge - offset * direction, y + j)); });
                        delta = qBound(-36, qRound(predicted * i), 36);
                    }
                    auto above = y > start ? pixel(edge + i * direction, y - 1) : sample;
                    auto blend = [&](int a, int b, int c) {
                        int t = neural ? qMin(5, 1 + i / 3) : qMin(5, i), u = qMin(5, j + 1);
                        b = qBound(0, b + delta, 255);
                        return ((a * t + b * (5 - t)) * u + c * 5 * (5 - u) + 12) / 25;
                    };
                    pixel(edge + i * direction, y + j) =
                        qRgb(blend(qRed(sample), qRed(prior), qRed(above)),
                             blend(qGreen(sample), qGreen(prior), qGreen(above)),
                             blend(qBlue(sample), qBlue(prior), qBlue(above)));
                }
        }
    }
}
} // namespace
QImage expandArtwork(const QImage &input, const std::atomic_bool &cancel, bool neural) {
    check(input.width() >= 64 && input.height() >= 64, "Canvas too small");
    QImage out(input.size(), QImage::Format_RGB32);
    check(!out.isNull(), "Cannot allocate expanded image");
    out.fill(Qt::black);
    int x = qRound(input.width() / 8.), y = qRound(input.height() / 8.);
    QRect inner = out.rect().adjusted(x, y, -x, -y);
    {
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(inner, input);
    }
    for (int dir : {-1, 1})
        grow(out, inner, false, dir, cancel, neural);
    inner.setLeft(0);
    inner.setRight(out.width() - 1);
    for (int dir : {-1, 1})
        grow(out, inner, true, dir, cancel, neural);
    out.setColorSpace(QColorSpace::SRgb);
    return out;
}
QString addRoute(Project &p, QString name, QList<Step> steps) {
    QString base = name;
    for (int n = 2; p.routes.contains(name); n++)
        name = base + " " + QString::number(n);
    p.routes.insert(name, steps);
    p.active = name;
    Route verify(p);
    return name;
}
void insertExpansion(Project &p, int index, const QImage &image, const QString &path) {
    check(image.size() == QSize(p.w, p.h) && index >= 0 && index < p.steps().size(),
          "Invalid expansion");
    Project draft = p;
    Scene scene;
    scene.file = QFileInfo(path).absoluteFilePath();
    draft.scenes.insert(scene.id, scene);
    auto route = draft.steps();
    Step outer;
    outer.scene = scene.id;
    outer.x = outer.y = .125;
    outer.r = .75;
    outer.transition = "Feather";
    outer.feather = 6;
    route.insert(index, outer);
    addRoute(draft, "Expanded", route);
    QTemporaryFile file(scene.file + ".XXXXXX");
    check(file.open() && image.save(&file, "PNG") && file.flush(), "Cannot write expanded PNG");
    file.close();
    draft.scenes[scene.id].hash = digest(file.fileName());
    check(file.rename(scene.file), "Choose a new PNG filename");
    file.setAutoRemove(false);
    p = std::move(draft);
}
JourneyDraft planJourney(Project p, const SceneReader &read, const std::atomic_bool &cancel,
                         const std::function<void(int)> &progress) {
    JourneyDraft draft;
    draft.steps = p.steps();
    check(draft.steps.size() > 1, "Import at least two scenes first");
    int count = draft.steps.size() - (p.mode != "Loop");
    QImage parent = read(0);
    for (int i = 0; i < count; i++) {
        check(!cancel, "Cancelled");
        auto child = read((i + 1) % draft.steps.size());
        auto &s = draft.steps[i];
        if (s.flight != Flight{} || s.rig != Rig{} || !s.portals.empty() || !s.quad.isEmpty() ||
            !s.mask.isEmpty() || !s.keys.empty() || s.seam != std::array<double, 3>{}) {
            draft.kept++;
        } else {
            auto fit = matchPortal(parent, child, cancel);
            check(!cancel, "Cancelled");
            if (fit.accepted) {
                s = fit.placement(s);
                s.transition = "Feather";
                s.feather = 12;
                draft.aligned++;
            } else {
                auto center = focus(parent);
                s.r = .32;
                s.x = center.x() - .16;
                s.y = center.y() - .16;
                s.transition = "Dissolve";
                s.feather = 0;
                draft.focused++;
            }
        }
        parent = child;
        if (progress)
            progress(i + 1);
    }
    return draft;
}
} // namespace oz
