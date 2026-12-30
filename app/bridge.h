#pragma once
#include "depth.h"

namespace oz {
// Factor a crop into two similarities, or express a quad in an intermediate parent frame.
// The outer rim samples the exact parent crop. Increase the contribution of
// texture synthesized from the destination towards the second portal.
inline void makeBridge(Project &p, int index, const QImage &parent, const QImage &child,
                       const QString &file, const std::atomic_bool &cancel) {
    auto chain = p.steps();
    auto &first = chain[index];
    check(first.mask.empty(), "Remove the custom mask before inserting a bridge");
    check(first.r >= .01 && first.r <= .9, "Choose a portal scale between 1% and 90%");
    Step middle;
    middle.r = std::sqrt(first.r);
    middle.x = first.x / (1 + middle.r);
    middle.y = first.y / (1 + middle.r);
    middle.transition = "Feather";
    middle.feather = 18;
    middle.seam = first.seam;
    if (first.weight > 0)
        middle.weight = first.weight *= .5;
    first.r = middle.r;
    first.x = middle.x;
    first.y = middle.y;
    if (!first.quad.isEmpty()) {
        const auto originalQuad = first.quad;
        QPolygonF unit{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i = 0; i < 4; i++)
            first.quad[i] = .5 * (originalQuad[i] + unit[i]);
        validateQuad(first.quad);
        QTransform inv;
        check(QTransform::quadToQuad(first.quad, unit, inv), "Cannot factor perspective");
        middle.quad = inv.map(originalQuad);
        validateQuad(middle.quad);
    }
    first.seam = {};
    first.transition = "Feather";
    first.feather = 18;
    int w = parent.width(), h = parent.height();
    QImage frame(w, h, QImage::Format_RGB32);
    {
        QPainter paint(&frame);
        paint.setRenderHint(QPainter::SmoothPixmapTransform);
        paint.setTransform(placement(first, frame.size()).inverted());
        paint.drawImage(0, 0, parent);
    }
    auto hint = relativeDepth(frame);
    auto outer = expandArtwork(child, cancel, true);
    auto original = frame.copy();
    QRectF dest(-w / 6., -h / 6., w * 4. / 3, h * 4. / 3);
    auto model = placement(middle, frame.size()), inverse = model.inverted();
    {
        QPainter paint(&frame);
        paint.setRenderHint(QPainter::SmoothPixmapTransform);
        paint.setTransform(model);
        paint.drawImage(dest, outer);
    }
    for (int y = 0; y < h; y++) {
        auto line = reinterpret_cast<QRgb *>(frame.scanLine(y));
        auto src = reinterpret_cast<const QRgb *>(original.constScanLine(y));
        for (int x = 0; x < w; x++) {
            auto pt = inverse.map(QPointF(x + .5, y + .5));
            double a = (pt.x() - dest.x()) / dest.width(), b = (pt.y() - dest.y()) / dest.height();
            double d = std::min({a, b, 1 - a, 1 - b});
            double f = qBound(0., d * 8, 1.);
            f = std::pow(f, 1 + hint.constScanLine(y)[x] / 127.5);
            f = f * f * (3 - 2 * f);
            auto blend = [&](int a, int b) { return qRound(a + (b - a) * f); };
            line[x] = qRgb(blend(qRed(src[x]), qRed(line[x])), blend(qGreen(src[x]), qGreen(line[x])),
                           blend(qBlue(src[x]), qBlue(line[x])));
        }
    }
    Scene next;
    next.file = file;
    check(frame.save(file, "PNG"), "Cannot save intermediate artwork");
    next.hash = digest(file);
    middle.scene = next.id;
    p.scenes.insert(next.id, next);
    chain.insert(index + 1, middle);
    addRoute(p, "Bridge", chain);
}
} // namespace oz
