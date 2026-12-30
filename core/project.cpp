#include "studio.h"
namespace oz {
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
    auto obj = Obj{{"rotation", a.rotation}, {"left", a.left},         {"top", a.top},
                   {"right", a.right},       {"bottom", a.bottom},     {"mask", a.mask},
                   {"blend", a.blend},       {"exposure", a.exposure}, {"warmth", a.warmth},
                   {"gamma", a.gamma},       {"contrast", a.contrast}, {"saturation", a.saturation}};

    if (!extraMasks.empty()) {
        Arr stack;
        for (const auto &m : extraMasks) {
            auto src = component(m).json();
            Obj entry{{"operation", m.operation}};
            for (auto key :
                 {"mask", "polygon", "maskKeys", "feather", "featherKeys", "inverted", "handles",
                  "expansion", "incoming", "handleKeys", "maskOpacity", "opacityKeys", "featherRamp"})
                if (src.contains(key))
                    entry[key] = src[key];
            stack.append(entry);
        }
        obj["extraMasks"] = stack;
    }
    if (expansion != 0)
        obj["expansion"] = expansion;
    auto pairsOf = [](const QPolygonF &pts) {
        Arr a;
        for (auto v : pts)
            a.append(Arr{v.x(), v.y()});
        return a;
    };
    if (!incoming.empty())
        obj["incoming"] = pairsOf(incoming);
    if (!handleKeys.empty()) {
        Arr keys;
        for (auto it = handleKeys.cbegin(); it != handleKeys.cend(); ++it)
            keys.append(Obj{{"percent", it.key()}, {"controls", pairsOf(it.value())}});
        obj["handleKeys"] = keys;
    }
    if (maskOpacity != 1)
        obj["maskOpacity"] = maskOpacity;
    if (!opacityKeys.empty()) {
        Arr keys;
        for (auto it = opacityKeys.cbegin(); it != opacityKeys.cend(); ++it)
            keys.append(Obj{{"percent", it.key()}, {"opacity", it.value()}});
        obj["opacityKeys"] = keys;
    }
    if (endFeather >= 0)
        obj["featherRamp"] = Obj{{"vertical", verticalFeather}, {"end", endFeather}};
    if (!handles.empty()) {
        Arr pairs;
        for (auto h : handles)
            pairs.append(Arr{h.x(), h.y()});
        obj["handles"] = pairs;
    }
    if (!polygon.empty()) {
        Arr points;
        for (auto pt : polygon)
            points.append(Arr{pt.x(), pt.y()});
        obj["polygon"] = points;
    }
    if (!maskKeys.empty()) {
        Arr keys;
        for (auto it = maskKeys.cbegin(); it != maskKeys.cend(); ++it) {
            Arr pts;
            for (auto pt : it.value())
                pts.append(Arr{pt.x(), pt.y()});
            keys.append(Obj{{"percent", it.key()}, {"points", pts}});
        }
        obj["maskKeys"] = keys;
    }
    if (inverted)
        obj["inverted"] = true;
    if (!featherKeys.empty()) {
        Arr keys;
        for (auto it = featherKeys.cbegin(); it != featherKeys.cend(); ++it)
            keys.append(Obj{{"percent", it.key()}, {"feather", it.value()}});
        obj["featherKeys"] = keys;
    }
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
    auto num = [&](QString field, double fallback) {
        check(!a.contains(field) || a[field].isDouble(), "Invalid appearance value for " + field);
        return a[field].toDouble(fallback);
    };
    VideoStyle style;
    if (a.contains("extraMasks")) {
        auto stack = a["extraMasks"].toArray();
        check(schema >= 15 && !stack.empty() && stack.size() <= 3,
              "Expected one to three additional masks in schema 15");
        const QStringList fields{"mask",        "polygon",     "maskKeys",   "feather",  "featherKeys",
                                 "inverted",    "handles",     "expansion",  "incoming", "handleKeys",
                                 "maskOpacity", "opacityKeys", "featherRamp"};
        for (auto item : stack) {
            auto entry = item.toObject();
            auto op = entry.take("operation").toString();
            for (auto key : entry.keys())
                check(fields.contains(key), "Invalid mask property");
            MaskData m = parse(entry, schema);
            m.operation = op;
            style.extraMasks.append(m);
        }
    }
    check(schema >= 16 || (!a.contains("handles") && !a.contains("expansion")),
          "Curve handles and expansion require schema 16");
    style.expansion = num("expansion", 0);
    if (a.contains("handles")) {
        auto controls = a["handles"].toArray();
        check(!controls.empty() && controls.size() <= 64, "Invalid handle count");
        for (auto item : controls) {
            auto pair = item.toArray();
            check(pair.size() == 2 && pair[0].isDouble() && pair[1].isDouble(),
                  "Expected two handle coordinates");
            style.handles << QPointF(pair[0].toDouble(), pair[1].toDouble());
        }
    }
    for (auto name : {"incoming", "handleKeys", "maskOpacity", "opacityKeys", "featherRamp"})
        check(!a.contains(name) || schema >= 17, "Advanced mask controls require schema 17");
    auto pairsOf = [](QJsonValue v) {
        auto arr = v.toArray();
        check(!arr.empty() && arr.size() <= 128, "Invalid control count");
        QPolygonF out;
        for (auto item : arr) {
            auto pair = item.toArray();
            check(pair.size() == 2 && pair[0].isDouble() && pair[1].isDouble(), "Invalid controls");
            out << QPointF(pair[0].toDouble(), pair[1].toDouble());
        }
        return out;
    };
    if (a.contains("incoming"))
        style.incoming = pairsOf(a["incoming"]);
    for (QString field : {"handleKeys", "opacityKeys"})
        if (a.contains(field)) {
            auto keys = a[field].toArray();
            check(!keys.empty() && keys.size() <= 16, "Invalid mask key count");
            int prior = 0;
            for (auto item : keys) {
                auto key = item.toObject();
                int t = key["percent"].toInt(-1);
                check(t > prior && t <= 100, "Invalid mask key time");
                prior = t;
                if (field == "handleKeys")
                    style.handleKeys.insert(t, pairsOf(key["controls"]));
                else
                    style.opacityKeys.insert(t, key["opacity"].toDouble(-1));
            }
        }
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

