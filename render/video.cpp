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

// Match a sparse, fixed first-frame template against each decoded frame.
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
    auto first = read(0);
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
    int n = qMin(16, span);
    QMap<int, int> times;
    for (int k = 1; k <= n; ++k) {
        int t = qRound(100. * k / n);
        times.insert(qRound(span * t / 100.), t);
    }
    QMap<int, QPolygonF> result;
    QPoint offset;
    for (int frame = 1; frame <= span; ++frame) {
        if (progress && !progress(qRound(100. * (frame - 1) / span)))
            return {};
        auto image = read(frame);
        check(image.size() == first.size(), "Video dimensions changed");
        auto data = image.constBits();
        int stride = int(image.bytesPerLine());
        int best = INT_MAX;
        QPoint match;
        for (int dy = -10; dy <= 10; ++dy)
            for (int dx = -10; dx <= 10; ++dx) {
                auto shift = offset + QPoint(dx, dy);
                if (!image.rect().contains(bounds.translated(shift)))
                    continue;
                auto base = shift.y() * stride + shift.x();
                int score = (dx * dx + dy * dy) * count / 24;
                for (const auto &pt : std::as_const(samples)) {
                    score += qAbs(pt.gray - data[base + pt.y * stride + pt.x]);
                    if (score >= best)
                        break;
                }
                if (score < best) {
                    best = score;
                    match = shift;
                }
            }
        check(best < 36 * count, "Tracking lost the subject at frame " + QString::number(frame) +
                                     ". Try a tighter polygon or a shorter clip.");
        offset = match;
        if (times.contains(frame)) {
            auto points = style.polygon;
            points.translate(double(offset.x()) / w, double(offset.y()) / h);
            result.insert(times.value(frame), points);
        }
    }
    style.maskKeys = result;
    style.validate();
    return result;
}
} // namespace oz
