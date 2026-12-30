#include "cinematic.h"
#include "controls.h"
#include "core/automation.h"
#include "core/recipe.h"
#include "core/studio.h"
#include "exportprofile.h"
#include "framecache.h"
#include "imagepipe.h"
#include "junction.h"
#include "matte.h"
#include "narration.h"
#include "perspective.h"
#include "portals.h"
#include <QActionGroup>
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QThreadPool>
#include <QToolBar>
#include <QTreeWidget>
#include <QtOpenGLWidgets/QOpenGLWidget>
namespace oz {
const QString filters = "Artwork (*.png *.jpg *.jpeg *.webp *.svg)";
class GLPreview final : public QOpenGLWidget {
  public:
    explicit GLPreview(QWidget *owner) : QOpenGLWidget(owner) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
    }
    std::function<void(QPainter &)> draw;
    void paintGL() override {
        QPainter painter(this);
        draw(painter);
    }
};
class Canvas : public QWidget {
  public:
    QImage image;
    bool noMatch = false;
    int layer = -1;
    QSize media;
    VideoStyle appearance;
    VideoKey pose{}, startPose{};
    QPointF press;
    bool dragging = false, scaling = false;
    std::function<void(int, VideoKey)> place;
    QRectF videoBox() const {
        QRectF a = area();
        QSizeF s = QSizeF(media).scaled(a.size(), Qt::KeepAspectRatio) * pose.scale;
        QRectF r(QPointF(), appearance.crop(s).size());
        r.moveCenter(a.topLeft() + QPointF(a.width() * pose.x, a.height() * pose.y));
        return r;
    }
    void deselect() {
        layer = -1;
        dragging = false;
        redraw();
    }
    QList<Caption> captions;
    int captionFrame = 0, captionRate = 30;
    QSize aspect{16, 9};
    Step portal, original;
    bool editing = false, resizeMode = false;
    QPointF origin;
    int vertex = -1;
    bool safe = false;
    QPointF vertexPoint(int j) const {
        auto pt = portal.mask[j];
        if (!portal.quad.isEmpty())
            return projection().map(pt);
        return box().topLeft() + QPointF(pt.x() * box().width(), pt.y() * box().height());
    }
    QPointF normalized(QPointF pt) const {
        if (!portal.quad.isEmpty()) {
            auto uv = projection().inverted().map(pt);
            return {qBound(0., uv.x(), 1.), qBound(0., uv.y(), 1.)};
        }
        auto v = pt - box().topLeft();
        return {qBound(0., v.x() / box().width(), 1.), qBound(0., v.y() / box().height(), 1.)};
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (layer >= 0 && e->key() == Qt::Key_Escape) {
            deselect();
            return;
        }
        if (editing && portal.quad.isEmpty() && e->key() >= Qt::Key_Left && e->key() <= Qt::Key_Down) {
            double amount = e->modifiers().testFlag(Qt::ShiftModifier) ? 10 : 1;
            auto next = portal;
            next.x = qBound(0.,
                            next.x + ((e->key() == Qt::Key_Right) - (e->key() == Qt::Key_Left)) *
                                         amount / aspect.width(),
                            1 - next.r);
            next.y = qBound(0.,
                            next.y + ((e->key() == Qt::Key_Down) - (e->key() == Qt::Key_Up)) * amount /
                                         aspect.height(),
                            1 - next.r);
            commit(next);
            return;
        }
        QWidget::keyPressEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (!editing || portal.mask.isEmpty() || portal.mask.size() >= 64 ||
            !box().contains(e->position()))
            return;
        int closest = 0;
        double best = 1e9;
        for (int j = 0; j < portal.mask.size(); ++j) {
            auto a = vertexPoint(j), v = vertexPoint((j + 1) % portal.mask.size()) - a;
            double len = QPointF::dotProduct(v, v);
            if (!len)
                continue;
            auto dist = QLineF(e->position(),
                               a + v * qBound(0., QPointF::dotProduct(e->position() - a, v) / len, 1.))
                            .length();
            if (dist < best) {
                best = dist;
                closest = j;
            }
        }
        auto next = portal;
        next.mask.insert(closest + 1, normalized(e->position()));
        commit(next);
    }
    std::function<void(Step)> commit;
    QRectF area() const {
        QSize s = aspect.scaled(size() - QSize(36, 36), Qt::KeepAspectRatio);
        return QRectF((width() - s.width()) * .5, (height() - s.height()) * .5, s.width(), s.height());
    }
    QTransform projection() const {
        auto a = area();
        return placement(portal, {1, 1}) * QTransform::fromScale(a.width(), a.height()) *
               QTransform::fromTranslate(a.x(), a.y());
    }
    QRectF box() const {
        if (!portal.quad.isEmpty())
            return projection().mapRect(QRectF(0, 0, 1, 1));
        auto a = area();
        return QRectF(a.x() + portal.x * a.width(), a.y() + portal.y * a.height(), portal.r * a.width(),
                      portal.r * a.height());
    }
    GLPreview *surface = nullptr;
    bool accelerate(bool enable) {
        if (!enable) {
            delete surface;
            surface = nullptr;
            update();
            return true;
        }
        if (surface)
            return true;
        if (QGuiApplication::platformName() == "offscreen" ||
            QGuiApplication::platformName() == "minimal")
            return false;
        QOpenGLContext probe;
        if (!probe.create() || !probe.isValid())
            return false;
        surface = new GLPreview(this);
        surface->draw = [this](QPainter &p) { draw(p); };
        surface->setGeometry(rect());
        surface->show();
        surface->makeCurrent();
        bool ok = surface->isValid() && QOpenGLContext::currentContext() == surface->context();
        surface->doneCurrent();
        if (!ok)
            accelerate(false);
        return ok;
    }
    void redraw() {
        if (surface && !surface->isValid())
            accelerate(false);
        if (surface)
            surface->update();
        else
            update();
    }
    void resizeEvent(QResizeEvent *e) override {
        QWidget::resizeEvent(e);
        if (surface)
            surface->setGeometry(rect());
    }
    void paintEvent(QPaintEvent *) override {
        if (surface)
            return;
        QPainter p(this);
        draw(p);
    }
    void draw(QPainter &p) {
        p.fillRect(rect(), QColor("#0d1015"));
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        auto a = area();
        if (image.isNull()) {
            p.setPen(QColor("#acb9c7"));
            p.drawText(rect(), Qt::AlignCenter,
                       noMatch ? "No matching scene. Clear the search to continue."
                               : "Loading preview…");
            return;
        }
        p.drawImage(a, image);
        if (!captions.empty() && !a.isEmpty()) {
            p.save();
            p.setClipRect(a);
            p.translate(a.topLeft());
            p.scale(a.width() / image.width(), a.height() / image.height());
            paintCaptions(p, image.size(), captions, captionRate, captionFrame);
            p.restore();
        }
        if (layer >= 0 && !media.isEmpty()) {
            auto b = videoBox();
            p.save();
            p.setPen(QPen(QColor("#6fffd2"), 2));
            auto transform = appearance.transform(b.center());
            p.drawPath(transform.map(appearance.outline(b)));
            if (appearance.mask != "None") {
                p.setPen(QPen(QColor("#6fffd2"), 1, Qt::DashLine));
                p.drawPolygon(transform.map(QPolygonF(b)));
                p.setPen(QColor("#6fffd2"));
            }
            for (auto c : {b.topLeft(), b.topRight(), b.bottomLeft(), b.bottomRight()})
                p.fillRect(QRectF(transform.map(c) - QPointF(5, 5), QSizeF(10, 10)), QColor("#6fffd2"));
            b = transform.mapRect(b);
            auto label = QString("V%1   ·   %2%   ·   Fit %3%")
                             .arg(layer + 1)
                             .arg(pose.percent)
                             .arg(qRound(100 * pose.scale));
            QRectF tag(qBound(0., b.left(), qMax(0., width() - 190.)), qMax(0., b.top() - 27), 190, 22);
            p.fillRect(tag, QColor("#112831"));
            p.drawText(tag, Qt::AlignCenter, label);
            p.restore();
        }
        if (safe) {
            p.setPen(QPen(QColor(255, 255, 255, 170), 1, Qt::DashLine));
            p.drawRect(
                a.adjusted(a.width() * .05, a.height() * .05, -a.width() * .05, -a.height() * .05));
        }
        if (hasFocus()) {
            p.setPen(QPen(QColor("#88dacf"), 1));
            p.drawRect(rect().adjusted(1, 1, -1, -1));
        }
        if (editing) {
            auto b = box();
            p.setPen(QPen(QColor("#52e3cf"), 2));
            if (!portal.quad.isEmpty())
                p.drawPolygon(projection().map(QPolygonF(QRectF(0, 0, 1, 1))));
            else {
                p.drawRect(b);
                p.fillRect(QRectF(b.bottomRight() - QPointF(6, 6), QSizeF(12, 12)), QColor("#52e3cf"));
            }
            p.fillRect(QRectF(b.left() - 1, b.top() - 22, 76, 22), QColor("#52e3cf"));
            if (!portal.mask.empty()) {
                QPolygonF poly;
                for (int j = 0; j < portal.mask.size(); ++j)
                    poly << vertexPoint(j);
                p.setPen(QPen(QColor("#ffbe75"), 2));
                p.drawPolygon(poly);
                p.setBrush(QColor("#ffbe75"));
                for (auto v : poly)
                    p.drawEllipse(v, 5, 5);
            }
            p.setPen(Qt::black);
            p.drawText(QRectF(b.left(), b.top() - 22, 74, 22), Qt::AlignCenter, "PORTAL");
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (layer >= 0 && e->button() == Qt::LeftButton) {
            auto b = videoBox();
            press = e->position();
            scaling = false;
            for (auto c : {b.topLeft(), b.topRight(), b.bottomLeft(), b.bottomRight()})
                scaling |= QLineF(appearance.transform(b.center()).map(c), press).length() <= 10;
            if (!scaling && !b.contains(appearance.transform(b.center()).inverted().map(press))) {
                deselect();
                return;
            }
            setFocus();
            dragging = true;
            startPose = pose;
            return;
        }
        if (!editing)
            return;
        vertex = -1;
        for (int j = 0; j < portal.mask.size(); ++j)
            if (QLineF(e->position(), vertexPoint(j)).length() < 10) {
                if (e->button() == Qt::RightButton) {
                    auto next = portal;
                    if (next.mask.size() > 3)
                        next.mask.removeAt(j);
                    else
                        next.mask.clear();
                    commit(next);
                    return;
                }
                vertex = j;
                break;
            }
        if (e->button() != Qt::LeftButton)
            return;
        original = portal;
        if (!portal.quad.isEmpty())
            return;
        origin = e->position();
        resizeMode = !box().contains(origin) || QLineF(origin, box().bottomRight()).length() < 16;
        if (resizeMode && QLineF(origin, box().bottomRight()).length() >= 16) {
            auto a = area();
            original.x = qBound(0., (origin.x() - a.x()) / a.width(), .95);
            original.y = qBound(0., (origin.y() - a.y()) / a.height(), .95);
            original.r = .02;
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragging && !area().isEmpty()) {
            auto d = e->position() - press;
            auto c = videoBox().center();
            if (scaling)
                pose.scale = qBound(.05,
                                    startPose.scale * QLineF(c, e->position()).length() /
                                        qMax(1., QLineF(c, press).length()),
                                    1.);
            else {
                pose.x = qBound(0., startPose.x + d.x() / area().width(), 1.);
                pose.y = qBound(0., startPose.y + d.y() / area().height(), 1.);
            }
            redraw();
            return;
        }
        if (!editing)
            return;
        if (vertex >= 0 && vertex < portal.mask.size()) {
            portal.mask[vertex] = normalized(e->position());
            redraw();
            return;
        }
        if (!portal.quad.isEmpty())
            return;
        auto d = e->position() - origin;
        auto a = area();
        portal = original;
        if (resizeMode)
            portal.r = qBound(.005, original.r + d.x() / a.width(),
                              1 - std::max({.05, original.x, original.y}));
        else {
            portal.x = qBound(0., original.x + d.x() / a.width(), 1 - portal.r);
            portal.y = qBound(0., original.y + d.y() / a.height(), 1 - portal.r);
        }
        redraw();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (dragging && e->button() == Qt::LeftButton) {
            dragging = false;
            if (startPose.x != pose.x || startPose.y != pose.y || startPose.scale != pose.scale)
                place(layer, pose);
            return;
        }
        vertex = -1;
        if (editing && e->button() == Qt::LeftButton &&
            (portal.x != original.x || portal.y != original.y || portal.r != original.r ||
             portal.mask != original.mask))
            commit(portal);
    }
};
static QPolygonF shapeMask(const QString &choice, const QPolygonF &mask) {
    QPolygonF next;
    if (choice.startsWith("Smooth")) {
        check(mask.size() >= 3 && mask.size() <= 32, "Smoothing needs a polygon with 3–32 vertices.");
        for (int i = 0; i < mask.size(); ++i) {
            auto a = mask[i], b = mask[(i + 1) % mask.size()];
            next << a * .75 + b * .25 << a * .25 + b * .75;
        }
    } else if (choice.startsWith("Rounded")) {
        for (int corner = 0; corner < 4; corner++) {
            QPointF center(corner == 0 || corner == 3 ? .84 : .16, corner < 2 ? .84 : .16);
            for (int j = 0; j <= 5; ++j) {
                double angle = (corner + j / 5.) * 1.5707963267948966;
                next << center + QPointF(.16 * std::cos(angle), .16 * std::sin(angle));
            }
        }
    } else {
        int n = choice == "Ellipse" ? 32 : 6;
        for (int j = 0; j < n; ++j) {
            double angle = j * 6.283185307179586 / n;
            next << QPointF(.5 + .5 * std::cos(angle), .5 + .5 * std::sin(angle));
        }
    }
    return next;
}
class Ribbon : public QWidget {
  public:
    QList<double> ends;
    QStringList labels;
    QList<int> sceneRows;
    QListWidget *scenes = nullptr;
    std::function<void(int)> seek;
    double pos = 0;
    QList<VideoLayer> clips;
    std::function<void(int, int)> transition;
    std::function<void(int, int, int)> retimeKey;
    std::function<void(int, int)> selectLayer;
    int movingKey = -1;
    QList<QImage> posters;
    bool videoDrag = false;
    int videoTop = 53, laneHeight = 20;
    std::function<void(int, int, int, int)> moveClip;
    std::function<void(int)> editClip;
    std::function<void(QString, int)> addClip;
    int lane(double y) const { return y < videoTop ? -1 : int(y - videoTop) / laneHeight; }
    static QString dropped(const QMimeData *data) {
        auto urls = data->urls();
        if (urls.size() != 1 || !urls.first().isLocalFile())
            return {};
        auto file = urls.first().toLocalFile();
        return file.endsWith(".mp4", Qt::CaseInsensitive) || file.endsWith(".webm", Qt::CaseInsensitive)
                   ? file
                   : QString();
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (!ends.isEmpty() && clips.size() < VideoLayer::limit && !dropped(e->mimeData()).isEmpty()) {
            e->setDropAction(Qt::CopyAction);
            e->accept();
        }
    }
    void dropEvent(QDropEvent *e) override {
        auto file = dropped(e->mimeData());
        if (file.isEmpty() || !addClip || ends.empty() || clips.size() >= VideoLayer::limit)
            return;
        e->setDropAction(Qt::CopyAction);
        e->accept();
        addClip(file, qBound(0, qRound(e->position().x() * total / qMax(1, width())), total - 1));
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        int i = lane(e->position().y());
        if (i >= 0 && i < clips.size() && editClip) {
            drag = -1;
            videoDrag = false;
            editClip(i);
        }
    }
    int fps = 30;
    QList<double> markers;
    QList<QPair<double, double>> titles;
    int total = 1, drag = -1, handle = 0, anchor = 0;
    QPair<double, double> original;
    std::function<void(int, int, int)> retime;
    std::shared_ptr<const Narration> narration;
    Ribbon() {
        setAcceptDrops(true);
        setFixedHeight(60);
        setAccessibleName("Route timing and media tracks");
        setToolTip("Drop an MP4 or WebM here. Double-click a video lane to edit. Drag clips and "
                   "captions to move. Drag either end to trim. Hold Shift to snap to a "
                   "scene boundary or playhead. Drag gold tabs for transitions. Click a strip to "
                   "position a layer. Drag green diamonds to retime keys.");
    }
    void mousePressEvent(QMouseEvent *e) override {
        videoDrag = false;
        movingKey = -1;
        int i = lane(e->position().y());
        if (e->button() == Qt::LeftButton && i >= 0 && i < clips.size()) {
            const auto &v = clips[i];
            double x = e->position().x(), a = double(v.first) * width() / total,
                   b = double(v.last) * width() / total;
            if (e->position().y() - videoTop - i * laneHeight >= laneHeight - 10) {
                double nearest = 6;
                for (int j = 0; j < v.motion.size(); ++j) {
                    double px = (v.first + (v.last - v.first - 1) * v.motion[j].percent / 100.) *
                                width() / total;
                    if (qAbs(px - x) < nearest) {
                        movingKey = j;
                        nearest = qAbs(px - x);
                    }
                }
                if (movingKey >= 0) {
                    drag = i;
                    videoDrag = true;
                    return;
                }
            }
            if (x >= a - 2 && x <= b + 2) {
                drag = i;
                videoDrag = true;
                original = {double(v.first) / total, double(v.last) / total};
                anchor = qRound(x);
                double grip = qMin(7., (b - a) / 3);
                handle = x <= a + grip ? -1 : x >= b - grip ? 1 : 0;
                double fade = double(v.transitionFrames) * width() / total;
                if (fade > 0 && e->position().y() - videoTop - i * laneHeight < 9) {
                    if (qAbs(x - a - fade) <= 5)
                        handle = -2;
                    else if (qAbs(x - b + fade) <= 5)
                        handle = 2;
                }
                return;
            }
        }
        if (e->button() == Qt::LeftButton && e->position().y() >= 41 && e->position().y() <= 51) {
            double x = e->position().x();
            for (int i = int(titles.size()) - 1; i >= 0; --i) {
                auto [left, right] = titles[i];
                double a = left * width(), b = right * width();
                if (x < a - 2 || x > b + 2)
                    continue;
                drag = i;
                original = titles[i];
                anchor = qRound(x);
                double grip = qMin(6., (b - a) / 3);
                handle = x <= a + grip ? -1 : x >= b - grip ? 1 : 0;
                return;
            }
        }
        if (!ends.empty())
            seek(int(e->position().x()));
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag >= 0 && drag < (videoDrag ? clips.size() : titles.size())) {
            if (videoDrag && movingKey >= 0) {
                auto &v = clips[drag];
                auto &keys = v.motion;
                if (v.last - v.first > 1) {
                    int t = qRound(100 * (e->position().x() * total / width() - v.first) /
                                   (v.last - v.first - 1));
                    keys[movingKey].percent =
                        qBound(movingKey ? keys[movingKey - 1].percent + 1 : 1, t,
                               movingKey + 1 < keys.size() ? keys[movingKey + 1].percent - 1 : 100);
                    setToolTip(QString("Key %1%").arg(keys[movingKey].percent));
                    update();
                }
                return;
            }
            int first = qRound(original.first * total), last = qRound(original.second * total);
            if (videoDrag && qAbs(handle) == 2) {
                int cursor = qRound(e->position().x() * total / qMax(1, width()));
                auto &clip = clips[drag];
                clip.transitionFrames =
                    qBound(1, handle < 0 ? cursor - first : last - cursor, (last - first) / 2);
                setToolTip(QString("%1 · %2 frames").arg(clip.effect).arg(clip.transitionFrames));
                update();
                return;
            }
            int delta = qRound((e->position().x() - anchor) * total / qMax(1, width()));
            if (e->modifiers() & Qt::ShiftModifier) {
                int edge = handle > 0 ? last : first;
                int target = edge + delta;
                int snap = qRound(pos * total);
                for (double end : ends)
                    if (qAbs(qRound(end * total) - target) < qAbs(snap - target))
                        snap = qRound(end * total);
                if (qAbs(target) * double(width()) / total < 10)
                    snap = 0;
                if (qAbs(snap - target) * double(width()) / total <= 10)
                    delta = snap - edge;
            }
            if (handle < 0)
                first = qBound(0, first + delta, last - 1);
            else if (handle > 0)
                last = qBound(first + 1, last + delta, total);
            else {
                delta = qBound(-first, delta, total - last);
                first += delta;
                last += delta;
            }
            if (videoDrag) {
                clips[drag].first = first;
                clips[drag].last = last;
            } else
                titles[drag] = {double(first) / total, double(last) / total};
            setToolTip(QString("Frames %1–%2").arg(first).arg(last - 1));
            update();
            return;
        }
        if (e->buttons() & Qt::LeftButton && !ends.empty())
            seek(int(e->position().x()));
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton || drag < 0)
            return;
        int i = drag;
        drag = -1;
        if (videoDrag) {
            videoDrag = false;
            if (i < clips.size() && moveClip) {
                if (movingKey >= 0) {
                    int j = movingKey;
                    movingKey = -1;
                    retimeKey(i, j, clips[i].motion[j].percent);
                    return;
                }
                if (qAbs(handle) == 2 && transition) {
                    transition(i, clips[i].transitionFrames);
                    update();
                    return;
                }
                int first = clips[i].first, last = clips[i].last;
                if (first != qRound(original.first * total) || last != qRound(original.second * total))
                    moveClip(i, first, last, handle);
                else if (!handle)
                    selectLayer(i, -1);
            }
        } else if (i < titles.size() && titles[i] != original && retime)
            retime(i, qRound(titles[i].first * total), qRound(titles[i].second * total));
        update();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        int left = 0;
        for (int i = 0; i < ends.size(); i++) {
            int right = qRound(width() * ends[i]);
            QRect rect(left + 1, 4, right - left - 2, 36);
            if (rect.width() > 1) {
                p.setPen(Qt::NoPen);
                bool active = pos * width() >= left && pos * width() < right;
                p.setBrush(QColor(active ? "#493d81" : i % 2 ? "#293348" : "#2e2d44"));
                p.drawRoundedRect(rect, 5, 5);
                auto item = scenes ? scenes->item(sceneRows.value(i, -1)) : nullptr;
                auto area = rect.adjusted(6, 0, -6, 0);
                if (item && rect.width() >= 135 && !item->icon().isNull()) {
                    cover(p, QRect(rect.x() + 3, rect.y() + 3, 54, 30), item->icon().pixmap(104, 64));
                    area.setLeft(rect.left() + 64);
                }
                p.setPen(QColor("#e6e9ff"));
                auto text = labels[i];
                if (item && area.width() > 145)
                    text = item->text() + "   ·   " + text.section("·", -1).trimmed();
                p.drawText(area, Qt::AlignCenter,
                           fontMetrics().elidedText(text, Qt::ElideRight, area.width()));
            }
            left = right;
        }
        p.setPen(Qt::NoPen);
        for (auto m : markers) {
            p.setBrush(QColor("#ffbf70"));
            double x = width() * m;
            p.drawPolygon(QPolygonF{{x - 5, 34}, {x, 29}, {x + 5, 34}, {x, 39}});
        }
        for (int i = 0; i < titles.size(); ++i) {
            auto c = titles[i];
            double x = c.first * width(), w = (c.second - c.first) * width();
            p.fillRect(QRectF(x, 42, qMax(1., w), 9), QColor(i == drag ? "#ffbd70" : "#a98ce5"));
            if (w >= 10)
                for (double edge : {x + 1, x + w - 3})
                    p.fillRect(QRectF(edge, 43, 2, 7), QColor("#ede4ff"));
        }
        if (narration) {
            p.setRenderHint(QPainter::Antialiasing, false);
            p.fillRect(0, 52, width(), 38, QColor("#101921"));
            p.fillRect(0, 71, width(), 1, QColor("#2e4a50"));
            for (int x = 0; x < width(); ++x) {
                int lo = x * Narration::bins / width(), hi = (x + 1) * Narration::bins / width();
                float peak = 0;
                for (int i = lo; i < qMax(lo + 1, hi); i++)
                    peak = qMax(peak, narration->peaks[i]);
                if (peak > 0) {
                    int h = qMax(1, qRound(17 * qMin(1.f, peak)));
                    p.fillRect(x, 71 - h, 1, 2 * h + 1,
                               peak > 1 ? QColor("#ff806f") : QColor("#64e1c0"));
                }
            }
            int cue = int(width() * narration->start / narration->length);
            p.fillRect(cue, 52, 2, 38, QColor("#95d4f5"));
            if (narration->second)
                p.fillRect(int(width() * narration->second->start / narration->length), 52, 2, 38,
                           QColor("#ff9f80"));
        }
        int bottom = videoTop;
        for (int i = 0; i < clips.size(); ++i) {
            const auto &video = clips[i];
            p.fillRect(0, bottom, width(), laneHeight - 2, QColor("#111923"));
            QRect band(qRound(double(video.first) * width() / total), bottom,
                       qMax(1, qRound(double(video.last - video.first) * width() / total)),
                       laneHeight - 2);
            p.fillRect(band, QColor(videoDrag && drag == i ? "#bd763c"
                                    : i % 2                ? "#415990"
                                                           : "#235e82"));
            if (band.width() > 12) {
                int fade =
                    qMin(band.width() / 2, qRound(double(video.transitionFrames) * width() / total));
                p.fillRect(band.left(), bottom, fade, laneHeight - 2, QColor(255, 255, 255, 40));
                p.fillRect(band.right() - fade + 1, bottom, fade, laneHeight - 2,
                           QColor(255, 255, 255, 40));
                for (int edge : {band.left() + 1, band.right() - 2})
                    p.fillRect(edge, bottom + 3, 2, 12, QColor("#b6eaff"));
            }
            int inset = 5;
            if (band.width() > 85 && !posters.value(i).isNull()) {
                auto img = posters.at(i);
                QRect dest(band.left() + 5, bottom + 1, 32, 16);
                p.fillRect(dest, QColor("#111923"));
                auto sz = img.size().scaled(dest.size(), Qt::KeepAspectRatio);
                QRect thumb(QPoint(), sz);
                thumb.moveCenter(dest.center());
                p.drawImage(thumb, img);
                inset = 42;
            }
            p.setPen(QColor("#d5f0ff"));
            p.drawText(
                band.adjusted(inset, 0, -3, 0), Qt::AlignVCenter,
                fontMetrics().elidedText(QString("V%1   %2   %3")
                                             .arg(i + 1)
                                             .arg(video.effect, QFileInfo(video.file).fileName()),
                                         Qt::ElideMiddle, qMax(0, band.width() - inset - 5)));
            if (video.transitionFrames) {
                int fade = qRound(double(video.transitionFrames) * width() / total);
                for (int x : {band.left() + fade, band.right() + 1 - fade})
                    p.fillRect(x - 3, bottom, 6, 7, QColor("#ffbd70"));
            }
            auto marker = [&](int t, int y, QColor color) {
                double x = (video.first + (video.last - video.first - 1) * t / 100.) * width() / total;
                p.fillRect(QRectF(x - 1.5, bottom + y, 3, 5), color);
            };
            for (const auto &m : video.style.extraMasks) {
                for (int t : m.maskKeys.keys())
                    marker(t, 1, QColor("#ff92df"));
                for (int t : m.opacityKeys.keys())
                    marker(t, 4, QColor("#ffdb69"));
                for (int t : m.featherKeys.keys())
                    marker(t, 7, QColor("#9dcaff"));
            }
            for (int t : video.style.maskKeys.keys())
                marker(t, 1, QColor("#ff92df"));
            for (int t : video.style.opacityKeys.keys())
                marker(t, 4, QColor("#ffdb69"));
            for (int t : video.style.featherKeys.keys())
                marker(t, 7, QColor("#9dcaff"));
            for (auto k : video.motion) {
                double x =
                    (video.first + (video.last - video.first - 1) * k.percent / 100.) * width() / total;
                p.save();
                p.setPen(Qt::NoPen);
                p.setBrush(QColor("#6fffd2"));
                p.drawPolygon(QPolygonF{{x - 4, bottom + laneHeight - 5.},
                                        {x, bottom + laneHeight - 9.},
                                        {x + 4, bottom + laneHeight - 5.},
                                        {x, bottom + laneHeight - 1.}});
                p.restore();
            }
            bottom += laneHeight;
        }
        p.setPen(QColor("#aab9ce"));
        int skip = qMax(1, int(std::ceil(84. * total / (fps * qMax(1, width())))));
        for (int t = 0; t * fps < total; t += skip) {
            int at = qRound(double(t * fps) * width() / total);
            p.drawLine(at, bottom + 2, at, bottom + 8);
            p.drawText(at + 4, bottom + 14,
                       QString("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0')));
        }
        p.setPen(QPen(QColor("#ffbd70"), 2));
        int x = int(width() * pos);
        p.drawLine(x, 0, x, height());
    }
};
class Editor : public QMainWindow {
    Ribbon *ribbon = new Ribbon;
    QScrollArea *trackView = new QScrollArea;
    QComboBox *magnify = new QComboBox;
    int trackHeight = 0;
    void fitTracks() {
        int zoom = 1 << qMax(0, magnify->currentIndex());
        trackView->setHorizontalScrollBarPolicy(zoom == 1 ? Qt::ScrollBarAlwaysOff
                                                          : Qt::ScrollBarAlwaysOn);
        trackView->setVerticalScrollBarPolicy(trackHeight ? Qt::ScrollBarAsNeeded
                                                          : Qt::ScrollBarAlwaysOff);
        trackView->setFixedHeight(
            trackHeight ? qMax(60, trackHeight)
                        : ribbon->height() +
                              (zoom == 1 ? 0 : trackView->horizontalScrollBar()->sizeHint().height()));
        ribbon->setFixedWidth(qMin(32000, qMax(1, trackView->viewport()->width()) * zoom));
        trackView->horizontalScrollBar()->setValue(qRound(ribbon->pos * ribbon->width()) -
                                                   trackView->viewport()->width() / 2);
    }
    Project project;
    QList<Project> undo, redo;
    QString path;
    bool dirty = false, syncing = false, edit = true, needsFrame = false;
    QListWidget *list = new QListWidget;
    QLineEdit *search = new QLineEdit;
    QPushButton *removeScene = nullptr;
    Canvas *canvas = new Canvas;
    Welcome *welcome = new Welcome;
    QSlider *timeline = new QSlider(Qt::Horizontal);
    QLabel *clock = new QLabel, *title = new QLabel, *routeInfo = new QLabel;
    QComboBox *mode = new QComboBox, *route = new QComboBox, *transition = new QComboBox,
              *quality = new QComboBox, *rate = new QComboBox, *format = new QComboBox;
    QMap<QString, QDoubleSpinBox *> fields;
    QPushButton *play, *exportButton;
    QThreadPool assets;
    QCache<QString, QImage> icons{128};
    QSet<QString> pending;
    QHash<QString, QSize> dimensions;
    int adaptiveSide = 960, shown = 0, lastShown = -1, dropped = 0;
    QLabel *qualityInfo = new QLabel;
    QPushButton *pauseButton = nullptr;
    bool paused = false;
    QString controlPath;
    QLabel *tracks = new QLabel;
    int generation = 0;
    QTimer tick, autosave;
    QElapsedTimer elapsed;
    Monitor monitor;
    bool testOutput = false;
    QThreadPool audioPool;
    QByteArray audioKey;
    QCheckBox *mute = new QCheckBox("Mute preview");
    QSlider *volume = new QSlider(Qt::Horizontal);
    QLabel *peakLabel = new QLabel;
    qint64 lastAudio = -1, lastTick = 0;
    int base = 0;
    void prepareAudio() {
        const auto a = project.audio, b = project.backing;
        const int seconds = project.seconds;
        auto key = QJsonDocument(
                       QJsonArray{b.file, b.hash, b.trim, b.delay, b.gain, b.fade,
                                  b.file.isEmpty()
                                      ? 0.
                                      : double(QFileInfo(b.file).lastModified().toMSecsSinceEpoch()),
                                  a.file, a.hash, a.trim, a.delay, a.gain, a.fade, seconds,
                                  a.file.isEmpty()
                                      ? 0.
                                      : double(QFileInfo(a.file).lastModified().toMSecsSinceEpoch())})
                       .toJson();
        if (audioKey == key)
            return;
        audioKey = key;
        audioPool.clear();
        monitor.stop();
        ribbon->narration.reset();

        mute->setVisible(!a.file.isEmpty());
        volume->setVisible(!a.file.isEmpty());
        peakLabel->clear();
        if (a.file.isEmpty())
            return;
        peakLabel->setText("Loading WAV…");
        audioPool.start([this, a, b, key, seconds] {
            std::shared_ptr<Narration> clip;
            QString error;
            try {
                clip = std::make_shared<Narration>(a, b, seconds);
            } catch (const std::exception &e) {
                error = QString::fromUtf8(e.what());
            }
            QMetaObject::invokeMethod(
                this,
                [this, clip, key, error] {
                    if (key != audioKey)
                        return;
                    if (!clip) {
                        peakLabel->setText("Audio unavailable");
                        note(error);
                        return;
                    }
                    ribbon->narration = clip;
                    ribbon->update();
                    peakLabel->setStyleSheet(clip->maximum > 1 ? "color:#ff806f" : "color:#64e1c0");
                    peakLabel->setText(clip->maximum == 0
                                           ? "Silent WAV"
                                           : QString(clip->second ? "Mix ≤ %1%2 dBFS" : "%1%2 dBFS")
                                                 .arg(clip->maximum > 1 ? "Hot  " : "Peak  ")
                                                 .arg(20 * std::log10(clip->maximum), 0, 'f', 1));
                    if (elapsed.isValid())
                        startAudio();
                },
                Qt::QueuedConnection);
        });
    }
    void startAudio() {
        if (!ribbon->narration)
            return;
        const qint64 at = qint64(base) * Narration::rate / project.fps +
                          (elapsed.isValid() ? elapsed.elapsed() * 48 : 0);
        lastAudio = -1;
        lastTick = 0;
        if (!monitor.play(ribbon->narration, at, project.mode == "Loop" || project.mode == "Ping-pong",
                          testOutput))
            note("No audio output device. Visual preview continues. Export audio is unaffected.");
    }
    // Only one preview is outstanding. Destroy the pool before the renderer.
    QThreadPool previewPool;
    bool rendering = false;
    quint64 version = 0, epoch = 0, cacheReads = 0;
    int hits = 0;
    FrameCache frames;
    void invalidateFrames() {
        ++epoch;
        frames.clear();
    }
    QProcess worker;
    bool glFailed = false, autoGpu = true;
    QAction *accelerated = nullptr;
    QAction *gpuExport = nullptr;
    QComboBox *blur = new QComboBox;
    QTemporaryDir snapshot;
    QByteArray progress;
    QList<Step> &steps() { return project.steps(); }
    int row() const { return list->currentRow(); }
    Scene &scene() { return project.scenes[steps()[row()].scene]; }
    void guard(std::function<void()> f) {
        try {
            f();
        } catch (const std::exception &e) {
            QMessageBox::warning(this, "Omega Studio", e.what());
        }
    }
    void note(QString s) { statusBar()->showMessage(s); }
    void stop() {
        monitor.stop();
        if (elapsed.isValid() && project.shutter && quality->currentIndex() != 3) {
            invalidateFrames();
            request();
        }
        elapsed.invalidate();
        play->setText("Play");
        play->setAccessibleName("Play");
        play->setToolTip("Play (Space)");
        play->setIcon(glyph("Play", "#ffffff"));
    }
    void request() {
        if (canvas->layer >= 0 && (edit || elapsed.isValid() || timeline->value() != selectedFrame))
            canvas->deselect();
        needsFrame = true;
        version++;
        canvas->editing = edit && row() >= 0 && (row() + 1 < steps().size() || project.mode == "Loop");
        canvas->redraw();
    }
    void change(std::function<void()> f, bool rebuild = false, int select = -1) {
        Project old = project;
        int r = select < 0 ? row() : select;
        guard([&] {
            try {
                f();
                if (!steps().empty()) {
                    Route verify(project);
                } else if (project.routes.size() > 1)
                    check(false, "A named route must retain at least one scene.");
            } catch (...) {
                project = old;
                refresh(r);
                throw;
            }
            undo << old;
            if (undo.size() > 100)
                undo.removeFirst();
            redo.clear();
            dirty = true;
            stop();
            edit = true;
            if (rebuild)
                refresh(r);
            else
                sync();
        });
    }
    void history(bool back) {
        auto &from = back ? undo : redo;
        auto &to = back ? redo : undo;
        if (from.empty())
            return;
        stop();
        to << project;
        project = from.takeLast();
        dirty = true;
        edit = true;
        refresh(row());
    }
    int selectedFrame = -1;
    QCache<QString, QImage> posterCache{24};
    QSet<QString> loading;
    QStringList posterIds;
    void videoPosters() {
        ribbon->posters = QList<QImage>(project.clips.size());
        posterIds.clear();
        for (int i = 0; i < project.clips.size(); ++i) {
            auto v = project.clips[i];
            QFileInfo src(v.file);
            QString id = QString::fromUtf8(
                QJsonDocument(Arr{v.file, v.hash, v.trim,
                                  double(src.lastModified().toMSecsSinceEpoch()), double(src.size())})
                    .toJson(QJsonDocument::Compact));
            posterIds.append(id);
            if (auto hit = posterCache.object(id)) {
                ribbon->posters[i] = *hit;
                continue;
            }
            if (loading.contains(id))
                continue;
            loading.insert(id);
            assets.start([this, id, v, fps = project.fps]() mutable {
                QImage img;
                try {
                    v.last = v.first + 1;
                    v.scale = 1;
                    VideoReader reader;
                    img = reader.read(v, fps, 0, {128, 72}, false);
                } catch (const std::exception &) {
                }
                QMetaObject::invokeMethod(
                    this,
                    [this, id, img] {
                        loading.remove(id);
                        if (img.isNull())
                            return;
                        posterCache.insert(id, new QImage(img));
                        for (int i = 0; i < posterIds.size(); ++i)
                            if (posterIds[i] == id)
                                ribbon->posters[i] = img;
                        ribbon->update();
                    },
                    Qt::QueuedConnection);
            });
        }
    }
    void selectVideo(int i, int j) {
        const auto &v = project.clips.at(i);
        int span = v.last - v.first - 1;
        int frame = j >= 0                        ? v.first + qRound(span * v.motion[j].percent / 100.)
                    : v.active(timeline->value()) ? timeline->value()
                                                  : v.first + span / 2;
        seek(frame);
        auto size = ribbon->posters.value(i).size();
        if (size.isEmpty()) {
            try {
                size = probeVideo(v.file).size;
            } catch (const std::exception &) {
                note("Cannot read video size.");
                return;
            }
        }
        selectedFrame = frame;
        auto pose = j >= 0 ? v.motion[j] : v.at(frame);
        if (j < 0)
            pose.percent = v.motion.empty() ? 0 : qRound(100. * (frame - v.first) / qMax(1, span));
        canvas->media = size;
        canvas->appearance = v.style;
        canvas->appearance.rotation += pose.spin;
        canvas->appearance.evaluateMasks(100. * (frame - v.first) / qMax(1, span));
        canvas->pose = pose;
        canvas->layer = i;
        canvas->setFocus();
        canvas->redraw();
        note("Drag the outline to move or a corner to resize. Animated clips record a key. Esc clears "
             "selection.");
    }
    void thumbs() {
        if (row() < 0 || syncing)
            return;
        int first = qMax(0, list->indexAt(QPoint(3, 3)).row());
        // Include offscreen rows when a short route fits in the timeline.
        if (list->count() <= 16)
            first = 0;
        int remaining = list->count() <= 16 ? 16 : list->viewport()->height() / 70 + 5;
        for (int i = first; i < list->count() && remaining; ++i) {
            if (list->count() > 16 && list->isRowHidden(i))
                continue;
            --remaining;
            auto item = list->item(i);
            if (!item->icon().isNull() || item->data(Qt::UserRole).toBool())
                continue;
            QString file = item->toolTip();
            QFileInfo info(file);
            auto key = file + "|" + QString::number(info.lastModified().toMSecsSinceEpoch());
            if (auto found = icons.object(key)) {
                item->setIcon(QPixmap::fromImage(*found));
                ribbon->update();
                continue;
            }
            if (pending.size() >= 2 || pending.contains(key))
                continue;
            pending.insert(key);
            assets.start([this, key, file] {
                ImageResult result;
                try {
                    result = ImagePipe::thumb(file);
                } catch (const std::exception &) {
                }
                QMetaObject::invokeMethod(
                    this,
                    [this, file, key, result] {
                        pending.remove(key);
                        if (!result.image.isNull()) {
                            icons.insert(key, new QImage(result.image));
                            dimensions[file] = result.original;
                        } else {
                            for (int i = 0; i < list->count(); i++)
                                if (list->item(i)->toolTip() == file) {
                                    auto item = list->item(i);
                                    item->setData(Qt::UserRole, true);
                                    item->setText("Missing or invalid • " + QFileInfo(file).fileName());
                                }
                        }
                        thumbs();
                    },
                    Qt::QueuedConnection);
            });
        }
    }
    void addFiles(QStringList files) {
        if (files.isEmpty())
            return;
        auto dlg = new QProgressDialog("Checking artwork…", "Cancel", 0, files.size(), this);
        dlg->setWindowModality(Qt::WindowModal);
        dlg->setMinimumDuration(0);
        dlg->setValue(0);
        auto cancel = std::make_shared<std::atomic_bool>(false);
        connect(dlg, &QProgressDialog::canceled, this, [cancel] { *cancel = true; });
        int current = generation;
        assets.start([this, files, current, dlg, cancel] {
            QList<Scene> batch;
            QString error;
            try {
                for (auto &f : files) {
                    if (*cancel)
                        break;
                    auto result = ImagePipe::thumb(f, true);
                    Scene a;
                    a.file = f;
                    a.hash = result.hash;
                    batch << a;
                    QMetaObject::invokeMethod(
                        this,
                        [this, dlg, f, result, n = int(batch.size())] {
                            dimensions[f] = result.original;
                            dlg->setValue(n);
                        },
                        Qt::QueuedConnection);
                }
            } catch (const std::exception &e) {
                error = QString::fromUtf8(e.what());
            }
            QMetaObject::invokeMethod(
                this,
                [this, current, batch, error, dlg, cancel] {
                    dlg->deleteLater();
                    if (*cancel || generation != current)
                        return;
                    if (!error.isEmpty()) {
                        note(error);
                        return;
                    }
                    change(
                        [&] {
                            for (const auto &a : batch) {
                                project.scenes[a.id] = a;
                                steps().append(Step{a.id});
                            }
                        },
                        true, qMax(0, row()));
                    backup();
                    note(QString("Imported %1 scenes. Select a scene, then drag its portal.")
                             .arg(batch.size()));
                },
                Qt::QueuedConnection);
        });
    }
    void filterScenes() {
        const auto term = search->text().trimmed();
        int first = -1;
        for (int i = 0; i < list->count(); ++i) {
            auto item = list->item(i);
            bool match = term.isEmpty() || item->text().contains(term, Qt::CaseInsensitive) ||
                         QFileInfo(item->toolTip()).fileName().contains(term, Qt::CaseInsensitive);
            item->setHidden(!match);
            if (match && first < 0)
                first = i;
        }
        if (row() < 0 || list->isRowHidden(row()))
            list->setCurrentRow(first);
        if (first < 0 && list->count())
            note("No matching scene. Clear the search to see all scenes.");
        else if (statusBar()->currentMessage().startsWith("No matching scene."))
            statusBar()->clearMessage();
        thumbs();
    }
    void refresh(int index = 0) {
        syncing = true;
        list->clear();
        route->clear();
        route->addItems(project.routes.keys());
        route->setCurrentText(project.active);
        int n = 0;
        for (auto &s : steps()) {
            auto f = project.scenes[s.scene].file;
            QString label = QFileInfo(f).completeBaseName();
            bool numeric = false;
            label.toInt(&numeric);
            if (numeric)
                label = "Scene";
            auto item =
                new QListWidgetItem(QString("%1    %2").arg(++n, 2, 10, QChar('0')).arg(label), list);
            item->setToolTip(f);
            item->setSizeHint({145, 78});
            int layers = 1 + project.scenes[s.scene].overlays.size();
            item->setData(Qt::UserRole + 1, QString("%1  ·  %2 %3")
                                                .arg(QFileInfo(f).suffix().toUpper())
                                                .arg(layers)
                                                .arg(layers == 1 ? "layer" : "layers"));
            if (!QFileInfo::exists(f))
                item->setText("Missing • " + QFileInfo(f).fileName());
        }
        if (n)
            list->setCurrentRow(qBound(0, index, n - 1));
        filterScenes();
        syncing = false;
        sync();
        thumbs();
        QTimer::singleShot(0, this, [this] { thumbs(); });
    }
    void sync() {
        invalidateFrames();
        syncing = true;
        removeScene->setEnabled(row() >= 0 && !list->isRowHidden(row()));
        welcome->setVisible(steps().isEmpty());
        canvas->noMatch = !steps().isEmpty() && row() < 0;
        canvas->setVisible(!steps().isEmpty());
        title->setText(path.isEmpty() ? "Untitled journey" : QFileInfo(path).baseName());
        setWindowTitle(title->text() + (dirty ? " *" : "") + "  |  Omega Infinite Zoom Studio");
        timeline->setRange(0, project.count() - 1);
        canvas->aspect = {project.w, project.h};
        blur->setCurrentIndex(blur->findData(project.shutter));
        mode->setCurrentText(project.mode);
        rate->setCurrentText(QString::number(project.fps));
        format->setCurrentText(project.w == project.h  ? "Square"
                               : project.w < project.h ? "Vertical"
                                                       : "Landscape");
        fields["Seconds"]->setValue(project.seconds);
        routeInfo->setText(
            QString("%1 scenes    •    %2 × %3").arg(steps().size()).arg(project.w).arg(project.h));
        if (row() >= 0) {
            auto &s = steps()[row()];
            canvas->portal = s;
            for (auto k : {"Left", "Top", "Scale"})
                fields[k]->setEnabled(s.quad.isEmpty());
            canvas->vertex = -1;
            transition->setCurrentText(s.transition);
            for (auto [k, v] : QMap<QString, double>{{"Left", s.x * 100},
                                                     {"Top", s.y * 100},
                                                     {"Scale", s.r * 100},
                                                     {"Mid X", s.panX * 100},
                                                     {"Mid Y", s.panY * 100},
                                                     {"Rotation", s.rotation},
                                                     {"Feather", s.feather},
                                                     {"Time weight", s.weight},
                                                     {"Hold", s.hold},
                                                     {"Exposure", scene().exposure},
                                                     {"Warmth", scene().warmth},
                                                     {"Contrast", scene().contrast},
                                                     {"Saturation", scene().saturation},
                                                     {"Gamma", scene().gamma}}
                                   .asKeyValueRange())
                fields[k]->setValue(v);
        } else
            canvas->image = {};
        ribbon->labels.clear();
        ribbon->sceneRows.clear();
        ribbon->ends.clear();
        ribbon->markers.clear();
        ribbon->drag = -1;
        ribbon->total = project.count();
        canvas->deselect();
        ribbon->clips = project.clips;
        videoPosters();
        ribbon->videoDrag = false;
        ribbon->fps = project.fps;
        ribbon->videoTop = project.audio.file.isEmpty() ? 53 : 92;
        ribbon->setFixedHeight(ribbon->videoTop + int(project.clips.size()) * ribbon->laneHeight + 20);
        fitTracks();
        ribbon->titles.clear();
        for (auto &c : project.captions)
            ribbon->titles.append(
                {double(c.first) / project.count(), double(c.last) / project.count()});
        prepareAudio();
        if (!steps().empty()) {
            Route r(project);
            double last = 0;
            auto append = [&](int i, double end) {
                ribbon->sceneRows << i;
                ribbon->labels << QString("%1  ·  %2s")
                                      .arg(i + 1, 2, 10, QChar('0'))
                                      .arg((end - last) * project.seconds, 0, 'f', 1);
                ribbon->ends << end;
                last = end;
            };
            int count = r.ends.size();
            for (int i = 0; i < count; i++) {
                QList<double> times;
                for (const auto &k : r.steps[i].keys)
                    times << k.at;
                for (auto path : {&r.steps[i].flight.eye, &r.steps[i].flight.aim})
                    for (auto k : path->keys())
                        times << k / 1000.;
                for (double t : times) {
                    double pos = r.position(i, t);
                    if (r.mode == "Loop") {
                        for (int cycle = 0; cycle < r.endless.cycles; ++cycle)
                            ribbon->markers
                                << (cycle + (r.endless.outward ? 1 - pos : pos)) / r.endless.cycles;
                    } else if (r.mode == "Ping-pong")
                        ribbon->markers << pos / 2 << 1 - pos / 2;
                    else
                        ribbon->markers << (r.mode == "Reverse" ? 1 - pos : pos);
                }
            }
            std::sort(ribbon->markers.begin(), ribbon->markers.end());
            if (!count)
                append(0, 1);
            else if (r.mode == "Loop") {
                for (int cycle = 0; cycle < r.endless.cycles; ++cycle) {
                    for (int j = 0; j < count; ++j) {
                        int i = r.endless.outward ? count - 1 - j : j;
                        double end = r.endless.outward ? 1 - (i ? r.ends[i - 1] : 0) : r.ends[i];
                        append(i, (cycle + end) / r.endless.cycles);
                    }
                }
            } else if (r.mode == "Reverse") {
                for (int i = count - 1; i >= 0; i--)
                    append(i + 1, 1 - (i ? r.ends[i - 1] : 0));
            } else {
                double divisor = r.mode == "Ping-pong" ? 2 : 1;
                for (int i = 0; i < count; i++)
                    append(i, r.ends[i] / divisor);
                if (divisor == 2)
                    for (int i = count - 1; i >= 0; i--)
                        append(i + 1, 1 - (i ? r.ends[i - 1] : 0) / 2);
            }
        }
        ribbon->update();
        tracks->setText(
            QString("%1 captions   •   %2")
                .arg(project.captions.size())
                .arg(project.audio.file.isEmpty()
                         ? "Silent"
                         : fontMetrics().elidedText(QFileInfo(project.audio.file).fileName(),
                                                    Qt::ElideMiddle, 250)));
        syncing = false;
        request();
    }
    QSize previewSize() const {
        QSize size(project.w, project.h);
        int mode = quality->currentIndex();
        if (mode != 3) {
            int side = mode == 0 ? adaptiveSide : mode == 1 ? 960 : 1280;
            if (qMax(size.width(), size.height()) > side)
                size.scale(side, side, Qt::KeepAspectRatio);
        }
        return size;
    }
    void present(const QImage &image, int frame, bool cached) {
        if (elapsed.isValid()) {
            if (lastShown >= 0 && frame > lastShown)
                dropped += frame - lastShown - 1;
            ++shown;
            lastShown = frame;
            qualityInfo->setText(QString("%1 fps · %2 skipped · %3 cached")
                                     .arg(1000. * shown / qMax<qint64>(1, elapsed.elapsed()), 0, 'f', 1)
                                     .arg(dropped)
                                     .arg(hits));
        } else
            qualityInfo->clear();
        canvas->captions = project.captions;
        canvas->captionFrame = frame;
        canvas->captionRate = project.fps;
        canvas->image = image;
        canvas->redraw();
        if (cached)
            ++cacheReads;
    }
    void preview() {
        if (row() < 0 || (!needsFrame && (!elapsed.isValid() || rendering)))
            return;
        QSize size = previewSize();
        int frame = timeline->value();
        if (!edit && needsFrame) {
            auto image = frames.lookup(frame, size);
            if (!image.isNull()) {
                needsFrame = false;
                ++hits;
                present(image, frame, true);
            }
        }
        if (rendering)
            return;
        bool ahead = !needsFrame;
        if (ahead) {
            if (!elapsed.isValid() || edit)
                return;
            int offset = 1;
            // Limit speculative decoding by pixel cost and keep the audio clock authoritative.
            int horizon =
                qBound(2, (canvas->surface ? 6000000 : 3000000) / (size.width() * size.height()),
                       canvas->surface ? 12 : 6);
            for (; offset <= horizon; offset++) {
                frame = timeline->value() + offset;
                if (frame >= project.count()) {
                    if (project.mode != "Loop" && project.mode != "Ping-pong")
                        return;
                    frame %= project.count();
                }
                if (!frames.contains(frame, size))
                    break;
            }
            if (offset > horizon)
                return;
        }
        needsFrame = false;
        Project p = project;
        if (edit) {
            auto &v = p.steps();
            p.endless = {};
            p.secondRoute.clear();
            if (p.mode == "Loop")
                std::rotate(v.begin(), v.begin() + row(), v.end());
            else {
                v = v.mid(row());
                p.mode = "Forward";
            }
            for (auto &step : v)
                step.hold = 0;
            frame = 0;
        }
        if (edit) {
            p.clips.clear();
            p.shutter = 0;
        }
        // Proxy playback prioritizes timing. A paused frame and Full always
        // use the project shutter, so drop proxy cache entries on Play and Stop.
        if (elapsed.isValid() && quality->currentIndex() != 3)
            p.shutter = 0;
        // Keep artwork and animated text separate for native OpenGL compositing.
        p.captions.clear();
        rendering = true;
        previewPool.start([this, p, size, frame, ahead, gpu = bool(canvas->surface) && !glFailed,
                           editing = edit, ticket = version, revision = epoch] {
            FrameCache::Entry item;
            QElapsedTimer cost;
            cost.start();
            QString error;
            try {
                if (!editing)
                    item = FrameCache::dependencies(p, frame);
                try {
                    item.image = ImagePipe::frame(p, frame, size, size != QSize(p.w, p.h), gpu);
                } catch (const std::exception &) {
                    if (!gpu)
                        throw;
                    QMetaObject::invokeMethod(
                        this,
                        [this, revision] {
                            if (revision != epoch)
                                return;
                            glFailed = true;
                            accelerated->setChecked(false);
                            canvas->accelerate(false);
                            invalidateFrames();
                            request();
                            note("OpenGL layer failed. Switched to CPU preview.");
                        },
                        Qt::QueuedConnection);
                    throw;
                }
                if (!item.current())
                    item.image = {};
            } catch (const std::exception &e) {
                error = QString::fromUtf8(e.what());
            }
            QMetaObject::invokeMethod(
                this,
                [this, item, error, frame, size, ahead, editing, ticket, revision,
                 ms = cost.elapsed()] {
                    rendering = false;
                    if (revision != epoch || size != previewSize())
                        return;
                    if (!editing && !item.image.isNull())
                        frames.insert(frame, item);
                    // Never present a speculative frame ahead of the audio clock.
                    if (ahead) {
                        if (needsFrame ||
                            (error.isEmpty() && !item.image.isNull() && elapsed.isValid()))
                            preview();
                        return;
                    }
                    if (ticket != version && (!elapsed.isValid() || editing || !needsFrame))
                        return;
                    if (!error.isEmpty()) {
                        stop();
                        note(error);
                        return;
                    }
                    if (item.image.isNull()) {
                        request();
                        return;
                    }
                    if (elapsed.isValid() && quality->currentIndex() == 0 && !project.hasClip(frame)) {
                        const auto budget = 1000 / project.fps;
                        if (ms > budget * 1.25)
                            adaptiveSide = qMax(480, adaptiveSide - 160);
                        else if (ms < budget * .55)
                            adaptiveSide = qMin(1280, adaptiveSide + 80);
                    }
                    present(item.image, frame, false);
                    if (elapsed.isValid() || needsFrame)
                        preview();
                },
                Qt::QueuedConnection);
        });
    }
    bool discard() {
        return !dirty || QMessageBox::question(this, "Unsaved edits", "Discard unsaved edits?") ==
                             QMessageBox::Yes;
    }
    QSettings recent{QSettings::IniFormat, QSettings::UserScope, "Omega", "InfiniteZoom"};
    void remember(QString file) {
        if (QCoreApplication::arguments().value(2).endsWith("-test"))
            return;
        file = QFileInfo(file).absoluteFilePath();
        auto paths = recent.value("projects").toStringList();
        paths.removeAll(file);
        paths.prepend(file);
        recent.setValue("projects", paths.mid(0, 12));
    }
    bool gallery(QString shot = {}, bool demos = false) {
        stop();
        const bool testing = !shot.isEmpty();
        auto paths = recent.value("projects").toStringList().mid(0, 12);
        if (demos) {
            paths.clear();
            auto root = QCoreApplication::applicationDirPath() + "/examples/";
            if (!QDir(root).exists())
                root = "examples/";
            for (auto name : {"Endless", "Journey", "InfiniteBook", "Five", "Canal", "Window", "Orbit"})
                paths.append(root + name + ".ozm");
        } else if (testing) {
            paths = {path};
            for (auto demo : {"Window", "Canal", "InfiniteBook", "Journey", "Five"}) {
                auto demoPath = QDir("examples").absoluteFilePath(QString(demo) + ".ozm");
                if (QFileInfo::exists(demoPath))
                    paths.append(demoPath);
            }
        }
        QDialog dialog(this);
        dialog.setWindowTitle(demos ? "Open demo" : "Recent projects");
        dialog.resize(820, 492);
        auto layout = new QVBoxLayout(&dialog);
        auto title = new QLabel(demos             ? "EXPLORE DEMOS"
                                : paths.isEmpty() ? "Open a project to start your recent list."
                                                  : "RECENT PROJECTS");
        title->setObjectName("heading");
        layout->addWidget(title);
        auto grid = new QListWidget;
        grid->setViewMode(QListView::IconMode);
        grid->setMovement(QListView::Static);
        grid->setResizeMode(QListView::Adjust);
        grid->setIconSize({238, 134});
        grid->setGridSize({262, 191});
        grid->setAccessibleName(demos ? "Demo thumbnails" : "Recent project thumbnails");
        layout->addWidget(grid);
        auto bar = new QHBoxLayout;
        layout->addLayout(bar);
        auto clear = new QPushButton("Clear history");
        auto browse = new QPushButton("Browse…");
        auto open = new QPushButton("Open selected");
        open->setObjectName("accent");
        clear->setVisible(!demos);
        browse->setVisible(!demos);
        open->setIcon(glyph("Open", "#ffffff"));
        if (demos)
            open->setText("Open demo");
        clear->setEnabled(!paths.isEmpty());
        open->setEnabled(!paths.isEmpty());
        bar->addWidget(clear);
        bar->addStretch();
        bar->addWidget(browse);
        bar->addWidget(open);
        QString selected;
        auto choose = [&] {
            if (grid->currentRow() >= 0) {
                selected = paths.at(grid->currentRow());
                dialog.accept();
            }
        };
        connect(grid, &QListWidget::itemActivated, &dialog, choose);
        connect(open, &QPushButton::clicked, &dialog, choose);
        connect(clear, &QPushButton::clicked, &dialog, [&] {
            recent.remove("projects");
            dialog.reject();
        });
        connect(browse, &QPushButton::clicked, &dialog, [&] {
            selected = QFileDialog::getOpenFileName(&dialog, "Open project", {},
                                                    "Project (project.json *.ozmp *.json)");
            if (!selected.isEmpty())
                dialog.accept();
        });
        auto captured = std::make_shared<bool>(false);
        auto cancelled = std::make_shared<std::atomic_bool>(false);
        QPointer<QListWidget> view(grid);
        for (int i = 0; i < paths.size(); ++i) {
            auto file = paths.at(i);
            auto label = QFileInfo(file).fileName() == "project.json" ? QFileInfo(file).dir().dirName()
                                                                      : QFileInfo(file).fileName();
            if (demos)
                label = QFileInfo(file).completeBaseName();
            auto item = new QListWidgetItem(label, grid);
            item->setToolTip(file);
            QPixmap blank(238, 134);
            blank.fill(QColor("#273446"));
            item->setIcon(blank);
            assets.start([this, view, cancelled, i, file, testing, shot, captured, demos] {
                if (cancelled->load())
                    return;
                QImage image;
                QString info;
                try {
                    auto p = Project::read(file);
                    auto size = QSize(p.w, p.h).scaled(476, 268, Qt::KeepAspectRatio);
                    int frame = p.clips.empty() ? 0 : p.clips.first().first;
                    // These journeys share the same opening artwork.
                    if (demos && QFileInfo(file).completeBaseName() == "Journey")
                        frame = p.count() / 2;
                    if (demos && QFileInfo(file).completeBaseName() == "Five")
                        frame = 3 * p.count() / 4;
                    image = ImagePipe::frame(p, frame, size, true);
                    info = QString("%1 × %2   •   %3 s").arg(p.w).arg(p.h).arg(p.seconds);
                } catch (const std::exception &) {
                    info = "Preview unavailable";
                }
                QMetaObject::invokeMethod(
                    this,
                    [view, cancelled, i, file, image, info, testing, shot, captured, demos] {
                        if (cancelled->load() || !view)
                            return;
                        auto item = view->item(i);
                        if (!image.isNull())
                            item->setIcon(QPixmap::fromImage(image));
                        item->setToolTip(file + "\n" + info);
                        if (demos)
                            item->setText(item->text() + "\n" + info);
                        if (testing && image.isNull())
                            view->setProperty("missingPreview", true);
                        if (testing && i + 1 == view->count()) {
                            auto win = view->window();
                            *captured = (!demos || !view->property("missingPreview").toBool()) &&
                                        !image.isNull() && !QFileInfo::exists(shot) &&
                                        win->grab().save(shot);
                            win->close();
                        }
                    },
                    Qt::QueuedConnection);
            });
        }
        if (!paths.isEmpty())
            grid->setCurrentRow(0);
        if (testing)
            QTimer::singleShot(30000, &dialog, &QDialog::reject);
        int result = dialog.exec();
        cancelled->store(true);
        if (result == QDialog::Accepted && !selected.isEmpty())
            load(selected, demos);
        return *captured;
    }
    void load(QString f, bool demo = false) {
        if (f.isEmpty() || !discard())
            return;
        guard([&] {
            if (f.endsWith(".ozmp", Qt::CaseInsensitive)) {
                auto d = f.left(f.size() - 1);
                if (QFileInfo::exists(d)) {
                    auto alternate = QFileDialog::getSaveFileName(
                        this, "Extract into a new project folder", d + "-copy.ozm", "Project (*.ozm)");
                    if (alternate.isEmpty())
                        return;
                    d = alternate;
                }
                unpack(f, d);
                f = d;
            }
            QString dir = QFileInfo(f).isDir() ? f : QFileInfo(f).absolutePath();
            QDir recovery(dir + "/autosave");
            auto files = recovery.entryInfoList({"*.json"}, QDir::Files, QDir::Time);
            bool recover =
                !files.empty() &&
                files.first().lastModified() > QFileInfo(dir + "/project.json").lastModified() &&
                QMessageBox::question(this, "Recovery", "Open newer autosave?") == QMessageBox::Yes;
            auto p = Project::read(recover ? files.first().absoluteFilePath() : f);
            Route verify(p);
            stop();
            ++generation;
            search->clear();
            project = p;
            path = demo ? QString() : dir;
            dirty = recover;
            if (!demo)
                remember(f);
            edit = true;
            undo.clear();
            redo.clear();
            refresh();
            note("Select a scene to edit its portal. Drag the lower-right handle to resize.");
        });
    }
    void save(bool as = false) {
        guard([&] {
            auto dir = path;
            if (dir.isEmpty() || as) {
                dir = QFileDialog::getSaveFileName(this, "Save editable project", "Journey.ozm",
                                                   "Project (*.ozm)");
                if (dir.isEmpty())
                    return;
                if (!dir.endsWith(".ozm"))
                    dir += ".ozm";
            }
            if (QFileInfo::exists(dir + "/project.json")) {
                auto prev = Project::read(dir);
                QDir hist(dir + "/autosave");
                check(hist.mkpath("."), "Cannot make version history");
                writeFile(hist.filePath(QString::number(QDateTime::currentMSecsSinceEpoch()) + ".json"),
                          QJsonDocument(prev.json(hist.absolutePath())).toJson());
            }
            project.save(dir);
            path = dir;
            dirty = false;
            sync();
            remember(dir);
            note("Saved " + dir);
        });
    }

