#pragma once
#include "controls.h"
#include "core/automation.h"
#include "optics.h"
#include <QMouseEvent>
#include <QSlider>
#include <QTimer>

namespace oz {
// The canvas shows local source coordinates. Timeline lanes share camera keys,
// so horizontal edits always keep pan, zoom and rotation synchronized.
class PathCanvas : public QWidget {
  public:
    Step &step;
    QImage source;
    int selected = -1, lane = -1;
    double cursor = .5;
    bool moving = false;
    std::function<void()> refresh;
    PathCanvas(Step &s, QImage image) : step(s), source(image) {
        setMinimumSize(410, 350);
        setMouseTracking(true);
    }
    QRectF art() const {
        auto size = source.size().scaled(width() - 18, height() - 146, Qt::KeepAspectRatio);
        return {(width() - size.width()) * .5, (height() - 146 - size.height()) * .5 + 6,
                double(size.width()), double(size.height())};
    }
    QPointF centerAt(double u) const {
        auto a = art();
        return a.topLeft() +
               camera(step, a.size().toSize(), u).inverted().map(a.center() - a.topLeft());
    }
    double x(double u) const { return 86 + u * (width() - 106); }
    double y(int i) const { return height() - 100 + i * 27; }
    double value(CameraKey k, int i) const {
        return i == 0 ? k.dx * 2 : i == 1 ? k.dy * 2 : i == 2 ? k.stops / 2 - 1 : k.angle / 180;
    }
    void insert(CameraKey key) {
        auto &keys = step.keys;
        auto it = std::lower_bound(keys.begin(), keys.end(), key.at,
                                   [](CameraKey k, double at) { return k.at < at; });
        selected = int(it - keys.begin());
        if (it != keys.end() && qAbs(it->at - key.at) < 1e-7)
            *it = key;
        else if (keys.size() < 128)
            keys.insert(selected, key);
        else
            selected = -1;
        cursor = key.at;
        refresh();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#101621"));
        p.setRenderHint(QPainter::Antialiasing);
        p.drawImage(art(), source);
        QPolygonF path;
        for (int i = 0; i <= 120; i++)
            path << centerAt(i / 120.);
        p.setPen(QPen(QColor("#172434"), 5));
        p.drawPolyline(path);
        p.setPen(QPen(QColor("#51efd9"), 2));
        p.drawPolyline(path);
        p.setPen(QPen(Qt::white, 1, Qt::DashLine));
        p.drawPolygon(camera(step, art().size().toSize(), cursor)
                          .inverted()
                          .map(QPolygonF(QRectF(QPointF(), art().size())))
                          .translated(art().topLeft()));
        p.setPen(QPen(QColor("#ffd583"), 2));
        p.drawLine(QPointF(x(cursor), y(0) - 15), QPointF(x(cursor), y(3) + 14));
        QStringList names = {"Pan X", "Pan Y", "Zoom", "Roll"};
        for (int i = 0; i < 4; i++) {
            p.setPen(QColor("#d8dfed"));
            p.drawText(10, int(y(i)) + 4, names[i]);
            p.setPen(QColor("#34435b"));
            p.drawLine(QPointF(x(0), y(i)), QPointF(x(1), y(i)));
            QPolygonF curve;
            for (int n = 0; n <= 200; n++)
                curve << QPointF(x(n / 200.), y(i) - 9 * value(poseKey(step, n / 200.), i));
            p.setPen(QPen(QColor("#638ec8"), 1.5));
            p.drawPolyline(curve);
        }
        for (int j = 0; j < step.keys.size(); j++) {
            auto k = step.keys[j];
            p.setBrush(QColor(j == selected ? "#ffd583" : "#51efd9"));
            p.setPen(QPen(QColor("#101621"), 2));
            p.drawEllipse(centerAt(k.at), 7, 7);
            for (int i = 0; i < 4; i++)
                p.drawEllipse(QPointF(x(k.at), y(i) - 9 * value(k, i)), 5, 5);
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        auto pos = e->position();
        moving = false;
        lane = pos.y() < y(0) - 14 ? -1 : qBound(0, qRound((pos.y() - y(0)) / 27), 3);
        double best = 13;
        for (int j = 0; j < step.keys.size(); j++) {
            auto k = step.keys[j];
            double d = lane < 0 ? QLineF(pos, centerAt(k.at)).length() : qAbs(x(k.at) - pos.x());
            if (d < best) {
                best = d;
                selected = j;
                moving = true;
                cursor = k.at;
            }
        }
        if (!moving && lane >= 0)
            cursor = qBound(.001, (pos.x() - 86) / (width() - 106), .999);
        refresh();
    }
    void mouseReleaseEvent(QMouseEvent *) override { moving = false; }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (moving && selected >= 0 && e->buttons().testFlag(Qt::LeftButton))
            drag(e->position());
    }
    void drag(QPointF pos) {
        auto &keys = step.keys;
        auto &k = keys[selected];
        if (lane < 0) {
            auto size = art().size().toSize();
            QPointF c(size.width() * .5, size.height() * .5);
            auto target = pos - art().topLeft();
            Step base = step;
            base.keys.clear();
            QPointF delta;
            if (step.quad.isEmpty()) {
                double t = k.at * k.at * (3 - 2 * k.at),
                       wave = std::pow(std::sin(3.141592653589793 * k.at), 2);
                delta = target - c - (placement(step, size).map(c) - c) * t -
                        QPointF(step.panX * size.width(), step.panY * size.height()) * wave;
            } else {
                base.rotation = 0;
                delta = camera(base, size, k.at).map(target) - c;
            }
            k.dx = qBound(-.5, delta.x() / size.width(), .5);
            k.dy = qBound(-.5, delta.y() / size.height(), .5);
        } else {
            double lo = selected ? keys[selected - 1].at : 0,
                   hi = selected + 1 < keys.size() ? keys[selected + 1].at : 1;
            double u = qRound((pos.x() - 86) * 1000 / (width() - 106)) * .001;
            if (u > lo && u < hi)
                cursor = k.at = u;
        }
        refresh();
    }
};

inline bool cinematic(QWidget *parent, Project &p, int index, int &frame, QString shot = {}) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Camera studio");
    dialog.resize(980, 660);
    auto layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel("Drag a dot on the source to pan. Click a lane to scrub, then add a "
                                 "key. Drag a lane dot to retime all four channels."));
    auto &step = p.steps()[index];
    auto image = ImagePipe::frame(isolatedScene(p, index), 0,
                                  QSize(p.w, p.h).scaled(900, 650, Qt::KeepAspectRatio));
    auto canvas = new PathCanvas(step, image);
    auto main = new QHBoxLayout;
    layout->addLayout(main, 1);
    main->addWidget(canvas, 1);
    auto side = new QVBoxLayout;
    main->addLayout(side);
    auto view = new QLabel;
    view->setFixedSize(240, 146);
    view->setAlignment(Qt::AlignCenter);
    side->addWidget(view);
    auto status = new QLabel;
    side->addWidget(status);
    auto form = new QFormLayout;
    side->addLayout(form);
    QList<QDoubleSpinBox *> fields;
    QStringList labels = {"Pan X %", "Pan Y %", "Zoom stops", "Roll °"};
    for (int i = 0; i < 4; i++) {
        auto field = new QDoubleSpinBox;
        double limit = i == 2 ? 4 : i == 3 ? 180 : 50;
        field->setRange(i == 2 ? 0 : -limit, limit);
        field->setSingleStep(i == 2 ? .1 : 1);
        fields << field;
        form->addRow(labels[i], field);
        QObject::connect(field, &QDoubleSpinBox::valueChanged, &dialog, [&, i](double v) {
            if (canvas->selected < 0)
                return;
            auto &k = step.keys[canvas->selected];
            if (i == 0)
                k.dx = v / 100;
            else if (i == 1)
                k.dy = v / 100;
            else if (i == 2)
                k.stops = v;
            else
                k.angle = v;
            canvas->cursor = k.at;
            canvas->refresh();
        });
    }
    auto add = new QPushButton("+ Add at playhead"), remove = new QPushButton("Remove selected");
    side->addWidget(add);
    side->addWidget(remove);
    auto ramp = new QSlider(Qt::Horizontal);
    ramp->setRange(-100, 100);
    ramp->setValue(qRound(step.ramp * 100));
    auto speed = new QLabel;
    side->addWidget(speed);
    side->addWidget(ramp);
    auto advanced = new QPushButton("3D lens, curves & presets…");
    advanced->setObjectName("accent");
    side->addWidget(advanced);
    QObject::connect(advanced, &QPushButton::clicked, &dialog, [&] {
        if (optics(&dialog, p, index, image))
            canvas->refresh();
    });
    side->addStretch();
    auto strip = new QHBoxLayout;
    layout->addLayout(strip);
    QList<CameraKey> poses = {
        {.5, -.16, 0, .6, 0}, {.5, .16, 0, .6, 0}, {.5, 0, 0, 1.25, 0}, {.5, 0, -.08, .8, 18}};
    QStringList titles = {"Drift left", "Drift right", "Push in", "Rise & roll"};
    QList<QPushButton *> cards;
    for (int i = 0; i < 4; i++) {
        auto card = new QPushButton(titles[i]);
        card->setIconSize(QSize(94, 58));
        card->setToolTip("Set a midpoint key and keep other keys");
        strip->addWidget(card);
        cards << card;
        QObject::connect(card, &QPushButton::clicked, &dialog, [&, i] { canvas->insert(poses[i]); });
    }
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QTimer preview, animate;
    preview.setSingleShot(true);
    QObject::connect(&preview, &QTimer::timeout, &dialog, [&] {
        try {
            auto size = QSize(p.w, p.h).scaled(view->size(), Qt::KeepAspectRatio);
            view->setPixmap(QPixmap::fromImage(ImagePipe::frame(p, frame, size, true)));
        } catch (const std::exception &e) {
            view->setText(e.what());
        }
    });
    canvas->refresh = [&] {
        bool active = canvas->selected >= 0;
        auto k = active ? step.keys[canvas->selected] : CameraKey{};
        double values[] = {100 * k.dx, 100 * k.dy, k.stops, k.angle};
        for (int i = 0; i < 4; i++) {
            QSignalBlocker block(fields[i]);
            fields[i]->setEnabled(active);
            fields[i]->setValue(values[i]);
        }
        remove->setEnabled(active);
        add->setEnabled(step.keys.size() < 128 &&
                        std::none_of(step.keys.begin(), step.keys.end(),
                                     [&](auto key) { return qAbs(key.at - canvas->cursor) < 1e-7; }));
        frame = keyFrame(p, Route(p), index, canvas->cursor);
        status->setText(
            QString("Frame %1   ·   Move %2%").arg(frame).arg(canvas->cursor * 100, 0, 'f', 1));
        speed->setText(QString("Late    ·    Ramp %1%    ·    Early").arg(ramp->value()));
        canvas->update();
        preview.start(90);
    };
    QObject::connect(add, &QPushButton::clicked, &dialog,
                     [&] { canvas->insert({canvas->cursor, 0, 0, .5, 0}); });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        step.keys.removeAt(canvas->selected);
        canvas->selected = -1;
        canvas->refresh();
    });
    QObject::connect(ramp, &QSlider::valueChanged, &dialog, [&](int v) {
        step.ramp = v / 100.;
        canvas->refresh();
    });
    int tick = 0;
    auto small = image.scaled(94, 58, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QObject::connect(&animate, &QTimer::timeout, &dialog, [&] {
        double u = .5 - .5 * std::cos(++tick * 3.141592653589793 / 26);
        for (int i = 0; i < 4; i++) {
            Step s = step;
            s.keys = {poses[i]};
            QPixmap pic(small.size());
            pic.fill(Qt::black);
            QPainter painter(&pic);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.setTransform(camera(s, small.size(), u));
            painter.drawImage(0, 0, small);
            painter.end();
            cards[i]->setIcon(QIcon(pic));
        }
    });
    animate.start(67);
    if (!step.keys.empty()) {
        canvas->selected = 0;
        canvas->cursor = step.keys.first().at;
    }
    canvas->refresh();
    if (!shot.isEmpty()) {
        QTimer::singleShot(100, &dialog, [&] {
            cards[1]->click();
            ramp->setValue(65);
            canvas->lane = -1;
            canvas->drag(canvas->art().center() + QPointF(22, 24));
            canvas->lane = 2;
            canvas->drag({canvas->x(.63), canvas->y(2)});
        });
        QTimer::singleShot(700, &dialog, [&] { dialog.done(dialog.grab().save(shot) ? 1 : 0); });
    }
    return dialog.exec() == QDialog::Accepted;
}
} // namespace oz
