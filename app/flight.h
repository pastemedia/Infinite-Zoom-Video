#pragma once
#include "core/studio.h"
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
namespace oz {
class FlightView final : public QWidget {
  public:
    Step &s;
    QSlider *scrub;
    int view = 0;
    bool aiming = false;
    int dragging = 0, axis = -1;
    QPointF start;
    std::array<double, 3> origin{};
    QPointF direction(int i) const {
        std::array<double, 3> v{};
        v[i] = .25;
        auto q = project(v) - project({});
        return q * 46. / qMax(1., std::hypot(q.x(), q.y()));
    }
    std::function<void()> changed;
    FlightView(Step &step, QSlider *time) : s(step), scrub(time) {
        setMinimumSize(250, 145);
        setMouseTracking(true);
    }
    QPointF project(std::array<double, 3> v) const {
        double x = v[0], y = v[1], z = v[2];
        if (view == 1)
            y = -z;
        if (view == 2)
            x = z;
        if (view == 3) {
            x = (v[0] + z) * .59;
            y = .68 * y + .25 * (z - v[0]);
            double k = 1. / (1.15 + .15 * z);
            x *= k;
            y *= k;
        }
        return {width() * (.5 + .43 * x), height() * (.5 + .4 * y)};
    }
    Flight::Path &path() { return aiming ? s.flight.aim : s.flight.eye; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#0e1420"));
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = -10; i <= 10; i++) {
            p.setPen(QPen(QColor(i ? "#203046" : "#455e7c"), i ? 1 : 2));
            double f = i / 10.;
            auto grid = [&](double x, double y) {
                return project(view == 1   ? std::array<double, 3>{x, 0, y}
                               : view == 2 ? std::array<double, 3>{0, y, x}
                                           : std::array<double, 3>{x, y, 0});
            };
            p.drawLine(grid(f, -1), grid(f, 1));
            p.drawLine(grid(-1, f), grid(1, f));
        }
        double t = scrub->value() / 1000.;
        auto eye = s.flight.at(s.flight.eye, t), aim = s.flight.at(s.flight.aim, t);
        auto center = project(eye);
        QPolygonF cone;
        for (auto a : QPolygonF{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
            QPointF corner = project({aim[0] + .32 * a.x(), aim[1] + .18 * a.y(), aim[2] + .52});
            p.setPen(QPen(QColor("#537dab"), 1, Qt::DashLine));
            p.drawLine(center, corner);
            cone << corner;
        }
        p.setBrush(QColor(95, 145, 248, 36));
        p.drawPolygon(cone);
        for (bool target : {false, true}) {
            auto &points = target ? s.flight.aim : s.flight.eye;
            QColor color(target ? "#f1b66e" : "#53e4ce");
            p.setPen(QPen(color, 2));
            p.setBrush(color);
            QPolygonF line;
            for (int i = 0; i <= 300; i++)
                line << project(s.flight.at(points, i / 300.));
            p.drawPolyline(line);
            for (auto it = points.begin(); it != points.end(); ++it) {
                auto q = project(it.value());
                p.drawEllipse(q, 5, 5);
                if (target == aiming)
                    p.drawText(q + QPointF(9, -8), QString::number(it.key() / 10.) + "%");
            }
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(project(target ? aim : eye), 9, 9);
        }
        if (view == 3) {
            auto anchor = project(aiming ? aim : eye);
            for (int i = 0; i < 3; i++) {
                auto end = anchor + direction(i);
                QColor c(QStringList{"#ff7180", "#84e796", "#64aaff"}[i]);
                p.setPen(QPen(c, 3));
                p.drawLine(anchor, end);
                p.setBrush(c);
                p.drawEllipse(end, 5, 5);
                p.drawText(end + QPointF(5, -6), QString("XYZ").mid(i, 1));
            }
        }
        p.setPen(Qt::white);
        p.drawText(14, 23,
                   QStringList{"Front   XY", "Top   XZ", "Side   ZY", "Perspective"}[view] + "    " +
                       QString::number(t * 100, 'f', 1) + "%");
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (view == 3) {
            start = e->position();
            origin = s.flight.at(path(), scrub->value() / 1000.);
            if (path().size() >= 64 && !path().contains(scrub->value()))
                return;
            for (int i = 0; i < 3; i++)
                if (QLineF(start, project(origin) + direction(i)).length() < 12) {
                    axis = i;
                    dragging = scrub->value();
                    break;
                }
            return;
        }
        dragging = 0;
        for (auto it = path().begin(); it != path().end(); ++it)
            if (QLineF(project(it.value()), e->position()).length() < 10) {
                dragging = it.key();
                scrub->setValue(dragging);
                return;
            }
        if (path().size() >= 64 && !path().contains(scrub->value()))
            return;
        dragging = scrub->value();
        path().insert(dragging, s.flight.at(path(), dragging / 1000.));
        movePoint(e->position());
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragging && e->buttons())
            movePoint(e->position());
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        dragging = 0;
        axis = -1;
    }
    void movePoint(QPointF p) {
        auto &v = path()[dragging];
        if (axis >= 0) {
            v = origin;
            v[axis] =
                qBound(-1., v[axis] + QPointF::dotProduct(p - start, direction(axis)) / 6500., 1.);
            changed();
            return;
        }
        v[view == 2 ? 2 : 0] = qBound(-1., (p.x() / width() - .5) / .43, 1.);
        v[view == 1 ? 2 : 1] = qBound(-1., (p.y() / height() - .5) / .4 * (view == 1 ? -1 : 1), 1.);
        changed();
    }
};
inline FlightView *flightPanel(QTabWidget *tabs, Step &s, QSlider *scrub,
                               std::function<void()> refresh) {
    auto tab = new QWidget;
    tabs->addTab(tab, "Spatial paths");
    auto layout = new QVBoxLayout(tab);
    auto bar = new QHBoxLayout;
    layout->addLayout(bar);
    auto projection = new QComboBox;
    projection->addItems({"Front · XY", "Top · XZ", "Side · ZY", "Perspective", "Four views"});
    auto active = new QComboBox;
    active->addItems({"Camera", "Target"});
    auto erase = new QPushButton("Delete key");
    auto clear = new QPushButton("Clear path");
    for (auto b : {projection, active})
        bar->addWidget(b);
    bar->addStretch();
    bar->addWidget(erase);
    bar->addWidget(clear);
    projection->setCurrentIndex(4);
    auto grid = new QGridLayout;
    layout->addLayout(grid, 1);
    QList<FlightView *> views;
    for (int i = 0; i < 4; i++) {
        auto w = new FlightView(s, scrub);
        w->view = i;
        views << w;
        grid->addWidget(w, i / 2, i % 2);
    }
    auto plot = views.first();
    auto redraw = [views] {
        for (auto w : views)
            w->update();
    };
    for (auto w : views)
        w->changed = [=] {
            redraw();
            refresh();
        };
    QObject::connect(projection, &QComboBox::currentIndexChanged, tab, [=](int n) {
        for (auto w : views)
            w->setVisible(n == 4 || w->view == n);
    });
    QObject::connect(active, &QComboBox::currentIndexChanged, tab, [=](int n) {
        for (auto w : views)
            w->aiming = n;
        redraw();
    });
    auto controls = new QHBoxLayout;
    layout->addLayout(controls);
    auto smooth = new QSlider(Qt::Horizontal);
    smooth->setRange(0, 100);
    smooth->setValue(qRound(s.flight.curve * 100));
    controls->addWidget(new QLabel("Bézier flow"));
    controls->addWidget(smooth);
    QObject::connect(smooth, &QSlider::valueChanged, tab, [=, &s](int n) {
        s.flight.curve = n / 100.;
        plot->changed();
    });
    for (int i = 0; i < 2; i++) {
        auto box = new QCheckBox(i ? "Dolly zoom" : "Focus on target Z");
        controls->addWidget(box);
        box->setChecked(i ? s.flight.dollyZoom : s.flight.autofocus);
        QObject::connect(box, &QCheckBox::toggled, tab, [=, &s](bool b) {
            (i ? s.flight.dollyZoom : s.flight.autofocus) = b;
            plot->changed();
        });
    }
    auto route = new QComboBox;
    route->addItems({"Replace path…", "Orbit", "Fly through", "Dolly in", "Figure eight"});
    controls->addWidget(route);
    QObject::connect(route, &QComboBox::activated, tab, [=, &s](int n) {
        if (!n)
            return;
        plot->path().clear();
        s.flight.curve = 1;
        smooth->setValue(100);
        for (int i = 1; i < 12; i++) {
            double t = i / 12., a = t * 6.283185307, offset = .44 * (1 - std::cos(a));
            plot->path().insert(qRound(1000 * t), {n == 3 ? 0. : .7 * std::sin(a),
                                                   n == 4   ? .55 * std::sin(2 * a)
                                                   : n == 2 ? -.38 * offset
                                                            : 0.,
                                                   n == 4 ? 0. : offset});
        }
        route->setCurrentIndex(0);
        plot->changed();
    });
    layout->addWidget(new QLabel("Camera in mint   •   Target in gold      Add keys in an axis view or "
                                 "drag X, Y, Z in perspective."));
    QObject::connect(erase, &QPushButton::clicked, tab, [=] {
        plot->path().remove(scrub->value());
        plot->changed();
    });
    QObject::connect(clear, &QPushButton::clicked, tab, [=] {
        plot->path().clear();
        plot->changed();
    });
    QObject::connect(scrub, &QSlider::valueChanged, tab, redraw);
    auto fx = new QWidget;
    tabs->addTab(fx, "Lens & weather");
    auto form = new QGridLayout(fx);
    QStringList names = {"Spiral",     "Distortion",   "Anamorphic",   "Steady handheld",
                         "Fog",        "Dust",         "Rain",         "Snow",
                         "Light rays", "Moving shade", "Aperture disk"};
    for (int i = 0; i < names.size(); i++) {
        auto knob = new QSlider(Qt::Horizontal);
        knob->setRange(i <= Flight::Squeeze ? -100 : 0, 100);
        knob->setValue(qRound(s.flight.fx[i] * 100));
        auto value = new QLabel(QString::number(knob->value()) + "%");
        value->setMinimumWidth(48);
        form->addWidget(new QLabel(names[i]), i, 0);
        form->addWidget(knob, i, 1);
        form->addWidget(value, i, 2);
        QObject::connect(knob, &QSlider::valueChanged, tab, [&s, i, value, refresh](int n) {
            s.flight.fx[i] = n / 100.;
            value->setText(QString::number(n) + "%");
            refresh();
        });
    }
    return plot;
}
} // namespace oz