    for (auto name : {"polygon", "feather", "keyColor", "tolerance", "softness"})
        check(schema >= 12 || !a.contains(name), "Advanced appearance requires schema 12");
    if (a.contains("polygon")) {
        auto pts = a["polygon"].toArray();
        check(!pts.empty() && pts.size() <= 64, "Invalid polygon");
        for (auto item : pts) {
            auto point = item.toArray();
            check(point.size() == 2, "Expected a pair of mask coordinates");
            style.polygon << QPointF(point[0].toDouble(-1), point[1].toDouble(-1));
        }
    }
    check(schema >= 13 || (!a.contains("maskKeys") && !a.contains("spill")),
          "Mask keys and spill require schema 13");
    check(schema >= 14 || (!a.contains("inverted") && !a.contains("featherKeys")),
          "Inverted masks and feather keys require schema 14");
    if (a.contains("inverted")) {
        check(a["inverted"].isBool(), "Invalid inversion flag");
        style.inverted = a["inverted"].toBool();
    }
    if (a.contains("featherKeys")) {
        auto keys = a["featherKeys"].toArray();
        check(!keys.empty() && keys.size() <= 16, "Invalid feather key count");
        int prior = 0;
        for (auto item : keys) {
            auto obj = item.toObject();
            int time = obj["percent"].toInt(-1);
            check(time > prior, "Feather key times must increase");
            style.featherKeys.insert(time, obj["feather"].toDouble(-1));
            prior = time;
        }
    }
    style.spill = num("spill", 0);
    if (a.contains("maskKeys")) {
        auto keys = a["maskKeys"].toArray();
        check(!keys.empty() && keys.size() <= 16, "Invalid mask key count");
        int prior = 0;
        for (auto value : keys) {
            auto k = value.toObject();
            int t = k["percent"].toInt(-1);
            auto points = k["points"].toArray();
            check(t > prior && t <= 100 && points.size() == style.polygon.size(),
                  "Invalid mask key time or vertex count");
            QPolygonF poly;
            for (auto item : points) {
                auto pair = item.toArray();
                check(pair.size() == 2, "Invalid mask coordinates");
                poly << QPointF(pair[0].toDouble(-1), pair[1].toDouble(-1));
            }
            style.maskKeys.insert(t, poly);
            prior = t;
        }
    }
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
    writeFile(path, QJsonDocument(Obj{{"omegaAppearance", usesDetails()           ? 6
                                                          : usesCurves()          ? 5
                                                          : !extraMasks.empty()   ? 4
                                                          : newMatte()            ? 3
                                                          : animatedMaskOrSpill() ? 2
                                                                                  : 1},
                                      {"appearance", json()}})
                        .toJson(QJsonDocument::Compact));
}
VideoStyle VideoStyle::loadPreset(const QString &path) {
    auto obj = QJsonDocument::fromJson(readFile(path, 1048576)).object();
    int version = obj["omegaAppearance"].toInt();
    check((version >= 1 && version <= 6) && obj["appearance"].isObject(), "Invalid appearance preset");
    return parse(obj["appearance"].toObject(), version + 11);
}
Obj Project::json(QString root) const {
    auto ref = [&](QString f) { return root.isEmpty() ? f : QDir(root).relativeFilePath(f); };
    Arr a;
    Obj rs;
    bool graded = false, volume = false;
    for (auto &s : scenes) {
        Arr layers;
        for (auto &l : s.overlays)
            layers.append(ref(l));
        Obj item{{"id", s.id},        {"uri", ref(s.file)},     {"sha256", s.hash},
                 {"fit", s.fit},      {"exposure", s.exposure}, {"warmth", s.warmth},
                 {"overlays", layers}};
        if (s.contrast != 1 || s.saturation != 1 || s.gamma != 1) {
            graded = true;
            item["grade"] =
                Obj{{"contrast", s.contrast}, {"saturation", s.saturation}, {"gamma", s.gamma}};
        }
        Arr surfaces;
        bool transformed = false;
        for (int k = 0; k < s.overlays.size(); k++) {
            Arr values;
            for (double v : s.planes.at(k).v)
                values.append(v);
            surfaces.append(values);
            transformed |= s.planes.at(k) != Plane{};
        }
        if (transformed) {
            item["planes"] = surfaces;
            volume = true;
        }
        a.append(item);
    }
    bool cinema = fps == 60 || !secondRoute.isEmpty();
    bool spatial = false;
    bool ramped = false;
    bool extended = false;
    for (auto i = routes.begin(); i != routes.end(); ++i) {
        Arr list;
        for (auto &p : i.value()) {
            Arr m;
            for (auto v : p.mask)
                m.append(Arr{v.x(), v.y()});
            Arr keys;
            for (auto &k : p.keys) {
                Arr key{k.at, k.dx, k.dy, k.stops, k.angle};
                if (k.in != CameraKey{}.in || k.out != CameraKey{}.out) {
                    spatial = true;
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
                     {"mask", m}};
            if (!p.quad.isEmpty()) {
                Arr points;
                for (auto pt : p.quad)
                    points.append(Arr{pt.x(), pt.y()});
                item["quad"] = points;
                extended = true;
            }
            if (p.seam != std::array<double, 3>{}) {
                item["seamStops"] = Arr{p.seam[0], p.seam[1], p.seam[2]};
                extended = true;
            }
            if (p.ramp) {
                item["ramp"] = p.ramp;
                ramped = true;
            }
            if (p.flight != Flight{}) {
                cinema = true;
                auto curve = [](const Flight::Path &path) {
                    Arr a;
                    for (auto it = path.begin(); it != path.end(); ++it)
                        a.append(Arr{it.key(), it.value()[0], it.value()[1], it.value()[2]});
                    return a;
                };
                Arr fx;
                for (double d : p.flight.fx)
                    fx.append(d);
                item["flight"] =
                    Obj{{"eye", curve(p.flight.eye)}, {"aim", curve(p.flight.aim)}, {"effects", fx}};
                if (p.flight.curve || p.flight.autofocus || p.flight.dollyZoom) {
                    volume = true;
                    item["tracking"] = Arr{p.flight.curve, p.flight.autofocus, p.flight.dollyZoom};
                }
            }
            if (p.rig != Rig{}) {
                Arr lens;
                for (double d : p.rig.v)
                    lens.append(d);
                item["rig"] = lens;
                spatial = true;
            }
            if (!p.portals.isEmpty()) {
                Arr choices;
                for (auto &v : p.portals)
                    choices.append(Arr{v.scene, v.x, v.y, v.r});
                item["portals"] = choices;
                spatial = true;
            }
            list.append(item);
        }
        rs[i.key()] = list;
    }
    Arr titles;
    bool animated = false;
    for (const auto &c : captions) {
        Obj title{
            {"first", c.first}, {"last", c.last}, {"text", c.text}, {"height", c.height}, {"y", c.y}};
        if (c.effect != "Static") {
            title["effect"] = c.effect;
            animated = true;
        }
        titles.append(title);
    }
    Obj sound;
    if (!audio.file.isEmpty())
        sound = {{"uri", ref(audio.file)}, {"sha256", audio.hash}, {"trim", audio.trim},
                 {"delay", audio.delay},   {"gain", audio.gain},   {"fade", audio.fade}};
    if (!backing.file.isEmpty())
        sound["second"] =
            Obj{{"uri", ref(backing.file)}, {"sha256", backing.hash}, {"trim", backing.trim},
                {"delay", backing.delay},   {"gain", backing.gain},   {"fade", backing.fade}};
    bool keyed =
        std::any_of(clips.cbegin(), clips.cend(), [](const auto &v) { return !v.motion.empty(); });
    bool detailed = false, bezier = false, stacked = false, advanced = false, maskEffects = false,
         matte = false;
    for (const auto &v : clips) {
        detailed |= v.style.usesDetails();
        bezier |= v.style.usesCurves();
        stacked |= !v.style.extraMasks.empty();
        matte |= v.style.newMatte();
        maskEffects |= v.style.animatedMaskOrSpill();
        advanced |= v.style.advanced();
        for (const auto &k : v.motion)
            advanced |= k.spin != 0;
    }
    bool curves = false;
    for (const auto &v : clips)
        for (const auto &k : v.motion)
            curves |= k.curve != "Smooth";
    bool styled = std::any_of(clips.cbegin(), clips.cend(),
                              [](const auto &v) { return v.style != VideoStyle{}; });
    bool layered =
        styled || keyed || clips.size() > 1 || (!clips.empty() && clips.first().effect != "Cut");
    Obj result{{"schemaVersion", detailed                    ? 17
                                 : bezier                    ? 16
                                 : stacked                   ? 15
                                 : matte                     ? 14
                                 : maskEffects               ? 13
                                 : advanced                  ? 12
                                 : styled                    ? 11
                                 : curves                    ? 10
                                 : keyed                     ? 9
                                 : layered                   ? 8
                                 : shutter || !clips.empty() ? 7
                                 : !backing.file.isEmpty()   ? 6
                                 : graded                    ? 5
                                 : animated                  ? 4
                                 : extended                  ? 3
                                                             : 2},
               {"captions", titles},
               {"audio", sound},
               {"id", id},
               {"width", w},
               {"height", h},
               {"fps", fps},
               {"seconds", seconds},
               {"active", active},
               {"mode", mode},
               {"scenes", a},
               {"routes", rs}};
    if (endless != EndlessCamera{}) {
        result["schemaVersion"] = 18;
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
    if (ramped)
        result["schemaVersion"] = 19;
    if (spatial)
        result["schemaVersion"] = 20;
    if (shutter)
        result["shutter"] = shutter;
    // The scalar video field is valid only in schema 7, even for a single cut.
    if (!clips.empty() && (cinema || volume || result["schemaVersion"].toInt() >= 8))
        layered = true;
    Arr layers;
    for (const auto &video : clips) {
        Obj clip{{"uri", ref(video.file)}, {"sha256", video.hash}, {"first", video.first},
                 {"last", video.last},     {"trim", video.trim},   {"x", video.x},
                 {"y", video.y},           {"scale", video.scale}, {"opacity", video.opacity}};
        if (layered) {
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
            const auto &a = video.style;
            if (a != VideoStyle{})
                clip["appearance"] = a.json();
            layers.append(clip);
        } else
            result["video"] = clip;
    }
    if (layered)
        result["clips"] = layers;
    if (cinema)
        result["schemaVersion"] = 21;
    if (volume)
        result["schemaVersion"] = 22;
    if (!secondRoute.isEmpty())
        result["secondRoute"] = secondRoute;
    return result;
}
void Project::validate() const {
    for (auto &sc : scenes)
        for (auto &plane : sc.planes)
            for (double value : plane.v)
                check(qAbs(value) <= 1, "Plane control out of range");
    check(secondRoute.isEmpty() || routes.contains(secondRoute), "Missing second camera route");
    check(shutter == 0 || shutter == 90 || shutter == 180 || shutter == 360,
          "Unsupported shutter angle");
    check(!id.isEmpty() && w >= 64 && w <= 3840 && h >= 64 && h <= 3840 && w * h <= 8294400 &&
              (fps == 24 || fps == 25 || fps == 30 || fps == 60) && seconds >= 1 && seconds <= 3600,
          "Invalid canvas or timing");
    check(clips.size() <= VideoLayer::limit, "Use up to four video layers");
    for (const auto &video : clips) {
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
                  video.first >= 0 && video.last > video.first && video.last <= count() &&
                  video.last - video.first <= fps * 30 && video.trim >= 0 && video.trim <= 86400 &&
                  video.scale >= .05 && video.scale <= 1 && video.x >= 0 && video.x <= 1 &&
                  video.y >= 0 && video.y <= 1 && video.opacity >= 0 && video.opacity <= 1 &&
                  QRegularExpression("^[a-f0-9]{64}$").match(video.hash).hasMatch(),
              "Invalid video layer or timing (maximum 30 seconds)");
    }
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
    for (auto &c : captions)
        check(Caption::effects().contains(c.effect) && c.first >= 0 && c.last > c.first &&
                  c.last <= count() && !c.text.trimmed().isEmpty() && c.text.size() <= 2048 &&
                  c.height >= .015 && c.height <= .18 && c.y >= .1 && c.y <= .9,
              "Caption outside project or invalid text settings");
    check(backing.file.isEmpty() || !audio.file.isEmpty(), "Second track needs a first track");
    for (const auto &audio : {this->audio, backing})
        if (!audio.file.isEmpty())
            check(audio.file.endsWith(".wav", Qt::CaseInsensitive) && audio.trim >= 0 &&
                      audio.trim <= 86400 && audio.delay >= 0 && audio.delay < seconds &&
                      audio.fade >= 0 && 2 * audio.fade <= seconds - audio.delay && audio.gain >= -60 &&
                      audio.gain <= 12,
                  "Invalid WAV timing or gain");
    for (auto &s : scenes)
        check(!s.id.isEmpty() && !s.file.isEmpty() && s.overlays.size() <= 8 &&
                  std::abs(s.exposure) <= 4 && std::abs(s.warmth) <= 1 && s.contrast >= 0 &&
                  s.contrast <= 2 && s.saturation >= 0 && s.saturation <= 2 && s.gamma >= .25 &&
                  s.gamma <= 4,
              "Invalid scene");
    for (auto &list : routes) {
        check(!list.empty() && list.size() <= 4096, "Route needs 1–4096 scenes");
        for (auto &p : list) {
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
            for (auto &v : p.portals)
                check(scenes.contains(v.scene) && v.x >= 0 && v.y >= 0 && v.r >= .005 && v.r <= .95 &&
                          v.x + v.r <= 1.0000001 && v.y + v.r <= 1.0000001,
                      "Invalid side portal");
            double last = 0;
            check(p.keys.size() <= 128, "Too many camera keys");
            for (auto &k : p.keys) {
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
    }
}
static QString canonical(QString path) {
    return QFileInfo(path).isDir() ? path + "/project.json" : path;
}
Project Project::read(QString path) {
    path = canonical(path);
    return parse(QJsonDocument::fromJson(readFile(path)).object(), QFileInfo(path).absoluteDir());
}
Project Project::parse(const Obj &o, QDir d) {
    int schema = o["schemaVersion"].toInt();
    check(schema >= 1 && schema <= 22, "Unsupported project format");
    check(o["scenes"].isArray() && o["routes"].isObject(), "Expected scenes and routes");
    if (schema >= 2)
        check(o["captions"].isArray() && o["audio"].isObject(), "Malformed project tracks");
    Project p;
    p.routes.clear();
    if (o.contains("secondRoute")) {
        check(schema >= 21 && o["secondRoute"].isString(), "Invalid second route");
        p.secondRoute = o["secondRoute"].toString();
    }
    p.id = o["id"].toString();
    p.active = o["active"].toString();
    p.mode = o["mode"].toString();
    if (o.contains("endless")) {
        auto a = o["endless"].toObject();
        auto depths = a["depth"].toArray();
        check(schema >= 18 && a["outward"].isBool() && depths.size() == 8,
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
        check(schema >= 7, "Motion blur requires schema 7 or newer");
        p.shutter = o["shutter"].toInt(-1);
    }
    if (o.contains("video") || o.contains("clips")) {
        const bool layered = o.contains("clips");
        check(layered ? (schema >= 8 && !o.contains("video") && o["clips"].isArray()) : schema == 7,
              "Invalid video schema");
        auto layers = layered ? o["clips"].toArray() : Arr{o["video"]};
        check(!layers.isEmpty() && layers.size() <= VideoLayer::limit,
              "Expected one to four video layers");
        for (const auto &entry : layers) {
            auto v = entry.toObject();
            check(!v["uri"].toString().isEmpty(), "Missing video path");
            check(layered || (!v.contains("effect") && !v.contains("transitionFrames")),
                  "Clip transitions require schema 8");
            p.clips.append(VideoLayer{QDir::cleanPath(d.absoluteFilePath(v["uri"].toString())),
                                      v["sha256"].toString(), v["first"].toInt(-1), v["last"].toInt(-1),
                                      v["trim"].toDouble(-1), v["x"].toDouble(-1), v["y"].toDouble(-1),
                                      v["scale"].toDouble(-1), v["opacity"].toDouble(-1),
                                      layered ? v["effect"].toString() : QString("Cut"),
                                      layered ? v["transitionFrames"].toInt(-1) : 0});
            if (v.contains("appearance")) {
                check(schema >= 11 && v["appearance"].isObject(),
                      "Video appearance requires schema 11");
                p.clips.last().style = VideoStyle::parse(v["appearance"].toObject(), schema);
            }
            if (v.contains("motion")) {
                auto keys = v["motion"].toArray();
                check(schema >= 9 && !keys.empty() && keys.size() <= 100, "Invalid video motion track");
                for (auto item : keys) {
                    auto k = item.toObject();
                    check(!k.contains("spin") || (schema >= 12 && k["spin"].isDouble()),
                          "Rotation keys require schema 12");
                    check(schema >= 10 || !k.contains("curve"), "Video easing requires schema 10");
                    p.clips.last().motion.append(
                        VideoKey{k["percent"].toInt(-1), k["x"].toDouble(-1), k["y"].toDouble(-1),
                                 k["scale"].toDouble(-1), k["opacity"].toDouble(-1),
                                 k.contains("curve") ? k["curve"].toString() : QString("Smooth"),
                                 k["spin"].toDouble()});
                }
            }
        }
    }
    for (auto title : o["captions"].toArray()) {
        auto c = title.toObject();
        check(!c.contains("effect") || (schema >= 4 && c["effect"].isString()),
              "Invalid caption effect");
        p.captions.append({c["first"].toInt(-1), c["last"].toInt(-1), c["text"].toString(),
                           c["height"].toDouble(), c["y"].toDouble(), c["effect"].toString("Static")});
    }
    auto sound = o["audio"].toObject();
    if (!sound.empty()) {
        auto parseTrack = [&](const Obj &sound) -> Audio {
            check(!sound["uri"].toString().isEmpty(), "Missing WAV path");
            return {QDir::cleanPath(d.absoluteFilePath(sound["uri"].toString())),
                    sound["sha256"].toString(),
                    sound["trim"].toDouble(),
                    sound["delay"].toDouble(),
                    sound["gain"].toDouble(),
                    sound["fade"].toDouble()};
        };
        p.audio = parseTrack(sound);
        if (sound.contains("second")) {
            check(schema >= 6 && sound["second"].isObject(), "Invalid second track");
            p.backing = parseTrack(sound["second"].toObject());
        }
    }
    for (auto entry : o["scenes"].toArray()) {
        auto v = entry.toObject();
        Scene s;
        s.id = v["id"].toString();
        check(!p.scenes.contains(s.id) && !v["uri"].toString().isEmpty(),
              "Duplicate or incomplete scene");
        s.file = QDir::cleanPath(d.absoluteFilePath(v["uri"].toString()));
        s.hash = v["sha256"].toString();
        s.fit = v["fit"].toBool();
        s.exposure = v["exposure"].toDouble();
        s.warmth = v["warmth"].toDouble();
        if (v.contains("grade")) {
            check(schema >= 5 && v["grade"].isObject(), "Invalid grade format");
            auto grade = v["grade"].toObject();
            s.contrast = grade["contrast"].toDouble(-1);
            s.saturation = grade["saturation"].toDouble(-1);
            s.gamma = grade["gamma"].toDouble(-1);
        }
        for (auto layer : v["overlays"].toArray())
            s.overlays << QDir::cleanPath(d.absoluteFilePath(layer.toString()));
        if (v.contains("planes")) {
            auto surfaces = v["planes"].toArray();
            check(schema >= 22 && v["planes"].isArray() && surfaces.size() == s.overlays.size() &&
                      surfaces.size() <= 8,
                  "Invalid plane count");
            for (int k = 0; k < surfaces.size(); k++) {
                auto values = surfaces[k].toArray();
                check(values.size() == Plane::Count + 9, "Invalid depth mesh");
                for (int n = 0; n < values.size(); n++)
                    s.planes[k].v[n] = values[n].toDouble(2);
            }
        }
        p.scenes[s.id] = s;
    }
    auto rs = o["routes"].toObject();
    for (auto it = rs.begin(); it != rs.end(); ++it) {
        auto &list = p.routes[it.key()];
        for (auto e : it.value().toArray()) {
            auto v = e.toObject();
            Step t;
            t.scene = v["scene"].toString();
            t.x = v["x"].toDouble(-1);
            t.y = v["y"].toDouble(-1);
            t.r = v["scale"].toDouble();
            if (v.contains("ramp")) {
                check(schema >= 19 && v["ramp"].isDouble(), "Invalid speed ramp");
                t.ramp = v["ramp"].toDouble();
            }
            if (v.contains("tracking")) {
                auto a = v["tracking"].toArray();
                check(schema >= 22 && a.size() == 3 && a[1].isBool() && a[2].isBool(),
                      "Invalid tracking");
                t.flight.curve = a[0].toDouble(-1);
                t.flight.autofocus = a[1].toBool();
                t.flight.dollyZoom = a[2].toBool();
            }
            if (v.contains("flight")) {
                auto obj = v["flight"].toObject();
                auto fx = obj["effects"].toArray();
                check(schema >= 21 && fx.size() == Flight::Count, "Invalid camera effects");
                for (int j = 0; j < Flight::Count; j++)
                    t.flight.fx[j] = fx[j].toDouble(2);
                auto readPath = [&](QString name, Flight::Path &path) {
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
                check(schema >= 20 && values.size() == Rig::Count, "Invalid camera rig");
                for (int j = 0; j < Rig::Count; j++)
                    t.rig.v[j] = values[j].toDouble(2);
            }
            if (v.contains("portals")) {
                check(schema >= 20 && v["portals"].isArray(), "Invalid portal list");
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
                check(schema >= 3 && q.size() == 4, "Invalid perspective data");
                for (auto pt : q) {
                    auto xy = pt.toArray();
                    check(xy.size() == 2 && xy[0].isDouble() && xy[1].isDouble(),
                          "Invalid portal point");
                    t.quad << QPointF(xy[0].toDouble(), xy[1].toDouble());
                }
            }
            if (v.contains("seamStops")) {
                auto gains = v["seamStops"].toArray();
                check(schema >= 3 && gains.size() == 3, "Invalid seam data");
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
            if (schema >= 2)
                check(v["keys"].isArray(), "Missing key array");
            for (auto entry : v["keys"].toArray()) {
                auto a = entry.toArray();
                check(a.size() == 5 || (schema >= 20 && a.size() == 13), "Invalid key data");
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
            list << t;
        }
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
        if (version >= 1 &&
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
    json["schemaVersion"] = qMax(4, json.value("schemaVersion").toInt());
    for (auto field : {"width", "height", "fps", "seconds", "mode", "captions"})
        json[field] = spec[field];
    if (spec.contains("endless")) {
        json["endless"] = spec["endless"];
        json["schemaVersion"] = qMax(18, json["schemaVersion"].toInt());
    } else
        json.remove("endless");
    Arr entries;
    for (int i = 0; i < steps.size(); i++) {
        auto move = moves.at(i).toObject();
        if (move.contains("ramp"))
            json["schemaVersion"] = qMax(19, json["schemaVersion"].toInt());
        if (move.contains("rig"))
            json["schemaVersion"] = qMax(20, json["schemaVersion"].toInt());
        for (auto val : move["keys"].toArray())
            if (val.toArray().size() == 13)
                json["schemaVersion"] = qMax(20, json["schemaVersion"].toInt());
        if (move.contains("flight") || json["fps"].toInt() == 60)
            json["schemaVersion"] = qMax(21, json["schemaVersion"].toInt());
        if (move.contains("tracking"))
            json["schemaVersion"] = 22;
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
