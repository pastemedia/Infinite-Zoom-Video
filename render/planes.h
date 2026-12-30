#pragma once
#include "core/studio.h"
#include <QPainter>
#include <QPainterPath>
#include <cmath>
namespace oz {
// Perspective divide at each vertex. Use the same projected vertices on shared edges.
inline void drawPlane(QPainter &p, const Plane &plane, QSize size, double phase,
                      const QTransform &model, const std::function<void()> &draw) {
    const auto &v = plane.v;
    double w = size.width(), h = size.height(), f = qMax(w, h) * 1.45;
    double pitch = v[Plane::Pitch] * 1.1, yaw = v[Plane::Yaw] * 1.1, roll = v[Plane::Roll] * 3.14159265;
    double scale = std::exp2(v[Plane::Scale] * 1.5);
    double sway = std::sin(6.283185307 * phase), lift = (1 - std::cos(6.283185307 * phase)) * .5;
    QPointF vertex[3][3];
    bool mesh = false;
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            double x = (i - 1) * w * .5, y = (j - 1) * h * .5;
            double z = v[Plane::Count + j * 3 + i] * .125 * f;
            mesh |= z != 0;
            double Y = y * std::cos(pitch) - z * std::sin(pitch),
                   Z = y * std::sin(pitch) + z * std::cos(pitch);
            double X = x * std::cos(yaw) + Z * std::sin(yaw);
            double depth = Z * std::cos(yaw) - x * std::sin(yaw) + v[Plane::Z] * f * .22;
            double k = scale * f / qMax(.15 * f, f - depth);
            vertex[j][i] = {w * (.5 + v[Plane::X] + .18 * sway * v[Plane::DriftX]) +
                                k * (X * std::cos(roll) - Y * std::sin(roll)),
                            h * (.5 + v[Plane::Y] + .18 * lift * v[Plane::DriftY]) +
                                k * (X * std::sin(roll) + Y * std::cos(roll))};
        }
    int d = mesh ? 1 : 2;
    for (int j = 0; j < 2; j += d)
        for (int i = 0; i < 2; i += d) {
            QPolygonF src, dst;
            for (auto a : QPolygon{{i, j}, {i + d, j}, {i + d, j + d}, {i, j + d}}) {
                src << QPointF(a.x() * w * .5, a.y() * h * .5);
                dst << vertex[a.y()][a.x()];
            }
            QTransform local;
            if (!QTransform::quadToQuad(src, dst, local))
                continue;
            p.save();
            p.setTransform(local * model);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setClipRect(src.boundingRect(), Qt::IntersectClip);
            draw();
            p.restore();
        }
}
inline void castShade(QImage &out, const QImage &layer, QRect region, double amount, double phase,
                      const QPainterPath &clip) {
    auto blur = layer.scaled(qMax(1, layer.width() / 12), qMax(1, layer.height() / 12),
                             Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QPainter shade(&blur);
    shade.setCompositionMode(QPainter::CompositionMode_SourceIn);
    shade.fillRect(blur.rect(), QColor("#081121"));
    shade.end();
    QPainter p(&out);
    p.setClipPath(clip);
    p.setOpacity(.65 * amount);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(region.translated(qRound(out.width() * .025 * std::cos(phase * 6.283185307)),
                                  qRound(out.height() * .02)),
                blur);
}
} // namespace oz
