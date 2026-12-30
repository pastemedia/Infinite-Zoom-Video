#pragma once
#include <QColorSpace>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QtCore>
#include <array>
#include <cmath>
#include <stdexcept>
namespace oz {
inline void check(bool ok, QString reason) {
    if (!ok)
        throw std::runtime_error(reason.toStdString());
}
inline QString uuid() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
using Obj = QJsonObject;
using Arr = QJsonArray;
struct Plane {
    enum { X, Y, Z, Pitch, Yaw, Roll, Scale, DriftX, DriftY, Shadow, Count };
    std::array<double, Count + 9> v{};
    bool operator==(const Plane &) const = default;
};
struct Scene {
    QString id = uuid(), file, hash;
    bool fit = false;
    double exposure = 0, warmth = 0;
    QStringList overlays;
    double contrast = 1, saturation = 1, gamma = 1;
    std::array<Plane, 8> planes{};
};
struct CameraKey {
    double at = 0, dx = 0, dy = 0, stops = 0, angle = 0;
    // Incoming/outgoing control point offsets for pan, zoom and roll.
    std::array<double, 4> in{}, out{};
};
struct Caption {
    int first = 0, last = 1;
    QString text;
    double height = .055, y = .84;
    QString effect = "Static";
    static QStringList effects() { return {"Static", "Fade", "Rise", "Pop", "Reveal"}; }
};
struct Audio {
    QString file, hash;
    double trim = 0, delay = 0, gain = 0, fade = 0;
};
struct VideoKey {
    static QStringList curves() { return {"Smooth", "Linear", "Ease in", "Ease out", "Hold"}; }
    int percent;
    double x, y, scale, opacity;
    QString curve = "Smooth";
    double spin = 0;
};
struct MaskData {
    // Mirrored cubic controls in the local frame of the adjacent anchors.
    QPolygonF handles{}, incoming{};
    QMap<int, QPolygonF> handleKeys{};
    QMap<int, double> opacityKeys{};
    double maskOpacity = 1, endFeather = -1;
    bool verticalFeather = false;
    bool detailed() const {
        return !incoming.empty() || !handleKeys.empty() || maskOpacity != 1 || !opacityKeys.empty() ||
               endFeather >= 0;
    }
    static QPolygonF pack(QPolygonF out, const QPolygonF &in, int count) {
        if (out.empty())
            out.resize(count);
        auto second = in.empty() ? out : in;
        out += second;
        return out;
    }
    QPolygonF controlsAt(double t) const {
        auto prev = pack(handles, incoming, int(polygon.size()));
        int prior = 0;
        for (auto it = handleKeys.cbegin(); it != handleKeys.cend(); ++it) {
            if (t <= it.key()) {
                double f = qBound(0., (t - prior) / (it.key() - prior), 1.);
                for (int i = 0; i < prev.size(); ++i)
                    prev[i] += (it.value()[i] - prev[i]) * f;
                return prev;
            }
            prev = it.value();
            prior = it.key();
        }
        return prev;
    }
    void evaluateControls(double t) {
        if (!handleKeys.empty()) {
            auto c = controlsAt(t);
            handles = c.mid(0, polygon.size());
            incoming = c.mid(polygon.size());
        }
        int prior = 0;
        for (auto it = opacityKeys.cbegin(); it != opacityKeys.cend(); ++it) {
            if (t <= it.key()) {
                maskOpacity +=
                    (it.value() - maskOpacity) * qBound(0., (t - prior) / (it.key() - prior), 1.);
                break;
            }
            maskOpacity = it.value();
            prior = it.key();
        }
    }
    double expansion = 0;
    bool curvedOrExpanded() const { return !handles.empty() || expansion != 0; }
    static QPointF axis(const QPolygonF &points, int i) {
        int n = int(points.size());
        return points[(i + 1) % n] - points[(i + n - 1) % n];
    }
    static QPointF tangent(const QPolygonF &points, int i, QPointF weights) {
        auto v = axis(points, i);
        return v * weights.x() + QPointF(-v.y(), v.x()) * weights.y();
    }
    static QPainterPath contour(const QPolygonF &points, const QPolygonF &weights, QRectF box,
                                const QPolygonF &in = {}) {
        QPainterPath path;
        if (points.empty())
            return path;
        auto map = [&](QPointF p) {
            return box.topLeft() + QPointF(p.x() * box.width(), p.y() * box.height());
        };
        path.moveTo(map(points.first()));
        for (int i = 0; i < points.size(); ++i) {
            int j = (i + 1) % int(points.size());
            if (weights.empty())
                path.lineTo(map(points[j]));
            else
                path.cubicTo(map(points[i] + tangent(points, i, weights[i])),
                             map(points[j] - tangent(points, j, in.empty() ? weights[j] : in[j])),
                             map(points[j]));
        }
        path.closeSubpath();
        return path;
    }
    QString operation = "Add", mask = "None";
    double feather = 0;
    QPolygonF polygon{};
    QMap<int, QPolygonF> maskKeys{};
    bool inverted = false;
    QMap<int, double> featherKeys{};
    bool operator==(const MaskData &) const = default;
    static QStringList operations() { return {"Add", "Subtract", "Intersect"}; }
};
struct VideoStyle : MaskData {
    QList<MaskData> extraMasks{};
    bool usesDetails() const {
        return detailed() || std::any_of(extraMasks.cbegin(), extraMasks.cend(),
                                         [](const MaskData &m) { return m.detailed(); });
    }
    bool usesCurves() const {
        return curvedOrExpanded() ||
               std::any_of(extraMasks.cbegin(), extraMasks.cend(),
                           [](const MaskData &m) { return m.curvedOrExpanded(); });
    }
    VideoStyle component(const MaskData &m) const {
        VideoStyle a;
        static_cast<MaskData &>(a) = m;
        a.operation = "Add";
        a.left = left;
        a.right = right;
        a.top = top;
        a.bottom = bottom;
        return a;
    }
    void evaluateMasks(double time) {
        evaluateControls(time);
        feather = featherAt(time);
        polygon = polygonAt(time);
        for (auto &m : extraMasks) {
            auto a = component(m);
            m.evaluateControls(time);
            m.feather = a.featherAt(time);
            m.polygon = a.polygonAt(time);
        }
    }
    QPainterPath outline(QRectF box) const {
        auto path = shape(box);
        for (const auto &m : extraMasks) {
            auto next = component(m).shape(box);
            if (m.operation == "Add")
                path = path.united(next);
            else if (m.operation == "Subtract")
                path = path.subtracted(next);
            else
                path = path.intersected(next);
        }
        return path;
    }
    double rotation = 0, left = 0, top = 0, right = 0, bottom = 0;
    double exposure = 0, warmth = 0, gamma = 1, contrast = 1, saturation = 1;
    QString blend = "Normal";
    double spill = 0;
    double featherAt(double percent) const {
        int prior = 0;
        double prev = feather;
        for (auto it = featherKeys.cbegin(); it != featherKeys.cend(); ++it) {
            if (percent <= it.key())
                return prev + (it.value() - prev) * qMax(0., percent - prior) / (it.key() - prior);
            prev = it.value();
            prior = it.key();
        }
        return prev;
    }
    bool newMatte() const { return inverted || !featherKeys.empty(); }
    bool animatedMaskOrSpill() const { return !maskKeys.empty() || spill != 0; }
    QPolygonF polygonAt(double percent) const {
        if (maskKeys.empty() || percent <= 0)
            return polygon;
        auto from = polygon;
        int prior = 0;
        for (auto it = maskKeys.cbegin(); it != maskKeys.cend(); ++it) {
            if (percent <= it.key()) {
                double t = (percent - prior) / (it.key() - prior);
                for (int i = 0; i < from.size(); ++i)
                    from[i] += (it.value()[i] - from[i]) * t;
                return from;
            }
            prior = it.key();
            from = it.value();
        }
        return from;
    }
    double tolerance = .18, softness = .08;
    QString keyColor;
    bool advanced() const {
        return !polygon.empty() || feather != 0 || !keyColor.isEmpty() || tolerance != .18 ||
               softness != .08;
    }
    Obj json() const;
    static VideoStyle parse(Obj a, int schema);
    void savePreset(const QString &path) const;
    static VideoStyle loadPreset(const QString &path);
    bool operator==(const VideoStyle &) const = default;
    static QStringList masks() { return {"None", "Ellipse", "Rounded", "Diamond", "Polygon"}; }
    static QStringList blends() {
        return {"Normal", "Multiply", "Screen", "Overlay", "Darken", "Lighten", "Difference"};
    }
    void validate() const {
        check(operation == "Add" && extraMasks.size() <= 3 && (extraMasks.empty() || mask != "None"),
              "Choose a base shape and use up to four masks.");
        for (const auto &m : extraMasks) {
            check(operations().contains(m.operation) && m.mask != "None",
                  "Invalid mask operation or shape");
            component(m).validate();
        }
        check(expansion >= -.25 && expansion <= .25 && (expansion == 0 || mask != "None"),
              "Choose a shape and use expansion between −25% and 25%.");
        check(maskOpacity >= 0 && maskOpacity <= 1 && opacityKeys.size() <= 16 &&
                  (!detailed() || mask != "None"),
              "Invalid mask opacity or missing shape");
        for (auto it = opacityKeys.cbegin(); it != opacityKeys.cend(); ++it)
            check(it.key() > 0 && it.key() <= 100 && it.value() >= 0 && it.value() <= 1,
                  "Invalid opacity key");
        check((endFeather == -1 && !verticalFeather) || (endFeather >= 0 && endFeather <= .5),
              "Invalid feather gradient");
        check(incoming.empty() || (!handles.empty() && incoming.size() == handles.size()),
              "Incoming controls must match outgoing controls");
        auto valid = [](const QPolygonF &values) {
            for (auto v : values)
                check(qAbs(v.x()) <= 1 && qAbs(v.y()) <= 1, "Invalid handle");
        };
        valid(incoming);
        for (auto it = handleKeys.cbegin(); it != handleKeys.cend(); ++it) {
            check(maskKeys.contains(it.key()) && it.value().size() == polygon.size() * 2,
                  "Control key requires matching polygon pose");
            valid(it.value());
        }
        check(handles.empty() || (mask == "Polygon" && handles.size() == polygon.size()),
              "Each anchor needs a handle pair.");
        for (auto v : handles)
            check(qAbs(v.x()) <= 1 && qAbs(v.y()) <= 1, "Invalid curve handle");
        check(!inverted || mask != "None", "Choose a mask before inverting it");
        check(featherKeys.size() <= 16, "Use up to 16 feather keys");
        for (auto it = featherKeys.cbegin(); it != featherKeys.cend(); ++it)
            check(it.key() >= 1 && it.key() <= 100 && it.value() >= 0 && it.value() <= .5,
                  "Invalid feather key");
        check(spill >= 0 && spill <= 1 && (spill == 0 || !keyColor.isEmpty()),
              "Spill suppression requires a key color and strength from 0 to 100%");
        check(maskKeys.size() <= 16 && (maskKeys.empty() || mask == "Polygon"),
              "Use up to 16 polygon keys");
        for (auto it = maskKeys.cbegin(); it != maskKeys.cend(); ++it) {
            check(it.key() >= 1 && it.key() <= 100 && it.value().size() == polygon.size(),
                  "Each mask key needs the original vertex count and time between 1 and 100%");
            VideoStyle pose;
            pose.mask = "Polygon";
            pose.polygon = it.value();
            pose.validate();
        }
        check(feather >= 0 && feather <= .5 && tolerance >= 0 && tolerance <= 1 && softness >= 0 &&
                  softness <= 1,
              "Invalid feather or key settings");
        check(keyColor.isEmpty() || QRegularExpression("^#[0-9A-Fa-f]{6}$").match(keyColor).hasMatch(),
              "Use a six-digit hex key color");
        check((mask == "Polygon") == !polygon.empty(), "Select Polygon and draw a mask");
        if (!polygon.empty()) {
            int n = int(polygon.size());
            check(n >= 3 && n <= 64, "Use 3 to 64 polygon vertices");
            double area = 0;
            for (int i = 0; i < n; ++i) {
                auto a = polygon[i], b = polygon[(i + 1) % n];
                QLineF edge(a, b);
                check(QRectF(0, 0, 1, 1).contains(a) && edge.length() > 1e-5,
                      "Invalid or duplicate mask point");
                area += a.x() * b.y() - b.x() * a.y();
                for (int j = i + 2; j < n; ++j) {
                    if (i == 0 && j == n - 1)
                        continue;
                    check(edge.intersects(QLineF(polygon[j], polygon[(j + 1) % n]), nullptr) !=
                              QLineF::BoundedIntersection,
                          "Polygon edges cross");
                }
            }
            check(qAbs(area) > 1e-5, "Polygon has no area");
        }
        check(rotation >= -180 && rotation <= 180 && left >= 0 && right >= 0 && top >= 0 &&
                  bottom >= 0 && left + right <= .9500000001 && top + bottom <= .9500000001,
              "Crop must retain at least 5% on each axis. Rotation must be within 180 degrees.");
        check(masks().contains(mask) && blends().contains(blend), "Unknown video mask or blend mode");
        check(exposure >= -4 && exposure <= 4 && warmth >= -1 && warmth <= 1 && gamma >= .25 &&
                  gamma <= 4 && contrast >= 0 && contrast <= 3 && saturation >= 0 && saturation <= 3,
              "Invalid video color settings");
    }
    QRectF crop(QSizeF s) const {
        return {left * s.width(), top * s.height(), (1 - left - right) * s.width(),
                (1 - top - bottom) * s.height()};
    }
    QTransform transform(QPointF center) const {
        QTransform m;
        m.translate(center.x(), center.y());
        m.rotate(rotation);
        m.translate(-center.x(), -center.y());
        return m;
    }
    QPainterPath shape(QRectF box) const {
        QPainterPath path;
        if (mask == "Polygon") {
            path = contour(polygon, handles, box, incoming);
        } else if (mask == "Ellipse")
            path.addEllipse(box);
        else if (mask == "Rounded") {
            double r = .18 * qMin(box.width(), box.height());
            path.addRoundedRect(box, r, r);
        } else if (mask == "Diamond") {
            auto c = box.center();
            path.moveTo(c.x(), box.top());
            path.lineTo(box.right(), c.y());
            path.lineTo(c.x(), box.bottom());
            path.lineTo(box.left(), c.y());
            path.closeSubpath();
        } else
            path.addRect(box);
        if (curvedOrExpanded()) {
            if (expansion != 0) {
                QPainterPathStroker pen;
                pen.setJoinStyle(Qt::RoundJoin);
                pen.setWidth(2 * qAbs(expansion) * qMin(box.width(), box.height()));
                auto border = pen.createStroke(path);
                path = expansion > 0 ? path.united(border) : path.subtracted(border);
            }
            QPainterPath cropPath;
            cropPath.addRect(box);
            return inverted ? cropPath.subtracted(path) : path.intersected(cropPath);
        }
        if (inverted) {
            path.setFillRule(Qt::OddEvenFill);
            path.addRect(box);
        }
        return path;
    }
};
struct VideoLayer {
    QString file, hash;
    int first = 0, last = 1;
    double trim = 0, x = .5, y = .5, scale = .5, opacity = 1;
    QString effect = "Cut";
    int transitionFrames = 0;
    QList<VideoKey> motion{};
    VideoStyle style{};
    VideoKey at(double frame) const {
        VideoKey a{0, x, y, scale, opacity};
        double t = (frame - first) * 100 / qMax(1, last - first - 1);
        for (auto b : motion) {
            if (t <= b.percent) {
                double u = qBound(0., (t - a.percent) / (b.percent - a.percent), 1.);
                if (b.curve == "Smooth")
                    u *= u * (3 - 2 * u);
                else if (b.curve == "Ease in")
                    u *= u;
                else if (b.curve == "Ease out")
                    u *= 2 - u;
                else if (b.curve == "Hold")
                    u = u >= 1 ? 1 : 0;
                auto mix = [u](double l, double r) { return l + (r - l) * u; };
                return {qRound(t),
                        mix(a.x, b.x),
                        mix(a.y, b.y),
                        mix(a.scale, b.scale),
                        mix(a.opacity, b.opacity),
                        "Smooth",
                        mix(a.spin, b.spin)};
            }
            a = b;
        }
        return a;
    }
    static QStringList effects() { return {"Cut", "Fade", "Wipe", "Slide", "Zoom"}; }
    static constexpr int limit = 4;
    bool active(int frame) const { return frame >= first && frame < last; }
};
struct VideoInfo {
    QSize size;
    double duration;
};
VideoInfo probeVideo(const QString &path);
QMap<int, QPolygonF> trackPolygon(const VideoLayer &clip, int fps,
                                  const std::function<bool(int)> &progress);
struct Portal {
    QString scene;
    double x = .05, y = .05, r = .22;
};
struct Rig {
    enum {
        Truck,
        Crane,
        Dolly,
        Yaw,
        Pitch,
        Orbit,
        Shake,
        Aperture,
        FocusStart,
        FocusEnd,
        TargetX,
        TargetY,
        Track,
        Count
    };
    std::array<double, Count> v{};
    bool operator==(const Rig &) const = default;
};
struct Flight {
    enum { Spiral, Distortion, Squeeze, Stabilize, Fog, Dust, Rain, Snow, Rays, Shade, Bokeh, Count };
    std::array<double, Count> fx{};
    using Path = QMap<int, std::array<double, 3>>;
    Path eye, aim;
    bool autofocus = false, dollyZoom = false;
    double curve = 0;
    std::array<double, 3> at(const Path &path, double t) const { return sample(path, t, curve); }
    bool operator==(const Flight &) const = default;
    static std::array<double, 3> sample(const Path &path, double u, double curve = 0);
};
struct Step {
    QString scene;
    double x = .33, y = .33, r = .34, weight = 0, hold = 0, rotation = 0, feather = 0;
    double panX = 0, panY = 0;
    QString transition = "Hard";
    QPolygonF mask, quad;
    std::array<double, 3> seam{}; // Per-channel exposure stops, local to this portal.
    QList<CameraKey> keys;
    double ramp = 0;
    Rig rig;
    Flight flight;
    QList<Portal> portals;
};
struct EndlessCamera {
    int cycles = 1;
    bool outward = false;
    double x = 0, y = 0, pulse = 0, roll = 0, parallax = 0;
    // Far to near. Signed values also allow a distant plane to lag the base.
    std::array<double, 8> depth{.45, 1, 1.25, 1.5, 1.65, 1.8, 1.9, 2};
    bool operator==(const EndlessCamera &) const = default;
    QTransform motion(QSize size, double phase, double plane = 0) const;
};
struct Project {
    EndlessCamera endless;
    QString secondRoute;
    QString id = uuid(), active = "main", mode = "Forward";
    int w = 1920, h = 1080, fps = 30, seconds = 30;
    QMap<QString, Scene> scenes;
    QList<Caption> captions;
    Audio audio, backing;
    QList<VideoLayer> clips;
    bool hasClip(int frame) const {
        return std::any_of(clips.cbegin(), clips.cend(),
                           [&](const auto &v) { return v.active(frame); });
    }
    int shutter = 0;
    QMap<QString, QList<Step>> routes{{"main", {}}};
    QList<Step> &steps() { return routes[active]; }
    int count() const { return seconds * fps; }
    Obj json(QString root = {}) const;
    static Project read(QString path);
    static Project parse(const Obj &, QDir);
    void save(QString path) const;
    void validate() const;
};
Obj makeTemplate(const Project &);
Project applyTemplate(const Project &, const Obj &);
struct Pose {
    int index;
    double u;
};
struct Route {
    QList<Step> steps;
    QList<double> ends, moves, distances, tangents;
    QString mode;
    int frames;
    EndlessCamera endless;
    double phase(double frame) const;
    double progress(int index, double fraction) const;
    double position(int index, double u) const;
    explicit Route(const Project &);
    Pose at(double frame) const;
};
QPolygonF corners(const Step &);
void validateQuad(const QPolygonF &);
QPolygonF solvePortal(const QPolygonF &child, const QPolygonF &parent);
struct EdgeReport {
    QImage heat;
    double before = 0, after = 0;
    int count = 0;
};
EdgeReport edgeReport(const QImage &, const QImage &, const Step &);
std::array<double, 3> seamCorrection(const QImage &, const QImage &, const Step &);
QTransform placement(const Step &, QSize);
QTransform camera(const Step &, QSize, double);
QTransform lens(const Step &, QSize, double, double plane = 0);
CameraKey poseKey(const Step &, double);

QString digest(QString);
void writeFile(QString, QByteArray);
QByteArray readFile(QString, qint64 limit = 16777216);
Scene importAsset(QString);
QSize assetSize(QString);
struct WaveFormat {
    int type = 0, channels = 0, bits = 0, rate = 0, stride = 0;
    qint64 offset = 0, frames = 0;
};
WaveFormat waveFormat(QIODevice &);
void validateAudio(QString);
void bundle(Project, QString);
void unpack(QString, QString);
void paintCaptions(QPainter &, QSize, const QList<Caption> &, int fps, int frame);
class VideoReader {
    QProcess decoder;
    QCache<int, QImage> recent{12 * 1024};
    QImage current;
    QString key;
    int index = -1;
    void stop();

  public:
    ~VideoReader() { stop(); }
    QImage read(const VideoLayer &, int fps, int n, QSize canvas, bool rewind);
};
class Renderer {
    std::array<VideoReader, VideoLayer::limit> readers;
    QImage artwork(const Project &, const Route &, double, QSize);
    struct Pyramid {
        QString path;
        QList<QSize> sizes;
        qint64 bytes = 0;
    };
    QTemporaryDir scratch;
    QMap<QString, Pyramid> pyramids;
    QStringList recency;
    qint64 scratchBytes = 0;
    QCache<QString, QImage> cache{128 * 1024};
    QCache<QString, QSvgRenderer> vectors{16};
    void drawAsset(QPainter &, QString, bool);

  public:
    bool mediaOnly = false;
    using PaintPlane = std::function<void(QPainter &, int)>;
    std::function<QImage(QSize, const QList<QPointF> &, const PaintPlane &)> acceleratedStack;
    using Draw = std::function<void(QPainter &)>;
    std::function<QImage(QSize, const Draw &)> acceleratedLayer;
    bool draftJpeg = false, cacheVideo = false;
    QImage frame(const Project &, const Route &, double, QSize);
    QImage thumb(QString, QSize);
};
int cli(QStringList);
} // namespace oz