  public:
    void versions(bool last = false) {
        auto folder = last ? recent.value("lastSnapshot").toString() : path + "/autosave";
        if (folder.isEmpty() || (!last && path.isEmpty())) {
            note("Save the project to start local history.");
            return;
        }
        auto files = QDir(folder).entryInfoList({"*.json"}, QDir::Files, QDir::Time);
        if (files.isEmpty()) {
            note("No saved versions yet.");
            return;
        }
        QStringList options;
        for (auto &f : files)
            options << f.lastModified().toString("ddd d MMM yyyy    HH:mm:ss.zzz") + "    " +
                           f.completeBaseName();
        int at = 0;
        if (!last) {
            auto pick = QInputDialog::getItem(this, "Project history", "Restore a version as an edit",
                                              options, 0, false);
            at = options.indexOf(pick);
        }
        if (at < 0)
            return;
        guard([&] {
            auto saved = Project::read(files[at].absoluteFilePath());
            Route verify(saved);
            if (last && !discard())
                return;
            if (last) {
                path.clear();
                undo.clear();
                redo.clear();
                project = saved;
                dirty = true;
                stop();
                refresh(0);
            } else
                change([&] { project = saved; }, true, 0);
            note("Snapshot restored. Save to keep this version.");
        });
    }
    void backup() {
        if (!dirty || steps().empty())
            return;
        QDir d((path.isEmpty()
                    ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/" +
                          QString::fromLatin1(
                              QCryptographicHash::hash(project.id.toUtf8(), QCryptographicHash::Sha256)
                                  .toHex())
                    : path) +
               "/autosave");
        try {
            check(d.mkpath("."), "Cannot create autosave");
            writeFile(d.filePath(QString::number(QDateTime::currentMSecsSinceEpoch()) + ".json"),
                      QJsonDocument(project.json(d.absolutePath())).toJson());
            recent.setValue("lastSnapshot", d.absolutePath());
            recent.sync();
            auto files = d.entryList({"*.json"}, QDir::Files, QDir::Name);
            while (files.size() > 30)
                QFile::remove(d.filePath(files.takeFirst()));
        } catch (const std::exception &e) {
            note(e.what());
        }
    }
    void alignPortal(QString testShot = {}, bool perspective = false) {
        int index = row();
        if (index < 0 || steps().size() < 2 ||
            (index + 1 == steps().size() && project.mode != "Loop")) {
            note("Select a scene with a following scene to align.");
            return;
        }
        if (!perspective && !steps()[index].quad.isEmpty()) {
            note("Choose Use rectangle in Perspective before automatic alignment.");
            return;
        }
        stop();
        auto progress =
            new QProgressDialog("Comparing parent and child artwork…", "Cancel", 0, 0, this);
        progress->setWindowModality(Qt::WindowModal);
        auto cancel = std::make_shared<std::atomic_bool>(false);
        connect(progress, &QProgressDialog::canceled, this, [cancel] { *cancel = true; });
        progress->show();
        assets.start([this, index, p = project, cancel, progress, testShot, perspective] {
            auto pair = analyzePair(p, index, *cancel, !perspective);
            QMetaObject::invokeMethod(
                this,
                [this, index, p, cancel, progress, pair, testShot, perspective] {
                    progress->hide();
                    progress->deleteLater();
                    if (*cancel || index != row() || project.json() != p.json())
                        return;
                    if (!pair.error.isEmpty()) {
                        note(pair.error);
                        return;
                    }
                    if (auto adjusted = perspective ? reviewPerspective(this, p, index, pair, testShot)
                                                    : reviewPortal(this, p, index, pair, testShot)) {
                        change([&] { steps()[index] = *adjusted; });
                        note("Portal updated. Press Ctrl+Z to undo.");
                    }
                },
                Qt::QueuedConnection);
        });
    }
    void endlessCamera() {
        if (steps().empty()) {
            note("Import artwork or open the Endless demo first.");
            return;
        }
        stop();
        auto draft = project;
        int frame = timeline->value();
        if (endlessDialog(this, draft, frame)) {
            if (project.json() != draft.json())
                change([&] { project = draft; }, true);
            seek(frame);
            note("Endless camera applied. Space plays the loop. Check loop reviews the seam.");
        }
    }
    void quickLoop() {
        if (steps().empty()) {
            note("Open artwork first.");
            return;
        }
        stop();
        guard([&] {
            auto next = project;
            next.mode = "Loop";
            next.endless.cycles = 1;
            auto chain = next.steps();
            for (auto &move : chain) {
                if (move.transition == "Hard") {
                    move.transition = "Feather";
                    move.feather = 24;
                }
                if (move.flight == Flight{} && move.rig == Rig{} && move.keys.empty()) {
                    move.rig.v[Rig::Dolly] = .52;
                    move.rig.v[Rig::Orbit] = .25;
                    move.flight.fx[Flight::Spiral] = .018;
                }
            }
            addRoute(next, "Endless", chain);
            change([&] { project = next; }, true, 0);
            seek(0);
            play->click();
        });
    }
    void layerTree() {
        if (row() < 0)
            return;
        auto draft = project;
        auto &scene = draft.scenes[draft.steps()[row()].scene];
        QDialog d(this);
        d.setWindowTitle("Layer stack");
        d.resize(510, 450);
        auto root = new QVBoxLayout(&d);
        auto tree = new QTreeWidget;
        tree->setHeaderLabels({"Artwork and media", "Order"});
        tree->setColumnWidth(0, 320);
        root->addWidget(tree);
        auto rebuild = [&] {
            tree->clear();
            auto base = new QTreeWidgetItem(tree, {QFileInfo(scene.file).fileName(), "Base"});
            for (int n = 0; n < scene.overlays.size(); n++) {
                auto item = new QTreeWidgetItem(
                    base, {QFileInfo(scene.overlays[n]).fileName(), QString::number(n + 1)});
                item->setData(0, Qt::UserRole, n);
            }
            auto media = new QTreeWidgetItem(tree, {"Video tracks"});
            for (auto &v : draft.clips)
                new QTreeWidgetItem(media, {QFileInfo(v.file).fileName(), QString::number(v.first)});
            auto words = new QTreeWidgetItem(tree, {"Captions"});
            for (auto &v : draft.captions)
                new QTreeWidgetItem(words, {v.text, QString::number(v.first)});
            tree->expandAll();
        };
        rebuild();
        auto commands = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        root->addWidget(commands);
        auto transform = commands->addButton("Plane & mesh…", QDialogButtonBox::ActionRole);
        connect(transform, &QPushButton::clicked, &d, [&] {
            auto item = tree->currentItem();
            if (!item || !item->data(0, Qt::UserRole).isValid()) {
                QMessageBox::information(&d, "Plane", "Select an artwork overlay first.");
                return;
            }
            int n = item->data(0, Qt::UserRole).toInt();
            QDialog panel(&d);
            panel.setWindowTitle("Plane   /   " + item->text(0));
            auto grid = new QGridLayout(&panel);
            auto preview = new QLabel;
            preview->setMinimumSize(400, 222);
            preview->setAlignment(Qt::AlignCenter);
            grid->addWidget(preview, 0, 2, 6, 3);
            auto before = scene.planes[n];
            auto &v = scene.planes[n].v;
            QTimer timer;
            timer.setSingleShot(true);
            auto time = new QSlider(Qt::Horizontal);
            time->setRange(0, draft.count() - 1);
            time->setValue(keyFrame(draft, Route(draft), row(), .28));
            grid->addWidget(time, 6, 2, 1, 3);
            connect(time, &QSlider::valueChanged, &panel, [&] { timer.start(100); });
            connect(&timer, &QTimer::timeout, &panel, [&] {
                try {
                    preview->setPixmap(QPixmap::fromImage(ImagePipe::frame(
                        draft, time->value(),
                        QSize(draft.w, draft.h).scaled(420, 230, Qt::KeepAspectRatio), true)));
                } catch (const std::exception &e) {
                    preview->setText(e.what());
                }
            });
            QStringList names = {"Position X", "Position Y", "Depth Z",  "Pitch",    "Yaw",
                                 "Roll",       "Scale",      "Travel X", "Travel Y", "Cast shadow"};
            grid->addWidget(new QLabel("Depth mesh    /    far −100    near +100"), 7, 2, 1, 3);
            QList<QSpinBox *> inputs;
            for (int i = 0; i < int(v.size()); i++) {
                auto box = new QSpinBox;
                inputs << box;
                box->setRange(i == Plane::Shadow ? 0 : -100, 100);
                box->setValue(qRound(100 * v[i]));
                if (i < Plane::Count) {
                    grid->addWidget(new QLabel(names[i]), i, 0);
                    grid->addWidget(box, i, 1);
                } else {
                    int k = i - Plane::Count;
                    grid->addWidget(box, 8 + k / 3, 2 + k % 3);
                }
                connect(box, &QSpinBox::valueChanged, &panel, [&, i](int x) {
                    v[i] = x * .01;
                    timer.start(100);
                });
            }
            auto actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel |
                                                QDialogButtonBox::Reset);
            grid->addWidget(actions, 11, 0, 1, 5);
            connect(actions->button(QDialogButtonBox::Reset), &QPushButton::clicked, &panel, [&] {
                for (auto b : inputs)
                    b->setValue(0);
            });
            connect(actions, &QDialogButtonBox::accepted, &panel, &QDialog::accept);
            connect(actions, &QDialogButtonBox::rejected, &panel, &QDialog::reject);
            timer.start(1);
            if (!panel.exec())
                scene.planes[n] = before;
        });
        for (int dir : {-1, 1}) {
            auto b = commands->addButton(dir < 0 ? "Move back" : "Move forward",
                                         QDialogButtonBox::ActionRole);
            connect(b, &QPushButton::clicked, &d, [&, dir] {
                auto item = tree->currentItem();
                if (!item || !item->data(0, Qt::UserRole).isValid())
                    return;
                int n = item->data(0, Qt::UserRole).toInt();
                if (n + dir < 0 || n + dir >= scene.overlays.size())
                    return;
                scene.overlays.swapItemsAt(n, n + dir);
                std::swap(scene.planes[n], scene.planes[n + dir]);
                rebuild();
                tree->setCurrentItem(tree->topLevelItem(0)->child(n + dir));
            });
        }
        connect(commands, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        connect(commands, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        if (d.exec() && draft.json() != project.json())
            change([&] { project = draft; }, true);
    }
    void optimizeLoop() {
        if (project.mode != "Loop" || steps().empty()) {
            note("Select Loop first.");
            return;
        }
        stop();
        guard([&] {
            auto size = QSize(project.w, project.h).scaled(256, 256, Qt::KeepAspectRatio);
            auto score = [&](const Project &p) {
                auto sample = [&](int n) {
                    return ImagePipe::frame(p, n, size, true).convertToFormat(QImage::Format_RGB32);
                };
                auto diff = [](const QImage &a, const QImage &b) {
                    double d = 0;
                    for (int i = 0; i < a.sizeInBytes(); i++)
                        d += qAbs(a.constBits()[i] - b.constBits()[i]);
                    return d / a.sizeInBytes();
                };
                auto first = sample(0), last = sample(p.count() - 1);
                double jump = diff(first, last),
                       ref = (diff(sample(1), first) + diff(sample(p.count() - 2), last)) / 2;
                return jump + qAbs(jump - ref);
            };
            auto best = project;
            double before = score(project), minimum = before;
            QProgressDialog progress("Comparing loop boundaries…", "Cancel", 0, 9, this);
            progress.setWindowModality(Qt::WindowModal);
            progress.setMinimumDuration(0);
            int n = 0;
            for (auto transition : {"Hard", "Feather", "Dissolve"})
                for (double factor : {1., 1.5, 2.}) {
                    progress.setValue(n++);
                    if (progress.wasCanceled())
                        return;
                    auto candidate = project;
                    auto &last = candidate.steps().last();
                    last.transition = transition;
                    if (last.transition == "Feather" && !last.feather)
                        last.feather = 24;
                    if (factor != 1)
                        last.weight =
                            qMin(10000., factor * (last.weight ? last.weight
                                                               : Route(project).distances.last()));
                    double d = score(candidate);
                    if (d < minimum) {
                        minimum = d;
                        best = candidate;
                    }
                }
            progress.close();
            if (minimum >= before) {
                note("Current seam scored best. No changes made.");
                return;
            }
            if (QMessageBox::question(
                    this, "Optimize loop",
                    QString("Boundary score %1 → %2 (lower is better). Apply %3 to the last portal "
                            "with weight %4? This can shift scene timing against audio.")
                        .arg(before, 0, 'f', 3)
                        .arg(minimum, 0, 'f', 3)
                        .arg(best.steps().last().transition)
                        .arg(best.steps().last().weight)) == QMessageBox::Yes) {
                change([&] { project = best; }, true);
                seek(project.count() - 1);
            }
        });
    }
    void studio() {
        if (row() < 0 || row() >= Route(project).ends.size()) {
            note("Select a scene with an outgoing move.");
            return;
        }
        stop();
        guard([&] {
            auto draft = project;
            int frame = 0, i = row();
            if (cinematic(this, draft, i, frame)) {
                draft.validate();
                change([&] { project = draft; }, true, i);
                seek(frame);
            }
        });
    }
    void photoDepth(bool place = false, QString operation = {}, int category = 0) {
        if (row() < 0 || worker.state() != QProcess::NotRunning) {
            note("Select a scene and finish the current job first.");
            return;
        }
        stop();
        int threshold = 50;
        QString file = snapshot.filePath("depth-" + uuid() + ".png");
        bool ready = false;
        guard([&] {
            project.save(snapshot.path());
            QProcess job;
            job.start(QCoreApplication::applicationFilePath(),
                      {"depth", "--map-only", "--category", QString::number(category), "--project",
                       snapshot.path(), "--step", QString::number(row() + 1), "--out", file});
            QProgressDialog wait("Segmenting the subject locally…", "Cancel", 0, 0, this);
            wait.setWindowModality(Qt::WindowModal);
            wait.show();
            QElapsedTimer timer;
            timer.start();
            while (!job.waitForFinished(40) && job.state() != QProcess::NotRunning) {
                QCoreApplication::processEvents();
                if (wait.wasCanceled() || timer.elapsed() > 120000) {
                    job.kill();
                    job.waitForFinished();
                    note("Depth estimation stopped.");
                    return;
                }
            }
            wait.close();
            check(job.exitCode() == 0 && QFileInfo::exists(file),
                  "Depth unavailable. " + QString::fromUtf8(job.readAllStandardError()).left(200));
            if (place) {
                int i = row();
                check(i < Route(project).ends.size(), "Select a scene with a child.");
                auto depth = QImage(file).convertToFormat(QImage::Format_Grayscale8);
                check(!depth.isNull(), "Invalid depth map");
                // Depth-weighted subject centroid and spread in source space.
                double x = 0, y = 0, r2 = 0, total = 0;
                for (int j = 0; j < depth.height(); j += 2)
                    for (int k = 0; k < depth.width(); k += 2) {
                        double w = qMax(0, int(depth.constScanLine(j)[k]) - 150);
                        double dx = double(k) / depth.width(), dy = double(j) / depth.height();
                        x += w * dx;
                        y += w * dy;
                        r2 += w * (dx * dx + dy * dy);
                        total += w;
                    }
                check(total > 0, "No subject found.");
                x /= total;
                y /= total;
                auto draft = project;
                auto &s = draft.steps()[i];
                s.r = qBound(.12, 2 * std::sqrt(qMax(0., r2 / total - x * x - y * y)), .62);
                s.x = qBound(0., x - .5 * s.r, 1 - s.r);
                s.y = qBound(0., y - .5 * s.r, 1 - s.r);
                s.quad.clear();
                s.mask.clear();
                s.seam = {};
                s.transition = "Feather";
                s.feather = 24;
                auto size = QSize(project.w, project.h).scaled(560, 350, Qt::KeepAspectRatio);
                auto a = ImagePipe::frame(isolatedScene(project, i), 0, size);
                auto b = ImagePipe::frame(isolatedScene(project, (i + 1) % steps().size()), 0, size);
                try {
                    s.seam = seamCorrection(a, b, s);
                } catch (const std::runtime_error &) {
                    s.seam = {};
                }
                int frame = keyFrame(draft, Route(draft), i, .3);
                QMessageBox box(
                    QMessageBox::Question, "Depth-guided portal",
                    "Replace the current placement, mask and seam with this subject framing?",
                    QMessageBox::Yes | QMessageBox::No, this);
                box.setIconPixmap(QPixmap::fromImage(ImagePipe::frame(draft, frame, size)));
                if (box.exec() == QMessageBox::Yes) {
                    change([&] { project = draft; }, true, i);
                    seek(frame);
                }
                return;
            }
            ready = editMatte(this, project, row(), file, threshold);
        });
        if (!ready)
            return;
        auto out = QFileDialog::getSaveFileName(this, "Save a new layered project package",
                                                "Photo depth.ozmp", "Omega package (*.ozmp)");
        if (out.isEmpty())
            return;
        if (!out.endsWith(".ozmp", Qt::CaseInsensitive))
            out += ".ozmp";
        guard([&] {
            check(!QFileInfo::exists(out), "Choose a new package name.");
            QStringList command = {"depth",
                                   "--depth-map",
                                   file,
                                   "--step",
                                   QString::number(row() + 1),
                                   "--threshold",
                                   QString::number(threshold),
                                   "--out",
                                   out};
            if (!operation.isEmpty())
                command << operation.split(' ');
            startExport(command);
            pauseButton->hide();
            note("Estimating depth locally…");
        });
    }
    void checkLoop() {
        if (project.mode != "Loop" && project.mode != "Ping-pong") {
            note("Select Loop or Ping-pong in Direction first.");
            return;
        }
        guard([&] {
            Route r(project);
            // The same isolated renderer handles preview and loop comparison.
            auto size = QSize(project.w, project.h).scaled(480, 480, Qt::KeepAspectRatio);
            auto sample = [&](int n) { return ImagePipe::frame(project, n, size); };
            auto diff = [](QImage a, QImage b) {
                double sum = 0;
                for (int i = 0; i < a.sizeInBytes(); i++)
                    sum += std::abs(a.constBits()[i] - b.constBits()[i]);
                return sum / a.sizeInBytes();
            };
            auto a = sample(0), b = sample(project.count() - 1);
            auto jump = diff(a, b);
            double ref = (diff(a, sample(1)) + diff(sample(project.count() - 2), b)) / 2;
            bool ok = jump <= ref * 2 + .5 && a == sample(project.count());
            QMessageBox::information(
                this, "Loop review",
                QString("%1\nBoundary difference %2, neighbouring average %3.\nReview the loop in "
                        "playback before delivery.")
                    .arg(ok ? "Sampled seam within tolerance" : "Check the wraparound transition")
                    .arg(jump, 0, 'f', 2)
                    .arg(ref, 0, 'f', 2));
        });
    }
    void inspectMove() {
        if (row() < 0 || (row() + 1 == steps().size() && project.mode != "Loop")) {
            note("Select a scene with an outgoing portal.");
            return;
        }
        auto draft = project;
        int i = row();
        stop();
        if (motionDialog(this, draft, i)) {
            change([&] { project = draft; });
            Route r(project);
            auto &keys = steps()[i].keys;
            if (i < r.ends.size()) {
                double t = keys.isEmpty() ? .5 : keys.first().at;
                seek(keyFrame(project, r, i, t));
            }
        }
    }
    void seek(int frame) {
        stop();
        edit = false;
        timeline->setValue(qBound(0, frame, project.count() - 1));
        request();
    }
    void review() {
        if (steps().empty()) {
            note("Import artwork to check quality.");
            return;
        }
        stop();
        guard([&] {
            check(snapshot.isValid(), "Cannot create validation folder");
            QTemporaryDir dir;
            check(dir.isValid(), "Cannot create validation folder");
            project.save(dir.path());
            auto proc = new QProcess(this);
            auto dialog = new QProgressDialog("Checking source hashes, crop and resolution…", "Cancel",
                                              0, 0, this);
            dialog->setWindowModality(Qt::WindowModal);
            dialog->show();
            connect(dialog, &QProgressDialog::canceled, proc, &QProcess::kill);
            connect(proc, &QProcess::finished, this,
                    [this, proc, dialog, dirPath = dir.path()](int code, QProcess::ExitStatus) {
                        QDir(dirPath).removeRecursively();
                        auto warnings = QJsonDocument::fromJson(proc->readAllStandardOutput())
                                            .object()["warnings"]
                                            .toArray();
                        QStringList lines;
                        for (auto v : warnings)
                            lines << v.toString();
                        lines.removeDuplicates();
                        auto err = QString::fromUtf8(proc->readAllStandardError());
                        auto cancelled = dialog->wasCanceled();
                        dialog->deleteLater();
                        proc->deleteLater();
                        if (!cancelled)
                            QMessageBox::information(
                                this, "Project review",
                                code ? err
                                : lines.isEmpty()
                                    ? "Sources and routes passed. Review transitions in playback."
                                    : lines.mid(0, 40).join("\n"));
                    });
            proc->start(QCoreApplication::applicationFilePath(), {"validate", "--project", dir.path()});
            if (!proc->waitForStarted()) {
                dialog->deleteLater();
                proc->deleteLater();
                check(false, "Cannot start review");
            }
            dir.setAutoRemove(false);
        });
    }
    void graph() {
        if (steps().empty())
            return;
        QDialog dialog(this);
        dialog.setWindowTitle("Route map");
        dialog.resize(900, 510);
        auto layout = new QVBoxLayout(&dialog);
        layout->addWidget(new QLabel(
            "Drag from one node to another to connect routes, or select a scene to jump or branch."));
        auto map = new QGraphicsScene(&dialog);
        auto view = new JunctionView(map);
        view->setRenderHint(QPainter::Antialiasing);
        view->setDragMode(QGraphicsView::ScrollHandDrag);
        view->setAccessibleName("Scene connections");
        layout->addWidget(view);
        int y = 0, maxWidth = 0;
        QMap<QString, QPointF> shared;
        QGraphicsItem *current = nullptr;
        for (auto it = project.routes.cbegin(); it != project.routes.cend(); ++it) {
            auto &v = it.value();
            auto label = map->addSimpleText(it.key());
            label->setBrush(QColor("#75e2cf"));
            label->setPos(0, y);
            int x = 0;
            for (int j = 0; j < v.size(); j++, x += 190) {
                auto &step = v[j];
                auto &scene = project.scenes.constFind(step.scene).value();
                auto rect =
                    map->addRect(0, 0, 150, 62, QPen(QColor("#58999c")), QBrush(QColor("#223740")));
                rect->setPos(x, y + 30);
                rect->setFlag(QGraphicsItem::ItemIsSelectable);
                rect->setData(0, it.key());
                rect->setData(1, j);
                rect->setToolTip(scene.file);
                if (it.key() == project.active && j == row()) {
                    current = rect;
                    rect->setSelected(true);
                }
                QString text =
                    QString("%1   %2").arg(j + 1).arg(QFileInfo(scene.file).completeBaseName());
                auto title = new QGraphicsSimpleTextItem(
                    fontMetrics().elidedText(text, Qt::ElideMiddle, 128), rect);
                title->setBrush(Qt::white);
                title->setPos(10, 9);
                title->setAcceptedMouseButtons(Qt::NoButton);
                auto detail = new QGraphicsSimpleTextItem(
                    !step.quad.isEmpty()
                        ? QString("Quad   ") + step.transition
                        : QString("%1%   %2").arg(step.r * 100, 0, 'f', 1).arg(step.transition),
                    rect);
                detail->setPos(10, 34);
                detail->setBrush(QColor("#88dacf"));
                detail->setAcceptedMouseButtons(Qt::NoButton);
                if (j) {
                    map->addLine(x - 40, y + 61, x, y + 61, QPen(QColor("#75e2cf"), 2));
                    map->addPolygon(QPolygonF{{double(x - 9), double(y + 55)},
                                              {double(x), double(y + 61)},
                                              {double(x - 9), double(y + 67)}},
                                    Qt::NoPen, QBrush(QColor("#75e2cf")));
                }
                QPointF center(x + 75, y + 61);
                if (shared.contains(step.scene) && shared[step.scene].y() != center.y())
                    map->addLine(QLineF(shared.value(step.scene), center),
                                 QPen(QColor("#b18953"), 1, Qt::DashLine))
                        ->setZValue(-1);
                shared[step.scene] = center;
            }
            if (project.mode == "Loop") {
                QPainterPath path;
                path.moveTo(x - 40, y + 61);
                path.lineTo(x - 20, y + 61);
                path.lineTo(x - 20, y + 110);
                path.lineTo(-18, y + 110);
                path.lineTo(-18, y + 61);
                path.lineTo(0, y + 61);
                map->addPath(path, QPen(QColor("#75e2cf"), 1));
            }
            y += 140;
            maxWidth = qMax(x, maxWidth);
        }
        map->setSceneRect(-25, -8, maxWidth + 40, y + 10);
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
        auto jump = buttons->addButton("Go to scene", QDialogButtonBox::AcceptRole);
        auto fork = buttons->addButton("Branch here", QDialogButtonBox::ActionRole);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        auto choose = [&](bool branch) {
            auto selected = map->selectedItems();
            if (selected.size() != 1)
                return;
            auto node = selected.first();
            auto name = node->data(0).toString();
            int i = node->data(1).toInt();
            if (branch) {
                QString next = QInputDialog::getText(&dialog, "New branch", "Name").trimmed();
                if (next.isEmpty() || project.routes.contains(next))
                    return;
                change(
                    [&] {
                        project.routes[next] = project.routes.value(name).mid(0, i + 1);
                        project.active = next;
                    },
                    true, i);
            } else {
                search->clear();
                route->setCurrentText(name);
                list->setCurrentRow(i);
                edit = true;
                sync();
            }
            dialog.accept();
        };
        view->join = [&](QString a, int from, QString b, int to) {
            auto chain = project.routes.value(a).mid(0, from + 1) + project.routes.value(b).mid(to);
            guard([&] {
                auto draft = project;
                addRoute(draft, "Linked", chain);
                change([&] { project = draft; }, true, from);
                dialog.accept();
            });
        };
        auto splice = buttons->addButton("Connect from current", QDialogButtonBox::ActionRole);
        splice->setToolTip("Copy the active route up to the current scene and connect it to the "
                           "selected node and its successors");
        connect(splice, &QPushButton::clicked, &dialog, [&] {
            auto nodes = map->selectedItems();
            if (nodes.size() != 1 || row() < 0)
                return;
            auto node = nodes.first();
            int i = row();
            auto chain = steps().mid(0, i + 1) +
                         project.routes.value(node->data(0).toString()).mid(node->data(1).toInt());
            guard([&] {
                auto next = project;
                addRoute(next, "Connected", chain);
                change([&] { project = next; }, true, i);
                dialog.accept();
            });
        });
        connect(jump, &QPushButton::clicked, &dialog, [&] { choose(false); });
        connect(fork, &QPushButton::clicked, &dialog, [&] { choose(true); });
        QTimer::singleShot(0, &dialog, [=] {
            if (current)
                view->centerOn(current);
        });
        dialog.exec();
    }
    QString batchLabel;
    void generate(bool expand, QString shot = {}, bool neural = false) {
        if (row() < 0 || (!expand && steps().size() < 2)) {
            note(expand ? "Select an image to expand." : "Import two or more scenes first.");
            return;
        }
        stop();
        auto progress = new QProgressDialog(expand ? "Learning border textures…"
                                                   : "Finding shared details and framing centers…",
                                            "Cancel", 0, 0, this);
        progress->setWindowModality(Qt::WindowModal);
        auto cancel = std::make_shared<std::atomic_bool>(false);
        connect(progress, &QProgressDialog::canceled, this, [cancel] { *cancel = true; });
        progress->show();
        assets.start([this, p = project, index = row(), expand, progress, cancel, shot, neural] {
            JourneyDraft draft;
            QImage outer, preview;
            QString error;
            try {
                auto read = [&](int i) {
                    QSize size(p.w, p.h);
                    if (!expand)
                        size.scale(960, 960, Qt::KeepAspectRatio);
                    return ImagePipe::frame(isolatedScene(p, i), 0, size);
                };
                if (expand) {
                    outer = expandArtwork(read(index), *cancel, neural);
                    preview = outer.scaled(620, 350, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                } else {
                    draft = planJourney(p, read, *cancel, [&](int done) {
                        QMetaObject::invokeMethod(
                            progress,
                            [progress, done] {
                                progress->setLabelText(QString("Reviewed %1 transitions…").arg(done));
                            },
                            Qt::QueuedConnection);
                    });
                    auto test = p;
                    addRoute(test, "Automatic", draft.steps);
                    preview = ImagePipe::frame(test, 0,
                                               QSize(p.w, p.h).scaled(620, 350, Qt::KeepAspectRatio));
                }
            } catch (const std::exception &e) {
                error = QString::fromUtf8(e.what());
            }
            QMetaObject::invokeMethod(
                this,
                [this, p, index, expand, progress, cancel, shot, draft, outer, preview, error] {
                    progress->hide();
                    progress->deleteLater();
                    if (*cancel || index != row() || p.json() != project.json())
                        return;
                    if (!error.isEmpty()) {
                        note(error);
                        return;
                    }
                    QDialog dialog(this);
                    dialog.setWindowTitle(expand ? "Expand artwork" : "Automatic journey");
                    auto layout = new QVBoxLayout(&dialog);
                    auto heading = new QLabel(expand ? "EXPANDED FRAME   /   75% CENTER"
                                                     : "NEW ROUTE   /   FIRST FRAME");
                    heading->setObjectName("heading");
                    layout->addWidget(heading);
                    auto image = new QLabel;
                    image->setAlignment(Qt::AlignCenter);
                    image->setPixmap(QPixmap::fromImage(preview));
                    layout->addWidget(image);
                    auto details = new QLabel(
                        expand
                            ? "Save the synthesized border and center as a new PNG. The original scene "
                              "follows it on a new route. Check the edges for repeated details."
                            : QString("%1 aligned  ·  %2 detail-based dissolves  ·  %3 protected moves "
                                      "retained\nScene order and project duration stay unchanged.")
                                  .arg(draft.aligned)
                                  .arg(draft.focused)
                                  .arg(draft.kept));
                    details->setWordWrap(true);
                    details->setMinimumWidth(380);
                    layout->addWidget(details);
                    auto buttons =
                        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
                    buttons->button(QDialogButtonBox::Ok)
                        ->setText(expand ? "Save PNG and add route" : "Add route");
                    layout->addWidget(buttons);
                    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
                    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
                    if (!shot.isEmpty())
                        QTimer::singleShot(100, &dialog, [&] {
                            if (!QFileInfo::exists(shot) && dialog.grab().save(shot))
                                dialog.accept();
                            else
                                dialog.reject();
                        });
                    if (dialog.exec() != QDialog::Accepted)
                        return;
                    QString file;
                    if (expand) {
                        file = QFileDialog::getSaveFileName(this, "Save new artwork", "Expanded.png",
                                                            "PNG (*.png)");
                        if (file.isEmpty())
                            return;
                        if (!file.endsWith(".png", Qt::CaseInsensitive))
                            file += ".png";
                    }
                    change(
                        [&] {
                            if (expand)
                                insertExpansion(project, index, outer, file);
                            else
                                addRoute(project, "Automatic", draft.steps);
                        },
                        true, expand ? index : 0);
                    if (p.active != project.active)
                        note("New route added. Ctrl+Z restores the original journey.");
                },
                Qt::QueuedConnection);
        });
    }
    struct ExportTask {
        Project state;
        QStringList args;
    };
    QList<ExportTask> renderQueue;
    QString encoder;
    void startExport(QStringList command, const Project *state = nullptr) {
        check(snapshot.isValid(), "No scratch directory");
        (state ? *state : project).save(snapshot.path());
        controlPath = snapshot.filePath("action");
        writeFile(controlPath, "run");
        paused = false;
        progress.clear();
        batchLabel.clear();
        if (!state) {
            if (!encoder.isEmpty())
                command << encoder;
            if (gpuExport->isChecked())
                command << "--gpu";
        }
        command << "--project" << snapshot.path() << "--control" << controlPath;
        worker.start(QCoreApplication::applicationFilePath(), command);
        check(worker.waitForStarted(), "Cannot launch worker");
        exportButton->setText("Cancel");
        pauseButton->setText("Pause export");
        pauseButton->show();
        note("Validating sources…");
    }
    void batchExport() {
        if (worker.state() != QProcess::NotRunning || steps().isEmpty()) {
            note("Open a project and finish any active export first.");
            return;
        }
        QDialog dialog(this);
        dialog.setWindowTitle("Batch export");
        auto layout = new QVBoxLayout(&dialog);
        auto routes = new QCheckBox(QString("All %1 routes").arg(project.routes.size()));
        routes->setEnabled(project.routes.size() > 1);
        layout->addWidget(new QLabel("Active route  ·  " + project.active));
        layout->addWidget(routes);
        QList<QCheckBox *> options;
        for (auto preset : ExportProfile::names()) {
            auto option = new QCheckBox(preset);
            option->setChecked(preset == "1080p-mp4");
            options << option;
            layout->addWidget(option);
        }
        auto estimate = new QLabel;
        layout->addWidget(estimate);
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Ok)->setText("Choose destination…");
        layout->addWidget(buttons);
        QStringList selected;
        auto update = [&] {
            selected.clear();
            qint64 peak = 0;
            for (auto option : options)
                if (option->isChecked()) {
                    selected << option->text();
                    auto size = ExportProfile::resolve(option->text(), {project.w, project.h}).size;
                    peak = qMax(peak, qint64(size.width()) * size.height() * 4 * project.count());
                }
            buttons->button(QDialogButtonBox::Ok)->setEnabled(!selected.empty());
            estimate->setText(
                QString("%1 outputs  ·  largest raw frame set %2 GiB\nAllow extra space for finished "
                        "files and tiles.")
                    .arg(selected.size() * (routes->isChecked() ? project.routes.size() : 1))
                    .arg(peak / 1073741824., 0, 'f', 2));
        };
        for (auto option : options)
            connect(option, &QCheckBox::toggled, &dialog, update);
        connect(routes, &QCheckBox::toggled, &dialog, update);
        update();
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted)
            return;
        auto parent = QFileDialog::getExistingDirectory(this, "Choose parent folder for a new batch");
        if (parent.isEmpty())
            return;
        auto folder = QDir(parent).filePath(
            "Omega-" + QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss-zzz"));
        QStringList command = {"batch", "--out", folder, "--presets", selected.join(',')};
        if (routes->isChecked())
            command << "--all-routes";
        guard([&] {
            startExport(command);
            batchFolder = folder;
        });
    }
    QString batchFolder;
    void exportJob(bool enqueue = false) {
        if (!enqueue && worker.state() != QProcess::NotRunning) {
            guard([&] {
                writeFile(controlPath, "cancel");
                note("Cancelling after the current frame…");
            });
            const auto pid = worker.processId();
            QTimer::singleShot(15000, &worker, [this, pid] {
                if (worker.state() != QProcess::NotRunning && worker.processId() == pid)
                    worker.kill();
            });
            return;
        }
        if (steps().empty()) {
            note("Import artwork or open a demo before exporting.");
            return;
        }
        guard([&] {
            QString preset = QInputDialog::getItem(this, "Export", "Output profile",
                                                   ExportProfile::names(), 0, false);
            if (preset.isEmpty())
                return;
            auto profile = ExportProfile::resolve(preset, {project.w, project.h});
            auto suffix = profile.suffix;
            auto out = QFileDialog::getSaveFileName(
                this, "Choose new output", suffix.isEmpty() ? QString("Frames") : "Journey" + suffix,
                suffix.isEmpty() ? QString() : "Video (*" + suffix + ")");
            if (out.isEmpty())
                return;
            if (!suffix.isEmpty() && !out.endsWith(suffix, Qt::CaseInsensitive))
                out += suffix;
            QSize estimate = profile.size;
            qint64 total = qint64(estimate.width()) * estimate.height() * 4 * project.count();
            if (QMessageBox::question(this, "Confirm export",
                                      QString("%1 frames at %2 × %3. Allow up to %4 GiB for frame "
                                              "checkpoints, plus space for tiles and video. Continue?")
                                          .arg(project.count())
                                          .arg(estimate.width())
                                          .arg(estimate.height())
                                          .arg(total / 1073741824., 0, 'f', 2)) != QMessageBox::Yes)
                return;
            QStringList args = {"render", "--preset", preset, "--out", out, "--resume"};
            if (worker.state() != QProcess::NotRunning) {
                if (!encoder.isEmpty())
                    args << encoder;
                if (gpuExport->isChecked())
                    args << "--gpu";
                renderQueue.append({project, args});
                note(QString("%1 pending render(s)").arg(renderQueue.size()));
            } else
                startExport(args);
        });
    }
    void closeEvent(QCloseEvent *e) override {
        if (worker.state() != QProcess::NotRunning) {
            note("Finish or cancel the export before closing.");
            e->ignore();
            return;
        }
        if (!discard())
            e->ignore();
    }

  public:
    ~Editor() override {
        stop();
        audioPool.waitForDone();
        previewPool.waitForDone();
        assets.waitForDone();
    }
    bool alignmentSmoke(QString file, bool perspective = false) {
        QTemporaryDir temp;
        if (file.isEmpty())
            file = temp.filePath("alignment.png");
        if (steps().size() < 2 || !temp.isValid() || QFileInfo::exists(file))
            return false;
        auto before = project.json();
        bool automatic = perspective && steps()[0].quad.isEmpty();
        alignPortal(file, perspective);
        QEventLoop loop;
        QTimer poll, deadline;
        connect(&poll, &QTimer::timeout, &loop, [&] {
            if (project.json() != before)
                loop.quit();
        });
        connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
        poll.start(50);
        deadline.start(15000);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        auto after = project.json();
        if (before == after || !QFileInfo::exists(file) ||
            (perspective ? (steps()[0].quad.size() != 4 ||
                            (automatic ? QLineF(steps()[0].quad.first(), QPointF(.3, .2)).length() > .01
                                       : steps()[0].seam == std::array<double, 3>{}))
                         : (steps()[0].transition != "Feather" || steps()[0].feather <= 0)))
            return false;
        history(true);
        if (before != project.json())
            return false;
        history(false);
        return project.json() == after;
    }
    bool flightSmoke(QString shot) {
        if (steps().empty() || shot.isEmpty() || QFileInfo::exists(shot))
            return false;
        auto draft = project;
        auto image = ImagePipe::frame(isolatedScene(project, 0), 0, {640, 360});
        auto &move = draft.steps()[0];
        move.flight.eye = {{250, {-.55, .3, .22}}, {540, {.22, -.48, .6}}, {760, {.63, .12, .18}}};
        move.flight.aim = {{350, {.36, .28, .15}}, {620, {-.18, -.15, -.05}}};
        return optics(this, draft, 0, image, shot, true) && draft.steps()[0].flight.eye.size() == 3;
    }
    bool opticsSmoke(QString shot) {
        if (steps().empty() || shot.isEmpty() || QFileInfo::exists(shot))
            return false;
        auto draft = project;
        auto image = ImagePipe::frame(isolatedScene(project, 0), 0, {640, 360});
        return optics(this, draft, 0, image, shot) && draft.steps()[0].rig.v[Rig::Orbit] == .65;
    }
    bool studioSmoke(const QString &shot) {
        if (steps().empty() || shot.isEmpty() || QFileInfo::exists(shot))
            return false;
        int frame = 0;
        auto draft = project;
        draft.steps()[0].keys.clear();
        if (!cinematic(this, draft, 0, frame, shot))
            return false;
        auto s = draft.steps().first();
        return s.keys.size() == 1 && qAbs(s.keys[0].at - .63) < .001 && s.keys[0].dy != 0 &&
               s.ramp == .65 && frame == keyFrame(draft, Route(draft), 0, s.keys[0].at);
    }
    bool cameraSmoke(const QString &shot) {
        if (steps().size() != 3 || (!shot.isEmpty() && QFileInfo::exists(shot)))
            return false;
        steps()[0].hold = .25;
        steps()[1].weight = 2;
        auto before = project.json();
        bool ok = false;
        QTimer::singleShot(300, this, [&] {
            auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            auto preset = d->findChild<QComboBox *>("cameraPreset");
            auto count = d->findChild<QSpinBox *>();
            auto depth = d->findChild<QDoubleSpinBox *>("cameraDepth");
            auto compare = d->findChild<QPushButton *>("compareDepth");
            auto frame = d->findChild<QSlider *>("cameraFrame");
            auto wipe = d->findChild<QSlider *>("cameraWipe");
            auto image = d->findChild<QLabel *>("cameraPreview");
            if (!preset || !count || !depth || !compare || !frame || !wipe || !image) {
                d->reject();
                return;
            }
            count->setValue(3);
            depth->setValue(1.76);
            preset->setCurrentText("Spiral out");
            frame->setValue(71);
            compare->click();
            QTimer::singleShot(750, d, [&, d, wipe, image] {
                wipe->setValue(0);
                auto right = image->pixmap().toImage();
                wipe->setValue(100);
                auto left = image->pixmap().toImage();
                wipe->setValue(50);
                // Exclude the corner labels when checking the two image samples.
                QRect area(0, 40, left.width(), left.height() - 40);
                ok = wipe->isVisible() && !left.isNull() && right.size() == left.size() &&
                     left.copy(area) != right.copy(area) && (shot.isEmpty() || d->grab().save(shot));
                d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
            });
        });
        endlessCamera();
        if (!ok || timeline->value() != 71 || project.endless.cycles != 3 || !project.endless.outward ||
            project.endless.depth[0] != 1.76 || project.endless.parallax != 1 ||
            steps()[0].hold != .25 || steps()[1].weight != 2)
            return false;
        auto applied = project.json();
        history(true);
        if (project.json() != before)
            return false;
        history(false);
        if (project.json() != applied)
            return false;
        QTimer::singleShot(200, this, [] {
            if (auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                d->findChild<QSlider *>("cameraFrame")->setValue(12);
                d->findChild<QSpinBox *>()->setValue(8);
                d->reject();
            }
        });
        endlessCamera();
        return project.json() == applied && timeline->value() == 71;
    }
    bool searchSmoke() {
        if (list->count() != 3 || row() != 0)
            return false;
        search->setText("ember");
        if (row() != 1 || list->isRowHidden(1) || !removeScene->isEnabled())
            return false;
        search->setText("no-matching-scene");
        if (row() != -1 || removeScene->isEnabled() || canvas->editing)
            return false;
        search->setText("Ember");
        refresh(0);
        if (row() != 1 || !list->isRowHidden(0) || !list->isRowHidden(2))
            return false;
        search->clear();
        return row() == 1 && !list->isRowHidden(0) && !list->isRowHidden(2);
    }
    bool demoSmoke(QString shot) {
        QTemporaryDir tmp;
        if (shot.isEmpty())
            shot = tmp.filePath("demos.png");
        if (!gallery(shot, true))
            return false;
        if (play->icon().isNull() || exportButton->icon().isNull() ||
            ribbon->sceneRows.size() != ribbon->ends.size())
            return false;
        for (int i : ribbon->sceneRows)
            if (!list->item(i) || list->item(i)->icon().isNull())
                return false;
        return !ribbon->sceneRows.empty();
    }
    bool gallerySmoke(const QString &shot) { return !shot.isEmpty() && gallery(shot); }
    bool layersSmoke(QString shot) {
        if (project.clips.size() != 2)
            return false;
        auto initial = project.json();
        int w = ribbon->width();
        auto drop = project.clips.first().file;
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(drop)});
        QPoint where(w / 4, ribbon->videoTop + 8);
        QDragEnterEvent enter(where, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(ribbon, &enter);
        QDropEvent release(where, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(ribbon, &release);
        if (project.clips.size() != 3)
            return false;
        int start = project.clips.last().first;
        auto drag = [&](double a, double b, int y = 48) {
            auto send = [&](QEvent::Type type, double at, Qt::MouseButton button,
                            Qt::MouseButtons buttons) {
                QPointF point(at, ribbon->videoTop + y);
                QMouseEvent event(type, point, ribbon->mapToGlobal(point), button, buttons,
                                  Qt::NoModifier);
                QCoreApplication::sendEvent(ribbon, &event);
            };
            send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
        };
        drag(.5 * w, .375 * w);
        auto moved = project.clips.last();
        if (moved.first >= start)
            return false;
        double left = moved.first * double(w) / project.count();
        drag(left + 1, left + w * .1);
        if (project.clips.last().trim <= 0)
            return false;
        history(true);
        history(true);
        history(true);
        magnify->setCurrentIndex(2);
        if (ribbon->width() < w * 2)
            return false;
        auto v = project.clips.first();
        if (v.transitionFrames >= 2) {
            double unit = double(ribbon->width()) / project.count();
            drag((v.first + v.transitionFrames) * unit, (v.first + 1) * unit, 3);
            if (project.clips.first().transitionFrames != 1)
                return false;
            history(true);
        }
        magnify->setCurrentIndex(0);
        QElapsedTimer wait;
        wait.start();
        auto ready = [&] {
            while (wait.elapsed() < 15000) {
                if (!needsFrame && !rendering && !ribbon->posters.value(0).isNull() &&
                    !ribbon->posters.value(1).isNull())
                    return true;
                QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 20);
                QThread::msleep(10);
            }
            return false;
        };
        if (!ready())
            return false;
        for (int i = 0; i < 2; ++i) {
            auto clip = project.clips[i];
            if (clip.motion.empty())
                continue;
            int old = clip.motion.first().percent;
            int target = old > 10 ? old - 10 : old + 1;
            double unit = double(ribbon->width()) / project.count();
            auto pixel = [&](int t) {
                return unit * (clip.first + (clip.last - clip.first - 1) * t / 100.);
            };
            drag(pixel(old), pixel(target), i * 20 + 15);
            if (canvas->layer != i || project.clips[i].motion.first().percent != target)
                return false;
            if (!shot.isEmpty() && (!ready() || QFileInfo::exists(shot) || !grab().save(shot)))
                return false;
            auto gesture = [&](QPointF a, QPointF b) {
                auto send = [&](QEvent::Type type, QPointF pt, Qt::MouseButton button,
                                Qt::MouseButtons buttons) {
                    QMouseEvent e(type, pt, canvas->mapToGlobal(pt), button, buttons, Qt::NoModifier);
                    QCoreApplication::sendEvent(canvas, &e);
                };
                send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
                send(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
                send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
            };
            auto center = canvas->videoBox().center();
            gesture(center, center + QPointF(12, 0));
            if (project.clips[i].motion.first().x <= clip.motion.first().x)
                return false;
            auto box = canvas->videoBox();
            auto corner = canvas->appearance.transform(box.center()).map(box.bottomRight());
            gesture(corner, corner + (corner - box.center()) * .1);
            if (project.clips[i].motion.first().scale <= clip.motion.first().scale)
                return false;
            history(true);
            history(true);
            history(true);
            break;
        }
        return project.json() == initial;
    }
    bool motionSmoke(QString shot) {
        QTemporaryDir temp;
        if (shot.isEmpty())
            shot = temp.filePath("motion.png");
        auto before = project.json();
        auto draft = project;
        if (draft.steps().size() < 2)
            return false;
        draft.captions = {{0, draft.count(), "Harbor light", .06, .8, "Rise"}};
        // Exercise the export worker at full size. A bitmap fallback can leave an empty box.
        const auto sample = ImagePipe::frame(draft, 25, {1920, 1080});
        int ink = 0;
        for (int y = 815; y < 915; ++y)
            for (int x = 650; x < 1270; ++x)
                if (qGray(sample.pixel(x, y)) > 245)
                    ++ink;
        if (ink < 1500)
            return false;
        if (!motionDialog(this, draft, 0, shot) || draft.steps().first().keys.size() != 3)
            return false;
        for (auto name : {"Ellipse", "Rounded rectangle", "Hexagon", "Smooth current polygon"}) {
            draft.steps()[0].mask = shapeMask(name, draft.steps()[0].mask);
            draft.validate();
        }
        auto result = applyTemplate(project, makeTemplate(draft));
        change([&] { project = result; }, true, 0);
        auto after = project.json();
        history(true);
        if (project.json() != before)
            return false;
        history(false);
        if (!QFileInfo::exists(shot) || after != project.json() || after["schemaVersion"].toInt() != 4)
            return false;
        auto dragCaption = [&](double from, double to) {
            auto send = [&](QEvent::Type type, double x, Qt::MouseButton button,
                            Qt::MouseButtons buttons) {
                QPointF point(x, 46);
                QMouseEvent event(type, point, ribbon->mapToGlobal(point), button, buttons,
                                  Qt::NoModifier);
                QCoreApplication::sendEvent(ribbon, &event);
            };
            send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
        };
        double w = ribbon->width();
        dragCaption(w - 1, w * .65);
        int end = project.captions.first().last;
        if (end >= project.count() || end <= project.count() / 2)
            return false;
        dragCaption(.32 * w, .48 * w);
        auto moved = project.captions.first();
        if (moved.first <= 0 || moved.last - moved.first != end)
            return false;
        history(true);
        history(true);
        return project.json() == after;
    }
    bool generationSmoke(QString shot) {
        QTemporaryDir tmp;
        if (shot.isEmpty())
            shot = tmp.filePath("review.png");
        auto original = project.json();
        generate(false, shot);
        QEventLoop loop;
        QTimer poll;
        connect(&poll, &QTimer::timeout, &loop, [&] {
            if (project.json() != original)
                loop.quit();
        });
        poll.start(50);
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        if (!QFileInfo::exists(shot) || project.active != "Automatic" ||
            qAbs(steps().first().x - .3) > .005)
            return false;
        auto generated = project.json();
        history(true);
        if (project.json() != original)
            return false;
        history(false);
        return project.json() == generated;
    }
    bool previewSmoke(bool gpu, const QString &shot) {
        if (steps().size() < 2 || (!shot.isEmpty() && QFileInfo::exists(shot)))
            return false;
        auto before = project.json();
        auto waitFor = [&](std::function<bool()> condition) {
            QElapsedTimer timeout;
            timeout.start();
            while (!condition() && timeout.elapsed() < 5000) {
                QEventLoop loop;
                QTimer::singleShot(15, &loop, &QEventLoop::quit);
                loop.exec(QEventLoop::ExcludeUserInputEvents);
            }
            return condition();
        };
        if (gpu && !canvas->accelerate(true))
            return false;
        if (QGuiApplication::platformName() == "offscreen" && canvas->accelerate(true))
            return false;
        quality->setCurrentIndex(3);
        seek(1);
        if (!waitFor([&] { return !needsFrame && !rendering && frames.count() > 0; }))
            return false;
        auto first = canvas->image;
        if (first.size() != QSize(project.w, project.h))
            return false;
        seek(3);
        if (!waitFor([&] { return !needsFrame && !rendering && frames.count() == 2; }))
            return false;
        auto reads = cacheReads;
        seek(1);
        preview();
        if (cacheReads != reads + 1 || canvas->image != first)
            return false;
        if (gpu) {
            if (!canvas->surface || glFailed)
                return false;
            auto reference = project;
            reference.captions.clear();
            auto cpu = ImagePipe::frame(reference, 1, first.size());
            double delta = 0;
            for (int y = 0; y < cpu.height(); y += 4)
                for (int x = 0; x < cpu.width(); x += 4) {
                    QRgb a = cpu.pixel(x, y), b = first.pixel(x, y);
                    delta += qAbs(qRed(a) - qRed(b)) + qAbs(qGreen(a) - qGreen(b)) +
                             qAbs(qBlue(a) - qBlue(b));
                }
            delta /= 3. * ((cpu.width() + 3) / 4) * ((cpu.height() + 3) / 4);
            qInfo() << "OpenGL mean channel difference" << delta;
            if (delta > 5)
                return false;
            auto pixels = canvas->surface->grabFramebuffer();
            auto oldCaptions = canvas->captions;
            canvas->captions = {{0, 100, "GL caption", .08, .5, "Static"}};
            canvas->surface->repaint();
            auto withText = canvas->surface->grabFramebuffer();
            canvas->captions = oldCaptions;
            canvas->redraw();
            if (withText.isNull() || withText == pixels || pixels.isNull() ||
                pixels.pixelColor(pixels.width() / 2, pixels.height() / 2) == pixels.pixelColor(0, 0))
                return false;
        }
        quality->setCurrentIndex(1);
        if (frames.count() != 0)
            return false;
        play->click();
        bool ok = waitFor([&] { return shown >= 10 && timeline->value() > 9; });
        if (!ok)
            qWarning() << "Playback deadline missed" << shown << "frames shown," << dropped
                       << "skipped, timeline" << timeline->value();
        if (ok && !shot.isEmpty())
            ok = grab().save(shot);
        stop();
        if (!ok || !waitFor([&] { return !rendering && !needsFrame; }))
            return false;
        qInfo() << "Preview frames" << shown << "skipped" << dropped << "cache KiB" << frames.kib()
                << "hits" << cacheReads;

        if (gpu)
            canvas->accelerate(false);
        return project.json() == before && frames.kib() <= 96 * 1024;
    }
    bool smoke() {
        if (canvas->image.isNull() || steps().size() < 3 || fields["Scale"]->visibleRegion().isEmpty())
            return false;
        if (!project.audio.file.isEmpty()) {
            if (!ribbon->narration)
                return false;
            testOutput = true;
            auto snapshotBefore = project.json();
            seek(project.count() / 3);
            int startFrame = timeline->value();
            play->click();
            mute->setChecked(true);
            bool ok = monitor.playing() && monitor.volume.load() == 0;
            QEventLoop loop;
            QTimer::singleShot(250, &loop, &QEventLoop::quit);
            loop.exec(QEventLoop::ExcludeUserInputEvents);
            mute->setChecked(false);
            ok = ok && timeline->value() > startFrame && monitor.volume.load() == 1 &&
                 monitor.position.load() > qint64(startFrame) * Narration::rate / project.fps;
            stop();
            testOutput = false;
            if (!ok || monitor.playing() || snapshotBefore != project.json())
                return false;
        }
        auto before = project.json();
        fields["Scale"]->setValue(22);
        auto after = project.json();
        history(true);
        if (before != project.json())
            return false;
        history(false);
        bool ok = after == project.json() && before != after;
        history(true);
        dirty = false;
        sync();
        return ok;
    }
    Editor(QString file) {
        audioPool.setMaxThreadCount(1);
        previewPool.setMaxThreadCount(1);
        assets.setMaxThreadCount(1);
        canvas->setFocusPolicy(Qt::StrongFocus);
        canvas->setAccessibleName("Portal canvas");
        list->setAccessibleName("Ordered scenes");
        timeline->setAccessibleName("Journey frame");
        connect(list->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { thumbs(); });
        resize(1380, 880);
        setMinimumSize(910, 630);
        auto root = new QWidget;
        setCentralWidget(root);
        auto layout = new QVBoxLayout(root);
        auto top = new QHBoxLayout;
        layout->addLayout(top);
        auto button = [&](QBoxLayout *l, QString name, auto fun, QString key = "") {
            auto b = new QPushButton(name);
            b->setAccessibleName(name);
            b->setCursor(Qt::PointingHandCursor);
            b->setIcon(glyph(name, name == "Export" || name == "Import artwork" || name == "Play"
                                       ? "#ffffff"
                                       : "#c4cce4"));
            b->setToolTip(name);
            if (name == "Up" || name == "Down" || name == "Remove") {
                b->setText({});
                b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            }
            if (name == "Play")
                b->setObjectName("accent");
            if (name == "Endless…")
                b->setObjectName("camera");
            if (name == "Undo" || name == "Redo" || name == "Save as" || name == "Package" ||
                name == "Recent") {
                b->setText({});
                b->setFixedWidth(36);
            }
            l->addWidget(b);
            connect(b, &QPushButton::clicked, this, fun);
            if (!key.isEmpty()) {
                b->setToolTip(name + " (" + key + ")");
                auto shortcut = new QShortcut(QKeySequence(key), this);
                connect(shortcut, &QShortcut::activated, b, &QPushButton::click);
            }
            return b;
        };
        auto heading = [](QString t) {
            auto l = new QLabel(t);
            l->setObjectName("heading");
            return l;
        };
        auto logo = new QLabel;
        logo->setPixmap(glyph("Endless…", "#bbabff").pixmap(32, 32));
        top->addWidget(logo);
        top->addWidget(heading("INFINITE ZOOM   "));
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        top->addWidget(title);
        title->setMaximumWidth(180);
        top->setStretchFactor(title, 1);
        top->addStretch();
        button(
            top, "New",
            [&] {
                if (discard()) {
                    stop();
                    ++generation;
                    search->clear();
                    project = Project();
                    path.clear();
                    dirty = false;
                    undo.clear();
                    redo.clear();
                    refresh();
                }
            },
            "Ctrl+N");
        button(
            top, "Open",
            [&] {
                load(QFileDialog::getOpenFileName(this, "Open project.json or portable package", {},
                                                  "Project (project.json *.ozmp *.json)"));
            },
            "Ctrl+O");
        button(top, "Recent", [this] { gallery(); }, "Ctrl+Shift+O");
        button(top, "Save", [&] { save(); }, "Ctrl+S");
        button(top, "Save as", [&] { save(true); }, "Ctrl+Shift+S");
        button(top, "Package", [&] {
            auto f = QFileDialog::getSaveFileName(this, "Portable project", "Journey.ozmp");
            if (!f.isEmpty())
                guard([&] {
                    if (!f.endsWith(".ozmp", Qt::CaseInsensitive))
                        f += ".ozmp";
                    check(!QFileInfo::exists(f), "Choose a new package filename");
                    auto job = new QProcess(this);
                    auto dir = std::make_shared<QTemporaryDir>();
                    check(dir->isValid(), "Cannot create portable snapshot");
                    project.save(dir->path());
                    connect(job, &QProcess::finished, this,
                            [this, job, dir, f](int code, QProcess::ExitStatus status) {
                                note(!code && status == QProcess::NormalExit
                                         ? "Saved " + f
                                         : "Package failed. " +
                                               QString::fromUtf8(job->readAllStandardError()));
                                job->deleteLater();
                            });
                    job->start(QCoreApplication::applicationFilePath(),
                               {"package", "--project", dir->path(), "--out", f});
                    check(job->waitForStarted(), "Cannot start packaging");
                    note("Packaging artwork…");
                });
        });
        button(top, "Undo", [&] { history(true); }, "Ctrl+Z");
        button(top, "Redo", [&] { history(false); }, "Ctrl+Shift+Z");
        pauseButton = button(top, "Pause export", [&] {
            guard([&] {
                writeFile(controlPath, paused ? "run" : "pause");
                paused = !paused;
                pauseButton->setText(paused ? "Resume export" : "Pause export");
            });
        });
        pauseButton->hide();
        exportButton = button(top, "Export", [&] { exportJob(); }, "Ctrl+E");
        exportButton->setObjectName("accent");
        auto tools = menuBar()->addMenu("&Journey");
        tools->addAction("Camera studio…", this, [this] { studio(); }, QKeySequence("Ctrl+Shift+D"));
        tools->addAction("Create endless loop", this, [this] { quickLoop(); });
        tools->addAction("Split-screen cameras…", this, [this] {
            QStringList names = project.routes.keys();
            names.removeAll(project.active);
            if (names.empty()) {
                note("Branch the route first, then select a second camera.");
                return;
            }
            names.prepend("Off");
            bool ok = false;
            auto selected = QInputDialog::getItem(this, "Split-screen cameras", "Right side route",
                                                  names, 0, false, &ok);
            if (ok) {
                int frame = timeline->value();
                change([&] { project.secondRoute = selected == "Off" ? QString() : selected; });
                seek(frame);
            }
        });
        tools->addAction("Apply motion recipe…", this, [this] {
            if (steps().empty()) {
                note("Open a project first.");
                return;
            }
            auto f = QFileDialog::getOpenFileName(this, "Apply motion recipe",
                                                  QCoreApplication::applicationDirPath() + "/sdk",
                                                  "Omega recipes (*.ozfx)");
            if (!f.isEmpty())
                change(
                    [&] {
                        project = recipe(project, QJsonDocument::fromJson(readFile(f, 65536)).object());
                    },
                    true);
        });
        tools->addAction("Project history…", this, [this] { versions(); });
        tools->addAction("Recover latest snapshot…", this, [this] { versions(true); });
        tools->addAction("Separate depth planes…", this, [this] {
            bool ok = false;
            int layers = QInputDialog::getInt(this, "Photo depth", "Total planes including background",
                                              6, 2, 9, 1, &ok);
            if (ok)
                photoDepth(false, QString("--layers %1").arg(layers));
        });
        tools->addAction("Three-plane photo…", this, [this] { photoDepth(false, "--planes"); });
        tools->addAction("Select or remove subject…", this, [this] {
            QStringList labels = {"Airplane",     "Bicycle",      "Bird",
                                  "Boat",         "Bottle",       "Bus",
                                  "Car",          "Cat",          "Chair",
                                  "Cow",          "Dining table", "Dog",
                                  "Horse",        "Motorbike",    "Person",
                                  "Potted plant", "Sheep",        "Sofa",
                                  "Train",        "TV monitor",   "Any recognized object"};
            auto label = QInputDialog::getItem(this, "Semantic selection", "Subject category", labels,
                                               20, false);
            if (label.isEmpty())
                return;
            auto action = QInputDialog::getItem(this, "Subject action", "After painting corrections",
                                                {"Separate foreground", "Remove subject"}, 0, false);
            if (!action.isEmpty())
                photoDepth(false, action == "Remove subject" ? "--remove" : "",
                           labels.indexOf(label) + 1);
        });
        tools->addAction("Layer stack…", this, [this] { layerTree(); });
        tools->addAction("Optimize loop…", this, [this] { optimizeLoop(); });
        tools->addAction("Depth-guided portal…", this, [this] { photoDepth(true); });
        tools->addAction("Estimate photo depth…", this, [this] { photoDepth(); });
        tools->addAction("Generate intermediate scene…", this, [this] {
            if (row() < 0 || worker.state() != QProcess::NotRunning) {
                note("Select a scene and finish the current job first.");
                return;
            }
            auto out = QFileDialog::getSaveFileName(this, "Save a new bridge project", "Bridge.ozmp",
                                                    "Omega package (*.ozmp)");
            if (out.isEmpty())
                return;
            if (!out.endsWith(".ozmp", Qt::CaseInsensitive))
                out += ".ozmp";
            guard([&] {
                check(!QFileInfo::exists(out), "Choose a new file.");
                startExport({"expand", "--bridge", "--step", QString::number(row() + 1), "--out", out});
                pauseButton->hide();
            });
        });
        tools->addAction("Neural border expansion…", this, [this] { generate(true, {}, true); });
        auto lensAction = tools->addAction(
            "3D lens, curves & presets…", this,
            [this] {
                if (row() < 0 || row() >= Route(project).ends.size()) {
                    note("Select an outgoing move.");
                    return;
                }
                stop();
                guard([&] {
                    int i = row();
                    auto draft = project;
                    auto source = ImagePipe::frame(
                        isolatedScene(project, i), 0,
                        QSize(project.w, project.h).scaled(850, 520, Qt::KeepAspectRatio));
                    if (optics(this, draft, i, source)) {
                        change([&] { project = draft; }, true, i);
                        seek(keyFrame(project, Route(project), i, .5));
                    }
                });
            },
            QKeySequence("Ctrl+Shift+L"));
        tools->addAction("Portal destinations…", this, [this] {
            if (row() < 0)
                return;
            stop();
            guard([&] {
                auto draft = project;
                int i = row();
                if (portalEditor(this, draft, i))
                    change(
                        [&] {
                            draft.validate();
                            project = draft;
                        },
                        true, i);
            });
        });
        tools->addAction("Queue render…", this, [this] { exportJob(true); });
        tools->addAction("Pending renders…", this, [this] {
            QStringList files;
            for (auto &job : renderQueue)
                files << job.args.value(4);
            if (files.empty()) {
                note("No queued renders.");
                return;
            }
            bool ok = false;
            auto path = QInputDialog::getItem(
                this, "Pending renders", "Select a pending output to remove", files, 0, false, &ok);
            if (ok)
                for (int j = 0; j < renderQueue.size(); j++)
                    if (renderQueue[j].args.value(4) == path) {
                        renderQueue.removeAt(j);
                        break;
                    }
        });
        auto engines = tools->addMenu("MP4 encoder");
        auto group = new QActionGroup(this);
        for (auto flag : QStringList{"", "--nvenc", "--qsv", "--amf", "--cpu-encode"}) {
            auto item = engines->addAction(flag.isEmpty()      ? "Automatic at 4K"
                                           : flag == "--nvenc" ? "NVIDIA NVENC"
                                           : flag == "--qsv"   ? "Intel Quick Sync"
                                           : flag == "--amf"   ? "AMD AMF"
                                                               : "Software");
            group->addAction(item);
            item->setCheckable(true);
            item->setChecked(flag.isEmpty());
            connect(item, &QAction::triggered, this, [this, flag] { encoder = flag; });
        }
        gpuExport = tools->addAction("Render exports with OpenGL");
        gpuExport->setCheckable(true);
        gpuExport->setToolTip(
            "Use the graphics driver for artwork. 4K MP4 tries NVIDIA, Intel and AMD before software.");
        tools->addAction(
            "Automatic journey…", this, [&] { generate(false); }, QKeySequence("Ctrl+Shift+J"));
        tools->addAction("Expand artwork…", this, [&] { generate(true); });
        tools->addAction("Batch export…", this, [&] { batchExport(); }, QKeySequence("Ctrl+Shift+E"));
        tools->addSeparator();
        tools->addAction("Save route template…", this, [&] {
            if (steps().empty()) {
                note("Import artwork first.");
                return;
            }
            stop();
            auto file = QFileDialog::getSaveFileName(this, "Save motion and captions without artwork",
                                                     "Journey.ozt", "Omega template (*.ozt)");
            if (file.isEmpty())
                return;
            if (!file.endsWith(".ozt", Qt::CaseInsensitive))
                file += ".ozt";
            guard([&] {
                check(!QFileInfo::exists(file), "Choose a new template filename");
                writeFile(file, QJsonDocument(makeTemplate(project)).toJson());
                note("Saved template including caption text. Artwork and audio stay local.");
            });
        });
        tools->addAction("Apply route template…", this, [&] {
            if (steps().empty()) {
                note("Import artwork first.");
                return;
            }
            stop();
            auto file = QFileDialog::getOpenFileName(this, "Apply template to ordered artwork", {},
                                                     "Omega template (*.ozt)");
            if (file.isEmpty())
                return;
            guard([&] {
                auto draft = applyTemplate(project, QJsonDocument::fromJson(readFile(file)).object());
                if (QMessageBox::question(
                        this, "Apply template",
                        QString(
                            "Add a route for %1 scenes? This also updates the canvas, timing, "
                            "direction and captions for all routes.\n\n%2 × %3   ·   %4 fps   ·   %5 s "
                            "  ·   %6   ·   %7 captions\n\nUndo restores your previous settings.")
                            .arg(steps().size())
                            .arg(draft.w)
                            .arg(draft.h)
                            .arg(draft.fps)
                            .arg(draft.seconds)
                            .arg(draft.mode)
                            .arg(draft.captions.size())) != QMessageBox::Yes)
                    return;
                change([&] { project = draft; }, true, 0);
                seek(0);
            });
        });
        tools->addAction(
            "Camera keyframes and presets…", this, [&] { inspectMove(); }, QKeySequence("Ctrl+K"));
        tools->addAction("Route map", this, [&] { graph(); }, QKeySequence("Ctrl+G"));
        tools->addAction("Check project quality", this, [&] { review(); }, QKeySequence("Ctrl+R"));
        tools->addAction(
            "Perspective and edge colors…", this, [&] { alignPortal({}, true); },
            QKeySequence("Ctrl+Shift+P"));
        tools->addAction("Align portal…", this, [&] { alignPortal(); }, QKeySequence("Ctrl+Shift+A"));
        tools->addAction(
            "Endless camera…", this, [&] { endlessCamera(); }, QKeySequence("Ctrl+Shift+K"));
        tools->addAction("Check loop", this, [&] { checkLoop(); });
        tools->addAction("Import folder…", this, [&] {
            auto path = QFileDialog::getExistingDirectory(this, "Artwork folder");
            if (path.isEmpty())
                return;
            QDir dir(path);
            QStringList files;
            for (auto &f : dir.entryInfoList({"*.png", "*.jpg", "*.jpeg", "*.webp", "*.svg"},
                                             QDir::Files, QDir::Name | QDir::IgnoreCase))
                files << f.absoluteFilePath();
            addFiles(files);
        });
        auto view = menuBar()->addMenu("&View");
        accelerated = view->addAction("OpenGL preview");
        accelerated->setCheckable(true);
        connect(accelerated, &QAction::triggered, this, [this](bool on) {
            autoGpu = false;
            glFailed = false;
            invalidateFrames();
            request();
            bool ok = canvas->accelerate(on);
            accelerated->setChecked(on && ok);
            note(!ok  ? "OpenGL unavailable. Using CPU preview."
                 : on ? "OpenGL preview enabled. Export settings are in Journey."
                      : "CPU preview enabled.");
        });
        view->addAction("Clear preview frames", this, [&] {
            invalidateFrames();
            request();
            note("Preview frames cleared.");
        });
        auto safe = view->addAction(
            "Safe area", this,
            [&] {
                canvas->safe = !canvas->safe;
                canvas->redraw();
            },
            QKeySequence("Ctrl+L"));
        safe->setCheckable(true);
        auto high = view->addAction("High contrast");
        high->setCheckable(true);
        connect(high, &QAction::toggled, this, [this](bool on) {
            setStyleSheet(
                on ? "QWidget {color:white;background:black;} QPushButton,QComboBox,QDoubleSpinBox "
                     "{border:1px solid white;} QWidget:focus {border:2px solid #fcdb51;} "
                     "QListWidget::item:selected {background:#185c67;}"
                   : "");
        });
        view->addAction(
            "Step back", this, [&] { seek(timeline->value() - 1); }, QKeySequence("Ctrl+Left"));
        view->addAction(
            "Step forward", this, [&] { seek(timeline->value() + 1); }, QKeySequence("Ctrl+Right"));
        view->addAction("First frame", this, [&] { seek(0); }, QKeySequence("Home"));
        view->addAction("Last frame", this, [&] { seek(project.count() - 1); }, QKeySequence("End"));
        auto help = menuBar()->addMenu("&Help");
        help->addAction(
            "Guided workflow", this,
            [&] {
                QMessageBox::information(
                    this, "Create a journey",
                    "1. Import artwork or open a demo. Order scenes with Up and Down.\n2. Drag the "
                    "cyan portal to frame the next scene. Resize from its corner. Arrow keys nudge the "
                    "focused canvas. Shift increases the step.\n3. Set duration and direction. Ctrl+K "
                    "adds camera keys.\n4. Press Space to play, F to edit. Run Ctrl+R to check "
                    "quality.\n5. Save with Ctrl+S and export with Ctrl+E. Choose the same output to "
                    "resume after interruption.");
            },
            QKeySequence("F1"));
        auto rail = addToolBar("Camera tools");
        rail->setObjectName("cameraTools");
        addToolBar(Qt::LeftToolBarArea, rail);
        rail->setIconSize({22, 22});
        rail->setStyleSheet(
            "QToolBar{background:#10121c;border:0;padding:3px;spacing:5px} "
            "QToolButton{padding:7px;border-radius:6px} QToolButton:hover{background:#403765}");
        auto action = [&](QString icon, QString title, auto fn) {
            auto item = rail->addAction(glyph(icon, "#bdb5ff"), title);
            connect(item, &QAction::triggered, this, fn);
        };
        action("Open demo", "Project gallery", [this] { gallery({}, true); });
        action("Recent", "Recent projects", [this] { gallery(); });
        rail->addSeparator();
        action("Keys", "Camera studio", [this] { studio(); });
        action("Slow orbit", "Spatial paths and effects", [lensAction] { lensAction->trigger(); });
        action("Endless…", "Create endless loop", [this] { quickLoop(); });
        action("Route map", "Connect route nodes", [this] { graph(); });
        action("Reuse scene", "Layer stack", [this] { layerTree(); });
        action("Align…", "Depth-guided framing", [this] { photoDepth(true); });
        rail->addSeparator();
        action("Check quality", "Check project", [this] { review(); });
        action("Export", "Queue render", [this] { exportJob(true); });
        view->addAction(rail->toggleViewAction());
        help->addAction("Illustrated handbook", this, [this] {
            auto f = QCoreApplication::applicationDirPath() + "/Handbook.html";
            if (!QFileInfo::exists(f))
                f = QFileInfo("docs/Handbook.html").absoluteFilePath();
            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(f)))
                note("Cannot open handbook.");
        });
        help->addAction("Benchmark preview…", this, [this] {
            if (steps().empty()) {
                note("Open a project first.");
                return;
            }
            stop();
            auto state = project;
            auto size = QSize(state.w, state.h).scaled(960, 540, Qt::KeepAspectRatio);
            QProgressDialog progress("Measuring preview…", "Stop", 0, 16, this);
            progress.setWindowModality(Qt::WindowModal);
            progress.show();
            QString message;
            for (bool gpu : {false, true}) {
                QString name = gpu ? "OpenGL" : "CPU";
                try {
                    QElapsedTimer timer;
                    for (int i = -1; i < 8; i++) {
                        progress.setValue((gpu ? 8 : 0) + qMax(0, i));
                        if (progress.wasCanceled())
                            return;
                        if (i == 0)
                            timer.start();
                        ImagePipe::frame(state, qMax(i, 0) * state.count() / 8, size, true, gpu);
                    }
                    message += name + QString("    %1 ms/frame\n").arg(timer.elapsed() / 8., 0, 'f', 1);
                } catch (const std::exception &) {
                    message += name + "    unavailable\n";
                }
            }
            progress.close();
            QMessageBox::information(
                this, "Preview benchmark",
                QString("8 samples   •   %1 × %2\n").arg(size.width()).arg(size.height()) + message);
        });
        help->addAction("Performance report…", this, [this] {
            QString text = QString("Qt %1   ·   %2\nPreview %3   ·   %4 shown   ·   %5 skipped\nCache "
                                   "%6 KiB   ·   %7 hits\nQueued exports %8")
                               .arg(qVersion(), QSysInfo::prettyProductName(),
                                    canvas->surface ? "OpenGL" : "Software")
                               .arg(shown)
                               .arg(dropped)
                               .arg(frames.kib())
                               .arg(hits)
                               .arg(renderQueue.size());
            QMessageBox::information(this, "Session performance", text);
        });
        auto split = new QMainWindow;
        split->setDockOptions(QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks);
        auto dock = [&](QWidget *widget, QString name, Qt::DockWidgetArea area) {
            auto panel = new QDockWidget(name, split);
            panel->setObjectName(name);
            panel->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
            panel->setWidget(widget);
            split->addDockWidget(area, panel);
            view->addAction(panel->toggleViewAction());
            return panel;
        };
        layout->addWidget(split, 1);
        auto left = new QWidget;
        auto scenesPanel = dock(left, "Scene browser", Qt::LeftDockWidgetArea);
        auto nav = new QVBoxLayout(left);
        nav->setSpacing(5);
        nav->addWidget(heading("SCENES"));
        auto routes = new QHBoxLayout;
        nav->addLayout(routes);
        routes->addWidget(route, 1);
        button(routes, "Branch", [&] {
            auto name = QInputDialog::getText(this, "Duplicate route", "Route name").trimmed();
            if (!name.isEmpty() && !project.routes.contains(name) && !steps().empty())
                change(
                    [&] {
                        auto copy = steps();
                        project.routes[name] = copy;
                        project.active = name;
                    },
                    true);
        });
        connect(route, &QComboBox::currentTextChanged, this, [&](QString s) {
            if (!syncing)
                change([&] { project.active = s; }, true, 0);
        });
        ribbon->scenes = list;
        list->setItemDelegate(new SceneCard(list));
        list->setMouseTracking(true);
        list->setIconSize({104, 64});
        list->setUniformItemSizes(true);
        nav->addWidget(list, 1);
        search->setPlaceholderText("Find a scene…");
        search->addAction(glyph("Search"), QLineEdit::LeadingPosition);
        search->setClearButtonEnabled(true);
        nav->insertWidget(2, search);
        connect(search, &QLineEdit::textChanged, this, [this] { filterScenes(); });
        connect(search, &QLineEdit::returnPressed, this, [&] {
            for (int i = 0; i < list->count(); i++)
                if (!list->item(i)->isHidden()) {
                    list->setCurrentRow(i);
                    break;
                }
        });
        connect(list, &QListWidget::currentRowChanged, this, [this] {
            if (!syncing) {
                stop();
                edit = true;
                sync();
            }
        });
        auto importButton = button(
            nav, "Import artwork",
            [&] {
                auto files = QFileDialog::getOpenFileNames(this, "Import in order", {}, filters);
                addFiles(files);
            },
            "Ctrl+I");
        importButton->setObjectName("accent");
        auto actions = new QHBoxLayout;
        nav->addLayout(actions);
        for (int dir : {-1, 1})
            button(actions, dir < 0 ? "Up" : "Down", [&, dir] {
                int r = row();
                if (r >= 0 && r + dir >= 0 && r + dir < steps().size())
                    change([&] { steps().move(r, r + dir); }, true, r + dir);
            });
        removeScene = button(
            actions, "Remove",
            [&] {
                const int target = row();
                if (target < 0 || list->isRowHidden(target))
                    return;
                auto question = QString("Remove step %1 (%2) from this route?")
                                    .arg(target + 1)
                                    .arg(QFileInfo(list->item(target)->toolTip()).fileName());
                if (QMessageBox::question(this, "Remove scene", question,
                                          QMessageBox::Yes | QMessageBox::No,
                                          QMessageBox::No) == QMessageBox::Yes &&
                    row() == target && !list->isRowHidden(target))
                    change([&] { steps().removeAt(target); }, true);
            },
            "Delete");
        auto sceneTools = new QHBoxLayout;
        nav->addLayout(sceneTools);
        button(sceneTools, "Reuse scene", [&] {
            QStringList labels, ids;
            for (auto &s : project.scenes) {
                labels << QString::number(ids.size() + 1) + "  " + QFileInfo(s.file).fileName();
                ids << s.id;
            }
            auto k =
                labels.indexOf(QInputDialog::getItem(this, "Reuse", "Append scene", labels, 0, false));
            if (k >= 0)
                change([&] { steps().append(Step{ids[k]}); }, true, steps().size());
        });
        button(sceneTools, "Route map", [&] { graph(); });
        auto more = new QHBoxLayout;
        nav->addLayout(more);
        button(more, "Check quality", [&] { review(); });
        auto demosButton = button(more, "Open demo", [this] { gallery({}, true); });
        auto center = new QWidget;
        auto mid = new QVBoxLayout(center);
        split->setCentralWidget(center);
        auto bar = new QHBoxLayout;
        mid->addLayout(bar);
        bar->addWidget(heading("COMPOSITION"));
        bar->addStretch();
        bar->addWidget(routeInfo);
        welcome->importFiles = [this](QStringList files) { addFiles(files); };
        mid->addWidget(welcome, 1);
        auto start = new QVBoxLayout(welcome);
        start->addStretch(3);
        auto prompt = new QLabel("Create a zoom journey");
        prompt->setStyleSheet("background:transparent;font-size:21px;font-weight:600;color:#f1edff;");
        start->addWidget(prompt, 0, Qt::AlignHCenter);
        auto hint = new QLabel("Drop artwork here or explore a layered example.");
        hint->setStyleSheet("background:transparent;color:#b9bfd3;padding-bottom:10px;");
        start->addWidget(hint, 0, Qt::AlignHCenter);
        auto quick = new QHBoxLayout;
        start->addLayout(quick);
        quick->addStretch();
        button(quick, "Import artwork", [importButton] {
            importButton->click();
        })->setObjectName("accent");
        button(quick, "Open demo", [demosButton] { demosButton->click(); });
        quick->addStretch();
        auto guide = new QPushButton("Start a guided project");
        start->addWidget(guide, 0, Qt::AlignHCenter);
        connect(guide, &QPushButton::clicked, this, [this] {
            auto folder = QCoreApplication::applicationDirPath() + "/examples/Endless.ozm";
            if (!QFileInfo::exists(folder))
                folder = "examples/Endless.ozm";
            auto before = generation;
            load(folder, true);
            if (generation == before || steps().empty())
                return;
            if (QMessageBox::question(this, "1 / 3    Find the gate",
                                      "The cyan rectangle is the next scene. Open Camera studio and "
                                      "try a moving preset?") != QMessageBox::Yes)
                return;
            studio();
            if (QMessageBox::question(this, "2 / 3    Create a loop",
                                      "Make an endless route and preview it?") != QMessageBox::Yes)
                return;
            quickLoop();
            note("3 / 3    Space pauses playback. Save a copy with Ctrl+S or export with Ctrl+E.");
        });
        start->addStretch(2);
        mid->addWidget(canvas, 1);
        canvas->commit = [&](Step s) { change([&] { steps()[row()] = s; }); };
        auto transport = new QHBoxLayout;
        mid->addLayout(transport);
        play = button(
            transport, "Play",
            [&] {
                if (elapsed.isValid()) {
                    stop();
                    return;
                }
                if (row() < 0)
                    return;
                edit = false;
                if (autoGpu) {
                    autoGpu = false;
                    if (canvas->accelerate(true)) {
                        accelerated->setChecked(true);
                        invalidateFrames();
                    }
                }
                base = timeline->value() == timeline->maximum() ? 0 : timeline->value();
                hits = shown = dropped = 0;
                if (project.shutter && quality->currentIndex() != 3)
                    invalidateFrames();
                else
                    ++epoch;
                timeline->setValue(base);
                lastShown = -1;
                startAudio();
                elapsed.start();
                play->setText("Pause");
                play->setAccessibleName("Pause");
                play->setToolTip("Pause (Space)");
                play->setIcon(glyph("Pause", "#ffffff"));
                request();
            },
            "Space");
        button(
            transport, "Edit portal",
            [&] {
                stop();
                edit = true;
                sync();
            },
            "F");
        button(transport, "Keys", [&] {
            if (row() >= 0) {
                edit = true;
                sync();
                inspectMove();
            }
        });
        button(transport, "Align…", [&] { alignPortal(); })->setToolTip("Align portal (Ctrl+Shift+A)");
        button(transport, "Endless…", [&] {
            endlessCamera();
        })->setToolTip("Pan, zoom, parallax and looping (Ctrl+Shift+K)");
        auto loop = button(transport, "Check loop", [&] { checkLoop(); });
        loop->setText({});
        loop->setFixedWidth(34);
        transport->addStretch();
        bar->insertWidget(1, qualityInfo);
        quality->addItems({"Auto", "540p proxy", "720p proxy", "Full"});
        bar->insertWidget(2, quality);
        connect(quality, &QComboBox::currentIndexChanged, this, [&] {
            invalidateFrames();
            request();
        });
        auto scroll = new QScrollArea;
        scroll->setMinimumWidth(270);
        left->setMinimumWidth(qMax(240, nav->minimumSize().width()));

