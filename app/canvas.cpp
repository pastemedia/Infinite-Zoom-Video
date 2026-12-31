#include "canvas.h"
#include <QGuiApplication>

namespace oz {

GLPreview::GLPreview(QWidget *owner) : QOpenGLWidget(owner) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
}

void GLPreview::paintGL() {
    QPainter painter(this);
    draw(painter);
}

QRectF Canvas::videoBox() const {
    QRectF a = area();
    QSizeF s = QSizeF(media).scaled(a.size(), Qt::KeepAspectRatio) * pose.scale;
    QRectF r(QPointF(), appearance.crop(s).size());
    r.moveCenter(a.topLeft() + QPointF(a.width() * pose.x, a.height() * pose.y));
    return r;
}

void Canvas::deselect() {
    layer = -1;
    dragging = false;
    redraw();
}

QPointF Canvas::vertexPoint(int j) const {
    auto pt = portal.mask[j];
    if (!portal.quad.isEmpty())
        return projection().map(pt);
    return box().topLeft() + QPointF(pt.x() * box().width(), pt.y() * box().height());
}

QPointF Canvas::normalized(QPointF pt) const {
    if (!portal.quad.isEmpty()) {
        auto uv = projection().inverted().map(pt);
        return {qBound(0., uv.x(), 1.), qBound(0., uv.y(), 1.)};
    }
    auto v = pt - box().topLeft();
    return {qBound(0., v.x() / box().width(), 1.), qBound(0., v.y() / box().height(), 1.)};
}

void Canvas::keyPressEvent(QKeyEvent *e) {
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

void Canvas::mouseDoubleClickEvent(QMouseEvent *e) {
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

QRectF Canvas::area() const {
    QSize s = aspect.scaled(size() - QSize(36, 36), Qt::KeepAspectRatio);
    return QRectF((width() - s.width()) * .5, (height() - s.height()) * .5, s.width(), s.height());
}

QTransform Canvas::projection() const {
    auto a = area();
    return placement(portal, {1, 1}) * QTransform::fromScale(a.width(), a.height()) *
           QTransform::fromTranslate(a.x(), a.y());
}

QRectF Canvas::box() const {
    if (!portal.quad.isEmpty())
        return projection().mapRect(QRectF(0, 0, 1, 1));
    auto a = area();
    return QRectF(a.x() + portal.x * a.width(), a.y() + portal.y * a.height(), portal.r * a.width(),
                  portal.r * a.height());
}

bool Canvas::accelerate(bool enable) {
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

void Canvas::redraw() {
    if (surface && !surface->isValid())
        accelerate(false);
    if (surface)
        surface->update();
    else
        update();
}

void Canvas::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    if (surface)
        surface->setGeometry(rect());
}

void Canvas::paintEvent(QPaintEvent *) {
    if (surface)
        return;
    QPainter p(this);
    draw(p);
}

void Canvas::draw(QPainter &p) {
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

void Canvas::mousePressEvent(QMouseEvent *e) {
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

void Canvas::mouseMoveEvent(QMouseEvent *e) {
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

void Canvas::mouseReleaseEvent(QMouseEvent *e) {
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

QPolygonF shapeMask(const QString &choice, const QPolygonF &mask) {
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

} // namespace oz
