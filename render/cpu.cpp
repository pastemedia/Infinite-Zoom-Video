#include "core/studio.h"
#include <QSvgRenderer>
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
    else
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
        if (!vectors.contains(key)) {
            if (vectors.size() >= 16)
                vectors.clear();
            vectors[key] = svg(file);
        }
        QSvgRenderer v(vectors[key]);
        check(!v.defaultSize().isEmpty(), "Empty SVG canvas");
        v.render(&p, destination(v.defaultSize()));
        return;
    }
    if (auto cached = cache.object(key)) {
        p.drawImage(destination(cached->size()), *cached);
        return;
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
        Pyramid pyramid;
        pyramid.path = scratch.filePath(uuid());
        check(QDir().mkpath(pyramid.path), "Cannot create tile storage");
        for (int l = 0;; l++) {
            pyramid.sizes << image.size();
            for (int y = 0; y < image.height(); y += tile)
                for (int x = 0; x < image.width(); x += tile) {
                    auto part = image.copy(padded(image.size(), x, y));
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
    }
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
        auto asset = raster(file);
        QRectF dst({}, asset.size().scaled(size, Qt::KeepAspectRatio));
        dst.moveCenter(QRectF(img.rect()).center());
        p.drawImage(dst, asset);
    }
    return img;
}
static void grade(QImage &img, const Scene &s) {
    if (!s.exposure && !s.warmth)
        return;
    double k = std::exp2(s.exposure);
    for (int y = 0; y < img.height(); y++) {
        auto line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); x++) {
            QRgb c = line[x];
            line[x] =
                qRgb(qMin(255, int(qRed(c) * k * (1 + s.warmth * .35))), qMin(255, int(qGreen(c) * k)),
                     qMin(255, int(qBlue(c) * k * (1 - s.warmth * .35))));
        }
    }
}
QImage Renderer::frame(const Project &pr, const Route &r, double frame, QSize size) {
    auto [start, u] = r.at(frame);
    auto &steps = r.steps;
    QImage out(size, QImage::Format_RGB32);
    out.fill(0xff10141a);
    QTransform matrix = camera(steps[start], size, u);
    QRectF canvas(QPointF(), QSizeF(size.width(), size.height()));
    QPainterPath clip;
    clip.addRect(canvas);
    for (int depth = 0; depth < 16; depth++) {
        int i = (start + depth) % steps.size();
        const Step &s = steps[i];
        auto &scene = pr.scenes.constFind(s.scene).value();
        const Step &prev = steps[(i + steps.size() - 1) % steps.size()];
        double progress = depth == 1 ? u : 0;
        bool blend = depth && prev.transition != "Hard";
        bool layer = blend || scene.exposure || scene.warmth;
        QImage temp;
        if (layer) {
            temp = QImage(size, QImage::Format_RGB32);
            temp.fill(0xff10141a);
        }
        {
            QPainter p(layer ? &temp : &out);
            p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            p.setClipPath(clip);
            p.setTransform(matrix);
            p.fillRect(canvas, QColor("#10141a"));
            drawAsset(p, scene.file, scene.fit);
            for (auto &l : scene.overlays)
                drawAsset(p, l, scene.fit);
        }
        if (layer) {
            grade(temp, scene);
            QRectF bounds = matrix.mapRect(canvas);
            if (blend) {
                // Mix the aperture in linear light, then composite through the polygon.
                static const auto lut = []() {
                    std::array<double, 256> a{};
                    for (int i = 0; i < 256; i++) {
                        double v = i / 255.;
                        a[i] = v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4);
                    }
                    return a;
                }();
                auto region = clip.boundingRect().toAlignedRect().intersected(out.rect());
                for (int y = region.top(); y <= region.bottom(); y++) {
                    auto a = reinterpret_cast<QRgb *>(out.scanLine(y)),
                         b = reinterpret_cast<QRgb *>(temp.scanLine(y));
                    for (int x = region.left(); x <= region.right(); x++) {
                        double d = std::min({x + .5 - bounds.left(), bounds.right() - x - .5,
                                             y + .5 - bounds.top(), bounds.bottom() - y - .5});
                        double t = prev.transition == "Dissolve"
                                       ? progress
                                       : qBound(0.,
                                                d / qMax(.001, prev.feather * size.width() / pr.w *
                                                                   (1 - progress)),
                                                1.);
                        if (t >= 1)
                            continue;
                        auto mix = [&](int l, int h) {
                            double c = lut[l] * (1 - t) + lut[h] * t;
                            return qRound(255 * (c <= .0031308 ? 12.92 * c
                                                               : 1.055 * std::pow(c, 1 / 2.4) - .055));
                        };
                        b[x] = qRgb(mix(qRed(a[x]), qRed(b[x])), mix(qGreen(a[x]), qGreen(b[x])),
                                    mix(qBlue(a[x]), qBlue(b[x])));
                    }
                }
            }
            QPainter p(&out);
            p.setClipPath(clip);
            p.drawImage(0, 0, temp);
        }
        if ((i + 1 == steps.size() && r.mode != "Loop") || s.transition == "Dissolve" && depth > 0)
            break;
        matrix = placement(s, size) * matrix;
        if (matrix.mapRect(canvas).width() < 1)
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
    return out;
}
} // namespace oz
