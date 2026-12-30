#pragma once
#include "core/studio.h"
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
    int dragging = 0;
    std::function<void()> changed;
    FlightView(Step &step, QSlider *time) : s(step), scrub(time) {
        setMinimumSize(400, 280);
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
        auto eye = Flight::sample(s.flight.eye, t), aim = Flight::sample(s.flight.aim, t);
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
                line << project(Flight::sample(points, i / 300.));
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
        p.setPen(Qt::white);
        p.drawText(14, 23,
                   "Camera  •  mint     Target  •  gold     " + QString::number(t * 100, 'f', 1) + "%");
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (view == 3)
            return;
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
        path().insert(dragging, Flight::sample(path(), dragging / 1000.));
        movePoint(e->position());
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragging && e->buttons())
            movePoint(e->position());
    }
    void mouseReleaseEvent(QMouseEvent *) override { dragging = 0; }
    void movePoint(QPointF p) {
        auto &v = path()[dragging];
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
    projection->addItems({"Front · XY", "Top · XZ", "Side · ZY", "Perspective guide"});
    auto active = new QComboBox;
    active->addItems({"Camera", "Target"});
    auto erase = new QPushButton("Delete key");
    auto clear = new QPushButton("Clear path");
    for (auto b : {projection, active})
        bar->addWidget(b);
    bar->addStretch();
    bar->addWidget(erase);
    bar->addWidget(clear);
    auto plot = new FlightView(s, scrub);
    layout->addWidget(plot, 1);
    layout->addWidget(new QLabel("Scrub to a time, click in an axis view to add a point and drag to "
                                 "move it. Perspective shows the direction guide."));
    plot->changed = [=] {
        plot->update();
        refresh();
    };
    QObject::connect(projection, &QComboBox::currentIndexChanged, tab, [=](int n) {
        plot->view = n;
        plot->update();
    });
    QObject::connect(active, &QComboBox::currentIndexChanged, tab, [=](int n) {
        plot->aiming = n;
        plot->update();
    });
    QObject::connect(erase, &QPushButton::clicked, tab, [=] {
        plot->path().remove(scrub->value());
        plot->changed();
    });
    QObject::connect(clear, &QPushButton::clicked, tab, [=] {
        plot->path().clear();
        plot->changed();
    });
    QObject::connect(scrub, &QSlider::valueChanged, tab, [=] { plot->update(); });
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
