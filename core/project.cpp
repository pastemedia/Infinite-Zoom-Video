#include "studio.h"
#include <algorithm>

namespace oz {
namespace {

// Named schema milestones (1..22) preserving full backward compatibility.
enum Schema : int {
    Base = 1,
    TracksAndKeys = 2,
    PerspectiveAndSeam = 3,
    AnimatedCaptions = 4,
    SceneGrade = 5,
    DualAudio = 6,
    SingleVideoAndShutter = 7,
    LayeredClips = 8,
    VideoMotion = 9,
    VideoCurves = 10,
    VideoAppearance = 11,
    VideoSpinAndMatte = 12,
    AnimatedMasksAndSpill = 13,
    InvertedAndFeatherKeys = 14,
    ExtraMasks = 15,
    BezierMasksAndExpansion = 16,
    AdvancedMaskControls = 17,
    EndlessCameraSchema = 18,
    SpeedRamp = 19,
    SpatialRigAndPortals = 20,
    FlightAnd60Fps = 21,
    PlanesAndTracking = 22,
    Latest = PlanesAndTracking,
};

const QStringList kMaskFields{"mask",        "polygon",     "maskKeys",   "feather",  "featherKeys",
                              "inverted",    "handles",     "expansion",  "incoming", "handleKeys",
                              "maskOpacity", "opacityKeys", "featherRamp"};

Arr toJsonPairs(const QPolygonF &points) {
    Arr out;
    for (auto pt : points)
        out.append(Arr{pt.x(), pt.y()});
    return out;
}

QPolygonF parseCheckedPairs(const QJsonValue &val, int maxCount, const QString &countError,
                            const QString &pairError) {
    auto arr = val.toArray();
    check(!arr.empty() && arr.size() <= maxCount, countError);
    QPolygonF out;
    out.reserve(arr.size());
    for (auto item : arr) {
        auto pair = item.toArray();
        check(pair.size() == 2 && pair[0].isDouble() && pair[1].isDouble(), pairError);
        out << QPointF(pair[0].toDouble(), pair[1].toDouble());
    }
    return out;
}

QPolygonF parsePolygonPoints(const QJsonValue &val, int maxCount, const QString &countError,
                             const QString &pairError) {
    auto arr = val.toArray();
    check(!arr.empty() && arr.size() <= maxCount, countError);
    QPolygonF out;
    out.reserve(arr.size());
    for (auto item : arr) {
        auto pair = item.toArray();
        check(pair.size() == 2, pairError);
        out << QPointF(pair[0].toDouble(-1), pair[1].toDouble(-1));
    }
    return out;
}

void requireSchemaFields(const Obj &obj, int schema, int minSchema,
                         std::initializer_list<const char *> fields, const QString &reason) {
    if (schema >= minSchema)
        return;
    for (auto name : fields)
        check(!obj.contains(name), reason);
}

template <typename MapT, typename ExtractFn>
void parsePercentMap(const Obj &parent, const QString &field, int maxKeys, bool checkMaxPercent,
                     const QString &countError, const QString &timeError, MapT &out,
                     ExtractFn &&extract) {
    if (!parent.contains(field))
        return;
    auto keys = parent[field].toArray();
    check(!keys.empty() && keys.size() <= maxKeys, countError);
    int prior = 0;
    for (auto item : keys) {
        auto key = item.toObject();
        int t = key["percent"].toInt(-1);
        check(t > prior && (!checkMaxPercent || t <= 100), timeError);
        prior = t;
        out.insert(t, extract(key));
    }
}

template <typename MapT, typename ValueFn>
void writePercentMap(Obj &out, const QString &field, const QString &valueKey, const MapT &map,
                     ValueFn &&encode) {
    if (map.empty())
        return;
    Arr keys;
    for (auto it = map.cbegin(); it != map.cend(); ++it)
        keys.append(Obj{{"percent", it.key()}, {valueKey, encode(it.value())}});
    out[field] = keys;
}

int requiredAppearanceVersion(const VideoStyle &s) {
    if (s.usesDetails())
        return 6;
    if (s.usesCurves())
        return 5;
    if (!s.extraMasks.empty())
        return 4;
    if (s.newMatte())
        return 3;
    if (s.animatedMaskOrSpill())
        return 2;
    return 1;
}

// Single authoritative computation of the minimum schema version required to represent a Project.
int requiredSchema(const Project &p) {
    int version = Schema::TracksAndKeys;
    auto require = [&](int v) { version = qMax(version, v); };

    for (const auto &s : p.scenes) {
        if (s.contrast != 1 || s.saturation != 1 || s.gamma != 1)
            require(Schema::SceneGrade);
        for (int k = 0; k < s.overlays.size(); ++k)
            if (s.planes.at(k) != Plane{})
                require(Schema::PlanesAndTracking);
    }

    if (p.fps == 60 || !p.secondRoute.isEmpty())
        require(Schema::FlightAnd60Fps);

    for (auto it = p.routes.cbegin(); it != p.routes.cend(); ++it) {
        for (const auto &step : it.value()) {
            if (!step.quad.isEmpty() || step.seam != std::array<double, 3>{})
                require(Schema::PerspectiveAndSeam);
            if (step.ramp != 0)
                require(Schema::SpeedRamp);
            if (step.rig != Rig{} || !step.portals.isEmpty())
                require(Schema::SpatialRigAndPortals);
            for (const auto &k : step.keys)
                if (k.in != CameraKey{}.in || k.out != CameraKey{}.out)
                    require(Schema::SpatialRigAndPortals);
            if (step.flight != Flight{}) {
                require(Schema::FlightAnd60Fps);
                if (step.flight.curve || step.flight.autofocus || step.flight.dollyZoom)
                    require(Schema::PlanesAndTracking);
            }
        }
    }

    for (const auto &c : p.captions)
        if (c.effect != "Static")
            require(Schema::AnimatedCaptions);

    if (!p.backing.file.isEmpty())
        require(Schema::DualAudio);

    if (p.shutter != 0 || !p.clips.empty())
        require(Schema::SingleVideoAndShutter);

    if (p.clips.size() > 1 || (!p.clips.empty() && p.clips.first().effect != "Cut"))
        require(Schema::LayeredClips);

    for (const auto &clip : p.clips) {
        if (!clip.motion.empty())
            require(Schema::VideoMotion);
        for (const auto &k : clip.motion) {
            if (k.curve != "Smooth")
                require(Schema::VideoCurves);
            if (k.spin != 0)
                require(Schema::VideoSpinAndMatte);
        }
        if (clip.style != VideoStyle{})
            require(Schema::VideoAppearance);
        if (clip.style.advanced())
            require(Schema::VideoSpinAndMatte);
        if (clip.style.animatedMaskOrSpill())
            require(Schema::AnimatedMasksAndSpill);
        if (clip.style.newMatte())
            require(Schema::InvertedAndFeatherKeys);
        if (!clip.style.extraMasks.empty())
            require(Schema::ExtraMasks);
        if (clip.style.usesCurves())
            require(Schema::BezierMasksAndExpansion);
        if (clip.style.usesDetails())
            require(Schema::AdvancedMaskControls);
    }

    if (p.endless != EndlessCamera{})
        require(Schema::EndlessCameraSchema);

    return version;
}

Obj serializeAudioTrack(const Audio &track, const std::function<QString(QString)> &ref) {
    return {{"uri", ref(track.file)}, {"sha256", track.hash}, {"trim", track.trim},
            {"delay", track.delay},   {"gain", track.gain},   {"fade", track.fade}};
}

Audio parseAudioTrack(const Obj &obj, const QDir &d) {
    check(!obj["uri"].toString().isEmpty(), "Missing WAV path");
    return {QDir::cleanPath(d.absoluteFilePath(obj["uri"].toString())),
            obj["sha256"].toString(),
            obj["trim"].toDouble(),
            obj["delay"].toDouble(),
            obj["gain"].toDouble(),
            obj["fade"].toDouble()};
}

Obj serializeScene(const Scene &s, const std::function<QString(QString)> &ref) {
    Arr layers;
    for (const auto &l : s.overlays)
        layers.append(ref(l));
    Obj item{{"id", s.id},        {"uri", ref(s.file)},     {"sha256", s.hash},
             {"fit", s.fit},      {"exposure", s.exposure}, {"warmth", s.warmth},
             {"overlays", layers}};
    if (s.contrast != 1 || s.saturation != 1 || s.gamma != 1)
        item["grade"] =
            Obj{{"contrast", s.contrast}, {"saturation", s.saturation}, {"gamma", s.gamma}};
    Arr surfaces;
    bool transformed = false;
    for (int k = 0; k < s.overlays.size(); k++) {
        Arr values;
        for (double v : s.planes.at(k).v)
            values.append(v);
        surfaces.append(values);
        transformed |= s.planes.at(k) != Plane{};
    }
    if (transformed)
        item["planes"] = surfaces;
    return item;
}

Obj serializeStep(const Step &p) {
    Arr keys;
    for (const auto &k : p.keys) {
        Arr key{k.at, k.dx, k.dy, k.stops, k.angle};
        if (k.in != CameraKey{}.in || k.out != CameraKey{}.out) {
            for (double d : k.in)
                key.append(d);
            for (double d : k.out)
                key.append(d);
        }
        keys.append(key);
    }
    Obj item{{"keys", keys},
             {"scene", p.scene},
             {"x", p.x},
             {"y", p.y},
             {"scale", p.r},
             {"weight", p.weight},
             {"hold", p.hold},
             {"panX", p.panX},
             {"panY", p.panY},
             {"rotation", p.rotation},
             {"transition", p.transition},
             {"feather", p.feather},
             {"mask", toJsonPairs(p.mask)}};
    if (!p.quad.isEmpty())
        item["quad"] = toJsonPairs(p.quad);
    if (p.seam != std::array<double, 3>{})
        item["seamStops"] = Arr{p.seam[0], p.seam[1], p.seam[2]};
    if (p.ramp)
        item["ramp"] = p.ramp;
    if (p.flight != Flight{}) {
        auto encodePath = [](const Flight::Path &path) {
            Arr a;
            for (auto it = path.begin(); it != path.end(); ++it)
                a.append(Arr{it.key(), it.value()[0], it.value()[1], it.value()[2]});
            return a;
        };
        Arr fx;
        for (double d : p.flight.fx)
            fx.append(d);
        item["flight"] =
            Obj{{"eye", encodePath(p.flight.eye)}, {"aim", encodePath(p.flight.aim)}, {"effects", fx}};
        if (p.flight.curve || p.flight.autofocus || p.flight.dollyZoom)
            item["tracking"] = Arr{p.flight.curve, p.flight.autofocus, p.flight.dollyZoom};
    }
    if (p.rig != Rig{}) {
        Arr lens;
        for (double d : p.rig.v)
            lens.append(d);
        item["rig"] = lens;
    }
    if (!p.portals.isEmpty()) {
        Arr choices;
        for (const auto &v : p.portals)
            choices.append(Arr{v.scene, v.x, v.y, v.r});
        item["portals"] = choices;
    }
    return item;
}

Obj serializeClip(const VideoLayer &video, bool layered, const std::function<QString(QString)> &ref) {
    Obj clip{{"uri", ref(video.file)}, {"sha256", video.hash}, {"first", video.first},
             {"last", video.last},     {"trim", video.trim},   {"x", video.x},
             {"y", video.y},           {"scale", video.scale}, {"opacity", video.opacity}};
    if (!layered)
        return clip;
    clip["effect"] = video.effect;
    clip["transitionFrames"] = video.transitionFrames;
    if (!video.motion.empty()) {
        Arr keys;
        for (const auto &k : video.motion) {
            Obj key{{"percent", k.percent},
                    {"x", k.x},
                    {"y", k.y},
                    {"scale", k.scale},
                    {"opacity", k.opacity}};
            if (k.curve != "Smooth")
                key["curve"] = k.curve;
            if (k.spin)
                key["spin"] = k.spin;
            keys.append(key);
        }
        clip["motion"] = keys;
    }
    if (video.style != VideoStyle{})
        clip["appearance"] = video.style.json();
    return clip;
}

Scene parseScene(const Obj &v, int schema, const QDir &d) {
    Scene s;
    s.id = v["id"].toString();
    s.file = QDir::cleanPath(d.absoluteFilePath(v["uri"].toString()));
    s.hash = v["sha256"].toString();
    s.fit = v["fit"].toBool();
    s.exposure = v["exposure"].toDouble();
    s.warmth = v["warmth"].toDouble();
    if (v.contains("grade")) {
        check(schema >= Schema::SceneGrade && v["grade"].isObject(), "Invalid grade format");
        auto grade = v["grade"].toObject();
        s.contrast = grade["contrast"].toDouble(-1);
        s.saturation = grade["saturation"].toDouble(-1);
        s.gamma = grade["gamma"].toDouble(-1);
    }
    for (auto layer : v["overlays"].toArray())
        s.overlays << QDir::cleanPath(d.absoluteFilePath(layer.toString()));
    if (v.contains("planes")) {
        auto surfaces = v["planes"].toArray();
        check(schema >= Schema::PlanesAndTracking && v["planes"].isArray() &&
                  surfaces.size() == s.overlays.size() && surfaces.size() <= 8,
              "Invalid plane count");
        for (int k = 0; k < surfaces.size(); k++) {
            auto values = surfaces[k].toArray();
            check(values.size() == Plane::Count + 9, "Invalid depth mesh");
            for (int n = 0; n < values.size(); n++)
                s.planes[k].v[n] = values[n].toDouble(2);
        }
    }
    return s;
}

Step parseStep(const Obj &v, int schema) {
    Step t;
    t.scene = v["scene"].toString();
    t.x = v["x"].toDouble(-1);
    t.y = v["y"].toDouble(-1);
    t.r = v["scale"].toDouble();
    if (v.contains("ramp")) {
        check(schema >= Schema::SpeedRamp && v["ramp"].isDouble(), "Invalid speed ramp");
        t.ramp = v["ramp"].toDouble();
    }
    if (v.contains("tracking")) {
        auto a = v["tracking"].toArray();
        check(schema >= Schema::PlanesAndTracking && a.size() == 3 && a[1].isBool() && a[2].isBool(),
              "Invalid tracking");
        t.flight.curve = a[0].toDouble(-1);
        t.flight.autofocus = a[1].toBool();
        t.flight.dollyZoom = a[2].toBool();
    }
    if (v.contains("flight")) {
        auto obj = v["flight"].toObject();
        auto fx = obj["effects"].toArray();
        check(schema >= Schema::FlightAnd60Fps && fx.size() == Flight::Count, "Invalid camera effects");
        for (int j = 0; j < Flight::Count; j++)
            t.flight.fx[j] = fx[j].toDouble(2);
        auto readPath = [&](const QString &name, Flight::Path &path) {
            check(obj[name].isArray(), "Invalid path");
            for (auto key : obj[name].toArray()) {
                auto a = key.toArray();
                int n = a.at(0).toInt();
                check(a.size() == 4 && !path.contains(n), "Invalid spatial key");
                path.insert(n, {a[1].toDouble(2), a[2].toDouble(2), a[3].toDouble(2)});
            }
        };
        readPath("eye", t.flight.eye);
        readPath("aim", t.flight.aim);
    }
    if (v.contains("rig")) {
        auto values = v["rig"].toArray();
        check(schema >= Schema::SpatialRigAndPortals && values.size() == Rig::Count,
              "Invalid camera rig");
        for (int j = 0; j < Rig::Count; j++)
            t.rig.v[j] = values[j].toDouble(2);
    }
    if (v.contains("portals")) {
        check(schema >= Schema::SpatialRigAndPortals && v["portals"].isArray(), "Invalid portal list");
        for (auto val : v["portals"].toArray()) {
            auto a = val.toArray();
            check(a.size() == 4, "Invalid side portal");
            t.portals.append(
                {a[0].toString(), a[1].toDouble(-1), a[2].toDouble(-1), a[3].toDouble(-1)});
        }
    }
    t.weight = v["weight"].toDouble();
    t.hold = v["hold"].toDouble();
    t.rotation = v["rotation"].toDouble();
    t.panX = v["panX"].toDouble();
    t.panY = v["panY"].toDouble();
    if (v.contains("quad")) {
        auto q = v["quad"].toArray();
        check(schema >= Schema::PerspectiveAndSeam && q.size() == 4, "Invalid perspective data");
        t.quad = parseCheckedPairs(v["quad"], 4, "Invalid perspective data", "Invalid portal point");
    }
    if (v.contains("seamStops")) {
        auto gains = v["seamStops"].toArray();
        check(schema >= Schema::PerspectiveAndSeam && gains.size() == 3, "Invalid seam data");
        for (int i = 0; i < 3; i++) {
            check(gains[i].isDouble(), "Invalid seam value");
            t.seam[i] = gains[i].toDouble();
        }
    }
    t.feather = v["feather"].toDouble();
    t.transition = v["transition"].toString();
    for (auto point : v["mask"].toArray()) {
        auto a = point.toArray();
        t.mask << QPointF(a.at(0).toDouble(-1), a.at(1).toDouble(-1));
    }
    if (schema >= Schema::TracksAndKeys)
        check(v["keys"].isArray(), "Missing key array");
    for (auto entry : v["keys"].toArray()) {
        auto a = entry.toArray();
        check(a.size() == 5 || (schema >= Schema::SpatialRigAndPortals && a.size() == 13),
              "Invalid key data");
        for (auto value : a)
            check(value.isDouble(), "Invalid key value");
        t.keys.append({a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble(),
                       a[4].toDouble()});
        if (a.size() == 13)
            for (int j = 0; j < 4; j++) {
                t.keys.last().in[j] = a[5 + j].toDouble();
                t.keys.last().out[j] = a[9 + j].toDouble();
            }
    }
    return t;
}

VideoLayer parseClip(const Obj &v, bool layered, int schema, const QDir &d) {
    check(!v["uri"].toString().isEmpty(), "Missing video path");
    check(layered || (!v.contains("effect") && !v.contains("transitionFrames")),
          "Clip transitions require schema 8");
    VideoLayer clip{QDir::cleanPath(d.absoluteFilePath(v["uri"].toString())),
                    v["sha256"].toString(),
                    v["first"].toInt(-1),
                    v["last"].toInt(-1),
                    v["trim"].toDouble(-1),
                    v["x"].toDouble(-1),
                    v["y"].toDouble(-1),
                    v["scale"].toDouble(-1),
                    v["opacity"].toDouble(-1),
                    layered ? v["effect"].toString() : QString("Cut"),
                    layered ? v["transitionFrames"].toInt(-1) : 0};
    if (v.contains("appearance")) {
        check(schema >= Schema::VideoAppearance && v["appearance"].isObject(),
              "Video appearance requires schema 11");
        clip.style = VideoStyle::parse(v["appearance"].toObject(), schema);
    }
    if (v.contains("motion")) {
        auto keys = v["motion"].toArray();
        check(schema >= Schema::VideoMotion && !keys.empty() && keys.size() <= 100,
              "Invalid video motion track");
        for (auto item : keys) {
            auto k = item.toObject();
            check(!k.contains("spin") || (schema >= Schema::VideoSpinAndMatte && k["spin"].isDouble()),
                  "Rotation keys require schema 12");
            check(schema >= Schema::VideoCurves || !k.contains("curve"),
                  "Video easing requires schema 10");
            clip.motion.append(
                VideoKey{k["percent"].toInt(-1), k["x"].toDouble(-1), k["y"].toDouble(-1),
                         k["scale"].toDouble(-1), k["opacity"].toDouble(-1),
                         k.contains("curve") ? k["curve"].toString() : QString("Smooth"),
                         k["spin"].toDouble()});
        }
    }
    return clip;
}

void validateClip(const VideoLayer &video, int projectFrames, int fps) {
    video.style.validate();
    int prior = 0;
    for (const auto &k : video.motion) {
        check(qAbs(k.spin) <= 1440 && VideoKey::curves().contains(k.curve) && k.percent > prior &&
                  k.percent <= 100 && k.x >= 0 && k.x <= 1 && k.y >= 0 && k.y <= 1 &&
                  k.scale >= .05 && k.scale <= 1 && k.opacity >= 0 && k.opacity <= 1,
              "Invalid video keyframe. Use increasing positions from 1 to 100 percent.");
        prior = k.percent;
    }
    check(VideoLayer::effects().contains(video.effect) &&
              (video.effect == "Cut"
                   ? video.transitionFrames == 0
                   : video.transitionFrames > 0 &&
                         video.transitionFrames <= (qint64(video.last) - video.first) / 2),
          "Transition must fit in half the clip");
    check((video.file.endsWith(".mp4", Qt::CaseInsensitive) ||
           video.file.endsWith(".webm", Qt::CaseInsensitive)) &&
              video.first >= 0 && video.last > video.first && video.last <= projectFrames &&
              video.last - video.first <= fps * 30 && video.trim >= 0 && video.trim <= 86400 &&
              video.scale >= .05 && video.scale <= 1 && video.x >= 0 && video.x <= 1 &&
              video.y >= 0 && video.y <= 1 && video.opacity >= 0 && video.opacity <= 1 &&
              QRegularExpression("^[a-f0-9]{64}$").match(video.hash).hasMatch(),
          "Invalid video layer or timing (maximum 30 seconds)");
}

void validateStep(const Step &p, const QMap<QString, Scene> &scenes) {
    check(scenes.contains(p.scene) && p.r >= .005 && p.r <= .95 && p.x >= 0 && p.y >= 0 &&
              p.x + p.r <= 1.00000001 && p.y + p.r <= 1.00000001,
          "Invalid portal or missing scene");
    check(qAbs(p.ramp) <= 1 && p.weight >= 0 && p.weight <= 10000 && p.hold >= 0 &&
              p.hold <= 3600 && std::abs(p.panX) <= .5 && std::abs(p.panY) <= .5 &&
              std::abs(p.rotation) <= 180 && p.feather >= 0 && p.feather <= 256 &&
              QStringList{"Hard", "Feather", "Dissolve"}.contains(p.transition),
          "Invalid transition");
    if (!p.quad.isEmpty())
        validateQuad(p.quad);
    for (double stop : p.seam)
        check(std::isfinite(stop) && std::abs(stop) <= .75, "Invalid seam gain");
    check(p.mask.empty() ||
              (p.mask.size() >= 3 && p.mask.size() <= 64 && p.mask.boundingRect().isValid() &&
               p.mask.containsPoint({.5, .5}, Qt::OddEvenFill)),
          "Invalid polygon");
    check(p.flight.curve >= 0 && p.flight.curve <= 1, "Invalid curve tension");
    for (auto path : {&p.flight.eye, &p.flight.aim}) {
        check(path->size() <= 64, "Too many spatial keys");
        for (auto it = path->begin(); it != path->end(); ++it) {
            check(it.key() > 0 && it.key() < 1000, "Invalid path time");
            for (double d : it.value())
                check(qAbs(d) <= 1, "Invalid path coordinate");
        }
    }
    for (int n = 0; n < Flight::Count; n++)
        check(p.flight.fx[n] >= (n <= Flight::Squeeze ? -1. : 0.) && p.flight.fx[n] <= 1,
              "Invalid effect");
    for (double d : p.rig.v)
        check(qAbs(d) <= 1, "Invalid lens control");
    check(p.portals.size() <= 8, "At most eight side portals");
    for (const auto &v : p.portals)
        check(scenes.contains(v.scene) && v.x >= 0 && v.y >= 0 && v.r >= .005 && v.r <= .95 &&
                  v.x + v.r <= 1.0000001 && v.y + v.r <= 1.0000001,
              "Invalid side portal");
    double last = 0;
    check(p.keys.size() <= 128, "Too many camera keys");
    for (const auto &k : p.keys) {
        check(k.at > last && k.at < 1 && std::abs(k.dx) <= .5 && std::abs(k.dy) <= .5 &&
                  k.stops >= 0 && k.stops <= 4 && std::abs(k.angle) <= 180,
              "Keys must have unique positions inside the move and valid values");
        for (int j = 0; j < 4; j++)
            check(qAbs(k.in[j]) <= 1 && qAbs(k.out[j]) <= 1, "Invalid curve handle");
        last = k.at;
    }
    for (int i = 0, n = p.mask.size(); i < n; i++) {
        QLineF edge(p.mask[i], p.mask[(i + 1) % n]);
        check(edge.length() > 1e-5, "Duplicate polygon point");
        for (int j = i + 2; j < n; j++) {
            if (i == 0 && j == n - 1)
                continue;
            check(edge.intersects(QLineF(p.mask[j], p.mask[(j + 1) % n]), nullptr) !=
                      QLineF::BoundedIntersection,
                  "Polygon edges cross");
        }
    }
    for (auto v : p.mask)
        check(QRectF(0, 0, 1, 1).contains(v), "Invalid mask point");
}

QString canonical(QString path) {
    return QFileInfo(path).isDir() ? path + "/project.json" : path;
}

} // namespace

QByteArray readFile(QString path, qint64 limit) {
    QFile f(path);
    check(f.open(QIODevice::ReadOnly) && f.size() <= limit, "Missing or oversized file: " + path);
    return f.readAll();
}

void writeFile(QString path, QByteArray b) {
    QSaveFile f(path);
    check(f.open(QIODevice::WriteOnly) && f.write(b) == b.size() && f.commit(), "Cannot write " + path);
}

QString digest(QString path) {
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    check(f.open(QIODevice::ReadOnly) && h.addData(&f), "Missing asset: " + path);
    return h.result().toHex();
}

Obj VideoStyle::json() const {
    const auto &a = *this;
    Obj obj{{"rotation", a.rotation}, {"left", a.left},         {"top", a.top},
            {"right", a.right},       {"bottom", a.bottom},     {"mask", a.mask},
            {"blend", a.blend},       {"exposure", a.exposure}, {"warmth", a.warmth},
            {"gamma", a.gamma},       {"contrast", a.contrast}, {"saturation", a.saturation}};

    if (!extraMasks.empty()) {
        Arr stack;
        for (const auto &m : extraMasks) {
            auto src = component(m).json();
            Obj entry{{"operation", m.operation}};
            for (const auto &key : kMaskFields)
                if (src.contains(key))
                    entry[key] = src[key];
            stack.append(entry);
        }
        obj["extraMasks"] = stack;
    }
    if (expansion != 0)
        obj["expansion"] = expansion;
    if (!incoming.empty())
        obj["incoming"] = toJsonPairs(incoming);
    writePercentMap(obj, "handleKeys", "controls", handleKeys, toJsonPairs);
    if (maskOpacity != 1)
        obj["maskOpacity"] = maskOpacity;
    writePercentMap(obj, "opacityKeys", "opacity", opacityKeys, [](double v) { return v; });
    if (endFeather >= 0)
        obj["featherRamp"] = Obj{{"vertical", verticalFeather}, {"end", endFeather}};
    if (!handles.empty())
        obj["handles"] = toJsonPairs(handles);
    if (!polygon.empty())
        obj["polygon"] = toJsonPairs(polygon);
    writePercentMap(obj, "maskKeys", "points", maskKeys, toJsonPairs);
    if (inverted)
        obj["inverted"] = true;
    writePercentMap(obj, "featherKeys", "feather", featherKeys, [](double v) { return v; });
    if (spill)
        obj["spill"] = spill;
    if (feather)
        obj["feather"] = feather;
    if (!keyColor.isEmpty())
        obj["keyColor"] = keyColor;
    if (tolerance != .18)
        obj["tolerance"] = tolerance;
    if (softness != .08)
        obj["softness"] = softness;
    return obj;
}

VideoStyle VideoStyle::parse(Obj a, int schema) {
    auto num = [&](const QString &field, double fallback) {
        check(!a.contains(field) || a[field].isDouble(), "Invalid appearance value for " + field);
        return a[field].toDouble(fallback);
    };

    requireSchemaFields(a, schema, Schema::VideoSpinAndMatte,
                        {"polygon", "feather", "keyColor", "tolerance", "softness"},
                        "Advanced appearance requires schema 12");
    requireSchemaFields(a, schema, Schema::AnimatedMasksAndSpill, {"maskKeys", "spill"},
                        "Mask keys and spill require schema 13");
    requireSchemaFields(a, schema, Schema::InvertedAndFeatherKeys, {"inverted", "featherKeys"},
                        "Inverted masks and feather keys require schema 14");
    requireSchemaFields(a, schema, Schema::BezierMasksAndExpansion, {"handles", "expansion"},
                        "Curve handles and expansion require schema 16");
    requireSchemaFields(a, schema, Schema::AdvancedMaskControls,
                        {"incoming", "handleKeys", "maskOpacity", "opacityKeys", "featherRamp"},
                        "Advanced mask controls require schema 17");

    VideoStyle style;
    if (a.contains("extraMasks")) {
        auto stack = a["extraMasks"].toArray();
        check(schema >= Schema::ExtraMasks && !stack.empty() && stack.size() <= 3,
              "Expected one to three additional masks in schema 15");
        for (auto item : stack) {
            auto entry = item.toObject();
            auto op = entry.take("operation").toString();
            for (const auto &key : entry.keys())
                check(kMaskFields.contains(key), "Invalid mask property");
            MaskData m = parse(entry, schema);
            m.operation = op;
            style.extraMasks.append(m);
        }
    }

    style.expansion = num("expansion", 0);
    if (a.contains("handles"))
        style.handles = parseCheckedPairs(a["handles"], 64, "Invalid handle count",
                                          "Expected two handle coordinates");
    if (a.contains("incoming"))
        style.incoming =
            parseCheckedPairs(a["incoming"], 128, "Invalid control count", "Invalid controls");
    parsePercentMap(a, "handleKeys", 16, true, "Invalid mask key count", "Invalid mask key time",
                    style.handleKeys, [](const Obj &k) {
                        return parseCheckedPairs(k["controls"], 128, "Invalid control count",
                                                 "Invalid controls");
                    });
    parsePercentMap(a, "opacityKeys", 16, true, "Invalid mask key count", "Invalid mask key time",
                    style.opacityKeys, [](const Obj &k) { return k["opacity"].toDouble(-1); });

    style.maskOpacity = num("maskOpacity", 1);
    if (a.contains("featherRamp")) {
        auto ramp = a["featherRamp"].toObject();
        check(ramp["vertical"].isBool() && ramp["end"].toDouble(-1) >= 0, "Invalid feather ramp");
        style.verticalFeather = ramp["vertical"].toBool();
        style.endFeather = ramp["end"].toDouble();
    }

    style.rotation = num("rotation", 0);
    style.left = num("left", 0);
    style.right = num("right", 0);
    style.top = num("top", 0);
    style.bottom = num("bottom", 0);
    style.exposure = num("exposure", 0);
    style.warmth = num("warmth", 0);
    style.contrast = num("contrast", 1);
    style.saturation = num("saturation", 1);
    style.gamma = num("gamma", 1);
    if (a.contains("blend"))
        style.blend = a["blend"].toString();
    if (a.contains("mask"))
        style.mask = a["mask"].toString();

    if (a.contains("polygon"))
        style.polygon = parsePolygonPoints(a["polygon"], 64, "Invalid polygon",
                                           "Expected a pair of mask coordinates");
    if (a.contains("inverted")) {
        check(a["inverted"].isBool(), "Invalid inversion flag");
        style.inverted = a["inverted"].toBool();
    }
    parsePercentMap(a, "featherKeys", 16, false, "Invalid feather key count",
                    "Feather key times must increase", style.featherKeys,
                    [](const Obj &k) { return k["feather"].toDouble(-1); });

    style.spill = num("spill", 0);
    parsePercentMap(a, "maskKeys", 16, true, "Invalid mask key count",
                    "Invalid mask key time or vertex count", style.maskKeys, [&](const Obj &k) {
                        auto points = k["points"].toArray();
                        check(points.size() == style.polygon.size(),
                              "Invalid mask key time or vertex count");
                        return parsePolygonPoints(k["points"], 64,
                                                  "Invalid mask key time or vertex count",
                                                  "Invalid mask coordinates");
                    });

    if (a.contains("keyColor")) {
        style.keyColor = a["keyColor"].toString();
        check(!style.keyColor.isEmpty(), "Missing key color");
    }
    style.feather = num("feather", 0);
    style.tolerance = num("tolerance", .18);
    style.softness = num("softness", .08);
    style.validate();
    return style;
}

void VideoStyle::savePreset(const QString &path) const {
    validate();
    writeFile(path, QJsonDocument(Obj{{"omegaAppearance", requiredAppearanceVersion(*this)},
                                      {"appearance", json()}})
                        .toJson(QJsonDocument::Compact));
}

VideoStyle VideoStyle::loadPreset(const QString &path) {
    auto obj = QJsonDocument::fromJson(readFile(path, 1048576)).object();
    int version = obj["omegaAppearance"].toInt();
    check((version >= 1 && version <= 6) && obj["appearance"].isObject(), "Invalid appearance preset");
    return parse(obj["appearance"].toObject(), version + (Schema::VideoSpinAndMatte - 1));
}

Obj Project::json(QString root) const {
    auto ref = [&](QString f) { return root.isEmpty() ? f : QDir(root).relativeFilePath(f); };
    const int schemaVersion = requiredSchema(*this);

    Arr sceneList;
    for (const auto &s : scenes)
        sceneList.append(serializeScene(s, ref));

    Obj routeMap;
    for (auto it = routes.cbegin(); it != routes.cend(); ++it) {
        Arr list;
        for (const auto &step : it.value())
            list.append(serializeStep(step));
        routeMap[it.key()] = list;
    }

    Arr titles;
    for (const auto &c : captions) {
        Obj title{
            {"first", c.first}, {"last", c.last}, {"text", c.text}, {"height", c.height}, {"y", c.y}};
        if (c.effect != "Static")
            title["effect"] = c.effect;
        titles.append(title);
    }

    Obj sound;
    if (!audio.file.isEmpty())
        sound = serializeAudioTrack(audio, ref);
    if (!backing.file.isEmpty())
        sound["second"] = serializeAudioTrack(backing, ref);

    Obj result{{"schemaVersion", schemaVersion},
               {"captions", titles},
               {"audio", sound},
               {"id", id},
               {"width", w},
               {"height", h},
               {"fps", fps},
               {"seconds", seconds},
               {"active", active},
               {"mode", mode},
               {"scenes", sceneList},
               {"routes", routeMap}};

    if (endless != EndlessCamera{}) {
        Arr depths;
        for (double d : endless.depth)
            depths.append(d);
        result["endless"] = Obj{{"cycles", endless.cycles},
                                {"outward", endless.outward},
                                {"x", endless.x},
                                {"y", endless.y},
                                {"pulse", endless.pulse},
                                {"roll", endless.roll},
                                {"parallax", endless.parallax},
                                {"depth", depths}};
    }
    if (shutter)
        result["shutter"] = shutter;

    // The scalar video field is valid only in schema 7; schema 8+ uses the clips array.
    const bool layered = !clips.empty() && schemaVersion >= Schema::LayeredClips;
    if (layered) {
        Arr layers;
        for (const auto &video : clips)
            layers.append(serializeClip(video, true, ref));
        result["clips"] = layers;
    } else if (!clips.empty()) {
        result["video"] = serializeClip(clips.first(), false, ref);
    }

    if (!secondRoute.isEmpty())
        result["secondRoute"] = secondRoute;
    return result;
}

void Project::validate() const {
    for (const auto &sc : scenes)
        for (const auto &plane : sc.planes)
            for (double value : plane.v)
                check(qAbs(value) <= 1, "Plane control out of range");
    check(secondRoute.isEmpty() || routes.contains(secondRoute), "Missing second camera route");
    check(shutter == 0 || shutter == 90 || shutter == 180 || shutter == 360,
          "Unsupported shutter angle");
    check(!id.isEmpty() && w >= 64 && w <= 3840 && h >= 64 && h <= 3840 && w * h <= 8294400 &&
              (fps == 24 || fps == 25 || fps == 30 || fps == 60) && seconds >= 1 && seconds <= 3600,
          "Invalid canvas or timing");
    check(clips.size() <= VideoLayer::limit, "Use up to four video layers");
    for (const auto &video : clips)
        validateClip(video, count(), fps);

    check(endless.cycles >= 1 && endless.cycles <= 12 && qAbs(endless.x) <= .25 &&
              qAbs(endless.y) <= .25 && endless.pulse >= 0 && endless.pulse <= 2 &&
              qAbs(endless.roll) <= 20 && endless.parallax >= 0 && endless.parallax <= 2,
          "Invalid endless camera settings");
    for (double d : endless.depth)
        check(qAbs(d) <= 2, "Invalid overlay depth");
    check(QStringList{"Forward", "Reverse", "Ping-pong", "Loop"}.contains(mode) &&
              routes.contains(active) && routes.size() <= 128 && scenes.size() <= 4096,
          "Invalid route settings");
    check(captions.size() <= 1024, "Too many captions");
    for (const auto &c : captions)
        check(Caption::effects().contains(c.effect) && c.first >= 0 && c.last > c.first &&
                  c.last <= count() && !c.text.trimmed().isEmpty() && c.text.size() <= 2048 &&
                  c.height >= .015 && c.height <= .18 && c.y >= .1 && c.y <= .9,
              "Caption outside project or invalid text settings");
    check(backing.file.isEmpty() || !audio.file.isEmpty(), "Second track needs a first track");
    for (const auto &track : {this->audio, backing})
        if (!track.file.isEmpty())
            check(track.file.endsWith(".wav", Qt::CaseInsensitive) && track.trim >= 0 &&
                      track.trim <= 86400 && track.delay >= 0 && track.delay < seconds &&
                      track.fade >= 0 && 2 * track.fade <= seconds - track.delay &&
                      track.gain >= -60 && track.gain <= 12,
                  "Invalid WAV timing or gain");
    for (const auto &s : scenes)
        check(!s.id.isEmpty() && !s.file.isEmpty() && s.overlays.size() <= 8 &&
                  std::abs(s.exposure) <= 4 && std::abs(s.warmth) <= 1 && s.contrast >= 0 &&
                  s.contrast <= 2 && s.saturation >= 0 && s.saturation <= 2 && s.gamma >= .25 &&
                  s.gamma <= 4,
              "Invalid scene");
    for (const auto &list : routes) {
        check(!list.empty() && list.size() <= 4096, "Route needs 1–4096 scenes");
        for (const auto &step : list)
            validateStep(step, scenes);
    }
}

Project Project::read(QString path) {
    path = canonical(path);
    return parse(QJsonDocument::fromJson(readFile(path)).object(), QFileInfo(path).absoluteDir());
}

Project Project::parse(const Obj &o, QDir d) {
    int schema = o["schemaVersion"].toInt();
    check(schema >= Schema::Base && schema <= Schema::Latest, "Unsupported project format");
    check(o["scenes"].isArray() && o["routes"].isObject(), "Expected scenes and routes");
    if (schema >= Schema::TracksAndKeys)
        check(o["captions"].isArray() && o["audio"].isObject(), "Malformed project tracks");

    Project p;
    p.routes.clear();
    if (o.contains("secondRoute")) {
        check(schema >= Schema::FlightAnd60Fps && o["secondRoute"].isString(), "Invalid second route");
        p.secondRoute = o["secondRoute"].toString();
    }
    p.id = o["id"].toString();
    p.active = o["active"].toString();
    p.mode = o["mode"].toString();
    if (o.contains("endless")) {
        auto a = o["endless"].toObject();
        auto depths = a["depth"].toArray();
        check(schema >= Schema::EndlessCameraSchema && a["outward"].isBool() && depths.size() == 8,
              "Invalid endless camera format");
        auto &e = p.endless;
        e.cycles = a["cycles"].toInt(-1);
        e.outward = a["outward"].toBool();
        e.x = a["x"].toDouble(10);
        e.y = a["y"].toDouble(10);
        e.pulse = a["pulse"].toDouble(-1);
        e.roll = a["roll"].toDouble(30);
        e.parallax = a["parallax"].toDouble(-1);
        for (int i = 0; i < 8; ++i)
            e.depth[i] = depths[i].toDouble(3);
    }
    p.w = o["width"].toInt();
    p.h = o["height"].toInt();
    p.seconds = o["seconds"].toInt();
    p.fps = o["fps"].toInt();
    if (o.contains("shutter")) {
        check(schema >= Schema::SingleVideoAndShutter, "Motion blur requires schema 7 or newer");
        p.shutter = o["shutter"].toInt(-1);
    }
    if (o.contains("video") || o.contains("clips")) {
        const bool layered = o.contains("clips");
        check(layered ? (schema >= Schema::LayeredClips && !o.contains("video") && o["clips"].isArray())
                      : schema == Schema::SingleVideoAndShutter,
              "Invalid video schema");
        auto layers = layered ? o["clips"].toArray() : Arr{o["video"]};
        check(!layers.isEmpty() && layers.size() <= VideoLayer::limit,
              "Expected one to four video layers");
        for (const auto &entry : layers)
            p.clips.append(parseClip(entry.toObject(), layered, schema, d));
    }
    for (auto title : o["captions"].toArray()) {
        auto c = title.toObject();
        check(!c.contains("effect") || (schema >= Schema::AnimatedCaptions && c["effect"].isString()),
              "Invalid caption effect");
        p.captions.append({c["first"].toInt(-1), c["last"].toInt(-1), c["text"].toString(),
                           c["height"].toDouble(), c["y"].toDouble(), c["effect"].toString("Static")});
    }
    auto sound = o["audio"].toObject();
    if (!sound.empty()) {
        p.audio = parseAudioTrack(sound, d);
        if (sound.contains("second")) {
            check(schema >= Schema::DualAudio && sound["second"].isObject(), "Invalid second track");
            p.backing = parseAudioTrack(sound["second"].toObject(), d);
        }
    }
    for (auto entry : o["scenes"].toArray()) {
        auto v = entry.toObject();
        QString sid = v["id"].toString();
        check(!p.scenes.contains(sid) && !v["uri"].toString().isEmpty(),
              "Duplicate or incomplete scene");
        p.scenes[sid] = parseScene(v, schema, d);
    }
    auto rs = o["routes"].toObject();
    for (auto it = rs.begin(); it != rs.end(); ++it) {
        auto &list = p.routes[it.key()];
        for (auto e : it.value().toArray())
            list << parseStep(e.toObject(), schema);
    }
    p.validate();
    return p;
}

void Project::save(QString dir) const {
    validate();
    check(QDir().mkpath(dir), "Cannot create project folder");
    QString path = dir + "/project.json";
    auto bytes = QJsonDocument(json(dir)).toJson(QJsonDocument::Compact);
    check(bytes.size() <= 16777216, "Project exceeds the 16 MiB limit");
    if (QFile::exists(path)) {
        auto old = readFile(path);
        int version = QJsonDocument::fromJson(old).object()["schemaVersion"].toInt();
        auto backup = path + QString(".v%1.bak").arg(version);
        if (version >= Schema::Base &&
            version < QJsonDocument::fromJson(bytes).object()["schemaVersion"].toInt() &&
            !QFile::exists(backup))
            writeFile(backup, old);
        writeFile(path + ".bak", old);
    }
    writeFile(path, bytes);
}

Obj makeTemplate(const Project &p) {
    p.validate();
    auto json = p.json();
    Arr moves;
    for (auto value : json["routes"].toObject()[p.active].toArray()) {
        auto move = value.toObject();
        move.remove("scene");
        move.remove("portals");
        move.remove("seamStops");
        moves.append(move);
    }
    Obj spec{
        {"omegaTemplate", 1},   {"width", p.w},   {"height", p.h},  {"fps", p.fps},
        {"seconds", p.seconds}, {"mode", p.mode}, {"moves", moves}, {"captions", json["captions"]}};
    if (json.contains("endless"))
        spec["endless"] = json["endless"];
    return spec;
}

Project applyTemplate(const Project &source, const Obj &spec) {
    check(spec["omegaTemplate"].toInt() == 1 && spec["moves"].isArray() && spec["captions"].isArray(),
          "Invalid Omega template");
    auto steps = source.routes.value(source.active);
    auto moves = spec["moves"].toArray();
    check(!steps.empty() && steps.size() == moves.size(),
          QString("This template needs %1 ordered scenes.").arg(moves.size()));
    Obj json = source.json();
    auto bumpSchema = [&](int minSchema) {
        json["schemaVersion"] = qMax(minSchema, json.value("schemaVersion").toInt());
    };
    bumpSchema(Schema::AnimatedCaptions);
    for (auto field : {"width", "height", "fps", "seconds", "mode", "captions"})
        json[field] = spec[field];
    if (spec.contains("endless")) {
        json["endless"] = spec["endless"];
        bumpSchema(Schema::EndlessCameraSchema);
    } else
        json.remove("endless");
    Arr entries;
    for (int i = 0; i < steps.size(); i++) {
        auto move = moves.at(i).toObject();
        if (move.contains("ramp"))
            bumpSchema(Schema::SpeedRamp);
        if (move.contains("rig"))
            bumpSchema(Schema::SpatialRigAndPortals);
        for (auto val : move["keys"].toArray())
            if (val.toArray().size() == 13)
                bumpSchema(Schema::SpatialRigAndPortals);
        if (move.contains("flight") || json["fps"].toInt() == 60)
            bumpSchema(Schema::FlightAnd60Fps);
        if (move.contains("tracking"))
            bumpSchema(Schema::PlanesAndTracking);
        move.remove("portals");
        move["scene"] = steps[i].scene;
        move.remove("seamStops");
        entries.append(move);
    }
    auto routes = json["routes"].toObject();
    QString name = "Template";
    for (int n = 2; routes.contains(name); n++)
        name = QString("Template %1").arg(n);
    routes[name] = entries;
    json["routes"] = routes;
    json["active"] = name;
    auto result = Project::parse(json, QDir::current());
    for (const auto &key : result.routes.keys()) {
        result.active = key;
        Route verify(result);
    }
    result.active = name;
    return result;
}

} // namespace oz
