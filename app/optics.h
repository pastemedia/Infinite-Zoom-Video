#pragma once
#include "controls.h"
#include "flight.h"
#include <QDrag>
#include <QDropEvent>
#include <QGridLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>

namespace oz {
class MotionTile final : public QToolButton {
  public:
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!(e->buttons() & Qt::LeftButton) || rect().contains(e->pos()))
            return QToolButton::mouseMoveEvent(e);
        setDown(false);
        auto drag = new QDrag(this);
        auto mime = new QMimeData;
        mime->setData("application/x-omega-motion", text().toUtf8());
        drag->setMimeData(mime);
        drag->setPixmap(icon().pixmap(144, 80));
        drag->exec(Qt::CopyAction);
        drag->deleteLater();
    }
};
class MotionDrop final : public QLabel {
  public:
    MotionDrop() : QLabel("Drop a motion here to apply it to this scene") {
        setAcceptDrops(true);
        setAlignment(Qt::AlignCenter);
        setStyleSheet("border:1px dashed #6986aa;padding:9px;color:#9adce3;");
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (dynamic_cast<MotionTile *>(e->source()))
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override {
        if (auto tile = dynamic_cast<MotionTile *>(e->source())) {
            e->acceptProposedAction();
            tile->click();
        }
    }
};
class CurvePlot final : public QWidget {
  public:
    Step &s;
    int channel = 0, index = 0, handle = 0;
    std::function<void(double)> changed;
    CurvePlot(Step &step) : s(step) { setMinimumSize(450, 245); }
    double value(CameraKey k) const {
        return channel == 0   ? k.dx * 2
               : channel == 1 ? k.dy * 2
               : channel == 2 ? k.stops / 2 - 1
                              : k.angle / 180;
    }
    QPointF point(int j, int h = 0) const {
        auto k = s.keys[j];
        double t = k.at, v = value(k);
        if (h) {
            double other =
                h < 0 ? (j ? s.keys[j - 1].at : 0) : (j + 1 < s.keys.size() ? s.keys[j + 1].at : 1);
            t += (other - t) / 3;
            v += (h < 0 ? k.in : k.out)[channel];
        }
        return {14 + t * (width() - 28), height() * (.5 - .22 * v)};
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#101621"));
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#31405a"));
        for (int i = 0; i < 11; i++) {
            int x = 14 + i * (width() - 28) / 10;
            p.drawLine(x, 0, x, height());
        }
        for (int i = -2; i <= 2; i++) {
            int y = int(height() * (.5 - .22 * i));
            p.drawLine(0, y, width(), y);
        }
        auto selected = channel;
        for (int c = 0; c < 4; c++) {
            channel = c;
            QPolygonF curve;
            for (int i = 0; i <= 400; i++)
                curve << QPointF(14 + i * (width() - 28) / 400.,
                                 height() * (.5 - .22 * value(poseKey(s, i / 400.))));
            QColor color(QStringList{"#5be9ca", "#e8b65e", "#bc98ff", "#ff7992"}[c]);
            if (selected != c)
                color.setAlpha(105);
            p.setPen(QPen(color, selected == c ? 3 : 1));
            p.drawPolyline(curve);
            p.drawText(16 + 85 * c, 20, QStringList{"Pan X", "Pan Y", "Zoom", "Roll"}[c]);
        }
        channel = selected;
        for (int j = 0; j < s.keys.size(); j++) {
            if (j == index)
                for (int h : {-1, 1}) {
                    p.setPen(QColor("#ffc768"));
                    p.drawLine(point(j), point(j, h));
                    p.setBrush(QColor("#ffc768"));
                    p.drawEllipse(point(j, h), 5, 5);
                }
            p.setBrush(j == index ? Qt::white : Qt::cyan);
            p.setPen(Qt::NoPen);
            p.drawEllipse(point(j), 6, 6);
        }
        if (s.keys.empty()) {
            p.setPen(Qt::white);
            p.drawText(rect(), Qt::AlignCenter, "Add a key in Camera studio first");
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (s.keys.empty())
            return;
        handle = 2;
        for (int h : {-1, 1})
            if (QLineF(point(index, h), e->position()).length() < 10) {
                handle = h;
                return;
            }
        for (int j = 0; j < s.keys.size(); j++)
            if (QLineF(point(j), e->position()).length() < 10) {
                index = j;
                handle = 0;
                update();
                changed(s.keys[j].at);
                return;
            }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (handle == 2 || s.keys.empty() || !(e->buttons() & Qt::LeftButton))
            return;
        auto &k = s.keys[index];
        double v = (.5 - e->position().y() / height()) / .22;
        if (handle)
            (handle < 0 ? k.in : k.out)[channel] = qBound(-1., v - value(k), 1.);
        else {
            v = qBound(-1., v, 1.);
            if (channel == 0)
                k.dx = v * .5;
            if (channel == 1)
                k.dy = v * .5;
            if (channel == 2)
                k.stops = 2 * (v + 1);
            if (channel == 3)
                k.angle = 180 * v;
            double t = (e->position().x() - 14) / (width() - 28);
            if (t > (index ? s.keys[index - 1].at : 0) &&
                t < (index + 1 < s.keys.size() ? s.keys[index + 1].at : 1))
                k.at = t;
        }
        update();
        changed(k.at);
    }
};

inline bool optics(QWidget *parent, Project &project, int index, const QImage &source,
                   QString shot = {}, bool paths = false) {
    auto draft = project;
    auto &s = draft.steps()[index];
    QDialog d(parent);
    d.setWindowTitle("Lens & curves");
    d.resize(940, 674);
    auto layout = new QVBoxLayout(&d);
    auto tabs = new QTabWidget;
    layout->addWidget(tabs, 1);
    auto rig = new QWidget;
    tabs->addTab(rig, "3D camera");
    auto body = new QHBoxLayout(rig);
    auto left = new QVBoxLayout;
    body->addLayout(left, 1);
    auto view = new QLabel;
    view->setAlignment(Qt::AlignCenter);
    view->setMinimumSize(410, 225);
    left->addWidget(view, 1);
    auto split = new QSlider(Qt::Horizontal);
    split->setRange(0, 100);
    split->setValue(0);
    left->addWidget(new QLabel("Compare original   /   edited"));
    left->addWidget(split);
    auto note = new QLabel("Track a point in the artwork with Target X and Y. Focus 0 is the base "
                           "plane. Positive values bring nearer overlays into focus.");
    note->setWordWrap(true);
    left->addWidget(note);
    auto controls = new QFormLayout;
    body->addLayout(controls);
    QStringList labels = {"Truck X",  "Crane Y",  "Dolly Z",     "Yaw",      "Pitch",
                          "Orbit",    "Handheld", "Aperture",    "Focus in", "Focus out",
                          "Target X", "Target Y", "Track target"};
    auto graph = new QWidget;
    tabs->addTab(graph, "Bézier graph");
    auto graphLayout = new QVBoxLayout(graph);
    auto channel = new QComboBox;
    channel->addItems({"Pan X", "Pan Y", "Zoom", "Roll"});
    graphLayout->addWidget(channel);
    graphLayout->addWidget(new QLabel("Drag a key to change position and value. Drag a gold tangent "
                                      "vertically to change acceleration."));
    auto plot = new CurvePlot(s);
    graphLayout->addWidget(plot, 1);
    auto groupBar = new QHBoxLayout;
    graphLayout->addLayout(groupBar);
    auto from = new QSpinBox, to = new QSpinBox, delta = new QSpinBox;
    from->setRange(0, 100);
    to->setRange(0, 100);
    to->setValue(100);
    delta->setRange(-99, 99);
    auto shift = new QPushButton("Move group");
    groupBar->addWidget(new QLabel("From %"));
    groupBar->addWidget(from);
    groupBar->addWidget(new QLabel("Through %"));
    groupBar->addWidget(to);
    groupBar->addWidget(new QLabel("Shift %"));
    groupBar->addWidget(delta);
    groupBar->addWidget(shift);
    QObject::connect(shift, &QPushButton::clicked, &d, [&] {
        auto copy = s.keys;
        double last = 0;
        for (auto &k : copy) {
            if (k.at >= from->value() / 100. && k.at <= to->value() / 100.)
                k.at += delta->value() / 100.;
            if (k.at <= last || k.at >= 1) {
                QMessageBox::warning(&d, "Move group", "Keys must remain ordered and inside the move.");
                return;
            }
            last = k.at;
        }
        s.keys = copy;
        plot->update();
        if (!copy.empty())
            plot->changed(copy[plot->index].at);
    });
    auto reset = new QPushButton("Flatten selected tangents");
    graphLayout->addWidget(reset);
    auto presets = new QWidget;
    tabs->addTab(presets, "Motion library");
    auto gallery = new QVBoxLayout(presets);
    auto filter = new QLineEdit;
    filter->setPlaceholderText("Find a motion by name…");
    filter->setClearButtonEnabled(true);
    gallery->addWidget(filter);
    gallery->addWidget(new MotionDrop);
    auto scroll = new QScrollArea;
    auto shelf = new QWidget;
    scroll->setWidgetResizable(true);
    scroll->setWidget(shelf);
    gallery->addWidget(scroll);
    auto cards = new QGridLayout(shelf);
    auto scrub = new QSlider(Qt::Horizontal);
    scrub->setRange(1, 999);
    scrub->setValue(500);
    layout->addWidget(scrub);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QTimer preview, animation;
    preview.setSingleShot(true);
    auto refresh = [&] { preview.start(100); };
    flightPanel(tabs, s, scrub, refresh);
    auto monitor = new QLabel;
    monitor->setAlignment(Qt::AlignCenter);
    monitor->setFixedSize(314, 180);
    static_cast<QGridLayout *>(tabs->widget(4)->layout())->addWidget(monitor, 0, 3, Flight::Count, 1);
    QObject::connect(&preview, &QTimer::timeout, &d, [&] {
        try {
            auto size = QSize(project.w, project.h).scaled(510, 310, Qt::KeepAspectRatio);
            int frame = keyFrame(draft, Route(draft), index, scrub->value() / 1000.);
            auto edited = ImagePipe::frame(draft, frame, size, true);
            if (split->value()) {
                auto original = ImagePipe::frame(project, frame, size, true);
                int x = size.width() * split->value() / 100;
                QPainter p(&edited);
                p.setClipRect(0, 0, x, size.height());
                p.drawImage(0, 0, original);
                p.setPen(QPen(Qt::white, 3));
                p.drawLine(x, 0, x, size.height());
            }
            view->setPixmap(QPixmap::fromImage(edited));
            monitor->setPixmap(QPixmap::fromImage(
                edited.scaled(monitor->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        } catch (const std::exception &e) {
            view->setText(e.what());
        }
    });
    QObject::connect(split, &QSlider::valueChanged, &d, refresh);
    QObject::connect(scrub, &QSlider::valueChanged, &d, refresh);
    QObject::connect(channel, &QComboBox::currentIndexChanged, &d, [&](int i) {
        plot->channel = i;
        plot->update();
    });
    plot->changed = [&](double u) {
        scrub->setValue(qRound(1000 * u));
        refresh();
    };
    QObject::connect(reset, &QPushButton::clicked, &d, [&] {
        if (!s.keys.empty()) {
            auto &k = s.keys[plot->index];
            k.in = {};
            k.out = {};
            plot->update();
            refresh();
        }
    });
    QList<QSpinBox *> inputs;
    for (int i = 0; i < Rig::Count; i++) {
        auto box = new QSpinBox;
        box->setRange(i == Rig::Shake || i == Rig::Aperture || i == Rig::Track ? 0 : -100, 100);
        box->setSuffix(" %");
        box->setValue(qRound(s.rig.v[i] * 100));
        controls->addRow(labels[i], box);
        inputs << box;
        QObject::connect(box, &QSpinBox::valueChanged, &d, [&, i](int n) {
            s.rig.v[i] = n / 100.;
            refresh();
        });
    }
    auto aim = new QPushButton("Auto frame subject");
    controls->addRow(aim);
    QObject::connect(aim, &QPushButton::clicked, &d, [&] {
        auto gray = source.convertToFormat(QImage::Format_Grayscale8);
        double sum = 1, x = 0, y = 0;
        for (int j = 1; j < gray.height(); j++)
            for (int i = 1; i < gray.width(); i++) {
                auto line = gray.constScanLine(j);
                double weight =
                    qAbs(line[i] - line[i - 1]) + qAbs(line[i] - gray.constScanLine(j - 1)[i]);
                x += weight * (2. * i / gray.width() - 1);
                y += weight * (2. * j / gray.height() - 1);
                sum += weight;
            }
        inputs[Rig::TargetX]->setValue(qRound(100 * x / sum));
        inputs[Rig::TargetY]->setValue(qRound(100 * y / sum));
        inputs[Rig::Track]->setValue(100);
    });
    QStringList names = {"Orbit left", "Orbit right", "Dolly in",    "Crane up",
                         "Truck left", "Truck right", "Fly through", "Handheld",
                         "Focus pull", "Tilt up",     "Arc rise",    "Reset lens"};
    QStringList families = {"Arc", "Truck", "Crane", "Fly", "Drift", "Swing", "Lift", "Handheld"};
    for (auto &family : families)
        for (auto direction : {"left", "right"})
            for (auto speed : {"soft", "medium", "bold"})
                names << family + " " + direction + " · " + speed;
    QList<Rig> styles;
    QList<QToolButton *> tiles;
    for (int i = 0; i < names.size(); i++) {
        Rig style;
        auto &v = style.v;
        if (i != 11)
            v[Rig::Dolly] = .74;
        if (i < 2)
            v[Rig::Orbit] = i ? .6 : -.6;
        if (i == 3)
            v[Rig::Crane] = -.48;
        if (i == 4 || i == 5)
            v[Rig::Truck] = i == 4 ? -.56 : .56;
        if (i == 6) {
            v[Rig::Dolly] = 1;
            v[Rig::Yaw] = .25;
            v[Rig::Pitch] = -.18;
        }
        if (i == 7)
            v[Rig::Shake] = .85;
        if (i == 8) {
            v[Rig::Aperture] = .88;
            v[Rig::FocusEnd] = .65;
        }
        if (i == 9)
            v[Rig::Pitch] = -.36;
        if (i == 10) {
            v[Rig::Crane] = -.27;
            v[Rig::Orbit] = .65;
        }
        if (i >= 12) {
            int n = i - 12, family = n / 6;
            double strength = .28 + .22 * (n % 3), dir = (n / 3) % 2 ? 1 : -1;
            v[Rig::Dolly] = .4 + .65 * strength;
            v[Rig::Truck] = dir * strength * .32;
            if (family == 0 || family == 5)
                v[Rig::Orbit] = dir * strength;
            if (family == 1)
                v[Rig::Truck] = dir * strength;
            if (family == 2 || family == 6)
                v[Rig::Crane] = -strength * .7;
            if (family == 3) {
                v[Rig::Yaw] = dir * strength * .36;
                v[Rig::Dolly] = 1;
            }
            if (family == 4)
                v[Rig::Pitch] = strength * .25;
            if (family == 5)
                v[Rig::Crane] = strength * .4;
            if (family == 6)
                v[Rig::Orbit] = dir * strength * .65;
            if (family == 7)
                v[Rig::Shake] = strength;
        }
        styles << style;
        auto b = new MotionTile;
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setIconSize({238, 128});
        b->setText(names[i]);
        cards->addWidget(b, i / 3, i % 3);
        tiles << b;
        QObject::connect(b, &QToolButton::clicked, &d, [&, i] {
            s.rig = styles[i];
            for (int j = 0; j < Rig::Count; j++)
                inputs[j]->setValue(qRound(100 * s.rig.v[j]));
            tabs->setCurrentIndex(0);
            refresh();
        });
    }
    QObject::connect(filter, &QLineEdit::textChanged, &d, [&](QString needle) {
        int n = 0;
        for (auto tile : tiles) {
            bool show = tile->text().contains(needle.trimmed(), Qt::CaseInsensitive);
            tile->setVisible(show);
            if (show) {
                cards->addWidget(tile, n / 3, n % 3);
                ++n;
            }
        }
    });
    int tick = 0;
    auto thumb = source.scaled(238, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QObject::connect(&animation, &QTimer::timeout, &d, [&] {
        if (tabs->currentIndex() != 2)
            return;
        double u = .5 - .5 * std::cos(++tick * .105);
        for (int i = 0; i < tiles.size(); i++) {
            if (!tiles[i]->isVisibleTo(scroll) ||
                !scroll->viewport()->rect().intersects(
                    QRect(tiles[i]->mapTo(scroll->viewport(), QPoint()), tiles[i]->size())))
                continue;
            auto sample = s;
            sample.rig = styles[i];
            QPixmap pic(thumb.size());
            pic.fill(Qt::black);
            QPainter p(&pic);
            p.setTransform(camera(sample, pic.size(), u) * lens(sample, pic.size(), u));
            p.drawImage(0, 0, thumb);
            p.end();
            tiles[i]->setIcon(QIcon(pic));
        }
    });
    animation.start(66);
    refresh();
    if (!shot.isEmpty()) {
        tiles[10]->click();
        if (paths)
            tabs->setCurrentIndex(3);
        split->setValue(42);
        QTimer::singleShot(800, &d, [&] { d.done(d.grab().save(shot) ? 1 : 0); });
    }
    if (!d.exec())
        return false;
    project.steps()[index] = s;
    return true;
}
} // namespace oz
