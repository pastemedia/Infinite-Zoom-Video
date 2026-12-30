#include "studio.h"
namespace oz {
QPolygonF corners(const Step &s) {
    if (!s.quad.isEmpty())
        return s.quad;
    return {{s.x, s.y}, {s.x + s.r, s.y}, {s.x + s.r, s.y + s.r}, {s.x, s.y + s.r}};
}
static const QPolygonF unit{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
static double area(const QPolygonF &q) {
    double a = 0;
    for (int i = 0; i < 4; ++i) {
        auto v = q[i], w = q[(i + 1) % 4];
        a += v.x() * w.y() - w.x() * v.y();
    }
    return a / 2;
}
static void convex(const QPolygonF &q) {
    check(q.size() == 4, "Four points are required");
    for (int i = 0; i < 4; ++i) {
        check(QRectF(0, 0, 1, 1).contains(q[i]), "All corners must fit inside the image");
        auto a = q[(i + 1) % 4] - q[i], b = q[(i + 2) % 4] - q[(i + 1) % 4];
        check(a.x() * b.y() - a.y() * b.x() > .0001,
              "Keep four distinct, clockwise corners without crossing edges");
    }
}
void validateQuad(const QPolygonF &q) {
    convex(q);
    check(area(q) >= .0004 && area(q) <= .9025, "Portal area must be between 0.04% and 90.25%");
    // Keep each edge progressing in the same direction as its full-canvas
    // counterpart. The interpolated view then remains strictly convex.
    for (int i = 0; i < 4; ++i)
        check(QPointF::dotProduct(q[(i + 1) % 4] - q[i], unit[(i + 1) % 4] - unit[i]) > .01,
              "Keep the portal upright");
    QTransform h;
    check(QTransform::quadToSquare(q, h), "Cannot invert the portal");
    // Avoid crossing the projective horizon anywhere on the parent canvas.
    for (auto pt : unit)
        check(h.m13() * pt.x() + h.m23() * pt.y() + h.m33() > .035,
              "Perspective too steep. Reduce the tilt.");
}
QPolygonF solvePortal(const QPolygonF &child, const QPolygonF &parent) {
    convex(child);
    convex(parent);
    QTransform h;
    check(QTransform::quadToQuad(child, parent, h), "The four pairs cannot define a portal");
    QPolygonF q;
    for (auto pt : unit) {
        auto v = h.map(pt);
        check(std::isfinite(v.x()) && std::isfinite(v.y()), "Invalid projection");
        if (qAbs(v.x()) < 1e-9)
            v.setX(0);
        if (qAbs(v.y()) < 1e-9)
            v.setY(0);
        if (qAbs(v.x() - 1) < 1e-9)
            v.setX(1);
        if (qAbs(v.y() - 1) < 1e-9)
            v.setY(1);
        q << v;
    }
    validateQuad(q);
    return q;
}
static QTransform warp(const QPolygonF &q, QSize size) {
    QTransform h;
    check(QTransform::squareToQuad(q, h), "Invalid portal transform");
    return QTransform::fromScale(1. / size.width(), 1. / size.height()) * h *
           QTransform::fromScale(size.width(), size.height());
}

Route::Route(const Project &p) : mode(p.mode), frames(p.count()) {
    p.validate();
    if (mode == "Loop")
        endless = p.endless;
    steps = p.routes.value(p.active);
    int n = steps.size() - (mode != "Loop");
    double sum = 0, holds = 0;
    QList<double> weights, speed;
    for (int i = 0; i < n; i++) {
        auto &s = steps[i];
        double z = -std::log(s.quad.isEmpty() ? s.r : std::sqrt(area(s.quad)));
        distances << z;
        weights << (s.weight ? s.weight : z);
        sum += weights.last();
        holds += s.hold;
    }
    double length = p.seconds / (mode == "Ping-pong" ? 2. : double(endless.cycles));
    check(holds < length, "Holds exceed route duration");
    double time = 0;
    for (int i = 0; i < n; i++) {
        double dt = (length - holds) * weights[i] / sum;
        speed << distances[i] / dt;
        moves << dt / length;
        time += dt + steps[i].hold;
        ends << time / length;
    }
    // Monotone Hermite interpolation in log space. A hold requires zero
    // incoming and outgoing velocity. Cycles share a wraparound tangent.
    for (int i = 0; i <= n && n; i++) {
        int a = (i + n - 1) % n, b = i % n;
        if (steps[b].hold || (mode == "Ping-pong" && (i == 0 || i == n)))
            tangents << 0.;
        else if (mode != "Loop" && (i == 0 || i == n))
            tangents << speed[i ? n - 1 : 0] * length;
        else
            tangents << 2 * length * speed[a] * speed[b] / (speed[a] + speed[b]);
    }
}
double Route::phase(double frame) const {
    if (mode != "Loop")
        return qBound(0., frame / frames, 1.);
    double t = std::fmod(frame * endless.cycles, double(frames)) / frames;
    if (endless.outward)
        t = -t;
    return t < 0 ? t + 1 : t;
}
QTransform EndlessCamera::motion(QSize size, double phase, double plane) const {
    if (!x && !y && !pulse && !roll)
        return {};
    double theta = phase * 6.283185307179586;
    double wave = std::sin(theta), swell = (1 - std::cos(theta)) * .5;
    double w = size.width(), h = size.height();
    // A constant safety crop covers every pan and roll without pumping at turns.
    double margin = 1 + std::sin(qDegreesToRadians(std::abs(roll))) * qMax(w / h, h / w);
    double zoom = margin * (1 + 2 * qMax(qAbs(x), qAbs(y))) * std::exp2(pulse * swell);
    double dx = x * w * wave, dy = y * h * std::cos(theta);
    if (plane != 0) {
        // Extra displacement in scene space keeps each nested plane attached to its portal.
        double strength = parallax * plane;
        double z = std::exp2(.25 * strength * pulse * swell);
        return QTransform()
            .translate(w / 2 - strength * dx, h / 2 - strength * dy)
            .scale(z, z)
            .translate(-w / 2, -h / 2);
    }
    return QTransform()
        .translate(w / 2, h / 2)
        .rotate(roll * wave)
        .scale(zoom, zoom)
        .translate(-w / 2 - dx, -h / 2 - dy);
}
Pose Route::at(double frame) const {
    if (ends.empty())
        return {0, 0};
    double t = phase(frame);
    if (mode == "Reverse")
        t = 1 - t;
    if (mode == "Ping-pong")
        t = 1 - std::abs(2 * t - 1);
    if (t >= 1)
        return {mode == "Loop" ? 0 : int(steps.size() - 1), 0};
    int i = std::min(int(ends.size() - 1),
                     int(std::upper_bound(ends.begin(), ends.end(), t) - ends.begin()));
    double f = qBound(0., 1 + (t - ends[i]) / moves[i], 1.);
    return {i, progress(i, f)};
}
double Route::progress(int i, double f) const {
    // Warp time with fixed endpoint velocities. Derivative stays positive at both extremes.
    f += steps[i].ramp * 4 * f * f * (1 - f) * (1 - f);
    double u = f * f * (3 - 2 * f) +
               moves[i] / distances[i] * f * (1 - f) * ((1 - f) * tangents[i] - f * tangents[i + 1]);
    return qBound(0., u, 1.);
}
double Route::position(int i, double u) const {
    check(i >= 0 && i < steps.size(), "Unknown scene position");
    // A terminal shot has no outgoing interval. Its artwork is visible at the handoff.
    if (i == ends.size())
        return ends.empty() ? 0. : 1.;
    double lo = 0, hi = 1;
    for (int j = 0; j < 32; ++j) {
        double mid = (lo + hi) * .5;
        if (progress(i, mid) < u)
            lo = mid;
        else
            hi = mid;
    }
    return ends[i] - moves[i] * (1 - (lo + hi) * .5);
}
QTransform placement(const Step &s, QSize sz) {
    if (!s.quad.isEmpty())
        return warp(s.quad, sz);
    return QTransform().translate(s.x * sz.width(), s.y * sz.height()).scale(s.r, s.r);
}
CameraKey poseKey(const Step &s, double u) {
    CameraKey left, right{1};
    for (auto &key : s.keys) {
        if (key.at > u) {
            right = key;
            break;
        }
        left = key;
    }
    double t = (u - left.at) / (right.at - left.at);

    auto channel = [&](int j, double a, double b, double range) {
        double w = 1 - t;
        return w * w * w * a + 3 * w * w * t * (a + range * left.out[j]) +
               3 * w * t * t * (b + range * right.in[j]) + t * t * t * b;
    };
    return {u, qBound(-.5, channel(0, left.dx, right.dx, .5), .5),
            qBound(-.5, channel(1, left.dy, right.dy, .5), .5),
            qBound(0., channel(2, left.stops, right.stops, 2), 4.),
            qBound(-180., channel(3, left.angle, right.angle, 180), 180.)};
}
std::array<double, 3> Flight::sample(const Path &path, double u, double curve) {
    std::array<double, 3> a{}, b{};
    if (path.empty() || u <= 0 || u >= 1)
        return a;
    auto next = path.lowerBound(qCeil(1000 * u));
    int lo = 0, hi = 1000;
    if (next != path.end()) {
        hi = next.key();
        b = next.value();
    }
    if (next != path.begin()) {
        --next;
        lo = next.key();
        a = next.value();
    }
    double t = qBound(0., (u * 1000 - lo) / (hi - lo), 1.);
    // Cubic Bezier handles follow adjacent secants in key time.
    auto handle = [&](int key, int axis) {
        if (!curve || key == 0 || key == 1000)
            return 0.;
        auto it = path.constFind(key), after = std::next(it);
        int prev = it == path.begin() ? 0 : std::prev(it).key(),
            end = after == path.end() ? 1000 : after.key();
        return curve * (hi - lo) *
               ((end == 1000 ? 0. : after.value()[axis]) - (prev ? std::prev(it).value()[axis] : 0.)) /
               (end - prev) / 3.;
    };
    double v = 1 - t;
    for (int i = 0; i < 3; i++)
        a[i] = qBound(-1.,
                      a[i] + (b[i] - a[i]) * t * t * (3 - 2 * t) +
                          3 * v * t * (v * handle(lo, i) - t * handle(hi, i)),
                      1.);
    return a;
}
// Pinhole projection of parallel artwork planes. Camera travel is expressed
// in units of the focal distance. At each handoff the rig returns to identity.
QTransform lens(const Step &s, QSize size, double u, double plane) {
    if ((s.rig == Rig{} && s.flight == Flight{}) || u <= 0 || u >= 1)
        return {};
    auto &v = s.rig.v;
    double w = size.width(), h = size.height(), f = qMax(w, h) * 1.25;
    double a = std::pow(std::sin(3.141592653589793 * u), 2), orbit = .42 * v[Rig::Orbit] * a;
    double x = a * .18 * v[Rig::Truck] + std::sin(orbit), y = a * .18 * v[Rig::Crane];
    double z = a * .28 * v[Rig::Dolly] + 1 - std::cos(orbit);
    auto eye = s.flight.at(s.flight.eye, u), aim = s.flight.at(s.flight.aim, u);
    x += eye[0] * .15;
    y += eye[1] * .15;
    z += eye[2] * .16;
    // Keep the eye clear of the nearest artwork and compensate focal length at the target.
    z = qMin(z, .64);
    double focal = s.flight.dollyZoom ? f * (1 - z / (1 + .15 * aim[2])) : f;
    double yaw = a * .24 * v[Rig::Yaw] - orbit, pitch = a * .24 * v[Rig::Pitch];
    double lock = s.flight.aim.empty() ? a * v[Rig::Track] : a;
    auto target = camera(s, size, u)
                      .map(QPointF((.5 + .5 * v[Rig::TargetX]) * w, (.5 + .5 * v[Rig::TargetY]) * h));
    double tx = (target.x() - w * .5) / f - x, ty = (target.y() - h * .5) / f - y, tz = 1 - z;
    if (!s.flight.aim.empty()) {
        tx = .25 * aim[0] - x;
        ty = .25 * aim[1] - y;
        tz = 1 + .15 * aim[2] - z;
    }
    yaw += lock * (std::atan2(tx, tz) - yaw);
    pitch += lock * (std::atan2(ty, std::hypot(tx, tz)) - pitch);
    double jitter = a * .009 * v[Rig::Shake] * (1 - s.flight.fx[Flight::Stabilize]);
    yaw += jitter * (std::sin(51 * u) + .45 * std::sin(103 * u));
    pitch += jitter * (std::sin(39 * u) + .3 * std::cos(79 * u));
    double depth = 1 - .12 * qBound(-2., plane, 2.);
    QPolygonF src, dst;
    for (auto pt : unit) {
        src << QPointF(pt.x() * w, pt.y() * h);
        double X = (pt.x() - .5) * w * depth / f - x, Y = (pt.y() - .5) * h * depth / f - y,
               Z = depth - z;
        double rx = std::cos(yaw) * X - std::sin(yaw) * Z, rz = std::sin(yaw) * X + std::cos(yaw) * Z;
        double ry = std::cos(pitch) * Y - std::sin(pitch) * rz;
        double distance = qMax(.08, std::sin(pitch) * Y + std::cos(pitch) * rz);
        dst << QPointF(w * .5 + focal * rx / distance, h * .5 + focal * ry / distance);
    }
    QTransform result;
    if (!QTransform::quadToQuad(src, dst, result))
        return {};
    double spin = 360 * s.flight.fx[Flight::Spiral] * a;
    return result * QTransform().translate(w * .5, h * .5).rotate(spin).translate(-w * .5, -h * .5);
}
QTransform camera(const Step &s, QSize sz, double u) {
    double e = u * u * (3 - 2 * u), scale = std::pow(s.r, -u);
    QPointF c(sz.width() * .5, sz.height() * .5), v = c + (placement(s, sz).map(c) - c) * e;
    double mid = std::pow(std::sin(3.141592653589793 * u), 2);
    // Keys are offsets in local coordinates. Neutral endpoints retain exact rebase and velocity.
    auto key = poseKey(s, u);
    if (!s.quad.isEmpty()) {
        // The camera is the inverse of a moving crop. At the handoff it
        // cancels the child's complete projective placement.
        const double r = std::sqrt(area(s.quad));
        const double progress = (1 - std::pow(r, u)) / (1 - r);
        QPolygonF view;
        for (int i = 0; i < 4; ++i)
            view << unit[i] + (s.quad[i] - unit[i]) * progress;
        bool ok = false;
        auto camera = warp(view, sz).inverted(&ok);
        check(ok, "Singular projective camera");
        auto offset =
            QPointF((key.dx + s.panX * mid) * sz.width(), (key.dy + s.panY * mid) * sz.height());
        auto zoom = std::exp2(key.stops);
        return camera * QTransform()
                            .translate(c.x(), c.y())
                            .rotate(s.rotation * mid + key.angle)
                            .scale(zoom, zoom)
                            .translate(-c.x() - offset.x(), -c.y() - offset.y());
    }
    v += QPointF(key.dx * sz.width(), key.dy * sz.height());
    scale *= std::exp2(key.stops);
    v += QPointF(s.panX * sz.width(), s.panY * sz.height()) * mid;
    // Keep an unrotated viewport inside the parent even for edge portals.
    v.setX(qBound(c.x() / scale, v.x(), sz.width() - c.x() / scale));
    v.setY(qBound(c.y() / scale, v.y(), sz.height() - c.y() / scale));
    return QTransform()
        .translate(c.x(), c.y())
        .rotate(s.rotation * mid + key.angle)
        .scale(scale, scale)
        .translate(-v.x(), -v.y());
}
} // namespace oz
