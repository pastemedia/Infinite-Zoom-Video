#include "studio.h"
namespace oz {
Route::Route(const Project &p) : mode(p.mode), frames(p.count()) {
    p.validate();
    steps = p.routes.value(p.active);
    int n = steps.size() - (mode != "Loop");
    double sum = 0, holds = 0;
    QList<double> weights, speed;
    for (int i = 0; i < n; i++) {
        auto &s = steps[i];
        double z = -std::log(s.r);
        distances << z;
        weights << (s.weight ? s.weight : z);
        sum += weights.last();
        holds += s.hold;
    }
    double length = p.seconds / (mode == "Ping-pong" ? 2. : 1.);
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
Pose Route::at(double frame) const {
    if (ends.empty())
        return {0, 0};
    double t = qBound(0., frame / frames, 1.);
    if (mode == "Reverse")
        t = 1 - t;
    if (mode == "Ping-pong")
        t = 1 - std::abs(2 * t - 1);
    if (t >= 1)
        return {mode == "Loop" ? 0 : int(steps.size() - 1), 0};
    int i = std::min(int(ends.size() - 1),
                     int(std::upper_bound(ends.begin(), ends.end(), t) - ends.begin()));
    double f = qBound(0., 1 + (t - ends[i]) / moves[i], 1.);
    double u = f * f * (3 - 2 * f) +
               moves[i] / distances[i] * f * (1 - f) * ((1 - f) * tangents[i] - f * tangents[i + 1]);
    return {i, qBound(0., u, 1.)};
}
QTransform placement(const Step &s, QSize sz) {
    return QTransform().translate(s.x * sz.width(), s.y * sz.height()).scale(s.r, s.r);
}
QTransform camera(const Step &s, QSize sz, double u) {
    double e = u * u * (3 - 2 * u), scale = std::pow(s.r, -u);
    QPointF c(sz.width() * .5, sz.height() * .5), v = c + (placement(s, sz).map(c) - c) * e;
    double mid = std::pow(std::sin(3.141592653589793 * u), 2);
    // Keys are offsets in local coordinates. Neutral endpoints retain exact rebase and velocity.
    CameraKey left, right{1};
    for (auto &key : s.keys) {
        if (key.at > u) {
            right = key;
            break;
        }
        left = key;
    }
    double t = (u - left.at) / (right.at - left.at);
    t = t * t * (3 - 2 * t);
    auto mix = [&](double a, double b) { return a + (b - a) * t; };
    v += QPointF(mix(left.dx, right.dx) * sz.width(), mix(left.dy, right.dy) * sz.height());
    scale *= std::exp2(mix(left.stops, right.stops));
    v += QPointF(s.panX * sz.width(), s.panY * sz.height()) * mid;
    // Keep an unrotated viewport inside the parent even for edge portals.
    v.setX(qBound(c.x() / scale, v.x(), sz.width() - c.x() / scale));
    v.setY(qBound(c.y() / scale, v.y(), sz.height() - c.y() / scale));
    return QTransform()
        .translate(c.x(), c.y())
        .rotate(s.rotation * mid + mix(left.angle, right.angle))
        .scale(scale, scale)
        .translate(-v.x(), -v.y());
}
} // namespace oz
