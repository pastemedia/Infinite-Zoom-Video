#include "core/studio.h"
namespace oz {
static QString mediaTool(QString name) {
#ifdef Q_OS_WIN
    return QCoreApplication::applicationDirPath() + "/" + name + ".exe";
#else
    return name;
#endif
}
static QStringList inputOptions(const QString &path) {
    // Force the local container demuxer and disable foreign protocols.
    return {"-v",   "error", "-protocol_whitelist",
            "file", "-f",    path.endsWith(".mp4", Qt::CaseInsensitive) ? "mov" : "matroska"};
}
VideoInfo probeVideo(const QString &path) {
    QFileInfo file(path);
    check(file.isFile() && file.size() > 0 && file.size() <= (128 << 20),
          "Missing or oversized video (128 MiB maximum)");
    QProcess proc;
    proc.start(mediaTool("ffprobe"),
               inputOptions(path) +
                   QStringList{"-select_streams", "v:0", "-show_entries",
                               "stream=codec_name,width,height,duration:format=duration", "-of", "json",
                               file.absoluteFilePath()});
    if (!proc.waitForFinished(12000)) {
        proc.kill();
        proc.waitForFinished();
        check(false, "Video probe unavailable or timed out");
    }
    auto json = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
    auto stream = json["streams"].toArray().at(0).toObject();
    auto codec = stream["codec_name"].toString();
    QSize size(stream["width"].toInt(), stream["height"].toInt());
    double duration = stream["duration"].toString().toDouble();
    if (duration <= 0)
        duration = json["format"].toObject()["duration"].toString().toDouble();
    check(proc.exitCode() == 0 && (codec == "h264" || codec == "vp9") && size.width() > 0 &&
              size.height() > 0 && size.width() <= 4096 && size.height() <= 4096 &&
              size.width() * size.height() <= 8847360 && duration > 0 && duration <= 86400,
          "Use a local H.264 MP4 or VP9 WebM with a known duration, up to 4K");
    return {size, duration};
}
void VideoReader::stop() {
    if (decoder.state() != QProcess::NotRunning) {
        decoder.kill();
        decoder.waitForFinished(3000);
    }
    decoder.close();
    recent.clear();
    key.clear();
    index = -1;
    current = {};
}
QImage VideoReader::read(const VideoLayer &v, int fps, int n, QSize canvas, bool rewind) {
    QFileInfo src(v.file);
    auto id =
        QString::fromUtf8(QJsonDocument(Arr{v.file, v.hash, double(src.size()),
                                            double(src.lastModified().toMSecsSinceEpoch()), fps, v.trim,
                                            v.scale, v.last - v.first, canvas.width(), canvas.height()})
                              .toJson(QJsonDocument::Compact));
    if (id == key && n <= index) {
        if (n == index)
            return current;
        if (auto hit = recent.object(n))
            return *hit;
    }
    if (id != key || n < index) {
        stop();
        auto meta = probeVideo(v.file);
        check(digest(v.file) == v.hash, "Video has changed. Select it again.");
        check(v.trim + (v.last - v.first - 1) / double(fps) < meta.duration,
              "Video is too short for this placement");
        QSize scaled = meta.size.scaled(canvas * v.scale, Qt::KeepAspectRatio).expandedTo({1, 1});
        current = QImage(scaled, QImage::Format_RGB32);
        check(!current.isNull(), "Video buffer allocation failed");
        auto args = inputOptions(v.file);
        args << "-nostdin" << "-threads" << "2" << "-ss" << QString::number(v.trim, 'f', 6)
             << "-noautorotate" << "-i" << src.absoluteFilePath() << "-map" << "0:v:0" << "-an" << "-sn"
             << "-vf" << QString("scale=%1:%2").arg(scaled.width()).arg(scaled.height()) << "-r"
             << QString::number(fps) << "-frames:v" << QString::number(v.last - v.first) << "-threads"
             << "1" << "-pix_fmt" << "bgra" << "-f" << "rawvideo"
             << "pipe:1";
        decoder.start(mediaTool("ffmpeg"), args);
        check(decoder.waitForStarted(4000), "Cannot start video decoder");
        key = id;
    }
    QElapsedTimer clock;
    clock.start();
    while (index < n) {
        // Retain a short window for backwards scrubbing without restarting FFmpeg.
        if (rewind && index >= 0 && current.sizeInBytes() <= 12 * 1024 * 1024) {
            recent.insert(index, new QImage(current), int((current.sizeInBytes() + 1023) / 1024));
            current = QImage(current.size(), QImage::Format_RGB32);
            check(!current.isNull(), "Video buffer allocation failed");
        }
        qint64 used = 0;
        while (used < current.sizeInBytes()) {
            auto bytes = decoder.read(reinterpret_cast<char *>(current.bits()) + used,
                                      current.sizeInBytes() - used);
            if (bytes < 0 || clock.elapsed() > 24000 || (!bytes && !decoder.waitForReadyRead(5000))) {
                auto why = QString::fromUtf8(decoder.readAllStandardError()).left(160);
                stop();
                check(false, "Video frame unavailable. Check clip timing. " + why);
            }
            used += bytes;
        }
        ++index;
    }
    return current;
}

// Match a sparse, fixed anchor-frame template against each decoded frame.
// Bounds prevent following a different object after a cut or leaving the crop.
QMap<int, QPolygonF> trackPolygon(const VideoLayer &clip, int fps,
                                  const std::function<bool(int)> &progress) {
    auto style = clip.style;
    style.validate();
    check(style.mask == "Polygon", "Draw a polygon at the start first.");
    int span = clip.last - clip.first - 1;
    check(fps > 0 && span > 0 && span < 30 * fps,
          "Tracking needs at least two frames and at most 30 seconds.");
    VideoReader decoder;
    auto source = clip;
    source.scale = 1;
    auto read = [&](int frame) {
        auto image = decoder.read(source, fps, frame, {320, 240}, false);
        auto crop = style.crop(image.size()).toAlignedRect().intersected(image.rect());
        return image.copy(crop).convertToFormat(QImage::Format_Grayscale8);
    };
    const auto prefix = style.maskKeys;
    const int start = prefix.empty() ? 0 : prefix.lastKey();
    const int anchor = qRound(span * start / 100.);
    check(anchor < span, "Choose a key before the final frame.");
    if (start)
        style.polygon = prefix.last();
    style.maskKeys.clear();
    auto first = read(anchor);
    int w = first.width(), h = first.height();
    style.inverted = false;
    auto path = style.shape(QRectF(0, 0, w, h));
    auto bounds = path.boundingRect().toAlignedRect().intersected(first.rect());
    struct Sample {
        int x, y, gray;
    };
    QList<Sample> samples;
    double sum = 0, squares = 0;
    int step = qMax(1, int(std::ceil(std::sqrt(bounds.width() * bounds.height() / 480.))));
    for (int y = bounds.top(); y <= bounds.bottom(); y += step) {
        for (int x = bounds.left(); x <= bounds.right(); x += step) {
            if (!path.contains({x + .5, y + .5}))
                continue;
            int g = first.constScanLine(y)[x];
            samples.append({x, y, g});
            sum += g;
            squares += g * g;
        }
    }
    int count = int(samples.size());
    check(count >= 20 && squares / count - (sum / count) * (sum / count) > 50,
          "Select a larger region with distinct texture.");
    int n = std::min({16 - int(prefix.size()), 100 - start, span - anchor});
    check(n > 0, "Choose an earlier key and leave room for tracking.");
    QMap<int, int> times;
    for (int k = 1; k <= n; ++k) {
        int t = start + qRound((100. - start) * k / n);
        int frame = qRound(span * t / 100.);
        if (frame > anchor)
            times.insert(frame, t);
    }
    auto result = prefix;
    // Compare every pose to the same texture to limit accumulated drift.
    const auto center = path.boundingRect().center();
    struct Pose {
        double x = 0, y = 0, angle = 0, scale = 1;
    };
    Pose previous;
    auto transform = [&](Pose p) {
        QTransform tr;
        tr.translate(center.x() + p.x, center.y() + p.y);
        tr.rotate(p.angle);
        tr.scale(p.scale, p.scale);
        tr.translate(-center.x(), -center.y());
        return tr;
    };
    const auto pixels = QTransform::fromScale(w, h).map(style.polygon);
    for (int frame = anchor + 1; frame <= span; ++frame) {
        if (progress && !progress(qRound(100. * (frame - anchor - 1) / (span - anchor))))
            return {};
        auto image = read(frame);
        check(image.size() == first.size(), "Video dimensions changed");
        const auto data = image.constBits();
        const int stride = int(image.bytesPerLine());
        Pose best = previous;
        int score = INT_MAX;
        auto evaluate = [&](Pose p) {
            if (p.scale < .45 || p.scale > 2.2)
                return;
            auto tr = transform(p);
            auto a = tr.m11(), b = tr.m12(), tx = tr.dx(), ty = tr.dy();
            int cost = 0;
            for (const auto &pt : std::as_const(samples)) {
                const double u = pt.x + .5, v = pt.y + .5;
                int x = int(a * u - b * v + tx), y = int(b * u + a * v + ty);
                if (x < 0 || x >= w || y < 0 || y >= h)
                    return;
                cost += qAbs(pt.gray - data[y * stride + x]);
                if (cost >= score)
                    return;
            }
            for (const auto &vertex : pixels)
                if (!QRectF(0, 0, w, h).contains(tr.map(vertex)))
                    return;
            score = cost;
            best = p;
        };
        auto search = [&](int range, int step) {
            auto origin = best;
            for (int y = -range; y <= range; y += step)
                for (int x = -range; x <= range; x += step)
                    evaluate({origin.x + x, origin.y + y, origin.angle, origin.scale});
        };
        evaluate(previous);
        search(10, 1);
        if (score > count * 24) {
            search(36, 3);
            search(2, 1);
        }
        for (double step : {1., .5, .25}) {
            if (score == 0)
                break;
            auto origin = best;
            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x)
                    for (int r = -2; r <= 2; ++r)
                        for (int s = -2; s <= 2; ++s)
                            evaluate({origin.x + x * step, origin.y + y * step,
                                      origin.angle + r * 2 * step,
                                      origin.scale * (1 + s * .02 * step)});
        }
        check(score < 36 * count,
              QString("Lost subject at %1%. Add or correct a key near this point and track from there.")
                  .arg(qRound(100. * frame / span)));
        previous = best;
        if (times.contains(frame)) {
            auto pose = QTransform::fromScale(1. / w, 1. / h).map(transform(best).map(pixels));
            result.insert(times.value(frame), pose);
        }
    }
    style = clip.style;
    style.maskKeys = result;
    style.validate();
    return result;
}
} // namespace oz
