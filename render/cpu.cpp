#include "atmosphere.h"
#include "core/studio.h"
#include "planes.h"
#include <QFontDatabase>
#include <QGuiApplication>
#include <QSvgRenderer>
#include <optional>
#include <webp/decode.h>
namespace oz {
static QByteArray svg(QString file) {
    auto b = readFile(file, 2097152);
    QXmlStreamReader r(b);
    static const QSet<QString> tags = {
        "svg",     "g",    "path",           "rect",           "circle", "ellipse", "line", "polyline",
        "polygon", "defs", "linearGradient", "radialGradient", "stop",   "title",   "desc"};
    int depth = 0, n = 0;
    while (!r.atEnd()) {
        auto token = r.readNext();
        check(token != QXmlStreamReader::DTD && token != QXmlStreamReader::ProcessingInstruction &&
                  token != QXmlStreamReader::EntityReference,
              "Unsupported SVG declaration");
        if (r.isEndElement())
            depth--;
        if (!r.isStartElement())
            continue;
        check(++depth <= 32 && ++n <= 12000 && tags.contains(r.name().toString()),
              "Unsupported SVG element: " + r.name().toString());
        for (auto a : r.attributes()) {
            auto name = a.name().toString().toLower(), value = a.value().toString().toLower();
            check(!name.startsWith("on") && name != "href" && name != "style" &&
                      !value.contains("://") &&
                      (!value.contains("url") ||
                       QRegularExpression("^url\\(#[a-z0-9_-]+\\)$").match(value).hasMatch()),
                  "Unsafe SVG attribute");
        }
    }
    check(!r.hasError() && QSvgRenderer(b).isValid(), "Invalid SVG");
    return b;
}
static bool jpeg(QString f) {
    QFile file(f);
    return file.open(QIODevice::ReadOnly) && file.read(2) == QByteArray::fromHex("ffd8");
}
QSize assetSize(QString f) {
    check(QFileInfo(f).isFile(), "Missing asset: " + f);
    if (f.endsWith(".svg", Qt::CaseInsensitive))
        return QSvgRenderer(svg(f)).defaultSize();
    if (f.endsWith(".webp", Qt::CaseInsensitive)) {
        QFile file(f);
        check(file.open(QIODevice::ReadOnly), "Cannot read WebP");
        auto b = file.read(65536);
        int w = 0, h = 0;
        check(WebPGetInfo(reinterpret_cast<const uint8_t *>(b.constData()), b.size(), &w, &h),
              "Invalid WebP");
        return {w, h};
    }
    QImageReader reader(f, jpeg(f) ? "jpeg" : "png");
    reader.setAutoDetectImageFormat(false);
    auto size = reader.size();
    check(size.isValid(), "Invalid raster image: " + f);
    if (int(reader.transformation()) & 4)
        size.transpose();
    return size;
}
void validateAudio(QString path) {
    QFile f(path);
    check(f.open(QIODevice::ReadOnly) && f.size() >= 44 && f.size() <= (128 << 20),
          "Missing or oversized WAV file");
    waveFormat(f);
}
WaveFormat waveFormat(QIODevice &f) {
    WaveFormat format;
    auto header = f.read(12);
    check(header.left(4) == "RIFF" && header.mid(8, 4) == "WAVE", "Expected a RIFF WAV file");
    bool valid = false;
    while (f.pos() + 8 <= f.size()) {
        auto tag = f.read(4);
        QDataStream stream(&f);
        stream.setByteOrder(QDataStream::LittleEndian);
        quint32 n;
        stream >> n;
        auto next = f.pos() + qint64(n);
        check(next <= f.size(), "Truncated WAV chunk");
        if (tag == "fmt " && n >= 16) {
            quint16 type, channels, align, bits;
            quint32 rate, bytes;
            stream >> type >> channels >> rate >> bytes >> align >> bits;
            valid = ((type == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) ||
                     (type == 3 && bits == 32)) &&
                    channels >= 1 && channels <= 2 && rate >= 8000 && rate <= 192000 &&
                    align == channels * bits / 8 && bytes == rate * align;
            if (valid)
                format = {type, channels, bits, int(rate), align};
        }
        if (tag == "data" && n && valid) {
            check(n % format.stride == 0, "Incomplete WAV sample");
            format.offset = f.pos();
            format.frames = n / format.stride;
            return format;
        }
        check(f.seek(next + n % 2), "Invalid WAV");
    }
    throw std::runtime_error("Use mono or stereo PCM WAV (8 to 192 kHz)");
}
static bool regional(QString file, QSize size) {
    if (qint64(size.width()) * size.height() <= 32000000)
        return false;
    QImageReader reader(file, "jpeg");
    reader.setAutoDetectImageFormat(false);
    check(jpeg(file) && qint64(size.width()) * size.height() <= 256000000 &&
              reader.transformation() == QImageIOHandler::TransformationNone &&
              reader.supportsOption(QImageIOHandler::ClipRect),
          "Over 32 MP requires a normal orientation JPEG up to 256 MP");
    return true;
}
static QImage raster(QString f) {
    QImage img;
    if (f.endsWith(".webp", Qt::CaseInsensitive)) {
        auto b = readFile(f, 128 << 20);
        auto data = reinterpret_cast<const uint8_t *>(b.constData());
        int w = 0, h = 0;
        check(WebPGetInfo(data, b.size(), &w, &h) && qint64(w) * h <= 32000000, "Unsupported WebP");
        img = QImage(w, h, QImage::Format_RGBA8888);
        check(!img.isNull() &&
                  WebPDecodeRGBAInto(data, b.size(), img.bits(), img.sizeInBytes(), img.bytesPerLine()),
              "Corrupt WebP");
    } else {
        QFile source(f);
        check(source.open(QIODevice::ReadOnly), "Cannot open " + f);
        auto magic = source.peek(8);
        QByteArray format = magic.startsWith(QByteArray::fromHex("89504e470d0a1a0a")) ? "png"
                            : magic.startsWith(QByteArray::fromHex("ffd8"))           ? "jpeg"
                                                                                      : "";
        check(!format.isEmpty(), "Unknown image format");
        QImageReader reader(&source, format);
        reader.setAutoDetectImageFormat(false);
        reader.setAutoTransform(true);
        auto sz = reader.size();
        check((reader.format() == "png" || reader.format() == "jpeg") && sz.isValid() &&
                  qint64(sz.width()) * sz.height() <= 32000000,
              "Unsupported, missing or oversized image: " + f);
        img = reader.read();
    }
    check(!img.isNull(), "Cannot decode " + f);
    if (img.colorSpace().isValid())
        img.convertToColorSpace(QColorSpace::SRgb);
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
Scene importAsset(QString file) {
    Scene s;
    s.file = QFileInfo(file).absoluteFilePath();
    s.hash = digest(s.file);
    if (file.endsWith(".svg", Qt::CaseInsensitive))
        svg(file);
    else if (!regional(file, assetSize(file)))
        raster(file);
    return s;
}
void Renderer::drawAsset(QPainter &p, QString file, bool fit) {
    // Decode once per asset revision. Large originals are released after the
    // pyramid is written. Each renderer owns its own short-lived scratch area.
    QFileInfo info(file);
    QString key = file + "|" + QString::number(info.size()) + "|" +
                  QString::number(info.lastModified().toMSecsSinceEpoch());
    QRectF canvas = p.window();
    auto destination = [&](QSize sz) {
        QRectF dst({}, QSizeF(sz).scaled(canvas.size(),
                                         fit ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding));
        dst.moveCenter(canvas.center());
        return dst;
    };
    if (file.endsWith(".svg", Qt::CaseInsensitive)) {
        auto v = vectors.object(key);
        if (!v) {
            auto parsed = std::make_unique<QSvgRenderer>(svg(file));
            check(!parsed->defaultSize().isEmpty(), "Empty SVG canvas");
            v = parsed.get();
            vectors.insert(key, parsed.release());
        }
        v->render(&p, destination(v->defaultSize()));
        return;
    }
    if (auto cached = cache.object(key)) {
        p.drawImage(destination(cached->size()), *cached);
        return;
    }
    // Oversized JPEGs decode only a scaled view or an aligned, visible source region.
    if (!pyramids.contains(key)) {
        auto original = assetSize(file);
        // For downscaled previews let the JPEG decoder reduce the source before
        // building tiles. Full resolution and rotated JPEGs retain the normal path.
        if (draftJpeg && jpeg(file) && (original.width() > 2048 || original.height() > 2048) &&
            qint64(original.width()) * original.height() <= 32000000) {
            auto tr = p.transform();
            auto dst = destination(original);
            double ratio = qMax(dst.width() * std::hypot(tr.m11(), tr.m12()) / original.width(),
                                dst.height() * std::hypot(tr.m21(), tr.m22()) / original.height());
            if (tr.isAffine() && ratio <= .5) {
                QImageReader reader(file, "jpeg");
                reader.setAutoDetectImageFormat(false);
                if (reader.transformation() == QImageIOHandler::TransformationNone) {
                    int scale = ratio <= .125 ? 8 : ratio <= .25 ? 4 : 2;
                    QString id = key + "/draft/" + QString::number(scale);
                    if (auto hit = cache.object(id))
                        p.drawImage(dst, *hit);
                    else {
                        reader.setScaledSize({(original.width() + scale - 1) / scale,
                                              (original.height() + scale - 1) / scale});
                        auto proxy = reader.read();
                        check(!proxy.isNull(), "Cannot read JPEG preview");
                        if (proxy.colorSpace().isValid())
                            proxy.convertToColorSpace(QColorSpace::SRgb);
                        p.drawImage(dst, proxy);
                        cache.insert(id, new QImage(proxy), int(proxy.sizeInBytes() / 1024 + 1));
                    }
                    return;
                }
            }
        }
        if (regional(file, original)) {
            auto dst = destination(original);
            auto tr = p.transform();
            double ratio = dst.width() * std::hypot(tr.m11(), tr.m12()) / original.width();
            int div = 1;
            while (div < 8 && ratio * div <= .5)
                div *= 2;
            QSize level((original.width() + div - 1) / div, (original.height() + div - 1) / div);
            p.save();
            p.translate(dst.topLeft());
            p.scale(dst.width() / level.width(), dst.height() / level.height());
            auto area =
                p.transform().inverted().mapRect(canvas).toAlignedRect().intersected(QRect({}, level));
            constexpr int edge = 1024;
            for (int y = area.top() / edge * edge; y <= area.bottom(); y += edge)
                for (int x = area.left() / edge * edge; x <= area.right(); x += edge) {
                    QRect tile = QRect(x - 2, y - 2, edge + 4, edge + 4).intersected(QRect({}, level));
                    auto id = key + QString("/%1/%2/%3").arg(div).arg(x).arg(y);
                    QImage part;
                    if (auto found = cache.object(id))
                        part = *found;
                    else {
                        QImageReader reader(file, "jpeg");
                        reader.setAutoDetectImageFormat(false);
                        QRect source(tile.topLeft() * div, tile.size() * div);
                        reader.setClipRect(source.intersected(QRect({}, original)));
                        reader.setScaledSize(tile.size());
                        part = reader.read();
                        check(!part.isNull(), "Cannot read JPEG region");
                        if (part.colorSpace().isValid())
                            part.convertToColorSpace(QColorSpace::SRgb);
                        cache.insert(id, new QImage(part), int(part.sizeInBytes() / 1024 + 1));
                    }
                    p.save();
                    p.setRenderHint(QPainter::Antialiasing, false);
                    p.setClipRect(QRect(x, y, edge, edge), Qt::IntersectClip);
                    p.drawImage(tile.topLeft(), part);
                    p.restore();
                }
            p.restore();
            return;
        }
    }
    constexpr int tile = 512;
    auto tileKey = [](QString root, int l, int x, int y) {
        return root + QString("/%1-%2-%3").arg(l).arg(x).arg(y);
    };
    auto padded = [](QSize size, int x, int y) {
        return QRect(x - 1, y - 1, 514, 514).intersected(QRect(QPoint(), size));
    };
    if (!pyramids.contains(key)) {
        QImage image = raster(file);
        if (image.width() <= 2048 && image.height() <= 2048) {
            p.drawImage(destination(image.size()), image);
            cache.insert(key, new QImage(image), int(image.sizeInBytes() / 1024 + 1));
            return;
        }
        check(scratch.isValid() &&
                  QStorageInfo(scratch.path()).bytesAvailable() > 2 * image.sizeInBytes(),
              "Insufficient tile storage");
        constexpr qint64 limit = 1024LL * 1024 * 1024;
        while (!recency.empty() && scratchBytes + 2 * image.sizeInBytes() > limit) {
            auto victim = recency.takeFirst();
            auto removed = pyramids.take(victim);
            check(QDir(removed.path).removeRecursively(), "Cannot evict old tiles");
            scratchBytes -= removed.bytes;
        }
        QTemporaryDir building(scratch.filePath("tiles-XXXXXX"));
        check(building.isValid(), "Cannot allocate tile folder");
        Pyramid pyramid;
        pyramid.path = building.path();
        check(QDir().mkpath(pyramid.path), "Cannot create tile storage");
        for (int l = 0;; l++) {
            pyramid.sizes << image.size();
            for (int y = 0; y < image.height(); y += tile)
                for (int x = 0; x < image.width(); x += tile) {
                    auto part = image.copy(padded(image.size(), x, y));
                    pyramid.bytes += part.sizeInBytes();
                    writeFile(tileKey(pyramid.path, l, x, y),
                              QByteArray::fromRawData(reinterpret_cast<const char *>(part.constBits()),
                                                      part.sizeInBytes()));
                }
            if (image.width() <= tile && image.height() <= tile)
                break;
            image = image.scaled(qMax(1, image.width() / 2), qMax(1, image.height() / 2),
                                 Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        pyramids[key] = pyramid;
        building.setAutoRemove(false);
        scratchBytes += pyramid.bytes;
    }
    recency.removeAll(key);
    recency.append(key);
    const auto &pyramid = pyramids.constFind(key).value();
    QRectF dst = destination(pyramid.sizes.first());
    double pixels = dst.width() * std::hypot(p.transform().m11(), p.transform().m12());
    int l = 0;
    while (l + 1 < pyramid.sizes.size() && pyramid.sizes[l + 1].width() >= pixels)
        ++l;
    auto sz = pyramid.sizes[l];
    p.save();
    p.translate(dst.topLeft());
    p.scale(dst.width() / sz.width(), dst.height() / sz.height());
    auto visible = p.transform()
                       .inverted()
                       .mapRect(QRectF(p.window()))
                       .intersected(QRectF({}, sz))
                       .toAlignedRect();
    for (int y = visible.top() / tile * tile; y <= visible.bottom(); y += tile)
        for (int x = visible.left() / tile * tile; x <= visible.right(); x += tile) {
            auto path = tileKey(pyramid.path, l, x, y);
            auto rect = padded(sz, x, y);
            auto part = cache.object(path);
            if (!part) {
                auto b = readFile(path);
                check(b.size() == rect.width() * rect.height() * 4, "Incomplete cached tile");
                auto chunk = QImage(reinterpret_cast<const uchar *>(b.constData()), rect.width(),
                                    rect.height(), QImage::Format_ARGB32_Premultiplied)
                                 .copy();
                cache.insert(path, new QImage(chunk), int(b.size() / 1024 + 1));
                part = cache.object(path);
            }
            p.save();
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setClipRect(QRect(x, y, tile, tile), Qt::IntersectClip);
            p.drawImage(rect.topLeft(), *part);
            p.restore();
        }
    p.restore();
}
QImage Renderer::thumb(QString file, QSize size) {
    QImage img(size, QImage::Format_RGB32);
    img.fill(0xff161b21);
    QPainter p(&img);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (file.endsWith(".svg", Qt::CaseInsensitive))
        drawAsset(p, file, true);
    else {
        QImage asset;
        if (jpeg(file)) {
            auto original = assetSize(file);
            regional(file, original);
            QImageReader reader(file, "jpeg");
            reader.setAutoTransform(true);
            reader.setScaledSize(reader.size().scaled(size, Qt::KeepAspectRatio));
            asset = reader.read();
            check(!asset.isNull(), "Thumbnail decode failed");
        } else
            asset = raster(file);
        QRectF dst({}, asset.size().scaled(size, Qt::KeepAspectRatio));
        dst.moveCenter(QRectF(img.rect()).center());
        p.drawImage(dst, asset);
    }
    return img;
}
// Convert sRGB into linear-light channel values before exposure and alpha blending.
static double linear(int v) {
    static const auto values = []() {
        std::array<double, 256> a{};
        for (int i = 0; i < 256; ++i) {
            double x = i / 255.;
            a[i] = x <= .04045 ? x / 12.92 : std::pow((x + .055) / 1.055, 2.4);
        }
        return a;
    }();
    return values[v];
}
template <class Visit>
static void visitBorder(const QImage &parent, const QImage &child, const Step &step, Visit visit) {
    check(!parent.isNull() && !child.isNull(), "Need both images to match color");
    if (!step.quad.isEmpty())
        validateQuad(step.quad);
    auto map = placement(step, {1, 1});
    auto read = [](const QImage &im, QPointF pt) {
        const int x = qBound(0, int(pt.x() * im.width()), im.width() - 1);
        const int y = qBound(0, int(pt.y() * im.height()), im.height() - 1);
        QRgb c = im.pixel(x, y);
        return std::array<int, 3>{qRed(c), qGreen(c), qBlue(c)};
    };
    // Sample just inside the aperture, excluding clipped shadows and highlights.
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            QPointF pt((x + .5) / 64, (y + .5) / 64);
            if (step.mask.empty()) {
                if (std::min({x, y, 63 - x, 63 - y}) >= 8)
                    continue;
            } else {
                if (!step.mask.containsPoint(pt, Qt::OddEvenFill))
                    continue;
                bool edge = false;
                for (auto offset :
                     {QPointF(.09, 0), QPointF(-.09, 0), QPointF(0, .09), QPointF(0, -.09)})
                    if (!step.mask.containsPoint(pt + offset, Qt::OddEvenFill))
                        edge = true;
                if (!edge)
                    continue;
            }
            auto a = read(parent, map.map(pt)), b = read(child, pt);
            visit(x, y, a, b);
        }
}
std::array<double, 3> seamCorrection(const QImage &parent, const QImage &child, const Step &step) {
    std::array<std::vector<double>, 3> samples;
    visitBorder(parent, child, step, [&](int, int, auto a, auto b) {
        for (int i = 0; i < 3; i++)
            if (qMin(a[i], b[i]) > 12 && qMax(a[i], b[i]) < 245)
                samples[i].push_back(std::log2(linear(a[i]) / linear(b[i])));
    });
    std::array<double, 3> result{};
    int usable = 0;
    for (int i = 0; i < 3; i++) {
        auto &v = samples[i];
        if (v.size() < 48)
            continue;
        std::sort(v.begin(), v.end());
        if (v[v.size() * 3 / 4] - v[v.size() / 4] > 1.25)
            continue;
        ++usable;
        auto median = v[v.size() / 2];
        result[i] = std::abs(median) < .015 ? 0 : qBound(-.75, median, .75);
    }
    check(usable >= 2,
          "Insufficient consistent edge colors. Check the point pairs or keep original colors.");
    return result;
}
static int encoded(double v) {
    static const auto values = []() {
        std::array<int, 65536> a{};
        for (int i = 0; i < 65536; ++i) {
            double x = i / 65535.;
            a[i] = qRound(255 * (x <= .0031308 ? 12.92 * x : 1.055 * std::pow(x, 1 / 2.4) - .055));
        }
        return a;
    }();
    return values[qRound(qBound(0., v, 1.) * 65535)];
}
EdgeReport edgeReport(const QImage &parent, const QImage &child, const Step &step) {
    EdgeReport report;
    report.heat = QImage(64, 64, QImage::Format_ARGB32);
    report.heat.fill(Qt::transparent);
    visitBorder(parent, child, step, [&](int x, int y, auto a, auto b) {
        double before = 0, after = 0;
        for (int i = 0; i < 3; i++) {
            before += std::abs(a[i] - b[i]) / 3.;
            int corrected = encoded(linear(b[i]) * std::exp2(step.seam[i]));
            after += std::abs(a[i] - corrected) / 3.;
        }
        report.before += before;
        report.after += after;
        report.count++;
        report.heat.setPixel(x, y,
                             after < 12   ? qRgba(31, 222, 183, 140)
                             : after < 32 ? qRgba(255, 187, 60, 190)
                                          : qRgba(255, 58, 86, 210));
    });
    if (report.count) {
        report.before /= report.count;
        report.after /= report.count;
    }
    return report;
}
static QRgb mix(QRgb a, QRgb b, double t) {
    if (t >= 1)
        return b;
    if (t <= 0)
        return a;
    auto channel = [&](int x, int y) { return encoded(linear(x) * (1 - t) + linear(y) * t); };
    return qRgb(channel(qRed(a), qRed(b)), channel(qGreen(a), qGreen(b)), channel(qBlue(a), qBlue(b)));
}
void paintCaptions(QPainter &painter, QSize img, const QList<Caption> &captions, int fps, int frame) {
    for (const auto &c : captions) {
        if (frame < c.first || frame >= c.last)
            continue;
        check(qobject_cast<QGuiApplication *>(QCoreApplication::instance()),
              "Caption rendering requires Qt Gui");
        painter.save();
        painter.setRenderHint(QPainter::TextAntialiasing);
        static const QString family = [] {
            int id = QFontDatabase::addApplicationFont(QCoreApplication::applicationDirPath() +
                                                       "/fonts/DejaVuSans-Bold.ttf");
            return id < 0 ? QString() : QFontDatabase::applicationFontFamilies(id).value(0);
        }();
        QFont font;
        if (!family.isEmpty())
            font.setFamily(family);
        font.setStyleStrategy(QFont::PreferOutline);
        font.setBold(true);
        font.setPixelSize(qMax(6, qRound(c.height * img.height())));
        painter.setFont(font);
        int flags = Qt::TextWordWrap | Qt::AlignCenter;
        QRectF space(0, 0, img.width() * .84, img.height() * .8);
        auto rect = painter.boundingRect(space, flags, c.text);
        while ((rect.width() > space.width() || rect.height() > space.height()) &&
               font.pixelSize() > 6) {
            font.setPixelSize(qMax(6, font.pixelSize() * 9 / 10));
            painter.setFont(font);
            rect = painter.boundingRect(space, flags, c.text);
        }
        rect.moveCenter(
            {img.width() * .5, qBound(rect.height() / 2 + img.height() * .04, c.y * img.height(),
                                      qMax(rect.height() / 2 + img.height() * .04,
                                           img.height() * .96 - rect.height() / 2))});
        double margin = font.pixelSize() * .32;
        if (c.effect != "Static") {
            // Frame-relative envelopes keep even one-frame captions visible.
            const double span = qMin(fps * .4, (c.last - c.first) * .5);
            auto ease = [&](double age) {
                double t = qMin(1., age / span);
                return t * t * (3 - 2 * t);
            };
            double enter = ease(frame - c.first + 1), leave = ease(c.last - frame);
            painter.setOpacity(leave * (c.effect == "Reveal" ? 1 : enter));
            if (c.effect == "Rise")
                painter.translate(0, (leave - enter) * qMin(img.height() * .07, font.pixelSize() * .9));
            if (c.effect == "Pop") {
                double scale = 1 - .33 * std::pow(1 - enter, 2) + .09 * std::sin(enter * 3.14159265);
                painter.translate(rect.center());
                painter.scale(scale, scale);
                painter.translate(-rect.center());
            }
            if (c.effect == "Reveal")
                painter.setClipRect(
                    QRectF(rect.left() - margin, 0, (rect.width() + 2 * margin) * enter, img.height()));
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(5, 10, 18, 190));
        painter.drawRoundedRect(rect.adjusted(-margin, -margin / 2, margin, margin / 2), margin,
                                margin);
        painter.setPen(Qt::white);
        painter.drawText(rect.adjusted(-1, -1, 1, 1), flags, c.text);
        painter.restore();
    }
}
template <typename Settings>
static void gradeImage(QImage &out, const Settings &scene, QRect region,
                       std::array<double, 3> stops = {}, const QPainterPath *clip = nullptr) {
    if (scene.exposure || scene.warmth || scene.gamma != 1 || scene.saturation != 1 ||
        scene.contrast != 1 || stops != std::array<double, 3>{}) {
        const double red = std::exp2(scene.exposure + stops[0]) * (1 + scene.warmth * .35);
        const double green = std::exp2(scene.exposure + stops[1]);
        const double blue = std::exp2(scene.exposure + stops[2]) * (1 - scene.warmth * .35);
        // Tabulate exposure in linear light and tone controls in display space.
        auto table = [&](double gain) {
            std::array<int, 256> lut;
            for (int v = 0; v < 256; ++v) {
                double x = encoded(linear(v) * gain) / 255.;
                x = qBound(0., (x - .5) * scene.contrast + .5, 1.);
                lut[v] = qRound(255 * std::pow(x, 1. / scene.gamma));
            }
            return lut;
        };
        auto reds = table(red), greens = table(green), blues = table(blue);
        out.bits();
        auto gradeRows = [&](int y0, int y1) {
            for (int y = y0; y <= y1; ++y) {
                auto line = reinterpret_cast<QRgb *>(out.scanLine(y));
                for (int x = region.left(); x <= region.right(); ++x) {
                    if (clip && !clip->contains(QPointF(x + .5, y + .5)))
                        continue;
                    QRgb c = line[x];
                    int rv = reds[qRed(c)], gv = greens[qGreen(c)], bv = blues[qBlue(c)];
                    if (scene.saturation != 1) {
                        double luma = .2126 * rv + .7152 * gv + .0722 * bv;
                        auto adjust = [&](int channel) {
                            return qBound(0, qRound(luma + (channel - luma) * scene.saturation), 255);
                        };
                        rv = adjust(rv);
                        gv = adjust(gv);
                        bv = adjust(bv);
                    }
                    line[x] = qRgb(rv, gv, bv);
                }
            }
        };
        if (clip)
            gradeRows(region.top(), region.bottom());
        else
            parallelRows(region.top(), region.bottom(), 32, gradeRows);
    }
}

// Approximate inward distance with two chamfer passes. A zero border includes
// the edges of the source when the mask reaches the canvas boundary.
static QImage featherMask(const VideoStyle &style, QSize size) {
    QImage mask(size, QImage::Format_Alpha8);
    check(!mask.isNull(), "Cannot allocate video matte");
    mask.fill(0);
    auto crop = style.crop(size);
    {
        QPainter p(&mask);
        p.fillPath(style.shape(crop), QColor(255, 255, 255, qRound(255 * style.maskOpacity)));
    }
    if (!style.feather && style.endFeather <= 0)
        return mask;
    int w = size.width(), h = size.height(), stride = w + 2;
    QVector<quint16> distance(stride * (h + 2), 0);
    auto *d = distance.data();
    for (int y = 0; y < h; ++y) {
        auto row = mask.constScanLine(y);
        for (int x = 0, i = (y + 1) * stride + 1; x < w; ++x, ++i)
            if (row[x])
                d[i] = std::min(
                    {d[i - 1] + 3, d[i - stride] + 3, d[i - stride - 1] + 4, d[i - stride + 1] + 4});
    }
    double width = qMax(1., style.feather * qMin(crop.width(), crop.height()));
    for (int y = h - 1; y >= 0; --y) {
        auto row = mask.scanLine(y);
        for (int x = w - 1, i = (y + 1) * stride + w; x >= 0; --x, --i) {
            if (!d[i])
                continue;
            d[i] = std::min({int(d[i]), d[i + 1] + 3, d[i + stride] + 3, d[i + stride - 1] + 4,
                             d[i + stride + 1] + 4});
            double local = width;
            if (style.endFeather >= 0) {
                double f = style.verticalFeather ? (y + .5 - crop.top()) / crop.height()
                                                 : (x + .5 - crop.left()) / crop.width();
                local = (style.feather + (style.endFeather - style.feather) * qBound(0., f, 1.)) *
                        qMin(crop.width(), crop.height());
            }
            double u = local <= 0 ? 1. : qMin(1., (d[i] / 3. - .5) / local);
            row[x] = qRound(255 * style.maskOpacity * u * u * (3 - 2 * u));
        }
    }
    return mask;
}
static void prepareVideo(QImage &layer, const VideoStyle &style) {
    bool matte = style.feather || style.endFeather > 0 || style.maskOpacity != 1;
    if (!matte && style.keyColor.isEmpty() && style.extraMasks.empty()) {
        gradeImage(layer, style, layer.rect());
        return;
    }
    QImage original = layer;
    gradeImage(layer, style, layer.rect());
    auto mask = matte || !style.extraMasks.empty() ? featherMask(style, layer.size()) : QImage{};
    for (const auto &m : style.extraMasks) {
        auto source = featherMask(style.component(m), layer.size());
        for (int y = 0; y < mask.height(); ++y) {
            auto dst = mask.scanLine(y);
            auto src = source.constScanLine(y);
            if (m.operation == "Add")
                for (int x = 0; x < mask.width(); ++x)
                    dst[x] = qMax(dst[x], src[x]);
            else if (m.operation == "Subtract")
                for (int x = 0; x < mask.width(); ++x)
                    dst[x] = uchar((dst[x] * (255 - src[x]) + 127) / 255);
            else
                for (int x = 0; x < mask.width(); ++x)
                    dst[x] = qMin(dst[x], src[x]);
        }
    }
    QColor key(style.keyColor);
    // Project chroma onto the chosen hue, leaving neutral pixels untouched.
    double mean = (key.red() + key.green() + key.blue()) / 3.;
    double kr = key.red() - mean, kg = key.green() - mean, kb = key.blue() - mean;
    double norm = kr * kr + kg * kg + kb * kb;
    QImage result(layer.size(), QImage::Format_ARGB32_Premultiplied);
    check(!result.isNull(), "Cannot allocate keyed video");
    const bool validKey = key.isValid();
    const int keyR = key.red(), keyG = key.green(), keyB = key.blue();
    parallelRows(0, layer.height() - 1, 32, [&](int y0, int y1) {
        for (int y = y0; y <= y1; ++y) {
            auto raw = reinterpret_cast<const QRgb *>(original.constScanLine(y));
            auto graded = reinterpret_cast<const QRgb *>(layer.constScanLine(y));
            auto dst = reinterpret_cast<QRgb *>(result.scanLine(y));
            auto alpha = mask.isNull() ? nullptr : mask.constScanLine(y);
            for (int x = 0; x < layer.width(); ++x) {
                int a = alpha ? alpha[x] : 255;
                QRgb pixel = graded[x];
                if (validKey && a) {
                    int r = qRed(raw[x]) - keyR, g = qGreen(raw[x]) - keyG, b = qBlue(raw[x]) - keyB;
                    double delta =
                        std::sqrt((r * r + g * g + b * b) / (3. * 255 * 255)) - style.tolerance;
                    if (style.spill > 0 && norm > 1 && delta > 0) {
                        double weight = style.spill * qBound(0., 1 - delta / (style.softness + .2), 1.);
                        double amount =
                            weight * qMax(0., (kr * qRed(pixel) + kg * qGreen(pixel) + kb * qBlue(pixel)) /
                                                  norm);
                        auto suppress = [&](int channel, double hue) {
                            return qBound(0, qRound(channel - amount * hue), 255);
                        };
                        pixel = qRgb(suppress(qRed(pixel), kr), suppress(qGreen(pixel), kg),
                                     suppress(qBlue(pixel), kb));
                    }
                    if (delta <= 0)
                        a = 0;
                    else if (delta < style.softness) {
                        double u = delta / style.softness;
                        a = qRound(a * u * u * (3 - 2 * u));
                    }
                }
                dst[x] = qPremultiply(qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), a));
            }
        }
    });
    layer = result;
}
static void compositeVideo(QPainter &p, const VideoStyle &style, QImage layer, QRectF box, double enter,
                           double leave, const QString &effect, QSize size) {
    prepareVideo(layer, style);
    auto src = style.crop(layer.size());
    auto c = box.center();
    box.setSize(style.crop(box.size()).size());
    box.moveCenter(c);
    if (effect == "Slide") {
        auto bounds = style.transform(c).mapRect(box);
        box.translate(-(1 - enter) * bounds.right() + (1 - leave) * (size.width() - bounds.left()), 0);
    }
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setTransform(style.transform(box.center()), true);
    if (effect == "Wipe")
        p.setClipRect(QRectF(box.left() + box.width() * (1 - leave), box.top(),
                             box.width() * enter * leave, box.height()));
    if (style.mask != "None" && style.extraMasks.empty())
        p.setClipPath(style.shape(box), Qt::IntersectClip);
    static const QMap<QString, QPainter::CompositionMode> modes{
        {"Multiply", QPainter::CompositionMode_Multiply},
        {"Screen", QPainter::CompositionMode_Screen},
        {"Overlay", QPainter::CompositionMode_Overlay},
        {"Darken", QPainter::CompositionMode_Darken},
        {"Lighten", QPainter::CompositionMode_Lighten},
        {"Difference", QPainter::CompositionMode_Difference}};
    p.setCompositionMode(modes.value(style.blend, QPainter::CompositionMode_SourceOver));
    p.drawImage(box, layer, src);
}
QImage Renderer::artwork(const Project &pr, const Route &r, double frame, QSize size) {
    auto [start, u] = r.at(frame);
    auto &steps = r.steps;
    QImage out(size, QImage::Format_RGB32);
    out.fill(0xff10141a);
    const double phase = r.phase(frame);
    auto base = camera(steps[start], size, u);
    auto end = r.endless.motion(size, phase);
    auto &rig = steps[start].rig.v;
    QTransform matrix = base * lens(steps[start], size, u) * end;
    QRectF canvas(QPointF(), QSizeF(size.width(), size.height()));
    QPainterPath clip;
    clip.addRect(canvas);
    QImage background;
    QTransform boundary;
    QPainterPath apertureClip;
    // Rebase at the current step. Repeated perspective cycles can converge
    // to a line, so stop if a full cycle no longer changes the footprint.
    double previous = std::numeric_limits<double>::infinity();
    for (int depth = 0;; depth++) {
        if (depth % steps.size() == 0) {
            auto bounds = matrix.mapRect(canvas);
            double extent = bounds.width() + bounds.height();
            if (!std::isfinite(extent) || (previous - extent < .01 && depth > steps.size()))
                break;
            previous = extent;
        }
        int i = (start + depth) % steps.size();
        const Step &s = steps[i];
        auto &scene = pr.scenes.constFind(s.scene).value();
        // Render each complete source into a transparent layer, then composite in
        // linear light. Defer the active transition until descendants are present.
        if (depth == 1 && steps[start].transition != "Hard") {
            background = out;
            boundary = matrix.inverted();
            apertureClip = clip;
        }
        auto region = clip.boundingRect().toAlignedRect().intersected(out.rect());
        if (region.isEmpty())
            break;
        QImage layer;
        auto paint = [&](QPainter &p, int k) {
            p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            p.setViewport(-region.left(), -region.top(), size.width(), size.height());
            p.setWindow(QRect(QPoint(), size));
            p.setClipPath(clip);
            auto model = matrix;
            if (k >= 0 && r.endless.parallax && r.endless.depth[k] != 0)
                model = r.endless.motion(size, phase, r.endless.depth[k]) * matrix;
            if (!depth && k >= 0 && (steps[start].rig != Rig{} || steps[start].flight != Flight{})) {
                double plane = steps[start].rig.v[Rig::Track] ? 0 : (r.endless.depth[k]);
                model = r.endless.motion(size, phase, r.endless.depth[k]) * base *
                        lens(steps[start], size, u, plane) * end;
            }
            if (k >= 0 && scene.planes[k] != Plane{}) {
                drawPlane(p, scene.planes[k], size, phase, model,
                          [&] { drawAsset(p, scene.overlays[k], scene.fit); });
                return;
            }
            p.setTransform(model);
            drawAsset(p, k < 0 ? scene.file : scene.overlays[k], scene.fit);
        };
        auto focusRadii = [&](int k) -> std::pair<double, double> {
            double focus = rig[Rig::FocusStart] * (1 - u) + rig[Rig::FocusEnd] * u;
            if (steps[start].flight.autofocus) {
                auto &flight = steps[start].flight;
                focus = flight.at(flight.aim, u)[2];
            }
            double plane = k < 0 ? 0 : r.endless.depth[k] * .5;
            double radius = std::abs(plane - focus) * rig[Rig::Aperture] * size.width() / 95 *
                            std::pow(std::sin(3.141592653589793 * u), 2);
            if (radius > 1.1 && steps[start].flight.fx[Flight::Bokeh] > 0) {
                // Thin-lens circle of confusion on parallel artwork planes.
                double D = 2. - .8 * plane, S = 2. - .8 * focus, F = .05;
                double stop = 1.2 + 10 * (1 - rig[Rig::Aperture]);
                double coc = F * F * std::abs(D - S) / (stop * D * (S - F));
                double blur = steps[start].flight.fx[Flight::Bokeh] * coc * size.width() / .072 *
                              std::pow(std::sin(3.141592653589793 * u), 2);
                return {radius, blur};
            }
            return {radius, 0.};
        };
        bool batch = acceleratedStack && !depth && !scene.overlays.empty() &&
                     size.width() * size.height() <= 8294400;
        for (const auto &plane : scene.planes)
            batch &= plane.v[Plane::Shadow] == 0;
        if (batch) {
            QList<QPointF> radii;
            for (int k = -1; k < scene.overlays.size(); k++) {
                auto [radius, blur] = focusRadii(k);
                if (blur >= 6 || (radius > 1.1 && steps[start].flight.fx[Flight::Bokeh] == 0)) {
                    batch = false;
                    break;
                }
                radii << QPointF(blur * (1 + .45 * steps[start].flight.fx[Flight::Squeeze]), blur);
            }
            if (batch)
                out = acceleratedStack(size, radii, paint);
            check(!out.isNull() && out.size() == size, "Invalid GPU stack");
        }
        if (!batch) {
            auto applyFocus = [&](QImage &img, int k) {
                if (!depth && rig[Rig::Aperture] > 0) {
                    auto [radius, blur] = focusRadii(k);
                    if (radius > 1.1 && steps[start].flight.fx[Flight::Bokeh] > 0) {
                        if (blur >= 1)
                            img = apertureDisk(img, blur, steps[start].flight.fx[Flight::Squeeze]);
                    } else if (radius > 1.1)
                        img = img.scaled(qMax(1, int(img.width() / radius)),
                                         qMax(1, int(img.height() / radius)), Qt::IgnoreAspectRatio,
                                         Qt::SmoothTransformation)
                                  .scaled(region.size(), Qt::IgnoreAspectRatio,
                                          Qt::SmoothTransformation);
                }
            };
            auto blendLayer = [&](const QImage &srcImg, int k) {
                if (k >= 0 && scene.planes[k].v[Plane::Shadow] > 0)
                    castShade(out, srcImg, region, scene.planes[k].v[Plane::Shadow], phase, clip);
                (void)linear(0);
                (void)encoded(0);
                out.bits();
                const int left = region.left(), right = region.right(), top = region.top();
                auto blendRows = [&](int y0, int y1) {
                    for (int y = y0; y <= y1; ++y) {
                        auto src = reinterpret_cast<const QRgb *>(srcImg.constScanLine(y - top));
                        auto dst = reinterpret_cast<QRgb *>(out.scanLine(y));
                        for (int x = left; x <= right; ++x) {
                            QRgb pixel = src[x - left];
                            if (k >= 0 && pixel == 0)
                                continue;
                            int alpha = qAlpha(pixel);
                            if (alpha == 255)
                                dst[x] = pixel;
                            else if (k < 0 || alpha) {
                                if (!alpha && (!depth || !clip.contains(QPointF(x + .5, y + .5))))
                                    continue;
                                dst[x] = mix(k < 0 ? qRgb(16, 20, 26) : dst[x],
                                             qUnpremultiply(pixel), alpha / 255.);
                            }
                        }
                    }
                };
                if ((depth > 0 && k < 0) || qint64(region.width()) * region.height() < 120000)
                    blendRows(top, region.bottom());
                else
                    parallelRows(top, region.bottom(), 32, blendRows);
            };
            for (int k = -1; k < scene.overlays.size(); k++) {
                auto draw = [&](QPainter &p) { paint(p, k); };
                if (acceleratedLayer)
                    layer = acceleratedLayer(region.size(), draw);
                else {
                    if (layer.isNull())
                        layer = QImage(region.size(), QImage::Format_ARGB32_Premultiplied);
                    check(!layer.isNull(), "Insufficient memory for composition");
                    layer.fill(Qt::transparent);
                    QPainter painter(&layer);
                    draw(painter);
                }
                check(!layer.isNull() && layer.size() == region.size(), "Scene rasterization failed");
                applyFocus(layer, k);
                blendLayer(layer, k);
            }
        }
        for (const auto &side : s.portals) {
            Step port;
            port.x = side.x;
            port.y = side.y;
            port.r = side.r;
            auto transform = placement(port, size) * matrix;
            if (!transform.mapRect(canvas).intersects(region))
                continue;
            auto &other = pr.scenes.constFind(side.scene).value();
            QPainter painter(&out);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.setClipPath(clip);
            painter.setTransform(transform);
            painter.setClipRect(canvas, Qt::IntersectClip);
            drawAsset(painter, other.file, other.fit);
            for (int k = 0; k < other.overlays.size(); k++) {
                auto draw = [&] { drawAsset(painter, other.overlays[k], other.fit); };
                if (other.planes[k] == Plane{})
                    draw();
                else
                    drawPlane(painter, other.planes[k], size, phase, transform, draw);
            }
        }
        std::array<double, 3> stops{};
        if (depth > 0) {
            stops = steps[(i + steps.size() - 1) % steps.size()].seam;
            if (depth == 1)
                for (auto &v : stops)
                    v *= 1 - u * u * (3 - 2 * u);
        }
        gradeImage(out, scene, region, stops, depth ? &clip : nullptr);
        if ((i + 1 == steps.size() && r.mode != "Loop") || (depth && s.transition == "Dissolve"))
            break;
        matrix = placement(s, size) * matrix;
        if (matrix.mapRect(canvas).width() < 1 || matrix.mapRect(canvas).height() < 1)
            break;
        QPainterPath aperture;
        aperture.addRect(canvas);
        if (!s.mask.empty() && (depth || u < .9999)) {
            QPainterPath polygon;
            double expansion = depth ? 1 : 1 / (1 - u);
            for (int j = 0; j < s.mask.size(); j++) {
                QPointF pt = canvas.center() + QPointF((s.mask[j].x() - .5) * size.width(),
                                                       (s.mask[j].y() - .5) * size.height()) *
                                                   expansion;
                if (j)
                    polygon.lineTo(pt);
                else
                    polygon.moveTo(pt);
            }
            polygon.closeSubpath();
            aperture = aperture.intersected(polygon);
        }
        clip = clip.intersected(matrix.map(aperture));
        if (clip.isEmpty())
            break;
    }
    if (!background.isNull()) {
        auto &s = steps[start];
        double softness = qMax(.001, s.feather * size.width() / pr.w * (1 - u));
        auto area = apertureClip.boundingRect().toAlignedRect().intersected(out.rect());
        const bool feather = s.transition == "Feather";
        const double scale = std::hypot(boundary.m11(), boundary.m12());
        struct Edge {
            QPointF a, v;
            double length2;
            QRectF bounds;
        };
        QList<Edge> edges;
        if (feather && !s.mask.empty()) {
            const auto polygon = apertureClip.toFillPolygon();
            for (int j = 1; j < polygon.size(); ++j) {
                const auto a = polygon[j - 1], v = polygon[j] - a;
                double length2 = QPointF::dotProduct(v, v);
                if (length2 > 0)
                    edges.append(Edge{a, v, length2,
                                      QRectF(a, polygon[j])
                                          .normalized()
                                          .adjusted(-softness, -softness, softness, softness)});
            }
        }
        (void)linear(0);
        (void)encoded(0);
        out.bits();
        parallelRows(area.top(), area.bottom(), 24, [&](int y0, int y1) {
            QList<Edge> active;
            active.reserve(edges.size());
            for (int y = y0; y <= y1; y++) {
                active.clear();
                for (const auto &edge : std::as_const(edges))
                    if (y + .5 >= edge.bounds.top() && y + .5 <= edge.bounds.bottom())
                        active.append(edge);
                auto a = reinterpret_cast<const QRgb *>(background.constScanLine(y));
                auto b = reinterpret_cast<QRgb *>(out.scanLine(y));
                for (int x = area.left(); x <= area.right(); x++) {
                    if (a[x] == b[x])
                        continue;
                    double t = u;
                    if (feather) {
                        QPointF pt(x + .5, y + .5);
                        auto q = boundary.map(pt);
                        double d = std::min({q.x(), q.y(), size.width() - q.x(),
                                             size.height() - q.y()}) /
                                   scale;
                        // Edges outside the feather band cannot affect the clamped blend.
                        for (const auto &edge : std::as_const(active)) {
                            if (pt.x() < edge.bounds.left() || pt.x() > edge.bounds.right())
                                continue;
                            auto nearest =
                                edge.a +
                                edge.v * qBound(0., QPointF::dotProduct(pt - edge.a, edge.v) /
                                                        edge.length2,
                                                1.);
                            d = qMin(d, QLineF(pt, nearest).length());
                        }
                        if (d >= softness)
                            continue;
                        t = d / softness;
                    }
                    b[x] = mix(a[x], b[x], t);
                }
            }
        });
    }
    if (steps[start].flight != Flight{})
        atmosphere(out, steps[start].flight, u);
    return out;
}
QImage Renderer::frame(const Project &pr, const Route &r, double frame, QSize size) {
    // Center a four-sample shutter on the output time. Only moving artwork is exposed.
    QImage out;
    std::optional<Route> secondary;
    if (!pr.secondRoute.isEmpty() && pr.secondRoute != pr.active) {
        auto copy = pr;
        copy.active = pr.secondRoute;
        secondary.emplace(copy);
    }
    if (mediaOnly) {
        out = QImage(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
    }
    int samples = mediaOnly ? 0 : pr.shutter ? 4 : 1;
    for (int i = 0; i < samples; ++i) {
        double time = frame + ((i + .5) / samples - .5) * pr.shutter / 360.;
        if (time < 0 && pr.mode == "Loop")
            time += pr.count();
        auto sample = artwork(pr, r, qMax(0., time), size);
        if (secondary) {
            auto other = artwork(pr, *secondary, qMax(0., time), size);
            auto left = sample.copy(size.width() / 4, 0, size.width() / 2, size.height());
            QPainter split(&sample);
            split.drawImage(0, 0, left);
            auto right = QRect(size.width() / 2, 0, size.width() - size.width() / 2, size.height());
            split.drawImage(right, other, right.translated(-size.width() / 4, 0));
            split.end();
        }
        if (!i) {
            out = sample;
            continue;
        }
        (void)linear(0);
        (void)encoded(0);
        out.bits();
        const double weight = 1. / (i + 1);
        parallelRows(0, size.height() - 1, 32, [&](int y0, int y1) {
            for (int y = y0; y <= y1; ++y) {
                auto dst = reinterpret_cast<QRgb *>(out.scanLine(y));
                auto src = reinterpret_cast<const QRgb *>(sample.constScanLine(y));
                for (int x = 0; x < size.width(); ++x)
                    if (dst[x] != src[x])
                        dst[x] = mix(dst[x], src[x], weight);
            }
        });
    }
    if (pr.hasClip(int(frame)) || !pr.captions.empty()) {
        auto composite = [&](QPainter &painter) {
            for (int i = 0; i < pr.clips.size(); ++i) {
                const auto &v = pr.clips[i];
                if (!v.active(int(frame)))
                    continue;
                auto pose = v.at(frame);
                // Decode at a fixed size so keyframes never restart a sequential decoder.
                auto source = v;
                for (const auto &k : v.motion)
                    source.scale = qMax(source.scale, k.scale);
                auto layer = readers.at(i).read(source, pr.fps, int(frame) - v.first, size, cacheVideo);
                const auto ease = [](double t) {
                    t = qBound(0., t, 1.);
                    return t * t * (3 - 2 * t);
                };
                double enter = 1, leave = 1;
                if (v.transitionFrames) {
                    enter = ease((frame - v.first + .5) / v.transitionFrames);
                    leave = ease((v.last - frame - .5) / v.transitionFrames);
                }
                double amount = enter * leave;
                QRectF box(QPointF(), QSizeF(layer.size()) * (pose.scale / source.scale));
                box.moveCenter({size.width() * pose.x, size.height() * pose.y});
                painter.save();
                auto restore = qScopeGuard([&] { painter.restore(); });
                painter.setOpacity(pose.opacity *
                                   ((v.effect == "Fade" || v.effect == "Zoom") ? amount : 1.));
                auto style = v.style;
                style.rotation += pose.spin;
                style.evaluateMasks(100. * (frame - v.first) / qMax(1, v.last - v.first - 1));
                if (style != VideoStyle{}) {
                    if (v.effect == "Zoom") {
                        auto c = box.center();
                        box.setSize(box.size() * (.65 + .35 * amount));
                        box.moveCenter(c);
                    }
                    compositeVideo(painter, style, layer, box, enter, leave, v.effect, size);
                    continue;
                }
                if (v.effect == "Wipe")
                    painter.setClipRect(QRectF(box.left() + box.width() * (1 - leave), box.top(),
                                               box.width() * amount, box.height()));
                if (v.effect == "Slide")
                    box.translate(
                        (1 - enter) * (-box.right()) + (1 - leave) * (size.width() - box.left()), 0);
                if (v.effect == "Zoom") {
                    auto center = box.center();
                    box.setSize(box.size() * (.65 + .35 * amount));
                    box.moveCenter(center);
                }
                if (v.effect == "Zoom" || !v.motion.empty()) {
                    painter.setRenderHint(QPainter::SmoothPixmapTransform);
                    painter.drawImage(box, layer);
                } else
                    painter.drawImage(box.topLeft().toPoint(), layer);
            }
            if (!pr.captions.empty()) {
                painter.save();
                auto restore = qScopeGuard([&] { painter.restore(); });
                paintCaptions(painter, size, pr.captions, pr.fps, qMin(pr.count() - 1, int(frame)));
            }
        };
        if (acceleratedLayer) {
            out = acceleratedLayer(size,
                                   [&](QPainter &painter) {
                                       painter.drawImage(0, 0, out);
                                       composite(painter);
                                   })
                      .convertToFormat(mediaOnly ? QImage::Format_ARGB32_Premultiplied
                                                 : QImage::Format_RGB32);
            check(!out.isNull(), "GPU composition failed");
        } else {
            QPainter painter(&out);
            composite(painter);
        }
    }
    out.setColorSpace(QColorSpace::SRgb);
    return out;
}
} // namespace oz
