#pragma once
#include "core/studio.h"
#include "parallel.h"
#include <vector>
namespace oz {
// The same spatial samples are used for every frame so grain-free aperture
// highlights stay stable while the focus plane moves.
inline QImage apertureDisk(const QImage &layer, double radius, double squeeze) {
    int shrink = qMax(1, int(radius / 5));
    auto small = layer.scaled(qMax(1, layer.width() / shrink), qMax(1, layer.height() / shrink),
                              Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double rx = radius / shrink * (1 + .45 * squeeze), ry = radius / shrink;
    QImage result(small.size(), QImage::Format_ARGB32_Premultiplied);
    check(!result.isNull(), "Insufficient focus buffer");
    // Each horizontal chord is a sliding box sum. Keep four independent
    // integer lanes so clamped borders and truncation match direct sampling.
    struct Sum {
        quint64 rb = 0, ag = 0;
        void add(QRgb c) {
            rb += quint64(qRed(c)) << 32 | qBlue(c);
            ag += quint64(qAlpha(c)) << 32 | qGreen(c);
        }
        void remove(QRgb c) {
            rb -= quint64(qRed(c)) << 32 | qBlue(c);
            ag -= quint64(qAlpha(c)) << 32 | qGreen(c);
        }
    };
    const int width = small.width();
    const int height = small.height();
    const int ryi = int(ry);
    QVector<int> spans;
    unsigned count = 0;
    for (int j = -ryi; j <= ryi; ++j) {
        int span = int(rx * std::sqrt(qMax(0., 1 - j * j / (ry * ry))));
        spans.append(span);
        count += 2 * span + 1;
    }
    parallelRows(0, height - 1, 16, [&](int y0, int y1) {
        std::vector<Sum> row(width);
        for (int y = y0; y <= y1; y++) {
            std::fill(row.begin(), row.end(), Sum{});
            for (int j = -ryi; j <= ryi; j++) {
                auto line =
                    reinterpret_cast<const QRgb *>(small.constScanLine(qBound(0, y + j, height - 1)));
                int span = spans.at(j + ryi);
                Sum window;
                for (int i = -span; i <= span; i++)
                    window.add(line[qBound(0, i, width - 1)]);
                for (int x = 0; x < width; x++) {
                    row[x].rb += window.rb;
                    row[x].ag += window.ag;
                    window.remove(line[qMax(0, x - span)]);
                    window.add(line[qMin(width - 1, x + span + 1)]);
                }
            }
            auto dest = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < width; x++) {
                auto [rb, ag] = row[x];
                dest[x] = qRgba(quint32(rb >> 32) / count, quint32(ag) / count,
                                quint32(rb) / count, quint32(ag >> 32) / count);
            }
        }
    });
    return result.scaled(layer.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
inline void atmosphere(QImage &out, const Flight &flight, double u) {
    auto &fx = flight.fx;
    double envelope = std::pow(std::sin(u * 3.14159265359), 2);
    if (envelope < 1e-8)
        return;
    int w = out.width(), h = out.height();
    if (fx[Flight::Distortion] || fx[Flight::Squeeze]) {
        const QImage original = out.copy();
        double warp = .14 * fx[Flight::Distortion] * envelope,
               stretch = .12 * fx[Flight::Squeeze] * envelope;
        parallelRows(0, h - 1, 24, [&](int y0, int y1) {
            for (int y = y0; y <= y1; y++) {
                auto line = reinterpret_cast<QRgb *>(out.scanLine(y));
                for (int x = 0; x < w; x++) {
                    double dx = (x + .5) * 2 / w - 1, dy = (y + .5) * 2 / h - 1;
                    double f =
                        (1 + warp * (dx * dx + dy * dy)) / (1 + 2 * qMax(warp, 0.) + qAbs(stretch));
                    double sx = qBound(0., (1 + dx * f * (1 - stretch)) * w / 2 - .5, w - 1.);
                    double sy = qBound(0., (1 + dy * f * (1 + stretch)) * h / 2 - .5, h - 1.);
                    int l = int(sx), r = qMin(l + 1, w - 1);
                    auto a = reinterpret_cast<const QRgb *>(original.constScanLine(int(sy)));
                    auto b = reinterpret_cast<const QRgb *>(
                        original.constScanLine(qMin(h - 1, int(sy) + 1)));
                    auto mix = [&](auto channel) {
                        return qRound(std::lerp(
                            std::lerp(double(channel(a[l])), double(channel(a[r])), sx - l),
                            std::lerp(double(channel(b[l])), double(channel(b[r])), sx - l),
                            sy - int(sy)));
                    };
                    line[x] = qRgb(mix([](QRgb p) { return qRed(p); }),
                                   mix([](QRgb p) { return qGreen(p); }),
                                   mix([](QRgb p) { return qBlue(p); }));
                }
            }
        });
    }
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(envelope);
    if (fx[Flight::Fog]) {
        QLinearGradient fog(0, h * .12, 0, h);
        fog.setColorAt(0, Qt::transparent);
        fog.setColorAt(1, QColor(197, 220, 235, int(205 * fx[Flight::Fog])));
        p.fillRect(out.rect(), fog);
    }
    QRandomGenerator random(779);
    auto rnd = [&] { return random.generateDouble(); };
    if (fx[Flight::Rays]) {
        p.setCompositionMode(QPainter::CompositionMode_Screen);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 18; i++) {
            double x = w * (rnd() + .2 * std::sin(u * 4 + i)), a = w * .24;
            QLinearGradient ray(0, 0, 0, h);
            ray.setColorAt(0, QColor(255, 222, 152, int((14 + 40 * rnd()) * fx[Flight::Rays])));
            ray.setColorAt(1, Qt::transparent);
            p.setBrush(ray);
            p.drawPolygon(
                QPolygonF{{a, 0}, {x, double(h)}, {x + w * .09, double(h)}, {a + w * .01, 0}});
        }
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    if (fx[Flight::Shade]) {
        QRadialGradient shade(w * (.42 + .2 * u), h * .45, qMax(w, h) * .68);
        shade.setColorAt(.25, Qt::transparent);
        shade.setColorAt(1, QColor(0, 4, 14, int(225 * fx[Flight::Shade])));
        p.fillRect(out.rect(), shade);
    }
    for (int mode : {Flight::Rain, Flight::Snow, Flight::Dust}) {
        QRandomGenerator field(31 + mode);
        for (int i = 0; i < int(680 * fx[mode]); i++) {
            double d = .25 + .75 * field.generateDouble(), z = field.generateDouble();
            double t = u * (mode == Flight::Rain ? 6 : mode == Flight::Snow ? 1.2 : -.35) * d;
            double x = w * std::fmod(1 + field.generateDouble() + .055 * std::sin(6 * u + 30 * z), 1.);
            double y = h * std::fmod(1 + z + t, 1.);
            if (mode == Flight::Rain) {
                p.setPen(QPen(QColor(184, 216, 242, int(145 * d)), qMax(.6, w * d / 1200)));
                p.drawLine(QPointF(x, y), QPointF(x - w * .004 * d, y + h * .045 * d));
            } else {
                p.setPen(Qt::NoPen);
                p.setBrush(mode == Flight::Snow ? QColor(245, 251, 255, int(d * 225))
                                                : QColor(255, 221, 144, int(d * 145)));
                double radius = qMax(.45, w * d / 580);
                p.drawEllipse(QPointF(x, y), radius, radius);
            }
        }
    }
}
} // namespace oz
