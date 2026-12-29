#pragma once
#include <QColorSpace>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QtCore>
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
struct Scene {
    QString id = uuid(), file, hash;
    bool fit = false;
    double exposure = 0, warmth = 0;
    QStringList overlays;
};
struct Step {
    QString scene;
    double x = .33, y = .33, r = .34, weight = 0, hold = 0, rotation = 0, feather = 0;
    double panX = 0, panY = 0;
    QString transition = "Hard";
    QPolygonF mask;
};
struct Project {
    QString id = uuid(), active = "main", mode = "Forward";
    int w = 1920, h = 1080, fps = 30, seconds = 30;
    QMap<QString, Scene> scenes;
    QMap<QString, QList<Step>> routes{{"main", {}}};
    QList<Step> &steps() { return routes[active]; }
    int count() const { return seconds * fps; }
    Obj json(QString root = {}) const;
    static Project read(QString path);
    void save(QString path) const;
    void validate() const;
};
struct Pose {
    int index;
    double u;
};
struct Route {
    QList<Step> steps;
    QList<double> ends, moves, distances, tangents;
    QString mode;
    int frames;
    explicit Route(const Project &);
    Pose at(double frame) const;
};
QTransform placement(const Step &, QSize);
QTransform camera(const Step &, QSize, double);
QString digest(QString);
void writeFile(QString, QByteArray);
QByteArray readFile(QString, qint64 limit = 16777216);
Scene importAsset(QString);
void bundle(Project, QString);
void unpack(QString, QString);
class Renderer {
    struct Pyramid {
        QString path;
        QList<QSize> sizes;
    };
    QTemporaryDir scratch;
    QMap<QString, Pyramid> pyramids;
    QCache<QString, QImage> cache{128 * 1024};
    QMap<QString, QByteArray> vectors;
    void drawAsset(QPainter &, QString, bool);

  public:
    QImage frame(const Project &, const Route &, double, QSize);
    QImage thumb(QString, QSize);
};
int cli(QStringList);
} // namespace oz
