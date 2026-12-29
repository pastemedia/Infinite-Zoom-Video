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
Obj Project::json(QString root) const {
    auto ref = [&](QString f) { return root.isEmpty() ? f : QDir(root).relativeFilePath(f); };
    Arr a;
    Obj rs;
    for (auto &s : scenes) {
        Arr layers;
        for (auto &l : s.overlays)
            layers.append(ref(l));
        a.append(Obj{{"id", s.id},
                     {"uri", ref(s.file)},
                     {"sha256", s.hash},
                     {"fit", s.fit},
                     {"exposure", s.exposure},
                     {"warmth", s.warmth},
                     {"overlays", layers}});
    }
    for (auto i = routes.begin(); i != routes.end(); ++i) {
        Arr list;
        for (auto &p : i.value()) {
            Arr m;
            for (auto v : p.mask)
                m.append(Arr{v.x(), v.y()});
            list.append(Obj{{"scene", p.scene},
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
                            {"mask", m}});
        }
        rs[i.key()] = list;
    }
    return {{"schemaVersion", 1}, {"id", id},         {"width", w},   {"height", h}, {"fps", fps},
            {"seconds", seconds}, {"active", active}, {"mode", mode}, {"scenes", a}, {"routes", rs}};
}
void Project::validate() const {
    check(!id.isEmpty() && w >= 64 && w <= 3840 && h >= 64 && h <= 3840 && w * h <= 8294400 &&
              (fps == 24 || fps == 25 || fps == 30) && seconds >= 1 && seconds <= 3600,
          "Invalid canvas or timing");
    check(QStringList{"Forward", "Reverse", "Ping-pong", "Loop"}.contains(mode) &&
              routes.contains(active) && routes.size() <= 128 && scenes.size() <= 4096,
          "Invalid route settings");
    for (auto &s : scenes)
        check(!s.id.isEmpty() && !s.file.isEmpty() && s.overlays.size() <= 8 &&
                  std::abs(s.exposure) <= 4 && std::abs(s.warmth) <= 1,
              "Invalid scene");
    for (auto &list : routes) {
        check(!list.empty() && list.size() <= 4096, "Route needs 1–4096 scenes");
        for (auto &p : list) {
            check(scenes.contains(p.scene) && p.r >= .005 && p.r <= .95 && p.x >= 0 && p.y >= 0 &&
                      p.x + p.r <= 1.00000001 && p.y + p.r <= 1.00000001,
                  "Invalid portal or missing scene");
            check(p.weight >= 0 && p.weight <= 10000 && p.hold >= 0 && p.hold <= 3600 &&
                      std::abs(p.panX) <= .5 && std::abs(p.panY) <= .5 && std::abs(p.rotation) <= 180 &&
                      p.feather >= 0 && p.feather <= 256 &&
                      QStringList{"Hard", "Feather", "Dissolve"}.contains(p.transition),
                  "Invalid transition");
            check(p.mask.empty() ||
                      (p.mask.size() >= 3 && p.mask.size() <= 64 && p.mask.boundingRect().isValid() &&
                       p.mask.containsPoint({.5, .5}, Qt::OddEvenFill)),
                  "Invalid polygon");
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
    auto o = QJsonDocument::fromJson(readFile(path)).object();
    check(o["schemaVersion"].toInt() == 1, "Unsupported project format");
    QDir d = QFileInfo(path).absoluteDir();
    Project p;
    p.routes.clear();
    p.id = o["id"].toString();
    p.active = o["active"].toString();
    p.mode = o["mode"].toString();
    p.w = o["width"].toInt();
    p.h = o["height"].toInt();
    p.seconds = o["seconds"].toInt();
    p.fps = o["fps"].toInt();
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
        for (auto layer : v["overlays"].toArray())
            s.overlays << QDir::cleanPath(d.absoluteFilePath(layer.toString()));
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
            t.weight = v["weight"].toDouble();
            t.hold = v["hold"].toDouble();
            t.rotation = v["rotation"].toDouble();
            t.panX = v["panX"].toDouble();
            t.panY = v["panY"].toDouble();
            t.feather = v["feather"].toDouble();
            t.transition = v["transition"].toString();
            for (auto point : v["mask"].toArray()) {
                auto a = point.toArray();
                t.mask << QPointF(a.at(0).toDouble(-1), a.at(1).toDouble(-1));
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
    if (QFile::exists(path))
        writeFile(path + ".bak", readFile(path));
    writeFile(path, QJsonDocument(json(dir)).toJson());
}
} // namespace oz