        scroll->setWidgetResizable(true);
        auto inspector = new QWidget;
        scroll->setWidget(inspector);
        auto inspectorPanel = dock(scroll, "Inspector", Qt::RightDockWidgetArea);
        for (int dir : {-1, 1})
            view->addAction(
                dir < 0 ? "Previous motion key" : "Next motion key", this,
                [this, dir] {
                    int current = timeline->value(), best = dir > 0 ? project.count() : -1;
                    for (double pos : ribbon->markers) {
                        int n = qMin(project.count() - 1, qRound(project.count() * pos));
                        if ((n - current) * dir > 0 && (best - n) * dir > 0)
                            best = n;
                    }
                    if (best >= 0 && best < project.count()) {
                        stop();
                        seek(best);
                    }
                },
                QKeySequence(dir < 0 ? "Alt+Left" : "Alt+Right"));
        auto layouts = view->addMenu("Workspaces");
        for (int i = 0; i < 3; i++)
            layouts->addAction(QStringList{"Editing", "Scene review", "Focus"}[i], this, [=] {
                scenesPanel->setVisible(i < 2);
                inspectorPanel->setVisible(i == 0);
            });
        for (int i = 1; i <= 3; i++) {
            auto key = QString("workspaces/%1").arg(i);
            layouts->addAction(QString("Store layout %1").arg(i), this,
                               [=] { QSettings("Omega", "Studio").setValue(key, split->saveState()); });
            layouts->addAction(QString("Load layout %1").arg(i), this, [=, this] {
                if (!split->restoreState(QSettings("Omega", "Studio").value(key).toByteArray()))
                    note("Save this layout first.");
            });
        }
        view->addAction("Save workspace", this, [split] {
            QSettings("Omega", "Studio").setValue("workspace4", split->saveState());
        });
        view->addAction("Restore workspace", this, [split] {
            split->restoreState(QSettings("Omega", "Studio").value("workspace4").toByteArray());
        });
        view->addAction(
            "Full screen preview", this,
            [this] {
                if (row() < 0)
                    return;
                QDialog window(this, Qt::Window | Qt::FramelessWindowHint);
                window.setStyleSheet("background:black");
                auto preview = new QLabel(&window);
                preview->setAlignment(Qt::AlignCenter);
                auto space = new QShortcut(QKeySequence("Space"), &window);
                connect(space, &QShortcut::activated, &window, [this] { play->click(); });
                auto exit = new QShortcut(QKeySequence("F11"), &window);
                connect(exit, &QShortcut::activated, &window, &QDialog::reject);
                QTimer timer;
                connect(&timer, &QTimer::timeout, &window, [&] {
                    preview->resize(window.size());
                    auto img = canvas->image;
                    if (img.isNull())
                        return;
                    if (!canvas->captions.empty()) {
                        QPainter p(&img);
                        paintCaptions(p, img.size(), canvas->captions, canvas->captionRate,
                                      canvas->captionFrame);
                    }
                    preview->setPixmap(QPixmap::fromImage(
                        img.scaled(window.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
                });
                timer.start(32);
                window.showFullScreen();
                window.exec();
            },
            QKeySequence("F11"));
        auto spaces = new QComboBox;
        spaces->setAccessibleName("Workspace");
        spaces->addItems({"Edit", "Arrange", "Preview"});
        spaces->setToolTip("Workspace • F6 Edit, F7 Arrange, F8 Preview");
        bar->insertWidget(1, spaces);
        connect(spaces, &QComboBox::currentIndexChanged, this, [scenesPanel, inspectorPanel](int mode) {
            scenesPanel->setVisible(mode != 2);
            inspectorPanel->setVisible(mode == 0);
        });
        for (int i = 0; i < 3; ++i)
            view->addAction(
                spaces->itemText(i) + " workspace", this, [spaces, i] { spaces->setCurrentIndex(i); },
                QKeySequence(QString("F%1").arg(6 + i)));
        view->addAction("Video lane size…", this, [this] {
            bool ok = false;
            int h = QInputDialog::getInt(this, "Video lane size", "Height of each video track",
                                         ribbon->laneHeight, 20, 80, 4, &ok);
            if (ok) {
                ribbon->laneHeight = h;
                ribbon->setFixedHeight(ribbon->videoTop + int(project.clips.size()) * h + 20);
                fitTracks();
                ribbon->update();
            }
        });
        view->addAction("Track height…", this, [this] {
            bool ok = false;
            int h = QInputDialog::getInt(this, "Track height",
                                         "Timeline viewport in pixels (0 fits content)", trackHeight, 0,
                                         500, 10, &ok);
            if (ok) {
                trackHeight = h;
                fitTracks();
            }
        });
        auto form = new QFormLayout(inspector);
        form->addRow(heading("JOURNEY"));
        auto combo = [&](QString label, QComboBox *box, QStringList items, auto fn) {
            form->addRow(label, box);
            box->addItems(items);
            connect(box, &QComboBox::currentTextChanged, this, [&, fn](QString s) {
                if (!syncing)
                    change([&] { fn(s); });
            });
        };
        combo("Canvas", format, {"Landscape", "Vertical", "Square"}, [&](QString s) {
            project.w = s == "Landscape" ? 1920 : 1080;
            project.h = s == "Vertical" ? 1920 : 1080;
        });
        combo("Direction", mode, {"Forward", "Reverse", "Loop", "Ping-pong"},
              [&](QString s) { project.mode = s; });
        combo("FPS", rate, {"24", "25", "30", "60"}, [&](QString s) { project.fps = s.toInt(); });
        auto field = [&](QString name, double lo, double hi, auto fn) {
            auto b = fields[name] = new QDoubleSpinBox;
            b->setRange(lo, hi);
            b->setDecimals(name == "Seconds" ? 0 : 2);
            b->setKeyboardTracking(false);
            form->addRow(name, b);
            connect(b, &QDoubleSpinBox::valueChanged, this, [&, name, fn](double v) {
                if (!syncing && (row() >= 0 || name == "Seconds"))
                    change([&] { fn(v); });
            });
        };
        field("Seconds", 1, 3600, [&](double v) { project.seconds = int(v); });
        form->addRow(heading("PORTAL   /   %"));
        field("Left", 0, 99.5, [&](double v) {
            auto &s = steps()[row()];
            s.x = qMin(1 - s.r, v / 100);
        });
        field("Top", 0, 99.5, [&](double v) {
            auto &s = steps()[row()];
            s.y = qMin(1 - s.r, v / 100);
        });
        field("Scale", .5, 95, [&](double v) {
            auto &s = steps()[row()];
            s.r = std::min({v / 100, 1 - s.x, 1 - s.y});
        });
        auto perspectiveButton = new QPushButton("Perspective and edge colors…");
        form->addRow(perspectiveButton);
        connect(perspectiveButton, &QPushButton::clicked, this, [&] { alignPortal({}, true); });
        field("Mid X", -50, 50, [&](double v) { steps()[row()].panX = v / 100; });
        field("Mid Y", -50, 50, [&](double v) { steps()[row()].panY = v / 100; });
        field("Rotation", -180, 180, [&](double v) { steps()[row()].rotation = v; });
        combo("Blend", transition, {"Hard", "Feather", "Dissolve"}, [&](QString s) {
            if (row() >= 0) {
                auto &t = steps()[row()];
                t.transition = s;
                if (s == "Feather" && !t.feather)
                    t.feather = 16;
            }
        });
        field("Feather", 0, 256, [&](double v) { steps()[row()].feather = v; });
        field("Time weight", 0, 10000, [&](double v) { steps()[row()].weight = v; });
        field("Hold", 0, 3600, [&](double v) { steps()[row()].hold = v; });
        auto extra = new QVBoxLayout;
        form->addRow(extra);
        button(extra, "Camera keyframes and presets…", [&] { inspectMove(); });
        button(extra, "Draw / reset mask", [&] {
            if (row() < 0)
                return;
            change([&] {
                auto &m = steps()[row()].mask;
                if (m.empty())
                    m = QPolygonF{{.5, 0}, {1, .5}, {.5, 1}, {0, .5}};
                else
                    m.clear();
            });
            note("Drag gold vertices. Double-click to insert a point. Right-click to remove one.");
        });
        button(extra, "Shape / smooth mask…", [&] {
            if (row() < 0)
                return;
            bool ok = false;
            auto choice = QInputDialog::getItem(
                this, "Portal mask", "Shape",
                {"Ellipse", "Rounded rectangle", "Hexagon", "Smooth current polygon"}, 0, false, &ok);
            if (!ok)
                return;
            change([&] {
                auto &mask = steps()[row()].mask;
                mask = shapeMask(choice, mask);
            });
        });
        button(extra, "Mask coordinates…", [&] {
            if (row() < 0)
                return;
            Arr pts;
            for (auto v : steps()[row()].mask)
                pts.append(Arr{v.x(), v.y()});
            bool ok;
            auto raw = QInputDialog::getText(
                this, "Mask", "Normalized vertices around centre. [] resets.", QLineEdit::Normal,
                pts.empty() ? "[[0.5,0],[1,0.5],[0.5,1],[0,0.5]]"
                            : QString::fromUtf8(QJsonDocument(pts).toJson(QJsonDocument::Compact)),
                &ok);
            if (ok)
                change([&] {
                    auto doc = QJsonDocument::fromJson(raw.toUtf8());
                    check(doc.isArray(), "Expected array");
                    QPolygonF poly;
                    for (auto a : doc.array()) {
                        auto v = a.toArray();
                        poly << QPointF(v.at(0).toDouble(-1), v.at(1).toDouble(-1));
                    }
                    steps()[row()].mask = poly;
                });
        });
        form->addRow(heading("ARTWORK"));
        field("Exposure", -4, 4, [&](double v) { scene().exposure = v; });
        field("Warmth", -1, 1, [&](double v) { scene().warmth = v; });
        field("Contrast", 0, 2, [&](double v) { scene().contrast = v; });
        field("Saturation", 0, 2, [&](double v) { scene().saturation = v; });
        field("Gamma", .25, 4, [&](double v) { scene().gamma = v; });
        for (auto name : {"Exposure", "Warmth", "Contrast", "Saturation", "Gamma"})
            fields[name]->setSingleStep(.05);
        auto layers = new QVBoxLayout;
        button(layers, "Reset color", [&] {
            if (row() >= 0)
                change([&] {
                    auto &s = scene();
                    s.exposure = s.warmth = 0;
                    s.contrast = s.saturation = s.gamma = 1;
                });
        });
        form->addRow(layers);
        button(layers, "Toggle fit / crop", [&] {
            if (row() >= 0)
                change([&] { scene().fit = !scene().fit; });
        });
        button(layers, "Add overlay", [&] {
            if (row() < 0)
                return;
            auto f = QFileDialog::getOpenFileName(this, "Overlay", {}, filters);
            if (!f.isEmpty())
                change([&] {
                    ImagePipe::thumb(f);
                    scene().overlays << f;
                });
        });
        button(layers, "Relink artwork", [&] {
            if (row() < 0)
                return;
            auto f = QFileDialog::getOpenFileName(this, "Relink", {}, filters);
            if (!f.isEmpty())
                change(
                    [&] {
                        auto a = ImagePipe::thumb(f, true);
                        scene().file = f;
                        scene().hash = a.hash;
                    },
                    true);
        });
        button(layers, "Remove last overlay", [&] {
            if (row() >= 0 && !scene().overlays.empty())
                change([&] {
                    scene().overlays.removeLast();
                    scene().planes[scene().overlays.size()] = {};
                });
        });
        auto trackbar = new QHBoxLayout;
        layout->addLayout(trackbar);
        trackbar->addWidget(heading("  TRACKS   "));
        ribbon->selectLayer = [this](int i, int j) { selectVideo(i, j); };
        ribbon->retimeKey = [this](int i, int j, int t) {
            if (project.clips[i].motion[j].percent != t)
                change([&] {
                    project.clips[i].motion[j].percent = t;
                    project.validate();
                });
            selectVideo(i, j);
        };
        canvas->place = [this](int i, VideoKey pose) {
            int j = -1;
            change([&] {
                auto &v = project.clips[i];
                if (pose.percent == 0) {
                    v.x = pose.x;
                    v.y = pose.y;
                    v.scale = pose.scale;
                } else {
                    j = 0;
                    while (j < v.motion.size() && v.motion[j].percent < pose.percent)
                        ++j;
                    if (j < v.motion.size() && v.motion[j].percent == pose.percent) {
                        auto &k = v.motion[j];
                        k.x = pose.x;
                        k.y = pose.y;
                        k.scale = pose.scale;
                    } else
                        v.motion.insert(j, pose);
                }
                project.validate();
            });
            selectVideo(i, j);
        };
        ribbon->editClip = [this](int index) {
            stop();
            auto draft = project;
            int frame = timeline->value();
            if (videoDialog(this, draft, frame, index)) {
                change([&] { project = draft; });
                seek(frame);
            }
        };
        ribbon->transition = [this](int i, int frames) {
            if (project.clips[i].transitionFrames == frames)
                return;
            stop();
            change([&] {
                project.clips[i].transitionFrames = frames;
                project.validate();
            });
        };
        ribbon->moveClip = [this](int i, int first, int last, int handle) {
            stop();
            change([&] {
                auto &v = project.clips[i];
                if (handle < 0)
                    v.trim += (first - v.first) / double(project.fps);
                v.first = first;
                v.last = last;
                if (handle) {
                    auto meta = probeVideo(v.file);
                    check(v.trim >= 0 &&
                              v.trim + (last - first - 1) / double(project.fps) < meta.duration,
                          "Trim exceeds the available footage.");
                }
                project.validate();
            });
            seek(project.clips[i].first);
        };
        ribbon->addClip = [this](QString file, int frame) {
            stop();
            change([&] {
                auto meta = probeVideo(file);
                VideoLayer v;
                v.file = file;
                v.hash = digest(file);
                v.first = frame;
                v.last = qMin(project.count(),
                              frame + qBound(1, int(meta.duration * project.fps), 30 * project.fps));
                project.clips.append(v);
            });
            seek(frame);
        };
        button(
            trackbar, "Video…",
            [this] {
                if (steps().empty()) {
                    note("Open a journey or import artwork first.");
                    return;
                }
                if (project.clips.empty()) {
                    ribbon->editClip(-1);
                    return;
                }
                QMenu choices(this);
                if (project.clips.size() < VideoLayer::limit)
                    choices.addAction("Add video layer…", this, [this] { ribbon->editClip(-1); });
                for (int i = 0; i < project.clips.size(); ++i) {
                    auto &v = project.clips[i];
                    choices.addAction(
                        QString("Edit V%1   %2").arg(i + 1).arg(QFileInfo(v.file).fileName()), this,
                        [this, i] { ribbon->editClip(i); });
                }
                choices.exec(ribbon->mapToGlobal(QPoint(0, 0)));
            },
            "Ctrl+Shift+V");
        blur->addItem("Blur off", 0);
        for (int angle : {90, 180, 360})
            blur->addItem(QString("Blur %1°").arg(angle), angle);
        blur->setToolTip(
            "Four samples in Full, paused preview and export. Proxy playback bypasses blur.");
        blur->setAccessibleName("Motion blur shutter angle");
        trackbar->addWidget(blur);
        connect(blur, &QComboBox::currentIndexChanged, this, [this](int) {
            if (syncing)
                return;
            int frame = timeline->value();
            change([&] { project.shutter = blur->currentData().toInt(); });
            seek(frame);
        });
        button(
            trackbar, "Captions",
            [&] {
                if (steps().isEmpty())
                    return;
                stop();
                auto draft = project;
                auto frame = timeline->value();
                if (captionDialog(this, draft, frame)) {
                    change([&] { project = draft; });
                    seek(frame);
                }
            },
            "Ctrl+T");
        button(
            trackbar, "Narration",
            [&] {
                if (steps().isEmpty())
                    return;
                stop();
                auto draft = project;
                if (audioDialog(this, draft, timeline->value()))
                    change([&] { project = draft; });
            },
            "Ctrl+M");
        button(
            trackbar, "Track 2",
            [&] {
                if (steps().isEmpty())
                    return;
                if (project.audio.file.isEmpty()) {
                    note("Choose a WAV in Narration before adding track 2.");
                    return;
                }
                stop();
                auto draft = project;
                int frame = timeline->value();
                if (audioDialog(this, draft, frame, true)) {
                    change([&] { project = draft; });
                    seek(frame);
                }
            },
            "Ctrl+Shift+M");
        trackbar->addWidget(tracks);
        tracks->setMinimumWidth(0);
        tracks->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        trackbar->setStretchFactor(tracks, 1);
        trackbar->addWidget(peakLabel);
        trackbar->addWidget(mute);
        volume->setRange(0, 100);
        volume->setValue(100);
        volume->setFixedWidth(110);
        volume->setAccessibleName("Preview volume");
        volume->setToolTip("Monitor volume only. Use Narration to change exported gain.");
        trackbar->addWidget(volume);
        auto adjustVolume = [this] {
            monitor.volume.store(mute->isChecked() ? 0.f : volume->value() / 100.f);
        };
        connect(mute, &QCheckBox::toggled, this, adjustVolume);
        connect(volume, &QSlider::valueChanged, this, adjustVolume);
        trackView->setFrameShape(QFrame::NoFrame);
        trackView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        trackView->setWidget(ribbon);
        layout->addWidget(trackView);
        magnify->addItems({"Fit", "2×", "4×", "8×", "16×"});
        magnify->setAccessibleName("Timeline zoom");
        connect(magnify, &QComboBox::currentIndexChanged, this, [this] { fitTracks(); });
        ribbon->retime = [&](int i, int first, int last) {
            if (i < 0 || i >= project.captions.size())
                return;
            change([&] {
                project.captions[i].first = first;
                project.captions[i].last = last;
            });
            seek(first);
        };
        ribbon->seek = [&](int x) {
            stop();
            edit = false;
            timeline->setValue(qint64(project.count()) * x / qMax(1, ribbon->width()));
            request();
        };
        auto time = new QHBoxLayout;
        layout->addLayout(time);
        time->addWidget(heading("  TIMELINE   "));
        time->addWidget(magnify);
        auto stepFrame = [this](int dir, bool key) {
            if (steps().empty())
                return;
            int frame = timeline->value();
            if (!key) {
                seek(frame + dir);
                return;
            }
            int next = dir > 0 ? project.count() - 1 : 0;
            for (const auto &clip : project.clips) {
                auto consider = [&](int t) {
                    int f = clip.first + qRound((clip.last - clip.first - 1) * t / 100.);
                    if ((f - frame) * dir > 0 && (f - next) * dir < 0)
                        next = f;
                };
                consider(0);
                consider(100);
                for (auto k : clip.motion)
                    consider(k.percent);
                for (const auto &m : clip.style.extraMasks) {
                    for (int t : m.maskKeys.keys())
                        consider(t);
                    for (int t : m.opacityKeys.keys())
                        consider(t);
                    for (int t : m.featherKeys.keys())
                        consider(t);
                }
                for (int t : clip.style.maskKeys.keys())
                    consider(t);
                for (int t : clip.style.opacityKeys.keys())
                    consider(t);
                for (int t : clip.style.featherKeys.keys())
                    consider(t);
            }
            seek(next);
        };
        auto keyNav = [&](QString title, int dir, bool key) {
            auto b = new QPushButton(title);
            b->setToolTip(key ? "Jump to a video boundary, motion key, pink mask, gold opacity or blue "
                                "feather key"
                              : "Move one frame");
            b->setAutoRepeat(!key);
            connect(b, &QPushButton::clicked, this, [stepFrame, dir, key] { stepFrame(dir, key); });
            time->addWidget(b);
        };
        keyNav("‹ Key", -1, true);
        keyNav("−1", -1, false);
        time->addWidget(timeline, 1);
        keyNav("+1", 1, false);
        keyNav("Key ›", 1, true);
        time->addWidget(clock);
        connect(timeline, &QSlider::sliderPressed, this, [&] { stop(); });
        connect(timeline, &QSlider::actionTriggered, this, [&](int) { stop(); });
        connect(timeline, &QSlider::valueChanged, this, [&](int) {
            if (!syncing) {
                edit = false;
                request();
            }
        });
        connect(&tick, &QTimer::timeout, this, [&] {
            if (elapsed.isValid()) {
                qint64 n = base + elapsed.elapsed() * project.fps / 1000;
                if (monitor.playing()) {
                    auto cursor = monitor.position.load();
                    n = cursor * project.fps / Narration::rate;
                    if (cursor != lastAudio) {
                        lastAudio = cursor;
                        lastTick = elapsed.elapsed();
                    } else if (elapsed.elapsed() - lastTick > 750) {
                        monitor.stop();
                        base = int(n % project.count());
                        elapsed.restart();
                        note("Audio device stopped. Continuing visual preview.");
                    }
                }
                if (n >= project.count() && project.mode != "Loop" && project.mode != "Ping-pong") {
                    stop();
                    n = project.count() - 1;
                }
                timeline->setValue(n % project.count());
            }
            int n = timeline->value(), fps = project.fps;
            if (ribbon->width() !=
                qMin(32000, trackView->viewport()->width() * (1 << magnify->currentIndex())))
                fitTracks();
            if (ribbon->pos != double(n) / project.count()) {
                ribbon->pos = double(n) / project.count();
                if (magnify->currentIndex() > 0 && ribbon->drag < 0)
                    trackView->ensureVisible(int(ribbon->pos * ribbon->width()), 0, 36, 0);
                ribbon->update();
            }
            clock->setText(QString(" %1:%2:%3  ")
                               .arg(n / fps / 60, 2, 10, QChar('0'))
                               .arg(n / fps % 60, 2, 10, QChar('0'))
                               .arg(n % fps, 2, 10, QChar('0')));
            preview();
        });
        tick.setTimerType(Qt::PreciseTimer);
        tick.setTimerType(Qt::PreciseTimer);
        tick.start(8);
        connect(&autosave, &QTimer::timeout, this, [&] { backup(); });
        autosave.start(20000);
        connect(&worker, &QProcess::readyReadStandardOutput, this, [&] {
            progress += worker.readAllStandardOutput();
            while (progress.contains('\n')) {
                auto pos = progress.indexOf('\n');
                auto o = QJsonDocument::fromJson(progress.left(pos)).object();
                progress.remove(0, pos + 1);
                if (o["stage"] == "encoder-fallback")
                    note("NVENC unavailable. Encoding with CPU…");
                else if (o["stage"] == "cpu-fallback")
                    note("OpenGL unavailable. Continuing with CPU rendering.");
                else if (o["stage"] == "rendering")
                    note("Rendering artwork with OpenGL…");
                else if (o["stage"] == "batch") {
                    batchLabel = QString("Batch %1/%2  ·  %3  ·  ")
                                     .arg(o["index"].toInt())
                                     .arg(o["jobs"].toInt())
                                     .arg(o["file"].toString());
                    pauseButton->show();
                    note(batchLabel + "Validating…");
                } else if (o["stage"] == "paused")
                    note("Checkpoint saved. Export paused.");
                else if (o["stage"] == "encoding") {
                    pauseButton->hide();
                    note(batchLabel + "Encoding and checking video…");
                } else if (o.contains("frame"))
                    note(batchLabel +
                         QString("Rendering %1 / %2").arg(o["frame"].toInt()).arg(o["total"].toInt()));
                else
                    note(batchLabel + "Encoding and checking video…");
            }
        });
        connect(&worker, &QProcess::finished, this, [&](int code, QProcess::ExitStatus st) {
            pauseButton->hide();
            exportButton->setText("Export");
            note(!code && st == QProcess::NormalExit
                     ? (batchFolder.isEmpty()
                            ? (worker.arguments().value(0) == "depth"
                                   ? QString(
                                         "Depth package ready. Open the .ozmp to edit the new route.")
                                   : QString("Export complete"))
                            : "Batch complete  ·  " + batchFolder)
                     : "Export interrupted. " +
                           QString::fromUtf8(worker.readAllStandardError()).left(200) +
                           (batchFolder.isEmpty() ? QString() : "  ·  " + batchFolder));
            batchFolder.clear();
            if (!renderQueue.isEmpty()) {
                while (!renderQueue.empty() && worker.state() == QProcess::NotRunning) {
                    auto next = renderQueue.takeFirst();
                    guard([&] { startExport(next.args, &next.state); });
                }
            }
        });
        QList<QAction *> bindings;
        for (auto menu : {tools, view})
            for (auto action : menu->actions())
                if (!action->shortcut().isEmpty()) {
                    action->setShortcut(
                        QKeySequence(QSettings("Omega", "Studio")
                                         .value("keys/" + action->text(), action->shortcut().toString())
                                         .toString()));
                    bindings << action;
                }
        view->addAction("Customize shortcuts…", this, [this, bindings] {
            QDialog dialog(this);
            dialog.setWindowTitle("Customize shortcuts");
            auto form = new QFormLayout(&dialog);
            auto list = new QComboBox;
            auto keys = new QKeySequenceEdit;
            for (auto action : bindings)
                list->addItem(action->text());
            form->addRow("Command", list);
            form->addRow("Shortcut", keys);
            keys->setKeySequence(bindings.first()->shortcut());
            connect(list, &QComboBox::currentIndexChanged, &dialog,
                    [&](int i) { keys->setKeySequence(bindings[i]->shortcut()); });
            auto save = new QPushButton("Save");
            form->addRow(save);
            connect(save, &QPushButton::clicked, &dialog, [&] {
                auto selected = bindings[list->currentIndex()];
                auto key = keys->keySequence();
                if (key.isEmpty())
                    return;
                for (auto action : findChildren<QAction *>())
                    if (action != selected && action->shortcut() == key) {
                        QMessageBox::warning(&dialog, "Shortcut", "Already in use.");
                        return;
                    }
                for (auto shortcut : findChildren<QShortcut *>())
                    if (shortcut->key() == key) {
                        QMessageBox::warning(&dialog, "Shortcut", "Reserved by toolbar.");
                        return;
                    }
                selected->setShortcut(key);
                QSettings("Omega", "Studio").setValue("keys/" + selected->text(), key.toString());
                dialog.accept();
            });
            dialog.exec();
        });
        refresh();
        if (!file.isEmpty())
            load(file);
        note("Ctrl+N creates a project. Space plays the journey. F returns to portal editing.");
    }
};
} // namespace oz
int main(int argc, char **argv) {
    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "image-worker-gl") {
        QGuiApplication app(argc, argv);
        return oz::serveImages(true);
    }
    if (argc > 1 && QStringList{"image-worker", "render", "align", "batch", "journey", "expand",
                                "depth", "template", "apply-template"}
                        .contains(QString::fromLocal8Bit(argv[1]))) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication app(argc, argv);
        if (app.arguments().at(1) == "image-worker")
            return oz::serveImages();
        return oz::cli(app.arguments());
    }
    if (argc > 1 &&
        QStringList{"validate", "inspect", "recipe", "render", "package", "unpack"}.contains(
            QString::fromLocal8Bit(argv[1]))) {
        QCoreApplication app(argc, argv);
        return oz::cli(app.arguments());
    }
    QApplication app(argc, argv);
    app.setApplicationName("Omega Infinite Zoom Studio");
    app.setStyle("Fusion");
    app.setStyleSheet(R"(
 QWidget{background:#151722;color:#dce4ed;font-size:13px;}
 QSplitter::handle{background:#0b0d15;}
 QSplitter::handle:hover{background:#8677e0;}
 QMenuBar{padding:2px;background:#10121c;}
 QMenuBar::item:selected{background:#493d81;}
 QToolTip{background:#253447;color:#f0f6fc;padding:6px;border:1px solid #47627a;}
 QLineEdit,QTableWidget{background:#121820;padding:5px;border:1px solid #34394c;border-radius:4px;}
 QComboBox QAbstractItemView::item:selected,QMenu::item:selected{background:#493d81;}
 QMenu::item{padding:6px 25px 6px 12px;} QPushButton:focus,QComboBox:focus,QLineEdit:focus,QDoubleSpinBox:focus{border:1px solid #b8aaff;}
 QLabel#heading{color:#b9abff;font-weight:700;font-size:12px;letter-spacing:1px;padding:7px 0;}
 QPushButton,QComboBox,QDoubleSpinBox,QSpinBox{background:#222634;padding:6px;border-radius:6px;border:1px solid #34394c;}
 QPushButton:hover{background:#3c4a59;}QPushButton#accent{background:#7055df;color:#ffffff;font-weight:bold;}
 QListWidget,QScrollArea{border:0;}QListWidget::item{padding:7px;border-radius:5px;}
 QListWidget::item:selected{background:#41386d;color:#ffffff;}
 QScrollBar:vertical{background:#161b23;width:8px;}QScrollBar::handle:vertical{background:#40505e;border-radius:3px;min-height:28px;}
 QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0px;}QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:#151a20;}
 QSlider::groove:horizontal{background:#34424e;height:10px;border-radius:4px;}
 QSlider::sub-page:horizontal{background:#8065f1;}QSlider::handle:horizontal{background:#c5bcff;width:7px;margin:-5px 0;}
 QPushButton#compareDepth:checked{background:#443774;border-color:#ab98fa;color:white;}
 QPushButton#camera{color:#e1d9ff;background:#362e59;border-color:#7565b6;}
 QPushButton#accent:hover,QPushButton#camera:hover{background:#8067ef;}
 QPushButton:pressed{background:#443773;}
 QPushButton:disabled,QComboBox:disabled,QDoubleSpinBox:disabled{color:#858da5;}
 QPushButton:focus,QPushButton#accent:focus,QPushButton#camera:focus,QComboBox:focus,QSpinBox:focus,QDoubleSpinBox:focus{border-color:#ddd5ff;}
 QListWidget::item:hover{background:#292b43;}
 QStatusBar{color:#aab7c9;}
 )");
    oz::Editor editor(app.arguments().value(1));
    editor.show();
    QSettings health("Omega", "Studio");
    const bool session = app.arguments().size() <= 2 && QGuiApplication::platformName() != "offscreen";
    if (session) {
        if (health.value("activeSession", false).toBool() && app.arguments().size() == 1 &&
            QSettings(QSettings::IniFormat, QSettings::UserScope, "Omega", "InfiniteZoom")
                .contains("lastSnapshot")) {
            QTimer::singleShot(0, &editor, [&editor] {
                if (QMessageBox::question(&editor, "Recovery",
                                          "Open the most recent autosave as a recovered copy?") ==
                    QMessageBox::Yes)
                    editor.versions(true);
            });
        } else if (health.value("activeSession", false).toBool())
            editor.statusBar()->showMessage("An earlier session did not close normally. Open your "
                                            "project to check autosave recovery.",
                                            12000);
        health.setValue("activeSession", true);
        health.setValue("lastLaunch", QDateTime::currentDateTimeUtc());
        health.sync();
    }
    if (app.arguments().value(2) == "--alignment-test" ||
        app.arguments().value(2) == "--perspective-test") {
        QTimer::singleShot(500, &editor, [&] {
            app.exit(editor.alignmentSmoke(app.arguments().value(3),
                                           app.arguments().value(2) == "--perspective-test")
                         ? 0
                         : 1);
        });
    }
    if (app.arguments().value(2) == "--preview-test" || app.arguments().value(2) == "--gl-test") {
        QTimer::singleShot(500, &editor, [&] {
            app.exit(editor.previewSmoke(app.arguments().at(2) == "--gl-test", app.arguments().value(3))
                         ? 0
                         : 1);
        });
    }
    if (app.arguments().value(2) == "--layers-test" || app.arguments().value(2) == "--gallery-test")
        QTimer::singleShot(500, &editor, [&] {
            bool result = app.arguments().value(2) == "--layers-test"
                              ? editor.layersSmoke(app.arguments().value(3))
                              : editor.gallerySmoke(app.arguments().value(3));
            app.exit(result ? 0 : 1);
        });
    if (app.arguments().value(2) == "--flight-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.flightSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--optics-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.opticsSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--studio-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.studioSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--camera-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.cameraSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--search-test")
        QTimer::singleShot(500, &editor, [&] { app.exit(editor.searchSmoke() ? 0 : 1); });
    if (app.arguments().value(2) == "--demo-test")
        QTimer::singleShot(700, &editor,
                           [&] { app.exit(editor.demoSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--motion-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.motionSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--journey-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.generationSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().contains("--smoke-test")) {
        QTimer::singleShot(1800, &editor, [&] {
            auto canvas = editor.findChild<QListWidget *>();
            auto ok = canvas && canvas->count() >= 3 && editor.smoke();
            if (ok) {
                canvas->setCurrentRow(1);
                canvas->setCurrentRow(0);
            }
            if (app.arguments().size() == 4 && app.arguments().at(2) == "--smoke-test" &&
                !QFileInfo::exists(app.arguments().at(3)))
                ok = ok && editor.grab().save(app.arguments().at(3));
            app.exit(ok ? 0 : 1);
        });
    }
    int result = app.exec();
    if (session) {
        health.setValue("activeSession", false);
        health.setValue("lastExit", result);
    }
    return result;
}
