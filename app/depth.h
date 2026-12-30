#pragma once
#include "core/automation.h"
#include <QRandomGenerator>
#ifdef __MINGW32__
#define _stdcall __stdcall
#define _Frees_ptr_opt_
#endif
#include "third_party/ort/onnxruntime_c_api.h"

namespace oz {
// Run only in a short-lived CLI worker. The model and runtime are application assets.
inline QImage relativeDepth(const QImage &source, int category = 0) {
    auto root = QCoreApplication::applicationDirPath() + "/";
    auto file = root + (category ? "semantic.onnx" : "depth.onnx");
    check(digest(file) == (category
                               ? "ba519d9ad9e390994347a710ad3dedb1763cb97b7e3afc47bc1e6b4e01e0aecc"
                               : "fcf51f1b230362b28690bb9d1809bf0431f29cad20534e3f589bd7285547f20d"),
          "Missing or modified depth model");
    QLibrary lib(root +
#ifdef Q_OS_WIN
                 "onnxruntime.dll"
#else
                 "libonnxruntime.so"
#endif
    );
    auto base = reinterpret_cast<decltype(&OrtGetApiBase)>(lib.resolve("OrtGetApiBase"));
    check(base, "Depth runtime unavailable: " + lib.errorString());
    auto api = base()->GetApi(ORT_API_VERSION);
    check(api, "Unsupported ONNX Runtime");
    auto call = [&](OrtStatus *s) {
        if (s) {
            auto why = QString::fromUtf8(api->GetErrorMessage(s));
            api->ReleaseStatus(s);
            check(false, why);
        }
    };
    OrtEnv *env = nullptr;
    OrtSessionOptions *options = nullptr;
    OrtSession *session = nullptr;
    OrtMemoryInfo *memory = nullptr;
    OrtValue *input = nullptr, *output = nullptr;
    OrtTensorTypeAndShapeInfo *shape = nullptr;
    auto cleanup = qScopeGuard([&] {
        api->ReleaseTensorTypeAndShapeInfo(shape);
        api->ReleaseValue(output);
        api->ReleaseValue(input);
        api->ReleaseMemoryInfo(memory);
        api->ReleaseSession(session);
        api->ReleaseSessionOptions(options);
        api->ReleaseEnv(env);
    });
    call(api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "omega", &env));
    call(api->DisableTelemetryEvents(env));
    call(api->CreateSessionOptions(&options));
    call(api->SetIntraOpNumThreads(options, 2));
    call(api->SetInterOpNumThreads(options, 1));
    call(api->CreateSession(env, QFileInfo(file).filesystemFilePath().c_str(), options, &session));
    QSize size = source.size().scaled(518, 518, Qt::KeepAspectRatio);
    int w = qMax(56, qRound(size.width() / 14.) * 14), h = qMax(56, qRound(size.height() / 14.) * 14);
    if (category)
        w = h = 384;
    auto sample = source.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_RGB888);
    QVector<float> channels(w * h * 3);
    constexpr float mean[] = {.485f, .456f, .406f}, sd[] = {.229f, .224f, .225f};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int c = 0; c < 3; c++)
                channels[(c * h + y) * w + x] =
                    (sample.constScanLine(y)[3 * x + c] / 255.f - mean[c]) / sd[c];
    int64_t dims[] = {1, 3, h, w};
    call(api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory));
    call(api->CreateTensorWithDataAsOrtValue(memory, channels.data(), channels.size() * sizeof(float),
                                             dims, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &input));
    const char *in = "pixel_values", *out = category ? "classes" : "predicted_depth";
    call(api->Run(session, nullptr, &in, &input, 1, &out, 1, &output));
    call(api->GetTensorTypeAndShape(output, &shape));
    size_t count = 0;
    call(api->GetTensorShapeElementCount(shape, &count));
    check(count == size_t(w * h), "Unexpected depth output");
    void *data = nullptr;
    call(api->GetTensorMutableData(output, &data));
    if (category) {
        auto labels = static_cast<const uchar *>(data);
        QImage mask(w, h, QImage::Format_Grayscale8);
        int hits = 0;
        for (int i = 0; i < w * h; i++) {
            bool selected = category == 21 ? labels[i] != 0 : labels[i] == category;
            mask.scanLine(i / w)[i % w] = selected ? 255 : 0;
            hits += selected;
        }
        check(hits > 0 && hits < w * h,
              "No distinct subject of this class found. Try another category or depth estimation.");
        return mask.scaled(source.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    auto values = static_cast<float *>(data);
    QVector<float> sorted(values, values + count);
    for (float v : sorted)
        check(std::isfinite(v), "Invalid depth estimate");
    std::sort(sorted.begin(), sorted.end());
    double lo = sorted[count / 50], hi = sorted[count * 98 / 100];
    check(hi > lo, "Insufficient depth variation");
    QImage map(w, h, QImage::Format_Grayscale8);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            map.scanLine(y)[x] = qBound(0, qRound(255 * (values[y * w + x] - lo) / (hi - lo)), 255);
    return map.scaled(source.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_Grayscale8);
}

// Fill the exposed background with the closest visible colors at reduced resolution.
inline void depthRoute(Project &p, int index, const QImage &input, const QString &folder, int cutoff,
                       QImage map = {}, bool remove = false, int planes = 2) {
    if (map.isNull())
        map = relativeDepth(input);
    auto fg = input.convertToFormat(QImage::Format_ARGB32);
    auto bg = fg.convertToFormat(QImage::Format_RGB32);
    auto mini = bg.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    auto small = map.scaled(mini.size()).convertToFormat(QImage::Format_Grayscale8);
    int w = mini.width(), h = mini.height();
    QVector<int> queue;
    QVector<bool> seen(w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (small.constScanLine(y)[x] < cutoff - 9) {
                queue << y * w + x;
                seen[y * w + x] = true;
            }
    check(!queue.isEmpty() && queue.size() < w * h, "Try a different depth threshold");
    // Continue texture into holes using reflected samples from the known
    // side of each nearest boundary. Never copy a masked subject back in.
    QVector<int> origin(w * h);
    for (int i : queue)
        origin[i] = i;
    for (int k = 0; k < queue.size(); k++) {
        int i = queue[k];
        for (int j : {i - 1, i + 1, i - w, i + w}) {
            if (j < 0 || j >= w * h || seen[j] || qAbs(j % w - i % w) > 1)
                continue;
            seen[j] = true;
            queue << j;
            int seed = origin[j] = origin[i];
            int sx = seed % w, sy = seed / w;
            int dx = sx - j % w, dy = sy - j / w;
            int x = qBound(0, sx + dx, w - 1), y = qBound(0, sy + dy, h - 1);
            if (small.constScanLine(y)[x] >= cutoff - 9) {
                x = sx;
                y = sy;
            }
            mini.setPixel(j % w, j / w, mini.pixel(x, y));
        }
    }
    // Refine the reflected seed by propagating coherent patch offsets through
    // the hole. Candidate source pixels must always lie in observed artwork.
    auto original = mini;
    auto known = [&](int i) { return small.constScanLine(i / w)[i % w] < cutoff - 9; };
    auto candidate = origin;
    QRandomGenerator random(52);
    for (int pass = 0; pass < 3; pass++) {
        int step = pass % 2 ? -1 : 1;
        for (int pos = 0; pos < queue.size(); pos++) {
            int i = queue[step == 1 ? pos : queue.size() - 1 - pos];
            if (known(i))
                continue;
            int best = candidate[i], score = INT_MAX;
            auto tryPatch = [&](int c) {
                if (c < 0 || c >= w * h || !known(c))
                    return;
                int diff = 0;
                for (int dy = -2; dy <= 2; dy += 2)
                    for (int dx = -2; dx <= 2; dx += 2) {
                        if (!(dx || dy))
                            continue;
                        int a = i + dy * w + dx, b = c + dy * w + dx;
                        if (a < 0 || a >= w * h || qAbs(a % w - i % w) > 2)
                            continue;
                        if (b < 0 || b >= w * h || qAbs(b % w - c % w) > 2 || !known(b)) {
                            diff += 500;
                            continue;
                        }
                        QRgb p1 = mini.pixel(a % w, a / w), p2 = original.pixel(b % w, b / w);
                        diff += qAbs(qRed(p1) - qRed(p2)) + qAbs(qGreen(p1) - qGreen(p2)) +
                                qAbs(qBlue(p1) - qBlue(p2));
                        if (diff >= score)
                            return;
                    }
                if (diff < score) {
                    best = c;
                    score = diff;
                }
            };
            tryPatch(best);
            for (int delta : {step, w * step})
                if (i - delta >= 0 && i - delta < w * h)
                    tryPatch(candidate[i - delta] + delta);
            for (int radius : {64, 16, 4})
                tryPatch(best + (random.bounded(radius * 2 + 1) - radius) * w +
                         random.bounded(radius * 2 + 1) - radius);
            candidate[i] = best;
            mini.setPixel(i % w, i / w, original.pixel(best % w, best / w));
        }
    }
    auto fill = mini.scaled(bg.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int y = 0; y < bg.height(); ++y) {
        auto a = reinterpret_cast<QRgb *>(fg.scanLine(y)), b = reinterpret_cast<QRgb *>(bg.scanLine(y));
        for (int x = 0; x < bg.width(); ++x) {
            int alpha = qBound(0, (map.constScanLine(y)[x] - cutoff + 8) * 16, 255);
            a[x] = qRgba(qRed(a[x]), qGreen(a[x]), qBlue(a[x]), alpha);
            if (alpha >= 128)
                b[x] = fill.pixel(x, y);
        }
    }
    Scene layer;
    layer.file = folder + "/Background.png";
    check(planes >= 2 && planes <= 9, "Use 2 to 9 depth planes");
    check(bg.save(layer.file), "Cannot write background");
    if (!remove) {
        std::array<int, 256> hist{}, band{};
        int total = 0;
        for (int y = 0; y < fg.height(); ++y)
            for (int x = 0; x < fg.width(); ++x)
                if (qAlpha(fg.pixel(x, y)) >= 128) {
                    hist[map.constScanLine(y)[x]]++;
                    ++total;
                }
        int base = 0;
        for (int i = 0; i < 256; i++) {
            band[i] = qMin(planes - 2, base * (planes - 1) / qMax(1, total));
            base += hist[i];
        }
        for (int b = 0; b < planes - 1; b++) {
            auto cut = fg.copy();
            for (int y = 0; y < cut.height(); y++) {
                auto pixels = reinterpret_cast<QRgb *>(cut.scanLine(y));
                auto z = map.constScanLine(y);
                for (int x = 0; x < cut.width(); x++)
                    if (band[z[x]] != b)
                        pixels[x] = 0;
            }
            layer.overlays << folder + QString("/Plane-%1.png").arg(b + 1);
            check(cut.save(layer.overlays.last()), "Cannot write depth layer");
            if (planes > 2)
                p.endless.depth[b] = .3 + 1.35 * b / (planes - 2);
        }
    }
    layer.hash = digest(layer.file);
    p.scenes.insert(layer.id, layer);
    auto route = p.steps();
    route[index].scene = layer.id;
    if (remove) {
        addRoute(p, "Clean plate", route);
        return;
    }
    p.mode = "Loop";
    if (!p.endless.parallax)
        p.endless.parallax = 1;
    if (!p.endless.depth[0])
        p.endless.depth[0] = .65;
    if (!p.endless.x && !p.endless.y && !p.endless.pulse)
        p.endless.x = .045;
    addRoute(p, "Photo depth", route);
}
} // namespace oz
