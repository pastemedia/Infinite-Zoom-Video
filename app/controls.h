#pragma once
#include "core/studio.h"
#include "imagepipe.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QProgressDialog>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <atomic>
#include <optional>

#include "visuals.h"
namespace oz {
inline QDoubleSpinBox *number(double value, double lo, double hi, int decimals = 2) {
    auto b = new QDoubleSpinBox;
    b->setDecimals(decimals);
    b->setRange(lo, hi);
    b->setValue(value);
    b->setKeyboardTracking(false);
    return b;
}
class GridEditor : public QDialog {
  public:
    QVBoxLayout *body = new QVBoxLayout(this);
    QTableWidget *table = new QTableWidget;
    std::function<void()> insert, apply;
    GridEditor(QWidget *parent, QString title, QString guide, QStringList columns) : QDialog(parent) {
        setWindowTitle(title);
        resize(800, 400);
        auto label = new QLabel(guide);
        label->setWordWrap(true);
        body->addWidget(label);
        table->setColumnCount(columns.size());
        table->setHorizontalHeaderLabels(columns);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        body->addWidget(table);
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save);
        auto add = buttons->addButton("Add", QDialogButtonBox::ActionRole);
        auto remove = buttons->addButton("Remove row", QDialogButtonBox::ActionRole);
        connect(add, &QPushButton::clicked, this, [this] { insert(); });
        connect(remove, &QPushButton::clicked, this, [this] {
            int r = table->currentRow();
            if (r >= 0)
                table->removeRow(r);
        });
        connect(buttons, &QDialogButtonBox::accepted, this, [this] {
            try {
                apply();
                accept();
            } catch (const std::exception &e) {
                QMessageBox::warning(this, windowTitle(), e.what());
            }
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        body->addWidget(buttons);
    }
    double value(int i, int j) {
        return static_cast<QDoubleSpinBox *>(table->cellWidget(i, j))->value();
    }
    int append(std::initializer_list<QDoubleSpinBox *> cells) {
        int i = table->rowCount(), j = 0;
        table->insertRow(i);
        for (auto c : cells) {
            c->setAccessibleName(table->horizontalHeaderItem(j)->text());
            table->setCellWidget(i, j++, c);
        }
        table->setCurrentCell(i, 0);
        return i;
    }
};
class KeyCurve final : public QWidget {
    GridEditor &grid;
    int drag = -1;
    QRectF plot() const { return QRectF(rect()).adjusted(52, 18, -20, -26); }
    double low() const { return channel == 3 ? 0 : channel == 4 ? -180 : -50; }
    double high() const { return channel == 3 ? 4 : -low(); }
    QPointF point(double percent, double value) const {
        auto r = plot();
        return {r.left() + percent * r.width() / 100,
                r.bottom() - (value - low()) * r.height() / (high() - low())};
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#101720"));
        auto r = plot();
        for (int i = 0; i <= 4; i++) {
            auto x = point(i * 25, 0).x();
            double y = r.top() + i * r.height() / 4;
            p.setPen(QColor("#2c3947"));
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            p.setPen(QColor("#a1b6cb"));
            p.drawText(QRectF(x - 19, r.bottom() + 4, 38, 20), Qt::AlignCenter,
                       QString::number(i * 25) + "%");
            p.drawText(QRectF(0, y - 10, 43, 20), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(high() - i * (high() - low()) / 4));
        }
        QList<QPointF> points;
        for (int i = 0; i < grid.table->rowCount(); ++i)
            points << point(grid.value(i, 0), grid.value(i, channel));
        auto sorted = points;
        std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a.x() < b.x(); });
        sorted << point(100, 0);
        auto last = point(0, 0);
        QPainterPath path(last);
        for (auto pt : sorted) {
            double delta = (pt.x() - last.x()) / 3;
            path.cubicTo(last + QPointF(delta, 0), pt - QPointF(delta, 0), pt);
            last = pt;
        }
        p.setPen(QPen(QColor("#54decb"), 2));
        p.drawPath(path);
        for (int i = 0; i < points.size(); i++) {
            bool current = i == grid.table->currentRow();
            p.setBrush(current ? QColor("#ffc26b") : QColor("#54decb"));
            p.setPen(QPen(QColor("#101720"), 2));
            p.drawEllipse(points[i], 7, 7);
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton)
            return;
        drag = -1;
        double nearest = 14;
        for (int i = 0; i < grid.table->rowCount(); i++) {
            double distance =
                QLineF(point(grid.value(i, 0), grid.value(i, channel)), e->position()).length();
            if (distance < nearest) {
                drag = i;
                nearest = distance;
            }
        }
        if (drag >= 0)
            grid.table->setCurrentCell(drag, channel);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag < 0 || drag >= grid.table->rowCount())
            return;
        auto r = plot();
        auto set = [&](int col, double v) {
            static_cast<QDoubleSpinBox *>(grid.table->cellWidget(drag, col))->setValue(v);
        };
        set(0, 100 * (e->position().x() - r.left()) / r.width());
        set(channel, low() + (high() - low()) * (r.bottom() - e->position().y()) / r.height());
    }
    void mouseReleaseEvent(QMouseEvent *) override { drag = -1; }

  public:
    int channel = 3;
    QPointF marker(int row) const { return point(grid.value(row, 0), grid.value(row, channel)); }
    explicit KeyCurve(GridEditor &owner) : grid(owner) {
        setMinimumSize(380, 188);
        setAccessibleName("Camera key curve");
        connect(grid.table, &QTableWidget::currentCellChanged, this, [this] { update(); });
        connect(grid.table->model(), &QAbstractItemModel::rowsRemoved, this, [this] { update(); });
    }
};
class CameraPreview final : public QLabel {
  public:
    QSlider *divider = nullptr;
    void mousePressEvent(QMouseEvent *e) override { mouseMoveEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (divider && divider->isVisible() && (e->buttons() & Qt::LeftButton)) {
            int w = qRound(pixmap().deviceIndependentSize().width());
            if (w > 0)
                divider->setValue(qRound((e->position().x() - (width() - w) * .5) * 100 / w));
        }
    }
};
inline bool endlessDialog(QWidget *parent, Project &project, int &frame) {
    QDialog d(parent);
    d.setWindowTitle("Endless camera");
    auto layout = new QVBoxLayout(&d);
    auto columns = new QHBoxLayout;
    layout->addLayout(columns);
    auto form = new QFormLayout;
    columns->addLayout(form);
    auto preview = new QVBoxLayout;
    columns->addLayout(preview);
    auto preset = new QComboBox;
    preset->addItems(
        {"Current settings", "Slow orbit", "Dolly through", "Side drift", "Spiral out", "Pure zoom"});
    for (int i = 1; i < preset->count(); ++i)
        preset->setItemIcon(i, glyph(preset->itemText(i), "#bbaaff"));
    preset->setObjectName("cameraPreset");
    form->addRow("Motion", preset);
    const auto initial = project.endless;
    auto direction = new QComboBox;
    direction->addItems({"Zoom in", "Zoom out"});
    form->addRow("Travel", direction);
    auto cycles = new QSpinBox;
    cycles->setRange(1, 12);
    cycles->setValue(initial.cycles);
    form->addRow("Cycles per export", cycles);
    auto x = number(0, -25, 25), y = number(0, -25, 25), pulse = number(0, 0, 2),
         roll = number(0, -20, 20), parallax = number(0, 0, 200);
    form->addRow("Pan X (%)", x);
    form->addRow("Pan Y (%)", y);
    form->addRow("Zoom pulse (stops)", pulse);
    form->addRow("Roll (°)", roll);
    form->addRow("Parallax (%)", parallax);
    auto continuous = new QCheckBox("Remove holds and timing weights");
    form->addRow(continuous);
    auto depthRow = new QHBoxLayout;
    auto slot = new QComboBox;
    int overlays = 0;
    for (const auto &s : project.steps())
        overlays = qMax(overlays, int(project.scenes.value(s.scene).overlays.size()));
    for (int i = 0; i < overlays; ++i)
        slot->addItem(QString("Overlay %1").arg(i + 1));
    auto depth = number(initial.depth[0], -2, 2);
    depth->setObjectName("cameraDepth");
    depth->setAccessibleName("Overlay depth");
    slot->setAccessibleName("Overlay position");
    auto depths = initial.depth;
    depthRow->addWidget(slot);
    depthRow->addWidget(depth);
    form->addRow("Depth", depthRow);
    auto source = new QLabel;
    source->setMaximumWidth(285);
    source->setTextFormat(Qt::PlainText);
    auto help =
        new QLabel(overlays ? "Depth follows overlay order across scenes. Zero anchors a layer. "
                              "Negative values reverse its motion."
                            : "Add a transparent overlay to use parallax, or try the Endless demo.");
    slot->setEnabled(overlays > 0);
    depth->setEnabled(overlays > 0);
    parallax->setEnabled(overlays > 0);
    source->setVisible(overlays > 0);
    form->addRow(source);
    help->setWordWrap(true);
    help->setMaximumWidth(290);
    form->addRow(help);
    QObject::connect(depth, &QDoubleSpinBox::valueChanged, &d, [&](double v) {
        if (slot->currentIndex() >= 0)
            depths[slot->currentIndex()] = v;
    });
    QObject::connect(slot, &QComboBox::currentIndexChanged, &d, [&](int i) {
        if (i >= 0) {
            QSignalBlocker block(depth);
            depth->setValue(depths[i]);
        }
    });
    auto image = new CameraPreview;
    image->setObjectName("cameraPreview");
    image->setFixedSize(500, 282);
    image->setAlignment(Qt::AlignCenter);
    image->setStyleSheet("background:#10151b;");
    preview->addWidget(image);
    auto wipe = new QSlider(Qt::Horizontal);
    image->divider = wipe;
    wipe->setObjectName("cameraWipe");
    wipe->setAccessibleName("Parallax comparison divider");
    wipe->setRange(0, 100);
    wipe->setValue(50);
    wipe->setToolTip("Move the divider between the base camera and the parallax preview.");
    wipe->hide();
    auto splitRow = new QHBoxLayout;
    auto splitLabel = new QLabel("Split");
    splitLabel->hide();
    splitLabel->setBuddy(wipe);
    splitRow->addWidget(splitLabel);
    splitRow->addWidget(wipe, 1);
    preview->addLayout(splitRow);
    auto scrub = new QSlider(Qt::Horizontal);
    scrub->setRange(0, project.count() - 1);
    scrub->setAccessibleName("Camera preview frame");
    scrub->setObjectName("cameraFrame");
    scrub->setValue(frame);
    auto scrubRow = new QHBoxLayout;
    auto scrubLabel = new QLabel("Time");
    scrubLabel->setBuddy(scrub);
    scrubRow->addWidget(scrubLabel);
    scrubRow->addWidget(scrub, 1);
    preview->addLayout(scrubRow);
    auto status = new QLabel;
    status->setMaximumWidth(500);
    status->setWordWrap(true);
    preview->addWidget(status);
    auto play = new QPushButton("Preview loop");
    play->setIcon(glyph("Play"));
    play->setCheckable(true);
    auto compare = new QPushButton("Compare parallax");
    compare->setObjectName("compareDepth");
    compare->setCheckable(true);
    compare->setEnabled(overlays > 0);
    compare->setToolTip("Left shows the base camera. Right shows your parallax settings. This "
                        "comparison is preview only.");
    compare->setIcon(glyph("Side drift"));
    auto controls = new QHBoxLayout;
    controls->addWidget(play);
    controls->addWidget(compare);
    preview->addLayout(controls);
    auto hint = new QLabel("Apply sets Direction to Loop. The camera repeats within the project "
                           "duration. Audio, captions and video keep their timeline timing.");
    hint->setWordWrap(true);
    hint->setMaximumWidth(820);
    layout->addWidget(hint);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Apply camera");
    buttons->button(QDialogButtonBox::Ok)->setObjectName("accent");
    buttons->button(QDialogButtonBox::Ok)->setIcon(glyph("Endless…", "#ffffff"));
    layout->addWidget(buttons);
    auto draft = [&] {
        Project p = project;
        p.mode = "Loop";
        auto &e = p.endless;
        e.outward = direction->currentIndex() == 1;
        e.cycles = cycles->value();
        // Keep full precision when reopening values rounded for display.
        auto value = [&](QDoubleSpinBox *box, double original, double scale = 1.) {
            if (!preset->currentIndex() && qAbs(box->value() - original * scale) < .005)
                return original;
            return box->value() / scale;
        };
        e.x = value(x, initial.x, 100);
        e.y = value(y, initial.y, 100);
        e.pulse = value(pulse, initial.pulse);
        e.roll = value(roll, initial.roll);
        e.parallax = value(parallax, initial.parallax, 100);
        e.depth = depths;
        if (continuous->isChecked())
            for (auto &s : p.steps()) {
                s.hold = 0;
                s.weight = 0;
            }
        return p;
    };
    auto load = [&](int i) {
        auto e = initial;
        if (i) {
            e = EndlessCamera{};
            if (i == 1) {
                e.x = .06;
                e.y = .035;
                e.pulse = .12;
                e.roll = 2;
                e.parallax = 1;
            }
            if (i == 2) {
                e.x = .035;
                e.y = .02;
                e.pulse = .55;
                e.parallax = 1.3;
            }
            if (i == 3) {
                e.x = .11;
                e.parallax = 1.25;
            }
            if (i == 4) {
                e.outward = true;
                e.x = .055;
                e.y = -.05;
                e.roll = 8;
                e.pulse = .25;
                e.parallax = 1;
            }
        }
        direction->setCurrentIndex(e.outward);

        x->setValue(e.x * 100);
        y->setValue(e.y * 100);
        pulse->setValue(e.pulse);
        roll->setValue(e.roll);
        parallax->setValue(e.parallax * 100);
        if (!i) {
            cycles->setValue(initial.cycles);
            depths = initial.depth;
            if (overlays) {
                QSignalBlocker block(depth);
                depth->setValue(depths[slot->currentIndex()]);
            }
            continuous->setChecked(false);
        }
    };
    load(0);
    // Moving the divider only composites the two cached samples.
    QImage camera, flat;
    auto composite = [&] {
        if (camera.isNull())
            return;
        // Give each divider position a fresh pixmap cache key for QLabel.
        auto pix = QPixmap::fromImage(camera.copy());
        if (compare->isChecked() && flat.size() == camera.size()) {
            int edge = qRound(camera.width() * wipe->value() / 100.);
            QPainter painter(&pix);
            QRect left(0, 0, edge, camera.height());
            if (edge > 0)
                painter.drawImage(left, flat, left);
            painter.setPen(QPen(QColor("#dbcaff"), 2));
            if (edge > 0 && edge < camera.width())
                painter.drawLine(edge, 0, edge, camera.height());
            auto label = [&](QString text, int x) {
                QRect badge(x, 8, painter.fontMetrics().horizontalAdvance(text) + 16, 23);
                painter.fillRect(badge, QColor(10, 12, 26, 215));
                painter.setPen(Qt::white);
                painter.drawText(badge, Qt::AlignCenter, text);
            };
            if (edge > 110)
                label("Base camera", 8);
            if (camera.width() - edge > 110)
                label("Parallax",
                      camera.width() - painter.fontMetrics().horizontalAdvance("Parallax") - 24);
        }
        image->setPixmap(pix);
    };
    auto draw = [&] {
        try {
            auto p = draft();
            Route route(p);
            int n = scrub->value();
            auto size = QSize(p.w, p.h).scaled(image->size(), Qt::KeepAspectRatio);
            auto pose = route.at(n);
            const auto &scene = p.scenes[route.steps[pose.index].scene];
            auto file = scene.overlays.value(slot->currentIndex());
            source->setText(file.isEmpty() ? QString("No layer in this scene")
                                           : source->fontMetrics().elidedText(
                                                 QFileInfo(file).fileName(), Qt::ElideMiddle, 278));
            source->setToolTip(file);
            camera = ImagePipe::frame(p, n, size, true);
            flat = {};
            if (compare->isChecked()) {
                p.endless.parallax = 0;
                flat = ImagePipe::frame(p, n, size, true);
            }
            composite();
            int cycle = 1 + qint64(n) * cycles->value() / p.count();
            double stops = 0;
            for (double span : route.distances)
                stops += span / std::log(2.);
            auto message = QString("Frame %1   ·   Scene %2/%3   ·   Cycle %4/%5   ·   %6 s per cycle")
                               .arg(n)
                               .arg(pose.index + 1)
                               .arg(route.steps.size())
                               .arg(cycle)
                               .arg(cycles->value())
                               .arg(double(p.seconds) / cycles->value(), 0, 'f', 2);
            status->setToolTip(
                QString("%1 stops/s average").arg(stops * cycles->value() / p.seconds, 0, 'f', 2));
            if (compare->isChecked() &&
                (!parallax->value() || (!x->value() && !y->value() && !pulse->value())))
                message += "\nSet parallax above zero and add pan or zoom pulse to see depth.";
            status->setText(message);
        } catch (const std::exception &e) {
            play->setChecked(false);
            image->clear();
            camera = {};
            status->setText(e.what());
        }
    };
    QTimer debounce, clock;
    debounce.setSingleShot(true);
    QObject::connect(&debounce, &QTimer::timeout, &d, draw);
    auto schedule = [&] {
        if (!play->isChecked())
            debounce.start(120);
    };
    for (auto field : {x, y, pulse, roll, parallax, depth})
        QObject::connect(field, &QDoubleSpinBox::valueChanged, &d, schedule);
    QObject::connect(wipe, &QSlider::valueChanged, &d, composite);
    QObject::connect(compare, &QPushButton::toggled, &d, [&](bool enabled) {
        wipe->setVisible(enabled);
        splitLabel->setVisible(enabled);
        image->setCursor(enabled ? Qt::SplitHCursor : Qt::ArrowCursor);
        schedule();
    });
    QObject::connect(slot, &QComboBox::currentIndexChanged, &d, schedule);
    QObject::connect(cycles, &QSpinBox::valueChanged, &d, schedule);
    QObject::connect(direction, &QComboBox::currentIndexChanged, &d, schedule);
    QObject::connect(continuous, &QCheckBox::toggled, &d, schedule);
    QObject::connect(preset, &QComboBox::currentIndexChanged, &d, [&](int i) {
        load(i);
        schedule();
    });
    QObject::connect(scrub, &QSlider::valueChanged, &d, schedule);
    QElapsedTimer elapsed;
    int base = frame;
    QObject::connect(play, &QPushButton::toggled, &d, [&](bool on) {
        play->setIcon(glyph(on ? "Pause" : "Play"));
        play->setText(on ? "Pause preview" : "Preview loop");
        if (on) {
            debounce.stop();
            elapsed.start();
            base = scrub->value();
            clock.start(40);
        } else
            clock.stop();
    });
    QObject::connect(scrub, &QSlider::sliderPressed, &d, [&] { play->setChecked(false); });
    QObject::connect(&clock, &QTimer::timeout, &d, [&] {
        scrub->setValue((base + elapsed.elapsed() * project.fps / 1000) % project.count());
        draw();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, [&] {
        try {
            auto p = draft();
            Route verify(p);
            project = p;
            frame = scrub->value();
            d.accept();
        } catch (const std::exception &e) {
            status->setText(e.what());
        }
    });
    debounce.start(0);
    return d.exec() == QDialog::Accepted;
}

inline int keyFrame(const Project &p, const Route &r, int index, double position) {
    double lo = r.ends[index] - r.moves[index], hi = r.ends[index];
    auto frameAt = [&](double t) {
        if (p.mode == "Loop")
            return p.count() * (r.endless.outward ? 1 - t : t) / r.endless.cycles;
        return p.count() * (p.mode == "Reverse" ? 1 - t : p.mode == "Ping-pong" ? t / 2 : t);
    };
    for (int i = 0; i < 24; ++i) {
        double t = (lo + hi) * .5;
        if (r.at(frameAt(t)).u < position)
            lo = t;
        else
            hi = t;
    }
    return qBound(0, qRound(frameAt(lo)), p.count() - 1);
}
inline bool motionDialog(QWidget *parent, Project &p, int index, QString shot = {}) {
    GridEditor grid(
        parent, "Camera keyframes",
        "Place keys by percentage of the zoom move. Pan is a percentage of the scene. Each stop "
        "doubles magnification. Keys add to the base path and ease back to neutral at each portal.",
        {"Position %", "Pan X %", "Pan Y %", "Zoom stops", "Angle °"});
    grid.resize(890, 570);
    auto tools = new QHBoxLayout;
    auto channel = new QComboBox;
    channel->addItems({"Pan X %", "Pan Y %", "Zoom stops", "Angle °"});
    channel->setCurrentIndex(2);
    auto preset = new QComboBox;
    preset->addItems({"Original move", "Soft push", "Drifting dissolve", "Spiral entry", "Snap zoom"});
    auto applyPreset = new QPushButton("Load preset");
    auto preview = new QPushButton("Preview selected key");
    tools->addWidget(new QLabel("Curve"));
    tools->addWidget(channel);
    tools->addStretch();
    tools->addWidget(preset);
    tools->addWidget(applyPreset);
    tools->addWidget(preview);
    grid.body->insertLayout(1, tools);
    auto panel = new QHBoxLayout;
    auto curve = new KeyCurve(grid);
    auto view = new QLabel("Select a key to preview");
    view->setAlignment(Qt::AlignCenter);
    view->setFixedSize(320, 180);
    view->setStyleSheet("background:#101720");
    panel->addWidget(curve, 1);
    panel->addWidget(view);
    grid.body->insertLayout(2, panel);
    auto description = new QLabel;
    grid.body->insertWidget(3, description);
    const Step original = p.steps()[index];
    auto refresh = [&] {
        curve->update();
        view->setText("Select a key to preview");
        const auto &step = p.steps()[index];
        description->setText(QString("%1 blend   ·   Drag a dot to adjust timing and value. Loading a "
                                     "preset replaces keys, midpoint motion and blend.")
                                 .arg(step.transition));
    };
    QObject::connect(channel, &QComboBox::currentIndexChanged, &grid, [&](int i) {
        curve->channel = i + 1;
        curve->update();
    });
    QObject::connect(grid.table->model(), &QAbstractItemModel::rowsRemoved, &grid, refresh);
    QObject::connect(grid.table, &QTableWidget::currentCellChanged, &grid, refresh);
    auto add = [&](CameraKey k) {
        int row = grid.append({number(k.at * 100, .01, 99.99), number(k.dx * 100, -50, 50),
                               number(k.dy * 100, -50, 50), number(k.stops, 0, 4),
                               number(k.angle, -180, 180)});
        for (int j = 0; j < 5; ++j)
            QObject::connect(static_cast<QDoubleSpinBox *>(grid.table->cellWidget(row, j)),
                             &QDoubleSpinBox::valueChanged, &grid, refresh);
        refresh();
    };
    for (auto k : p.steps()[index].keys)
        add(k);
    grid.insert = [&] {
        QList<double> positions{0, 100};
        for (int i = 0; i < grid.table->rowCount(); i++)
            positions << grid.value(i, 0);
        std::sort(positions.begin(), positions.end());
        double best = 0, at = 0;
        for (int j = 1; j < positions.size(); j++)
            if (positions[j] - positions[j - 1] > best) {
                best = positions[j] - positions[j - 1];
                at = (positions[j] + positions[j - 1]) / 200;
            }
        add({at});
    };
    if (!grid.table->rowCount())
        grid.insert();
    grid.apply = [&] {
        QList<CameraKey> keys;
        for (int i = 0; i < grid.table->rowCount(); i++)
            keys.append({grid.value(i, 0) / 100, grid.value(i, 1) / 100, grid.value(i, 2) / 100,
                         grid.value(i, 3), grid.value(i, 4)});
        std::sort(keys.begin(), keys.end(), [](auto a, auto b) { return a.at < b.at; });
        p.steps()[index].keys = keys;
        p.validate();
    };
    QObject::connect(applyPreset, &QPushButton::clicked, &grid, [&] {
        Step s = original;
        if (preset->currentIndex()) {
            s.keys.clear();
            s.panX = s.panY = s.rotation = 0;
            s.transition = "Feather";
            s.feather = 28;
        }
        switch (preset->currentIndex()) {
        case 1:
            s.keys = {{.30, 0, 0, .06, 0}, {.70, 0, 0, .22, 0}};
            break;
        case 2:
            s.transition = "Dissolve";
            s.feather = 0;
            s.keys = {{.28, -.015, .008, .14, 0}, {.72, .02, -.01, .23, 0}};
            break;
        case 3:
            s.keys = {{.23, 0, 0, .25, -5}, {.56, 0, 0, .45, 8}, {.82, 0, 0, .18, 3}};
            break;
        case 4:
            s.transition = "Hard";
            s.feather = 0;
            s.keys = {{.37, 0, 0, 0, 0}, {.51, 0, 0, .65, 0}, {.68, 0, 0, .15, 0}};
            break;
        }
        p.steps()[index] = s;
        grid.table->setRowCount(0);
        for (auto key : s.keys)
            add(key);
        refresh();
    });
    QObject::connect(preview, &QPushButton::clicked, &grid, [&] {
        try {
            grid.apply();
            const int row = grid.table->currentRow();
            check(row >= 0, "Select a key first.");
            const double position = grid.value(row, 0) / 100;
            Route r(p);
            check(index < r.ends.size(), "No outgoing move.");
            int frame = keyFrame(p, r, index, position);
            auto size = QSize(p.w, p.h).scaled(view->size(), Qt::KeepAspectRatio);
            view->setPixmap(QPixmap::fromImage(ImagePipe::frame(p, frame, size)));
            description->setText(
                QString("Frame %1   ·   %2 blend   ·   Drag any dot to edit the selected curve.")
                    .arg(frame)
                    .arg(p.steps()[index].transition));
        } catch (const std::exception &e) {
            description->setText(e.what());
        }
    });
    refresh();
    if (!shot.isEmpty())
        QTimer::singleShot(150, &grid, [&] {
            preset->setCurrentIndex(3);
            applyPreset->click();
            auto start = curve->marker(1);
            auto end = start + QPointF(8, -10);
            auto send = [&](QEvent::Type type, QPointF pos, Qt::MouseButton button,
                            Qt::MouseButtons buttons) {
                QMouseEvent event(type, pos, curve->mapToGlobal(pos), button, buttons, Qt::NoModifier);
                QCoreApplication::sendEvent(curve, &event);
            };
            send(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
            if (grid.table->currentRow() != 1 || grid.value(1, 3) <= .45 || grid.value(1, 0) <= 56) {
                grid.reject();
                return;
            }
            preview->click();
            if (!view->pixmap().isNull() && !QFileInfo::exists(shot) && grid.grab().save(shot))
                grid.accept();
            else
                grid.reject();
        });
    return grid.exec() == QDialog::Accepted;
}
inline bool captionDialog(QWidget *parent, Project &p, int frame) {
    GridEditor grid(parent, "Captions",
                    QString("Frames are numbered from 0. End is exclusive. Double-click a text cell to "
                            "edit. The project has %1 frames.")
                        .arg(p.count()),
                    {"Start", "End", "Size %", "Y %", "Caption", "Animation"});
    grid.resize(940, 410);
    auto add = [&](const Caption &c) {
        int i = grid.append({number(c.first, 0, p.count() - 1, 0), number(c.last, 1, p.count(), 0),
                             number(c.height * 100, 1.5, 18), number(c.y * 100, 10, 90)});
        grid.table->setItem(i, 4, new QTableWidgetItem(c.text));
        auto effects = new QComboBox;
        effects->addItems(Caption::effects());
        effects->setCurrentText(c.effect);
        effects->setAccessibleName("Caption animation");
        grid.table->setCellWidget(i, 5, effects);
    };
    for (auto c : p.captions)
        add(c);
    grid.insert = [&] {
        add({frame, qMin(p.count(), frame + 3 * p.fps), "Your caption"});
        grid.table->setCurrentCell(grid.table->rowCount() - 1, 4);
        grid.table->editItem(grid.table->currentItem());
    };
    if (!grid.table->rowCount())
        add({frame, qMin(p.count(), frame + 3 * p.fps), "Your caption"});
    grid.apply = [&] {
        p.captions.clear();
        for (int i = 0; i < grid.table->rowCount(); i++)
            p.captions.append({int(grid.value(i, 0)), int(grid.value(i, 1)),
                               grid.table->item(i, 4)->text(), grid.value(i, 2) / 100,
                               grid.value(i, 3) / 100,
                               static_cast<QComboBox *>(grid.table->cellWidget(i, 5))->currentText()});
        p.validate();
    };
    return grid.exec() == QDialog::Accepted;
}
class PolygonPad final : public QWidget {
    int drag = -1;
    QPointF origin;
    QPolygonF original;
    QRectF area() const { return QRectF(rect()).adjusted(10, 10, -10, -10); }
    QPointF screen(QPointF p) const {
        return area().topLeft() + QPointF(p.x() * area().width(), p.y() * area().height());
    }
    QPointF unit(QPointF p) const {
        p -= area().topLeft();
        return {qBound(0., p.x() / area().width(), 1.), qBound(0., p.y() / area().height(), 1.)};
    }

  public:
    using QWidget::QWidget;
    QPolygonF points, handles, incoming;
    bool independent = false;
    int handleSide = 0;
    double expansion = 0;
    void smooth() {
        incoming.clear();
        handles.clear();
        for (int i = 0; i < points.size(); ++i)
            handles << QPointF(1. / 6, 0);
    }
    QPointF control(int i, int side) const {
        return screen(
            points[i] +
            MaskData::tangent(points, i, side < 0 && !incoming.empty() ? incoming[i] : handles[i]) *
                side);
    }
    QImage source;
    bool fixedVertices = false;
    std::function<void(QColor)> sample;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#111923"));
        p.setRenderHint(QPainter::Antialiasing);
        if (!source.isNull())
            p.drawImage(area(), source);
        p.setPen(QPen(QColor("#6fffd2"), 2));
        QPolygonF poly;
        for (auto pt : points)
            poly << screen(pt);
        p.setBrush(QColor(15, 109, 118, 75));
        if (poly.size() > 2) {
            VideoStyle shape;
            shape.mask = "Polygon";
            shape.polygon = points;
            shape.handles = handles;
            shape.incoming = incoming;
            shape.expansion = expansion;
            p.drawPath(shape.shape(area()));
            if (expansion != 0) {
                p.setPen(QPen(QColor("#d2f9ff"), 1, Qt::DashLine));
                p.setBrush(Qt::NoBrush);
                p.drawPath(MaskData::contour(points, handles, area(), incoming));
            }
            p.setPen(QPen(QColor("#ffcc77"), 1.5));
            p.setBrush(QColor("#ffcc77"));
            for (int i = 0; i < handles.size(); ++i) {
                p.drawLine(control(i, -1), screen(points[i]));
                p.drawLine(screen(points[i]), control(i, 1));
                for (int side : {-1, 1}) {
                    p.setBrush(side < 0 && independent ? QColor("#74c8ff") : QColor("#ffcc77"));
                    p.drawEllipse(control(i, side), 4, 4);
                }
            }
            p.setPen(QPen(QColor("#6fffd2"), 2));
        } else
            p.drawPolyline(poly);
        p.setBrush(QColor("#112831"));
        for (auto pt : poly)
            p.drawEllipse(pt, 5, 5);
    }
    void mousePressEvent(QMouseEvent *e) override {
        drag = -1;
        handleSide = 0;
        if (sample) {
            if (e->button() == Qt::LeftButton && area().contains(e->position()) && !source.isNull()) {
                auto pt = unit(e->position());
                sample(source.pixelColor(qMin(source.width() - 1, int(pt.x() * source.width())),
                                         qMin(source.height() - 1, int(pt.y() * source.height()))));
            }
            return;
        }
        if (e->button() == Qt::LeftButton && e->modifiers().testFlag(Qt::ShiftModifier) &&
            !points.empty()) {
            drag = -2;
            origin = unit(e->position());
            original = points;
            return;
        }
        for (int i = 0; i < points.size(); ++i)
            if (QLineF(screen(points[i]), e->position()).length() < 9) {
                if (e->modifiers().testFlag(Qt::ControlModifier) && points.size() >= 3) {
                    if (handles.empty())
                        handles.resize(points.size());
                    handles[i] = handles[i].isNull() ? QPointF(1. / 6, 0) : QPointF();
                    if (!incoming.empty())
                        incoming[i] = handles[i];
                } else if (e->button() == Qt::RightButton) {
                    if (!fixedVertices) {
                        points.removeAt(i);
                        if (!handles.empty())
                            handles.removeAt(i);
                        if (!incoming.empty())
                            incoming.removeAt(i);
                        if (points.size() < 3) {
                            handles.clear();
                            incoming.clear();
                        }
                    }
                } else
                    drag = i;
                update();
                return;
            }
        if (e->button() == Qt::LeftButton)
            for (int i = 0; i < handles.size(); ++i)
                for (int side : {-1, 1})
                    if (QLineF(control(i, side), e->position()).length() < 8) {
                        drag = i;
                        handleSide = side;
                        return;
                    }
        if (fixedVertices || e->button() != Qt::LeftButton || points.size() >= 64)
            return;
        drag = int(points.size());
        if (points.size() >= 3) {
            double best = 12;
            for (int i = 0; i < points.size(); ++i) {
                auto a = screen(points[i]), v = screen(points[(i + 1) % points.size()]) - a;
                if (!handles.empty()) {
                    QPainterPath segment(a);
                    segment.cubicTo(control(i, 1), control((i + 1) % int(points.size()), -1), a + v);
                    for (int k = 1; k < 64; ++k) {
                        double dist = QLineF(segment.pointAtPercent(k / 64.), e->position()).length();
                        if (dist < best) {
                            best = dist;
                            drag = i + 1;
                        }
                    }
                    continue;
                }
                auto u = qBound(0.,
                                QPointF::dotProduct(e->position() - a, v) /
                                    qMax(.001, QPointF::dotProduct(v, v)),
                                1.);
                double d = QLineF(a + v * u, e->position()).length();
                if (d < best) {
                    best = d;
                    drag = i + 1;
                }
            }
        }
        if (!handles.empty())
            handles.insert(drag, QPointF(1. / 6, 0));
        if (!incoming.empty())
            incoming.insert(drag, QPointF(1. / 6, 0));
        points.insert(drag, unit(e->position()));
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag == -2 && (e->buttons() & Qt::LeftButton)) {
            auto delta = unit(e->position()) - origin;
            auto box = original.boundingRect();
            points = original.translated(qBound(-box.left(), delta.x(), 1 - box.right()),
                                         qBound(-box.top(), delta.y(), 1 - box.bottom()));
            update();
        }
        if (drag >= 0 && drag < points.size() && (e->buttons() & Qt::LeftButton)) {
            if (handleSide && drag < handles.size()) {
                auto v = MaskData::axis(points, drag);
                auto delta = (unit(e->position()) - points[drag]) * handleSide;
                double norm = qMax(1e-12, QPointF::dotProduct(v, v));
                if (independent && incoming.empty())
                    incoming = handles;
                auto &target = independent && handleSide < 0 ? incoming : handles;
                target[drag] = {qBound(-1., QPointF::dotProduct(delta, v) / norm, 1.),
                                qBound(-1., QPointF::dotProduct(delta, {-v.y(), v.x()}) / norm, 1.)};
            } else
                points[drag] = unit(e->position());
            update();
        }
    }
    void mouseReleaseEvent(QMouseEvent *) override { drag = -1; }
};
inline void presetLibrary(QWidget *parent, const std::function<VideoStyle()> &current,
                          const std::function<void(const VideoStyle &)> &apply) {
    QDialog dlg(parent);
    dlg.setWindowTitle("Appearance library");
    auto layout = new QVBoxLayout(&dlg);
    layout->addWidget(new QLabel("Built-in looks and saved appearances on this computer"));
    auto list = new QListWidget;
    layout->addWidget(list);
    auto status = new QLabel;
    status->setWordWrap(true);
    layout->addWidget(status);
    auto bar = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto add = bar->addButton("Save current…", QDialogButtonBox::ActionRole);
    auto remove = bar->addButton("Remove", QDialogButtonBox::ActionRole);
    auto use = bar->addButton("Apply", QDialogButtonBox::AcceptRole);
    layout->addWidget(bar);
    QSettings prefs(QSettings::IniFormat, QSettings::UserScope, "Omega", "InfiniteZoom");
    prefs.beginGroup("AppearanceLibrary");
    QMap<QString, VideoStyle> builtins;
    VideoStyle warm;
    warm.warmth = .35;
    warm.saturation = 1.15;
    warm.contrast = 1.1;
    builtins.insert("Golden hour", warm);
    VideoStyle mono;
    mono.saturation = 0;
    mono.contrast = 1.25;
    builtins.insert("Silver print", mono);
    VideoStyle iris;
    iris.mask = "Ellipse";
    iris.feather = .18;
    builtins.insert("Soft oval", iris);
    VideoStyle green;
    green.keyColor = "#00ff00";
    green.spill = .65;
    builtins.insert("Green screen", green);
    auto refresh = [&](QString select) {
        list->clear();
        list->addItems(builtins.keys());
        list->addItems(prefs.childKeys());
        auto found = list->findItems(select, Qt::MatchExactly);
        list->setCurrentRow(found.empty() ? 0 : list->row(found.first()));
    };
    QObject::connect(list, &QListWidget::currentTextChanged, &dlg, [&](QString name) {
        remove->setEnabled(!name.isEmpty() && !builtins.contains(name));
        use->setEnabled(!name.isEmpty());
        status->setText(builtins.contains(name) ? "Built-in preset" : "Local preset");
    });
    QObject::connect(add, &QPushButton::clicked, &dlg, [&] {
        try {
            auto look = current();
            auto name = QInputDialog::getText(&dlg, "Save current appearance", "Preset name").trimmed();
            if (name.isEmpty())
                return;
            check(name.size() <= 64 && !name.contains('/') && !name.contains(QChar(92)) &&
                      name != "." && name != "..",
                  "Choose a name up to 64 characters without slashes.");
            check(list->findItems(name, Qt::MatchFixedString).empty(),
                  "That name is in use. Choose another name.");
            prefs.setValue(name, QJsonDocument(look.json()).toJson(QJsonDocument::Compact));
            prefs.sync();
            check(prefs.status() == QSettings::NoError, "Cannot save the local preset.");
            refresh(name);
        } catch (const std::exception &e) {
            status->setText(QString::fromUtf8(e.what()));
        }
    });
    QObject::connect(remove, &QPushButton::clicked, &dlg, [&] {
        auto name = list->currentItem()->text();
        if (!builtins.contains(name) &&
            QMessageBox::question(&dlg, "Remove preset", "Remove " + name + " from this library?") ==
                QMessageBox::Yes) {
            prefs.remove(name);
            prefs.sync();
            refresh({});
        }
    });
    QObject::connect(bar, &QDialogButtonBox::accepted, &dlg, [&] {
        try {
            auto name = list->currentItem()->text();
            auto look =
                builtins.contains(name)
                    ? builtins.value(name)
                    : VideoStyle::parse(
                          QJsonDocument::fromJson(prefs.value(name).toByteArray()).object(), 17);
            apply(look);
            dlg.accept();
        } catch (const std::exception &e) {
            status->setText(QString::fromUtf8(e.what()));
        }
    });
    QObject::connect(bar, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    refresh({});
    dlg.resize(475, 365);
    dlg.exec();
}
inline QMap<int, QPolygonF> followMask(QWidget *parent, VideoLayer clip, int fps) {
    QProgressDialog progress("Tracking from the selected pose…", "Cancel", 0, 100, parent);
    progress.setWindowTitle("Follow polygon");
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    std::atomic<bool> cancel{false};
    std::atomic<int> percent{0};
    QMap<int, QPolygonF> result;
    QString failure;
    // Keep std::future and compiler-specific TLS imports out of the Windows executable.
    struct TrackerThread final : QThread {
        std::function<void()> task;
        void run() override { task(); }
    } worker;
    worker.task = [&] {
        try {
            result = trackPolygon(clip, fps, [&](int n) {
                percent.store(n);
                return !cancel.load();
            });
        } catch (const std::exception &e) {
            failure = QString::fromUtf8(e.what());
        }
    };
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &progress, [&] { progress.setValue(percent.load()); });
    QObject::connect(&worker, &QThread::finished, &progress, &QDialog::accept, Qt::QueuedConnection);
    tick.start(80);
    worker.start();
    bool stopped = progress.exec() != QDialog::Accepted || progress.wasCanceled();
    cancel.store(true);
    worker.wait();
    if (stopped)
        return {};
    check(failure.isEmpty(), failure);
    return result;
}

inline void featherDialog(QWidget *parent, QMap<int, double> &keys, double initial,
                          bool opacity = false) {
    QDialog d(parent);
    d.setWindowTitle(opacity ? "Animate mask opacity" : "Animate feather");
    auto layout = new QVBoxLayout(&d);
    layout->addWidget(new QLabel(
        QString("Starting value at 0% is %1%. Values interpolate between keys.").arg(initial)));
    auto table = new QTableWidget(0, 2);
    table->setHorizontalHeaderLabels({"Clip time (%)", opacity ? "Opacity (%)" : "Feather (%)"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setDefaultSectionSize(38);
    layout->addWidget(table);
    auto append = [&](int t, double value) {
        int r = table->rowCount();
        table->insertRow(r);
        table->setCellWidget(r, 0, number(t, 1, 100, 0));
        table->setCellWidget(r, 1, number(value, 0, opacity ? 100 : 50));
        table->setCurrentCell(r, 0);
        table->scrollToBottom();
    };
    for (auto it = keys.cbegin(); it != keys.cend(); ++it)
        append(it.key(), 100 * it.value());
    auto value = [&](int r, int c) {
        return static_cast<QDoubleSpinBox *>(table->cellWidget(r, c))->value();
    };
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    auto add = buttons->addButton("Add key", QDialogButtonBox::ActionRole);
    auto remove = buttons->addButton("Remove row", QDialogButtonBox::ActionRole);
    QObject::connect(add, &QPushButton::clicked, &d, [&] {
        if (table->rowCount() >= 16)
            return;
        QSet<int> used;
        for (int r = 0; r < table->rowCount(); ++r)
            used.insert(int(value(r, 0)));
        int t = 100;
        while (used.contains(t))
            t -= 5;
        append(t, initial);
    });
    QObject::connect(remove, &QPushButton::clicked, &d, [&] { table->removeRow(table->currentRow()); });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, [&] {
        QMap<int, double> draft;
        for (int r = 0; r < table->rowCount(); ++r)
            draft.insert(int(value(r, 0)), value(r, 1) / 100);
        if (draft.size() != table->rowCount()) {
            QMessageBox::warning(&d, "Duplicate time", "Use a different time for each key.");
            return;
        }
        keys = draft;
        d.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    d.resize(465, 350);
    d.exec();
}

inline void appearanceDialog(QWidget *parent, VideoStyle &style,
                             const std::function<QImage(VideoStyle)> &preview,
                             const std::function<QImage(VideoStyle, int)> &source,
                             const std::function<QMap<int, QPolygonF>(QWidget *, VideoStyle)> &track) {
    QDialog d(parent);
    d.setWindowTitle("Video appearance");
    auto layout = new QVBoxLayout(&d);
    auto columns = new QHBoxLayout;
    layout->addLayout(columns);
    auto form = new QFormLayout;
    columns->addLayout(form);
    auto view = new QLabel("Preview the middle frame of this clip");
    view->setAlignment(Qt::AlignCenter);
    view->setFixedSize(440, 248);
    view->setStyleSheet("background:#10151b;color:#a3bbcd;");
    auto side = new QVBoxLayout;
    columns->addLayout(side);
    side->addWidget(view);
    auto rotation = number(style.rotation, -180, 180);
    auto left = number(style.left * 100, 0, 95), right = number(style.right * 100, 0, 95);
    auto top = number(style.top * 100, 0, 95), bottom = number(style.bottom * 100, 0, 95);
    auto mask = new QComboBox;
    mask->addItems(VideoStyle::masks());
    mask->setCurrentText(style.mask);
    auto blend = new QComboBox;
    blend->addItems(VideoStyle::blends());
    blend->setCurrentText(style.blend);
    auto exposure = number(style.exposure, -4, 4), warmth = number(style.warmth, -1, 1);
    auto contrast = number(style.contrast, 0, 3), saturation = number(style.saturation, 0, 3),
         gamma = number(style.gamma, .25, 4);
    form->addRow("Rotation (°)", rotation);
    form->addRow("Crop left (%)", left);
    form->addRow("Crop right (%)", right);
    form->addRow("Crop top (%)", top);
    form->addRow("Crop bottom (%)", bottom);
    auto selector = new QComboBox;
    auto operation = new QComboBox;
    operation->addItems(VideoStyle::operations());
    auto addMask = new QPushButton("Add mask");
    auto removeMask = new QPushButton("Remove");
    auto earlier = new QPushButton("Earlier");
    auto later = new QPushButton("Later");
    form->addRow("Edit mask", selector);
    form->addRow(addMask, removeMask);
    form->addRow(earlier, later);
    form->addRow("Combine", operation);
    form->addRow("Shape", mask);
    form->addRow("Blend", blend);
    form->addRow("Exposure (EV)", exposure);
    form->addRow("Warmth", warmth);
    form->addRow("Contrast", contrast);
    form->addRow("Saturation", saturation);
    form->addRow("Gamma", gamma);
    auto extras = new QFormLayout;
    side->addLayout(extras);
    QPolygonF polygon = style.polygon, handles = style.handles;
    auto maskKeys = style.maskKeys;
    auto incoming = style.incoming;
    auto handleKeys = style.handleKeys;
    auto opacityKeys = style.opacityKeys;
    auto opacity = number(100, 0, 100);
    opacity->setSuffix("% mask opacity");
    auto opacityButton = new QPushButton;
    auto refreshOpacity = [&] {
        opacityButton->setText(QString("Opacity keys · %1").arg(opacityKeys.size()));
    };
    QObject::connect(opacityButton, &QPushButton::clicked, &d, [&] {
        featherDialog(&d, opacityKeys, opacity->value(), true);
        refreshOpacity();
    });
    extras->addRow(opacity, opacityButton);
    auto ramp = new QComboBox;
    ramp->addItems({"Uniform feather", "Left to right", "Top to bottom"});
    auto endFeather = number(0, 0, 50);
    endFeather->setSuffix("% end feather");
    QObject::connect(ramp, &QComboBox::currentIndexChanged, &d,
                     [&](int i) { endFeather->setEnabled(i != 0); });
    extras->addRow(ramp, endFeather);
    auto draw = new QPushButton("Draw polygon…");
    auto feather = number(style.feather * 100, 0, 50);
    extras->addRow(draw, feather);
    feather->setSuffix("% feather");
    auto invert = new QCheckBox("Invert mask");
    invert->setChecked(style.inverted);
    auto featherKeys = style.featherKeys;
    auto animate = new QPushButton;
    auto refreshFeather = [&] {
        animate->setText(QString("Feather keys · %1").arg(featherKeys.size()));
    };
    refreshFeather();
    extras->addRow(invert, animate);
    auto expansion = number(style.expansion * 100, -25, 25);
    expansion->setSuffix("%");
    expansion->setToolTip("Grow or shrink the shape before inversion and feathering");
    extras->addRow("Expansion", expansion);
    QObject::connect(animate, &QPushButton::clicked, &d, [&] {
        featherDialog(&d, featherKeys, feather->value());
        refreshFeather();
    });
    auto key = new QCheckBox("Chroma key");
    key->setChecked(!style.keyColor.isEmpty());
    auto color = new QPushButton;
    auto setColor = [&](QString name) {
        color->setText(name);
        color->setStyleSheet("border-left: 24px solid " + name + ";");
    };
    setColor(key->isChecked() ? style.keyColor : "#00ff00");
    QObject::connect(color, &QPushButton::clicked, &d, [&] {
        auto chosen = QColorDialog::getColor(QColor(color->text()), &d, "Key color",
                                             QColorDialog::DontUseNativeDialog);
        if (chosen.isValid()) {
            setColor(chosen.name());
            key->setChecked(true);
        }
    });
    extras->addRow(key, color);
    auto picker = new QPushButton("Eyedropper…");
    auto spill = number(style.spill * 100, 0, 100);
    spill->setSuffix("% spill suppression");
    extras->addRow(picker, spill);
    spill->setEnabled(key->isChecked());
    QObject::connect(key, &QCheckBox::toggled, spill, &QWidget::setEnabled);
    auto tolerance = number(style.tolerance * 100, 0, 100);
    auto softness = number(style.softness * 100, 0, 100);
    extras->addRow("Key tolerance (%)", tolerance);
    extras->addRow("Key softness (%)", softness);
    auto load = new QPushButton("Load preset…"), save = new QPushButton("Save preset…");
    extras->addRow(load, save);
    auto library = new QPushButton("Appearance library…");
    extras->addRow(library);
    auto msg = new QLabel;
    msg->setWordWrap(true);
    layout->addWidget(msg);
    auto bar =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset);
    auto update = bar->addButton("Preview midpoint", QDialogButtonBox::ActionRole);
    layout->addWidget(bar);
    QList<MaskData> masks;
    int activeMask = 0;
    auto captureMask = [&] {
        auto &m = masks[activeMask];
        m.mask = mask->currentText();
        m.operation = operation->currentText();
        m.polygon = m.mask == "Polygon" ? polygon : QPolygonF{};
        m.handles = m.mask == "Polygon" ? handles : QPolygonF{};
        m.incoming = m.mask == "Polygon" ? incoming : QPolygonF{};
        m.handleKeys = m.mask == "Polygon" ? handleKeys : QMap<int, QPolygonF>{};
        m.opacityKeys = opacityKeys;
        m.maskOpacity = opacity->value() / 100;
        m.endFeather = ramp->currentIndex() ? endFeather->value() / 100 : -1;
        m.verticalFeather = ramp->currentIndex() == 2;
        m.expansion = expansion->value() / 100;
        m.maskKeys = m.mask == "Polygon" ? maskKeys : QMap<int, QPolygonF>{};
        m.inverted = invert->isChecked();
        m.featherKeys = featherKeys;
        m.feather = feather->value() / 100;
    };
    auto showMask = [&](int index) {
        activeMask = index;
        auto &m = masks[index];
        QSignalBlocker block(selector);
        selector->clear();
        for (int i = 0; i < masks.size(); ++i)
            selector->addItem(i ? QString("Mask %1").arg(i + 1) : QString("Base"));
        selector->setCurrentIndex(index);
        operation->setEnabled(index != 0);
        operation->setCurrentText(m.operation);
        addMask->setEnabled(masks.size() < 4);
        removeMask->setEnabled(masks.size() > 1);
        earlier->setEnabled(index > 1);
        later->setEnabled(index > 0 && index + 1 < masks.size());
        polygon = m.polygon;
        handles = m.handles;
        incoming = m.incoming;
        handleKeys = m.handleKeys;
        opacityKeys = m.opacityKeys;
        refreshOpacity();
        opacity->setValue(m.maskOpacity * 100);
        ramp->setCurrentIndex(m.endFeather < 0 ? 0 : m.verticalFeather ? 2 : 1);
        endFeather->setEnabled(m.endFeather >= 0);
        endFeather->setValue(100 * qMax(0., m.endFeather));
        expansion->setValue(m.expansion * 100);
        maskKeys = m.maskKeys;
        mask->setCurrentText(m.mask);
        invert->setChecked(m.inverted);
        featherKeys = m.featherKeys;
        refreshFeather();
        feather->setValue(m.feather * 100);
        msg->clear();
    };
    auto loadMasks = [&](const VideoStyle &a) {
        masks = a.extraMasks;
        masks.prepend(a);
        showMask(0);
    };
    loadMasks(style);
    QObject::connect(selector, &QComboBox::currentIndexChanged, &d, [&](int index) {
        captureMask();
        showMask(index);
    });
    QObject::connect(addMask, &QPushButton::clicked, &d, [&] {
        captureMask();
        for (const auto &m : std::as_const(masks))
            if (m.mask == "None") {
                msg->setText("Choose a shape for each existing mask first.");
                return;
            }
        MaskData m;
        m.operation = "Subtract";
        m.mask = "Polygon";
        m.polygon = {{.5, .2}, {.8, .5}, {.5, .8}, {.2, .5}};
        masks.append(m);
        showMask(int(masks.size()) - 1);
    });
    QObject::connect(removeMask, &QPushButton::clicked, &d, [&] {
        masks.removeAt(activeMask);
        masks.first().operation = "Add";
        showMask(qMin(activeMask, int(masks.size()) - 1));
    });
    auto moveMask = [&](int by) {
        captureMask();
        masks.swapItemsAt(activeMask, activeMask + by);
        showMask(activeMask + by);
    };
    QObject::connect(earlier, &QPushButton::clicked, &d, [&] { moveMask(-1); });
    QObject::connect(later, &QPushButton::clicked, &d, [&] { moveMask(1); });
    auto read = [&] {
        VideoStyle a;
        a.rotation = rotation->value();
        a.left = left->value() / 100;
        a.right = right->value() / 100;
        a.top = top->value() / 100;
        a.bottom = bottom->value() / 100;
        captureMask();
        static_cast<MaskData &>(a) = masks.first();
        a.extraMasks = masks.mid(1);
        if (key->isChecked())
            a.keyColor = color->text();
        if (key->isChecked())
            a.spill = spill->value() / 100;
        a.tolerance = tolerance->value() / 100;
        a.softness = softness->value() / 100;
        a.blend = blend->currentText();
        a.exposure = exposure->value();
        a.warmth = warmth->value();
        a.contrast = contrast->value();
        a.saturation = saturation->value();
        a.gamma = gamma->value();
        a.validate();
        return a;
    };
    QObject::connect(update, &QPushButton::clicked, &d, [&] {
        try {
            view->setPixmap(QPixmap::fromImage(preview(read())));
            msg->clear();
        } catch (const std::exception &e) {
            msg->setText(QString::fromUtf8(e.what()));
        }
    });
    auto fill = [&](const VideoStyle &a) {
        rotation->setValue(a.rotation);
        left->setValue(a.left * 100);
        right->setValue(a.right * 100);
        top->setValue(a.top * 100);
        bottom->setValue(a.bottom * 100);
        exposure->setValue(a.exposure);
        warmth->setValue(a.warmth);
        contrast->setValue(a.contrast);
        saturation->setValue(a.saturation);
        gamma->setValue(a.gamma);
        loadMasks(a);
        spill->setValue(a.spill * 100);
        blend->setCurrentText(a.blend);
        tolerance->setValue(a.tolerance * 100);
        softness->setValue(a.softness * 100);
        setColor(a.keyColor.isEmpty() ? "#00ff00" : a.keyColor);
        key->setChecked(!a.keyColor.isEmpty());
        view->setText("Preview the middle frame of this clip");
        msg->clear();
    };
    QObject::connect(library, &QPushButton::clicked, &d, [&] { presetLibrary(&d, read, fill); });
    auto cropSettings = [&] {
        VideoStyle crop;
        crop.left = left->value() / 100;
        crop.right = right->value() / 100;
        crop.top = top->value() / 100;
        crop.bottom = bottom->value() / 100;
        crop.validate();
        return crop;
    };
    auto sourceAt = [&](int percent) { return source(cropSettings(), percent); };
    QObject::connect(picker, &QPushButton::clicked, &d, [&] {
        try {
            QDialog sample(&d);
            sample.setWindowTitle("Pick source color");
            auto layout = new QVBoxLayout(&sample);
            layout->addWidget(new QLabel("Click a color in the cropped midpoint before grading."));
            auto pad = new PolygonPad(&sample);
            pad->source = sourceAt(50);
            pad->setFixedSize(
                pad->source.size().scaled(680, 420, Qt::KeepAspectRatio).expandedTo({80, 80}) +
                QSize(20, 20));
            pad->setCursor(Qt::CrossCursor);
            pad->sample = [&](QColor value) {
                setColor(value.name());
                key->setChecked(true);
                sample.accept();
            };
            layout->addWidget(pad, 0, Qt::AlignCenter);
            sample.exec();
        } catch (const std::exception &e) {
            msg->setText(QString::fromUtf8(e.what()));
        }
    });
    QObject::connect(draw, &QPushButton::clicked, &d, [&] {
        QDialog editor(&d);
        editor.setWindowTitle("Polygon mask");
        auto l = new QVBoxLayout(&editor);
        l->addWidget(new QLabel("Draw at 0%. Click edges to insert and right-click points to "
                                "remove.\nShift-drag to move. Ctrl-click an anchor to toggle a corner. "
                                "Unlink to drag either handle separately."));
        auto row = new QHBoxLayout;
        l->addLayout(row);
        auto poses = new QComboBox;
        auto at = new QSpinBox;
        at->setRange(1, 100);
        at->setSuffix("%");
        at->setValue(100);
        auto add = new QPushButton("Add key");
        auto drop = new QPushButton("Remove key");
        row->addWidget(poses, 1);
        row->addWidget(at);
        row->addWidget(add);
        row->addWidget(drop);
        auto follow = new QPushButton("Track motion");
        follow->setToolTip(
            "Track position, rotation and size from this pose. Earlier keys stay unchanged.");
        row->addWidget(follow);
        auto pad = new PolygonPad(&editor);
        pad->handles = handles;
        pad->incoming = incoming;
        MaskData curves;
        curves.handles = handles;
        curves.incoming = incoming;
        curves.polygon = polygon;
        curves.handleKeys = handleKeys;
        auto controls = new QHBoxLayout;
        l->addLayout(controls);
        auto split = new QCheckBox("Unlink handles");
        auto animated = new QCheckBox("Animate handles at polygon keys");
        controls->addWidget(split);
        controls->addWidget(animated);
        animated->setChecked(!handleKeys.empty());
        QObject::connect(split, &QCheckBox::toggled, &editor, [&](bool on) {
            pad->independent = on;
            if (!on)
                pad->incoming.clear();
            pad->update();
        });
        pad->expansion = expansion->value() / 100;
        l->addWidget(pad, 0, Qt::AlignCenter);
        auto transforms = new QHBoxLayout;
        l->addLayout(transforms);
        auto error = new QLabel;
        auto adjust = [&](QString label, double angle, double scale) {
            auto b = new QPushButton(label);
            transforms->addWidget(b);
            QObject::connect(b, &QPushButton::clicked, &editor, [=] {
                if (pad->points.empty())
                    return;
                const double aspect = double(pad->source.width()) / pad->source.height();
                const auto c = pad->points.boundingRect().center();
                QTransform tr;
                tr.translate(c.x(), c.y());
                tr.scale(scale / aspect, scale);
                tr.rotate(angle);
                tr.scale(aspect, 1);
                tr.translate(-c.x(), -c.y());
                auto changed = tr.map(pad->points);
                for (auto pt : changed)
                    if (!QRectF(0, 0, 1, 1).contains(pt)) {
                        error->setText("Move or shrink the shape to keep it inside the crop.");
                        return;
                    }
                pad->points = changed;
                pad->update();
                error->clear();
            });
        };
        adjust("Rotate −5°", -5, 1);
        adjust("Rotate +5°", 5, 1);
        adjust("Shrink", 0, 1 / 1.05);
        adjust("Grow", 0, 1.05);
        error->setWordWrap(true);
        l->addWidget(error);
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        l->addWidget(buttons);
        auto clear = buttons->addButton("Clear points", QDialogButtonBox::ActionRole);
        auto smooth = buttons->addButton("Smooth all", QDialogButtonBox::ActionRole);
        auto straight = buttons->addButton("Straight edges", QDialogButtonBox::ActionRole);
        QObject::connect(smooth, &QPushButton::clicked, &editor, [&] {
            if (pad->points.size() < 3) {
                error->setText("Draw at least three points first.");
                return;
            }
            pad->smooth();
            pad->update();
            error->clear();
        });
        QObject::connect(straight, &QPushButton::clicked, &editor, [&] {
            pad->handles.clear();
            pad->incoming.clear();
            pad->update();
        });
        int active = 0;
        auto draft = maskKeys;
        draft.insert(0, polygon);
        auto display = [&](int t) {
            auto frame = sourceAt(t);
            active = t;
            pad->points = draft.value(t);
            pad->handles = curves.handles;
            pad->incoming = curves.incoming;
            if (t && animated->isChecked()) {
                auto c = curves.controlsAt(t);
                pad->handles = c.mid(0, pad->points.size());
                pad->incoming = c.mid(pad->points.size());
                if (pad->handles == pad->incoming)
                    pad->incoming.clear();
            }
            split->setChecked(!pad->incoming.empty());
            pad->independent = split->isChecked();
            pad->source = frame;
            pad->setFixedSize(frame.size().scaled(620, 390, Qt::KeepAspectRatio).expandedTo({80, 80}) +
                              QSize(20, 20));
            pad->fixedVertices = draft.size() > 1;
            clear->setEnabled(!pad->fixedVertices);
            drop->setEnabled(t != 0);
            follow->setEnabled(t < 100);
            add->setEnabled(draft.size() < 17);
            QSignalBlocker block(poses);
            poses->clear();
            for (auto time : draft.keys())
                poses->addItem(time ? QString("Key · %1%").arg(time) : QString("Start · 0%"), time);
            poses->setCurrentIndex(poses->findData(t));
            pad->update();
            error->clear();
        };
        auto record = [&] {
            VideoStyle test;
            test.mask = "Polygon";
            test.polygon = pad->points;
            test.handles = pad->handles;
            test.incoming = pad->incoming;
            test.validate();
            draft[active] = pad->points;
            curves.polygon = draft.value(0);
            if (active && animated->isChecked()) {
                curves.handleKeys[active] =
                    MaskData::pack(pad->handles, pad->incoming, int(pad->points.size()));
            } else {
                curves.handles = pad->handles;
                curves.incoming = pad->incoming;
            }
        };
        try {
            display(0);
        } catch (const std::exception &e) {
            msg->setText(QString::fromUtf8(e.what()));
            return;
        }
        QObject::connect(animated, &QCheckBox::toggled, &editor, [&](bool on) {
            if (!on && !curves.handleKeys.empty() &&
                QMessageBox::question(
                    &editor, "Share handles",
                    "Use the current handles for all poses and remove control keys?") !=
                    QMessageBox::Yes) {
                QSignalBlocker guard(animated);
                animated->setChecked(true);
                return;
            }
            curves.handleKeys.clear();
            curves.handles = pad->handles;
            curves.incoming = pad->incoming;
            if (on)
                for (int t : draft.keys())
                    if (t)
                        curves.handleKeys[t] =
                            MaskData::pack(pad->handles, pad->incoming, int(pad->points.size()));
        });
        QObject::connect(follow, &QPushButton::clicked, &editor, [&] {
            try {
                record();
                if (draft.lastKey() > active &&
                    QMessageBox::question(
                        &editor, "Track motion",
                        "Replace only the keys after the selected pose if tracking succeeds?") !=
                        QMessageBox::Yes)
                    return;
                auto a = cropSettings();
                a.mask = "Polygon";
                a.polygon = draft.value(0);
                a.handles = pad->handles;
                a.incoming = pad->incoming;
                for (auto it = draft.cbegin(); it != draft.cend() && it.key() <= active; ++it)
                    if (it.key())
                        a.maskKeys.insert(it.key(), it.value());
                a.validate();
                auto keys = track(&editor, a);
                if (keys.empty()) {
                    error->setText("Tracking cancelled. Existing keys are unchanged.");
                    return;
                }
                keys.insert(0, a.polygon);
                draft.swap(keys);
                auto saved = curves.handleKeys;
                for (auto t : saved.keys())
                    if (t > active)
                        curves.handleKeys.remove(t);
                try {
                    display(100);
                } catch (...) {
                    draft.swap(keys);
                    curves.handleKeys = saved;
                    throw;
                }
                error->setText("Review the generated keys and adjust points before accepting.");
            } catch (const std::exception &e) {
                error->setText(QString::fromUtf8(e.what()));
            }
        });
        QObject::connect(poses, &QComboBox::currentIndexChanged, &editor, [&] {
            try {
                record();
                display(poses->currentData().toInt());
            } catch (const std::exception &e) {
                QSignalBlocker block(poses);
                poses->setCurrentIndex(poses->findData(active));
                error->setText(QString::fromUtf8(e.what()));
            }
        });
        QObject::connect(add, &QPushButton::clicked, &editor, [&] {
            try {
                record();
                int t = at->value();
                check(!draft.contains(t), "A key already exists there.");
                VideoStyle test;
                test.polygon = draft.value(0);
                test.maskKeys = draft;
                test.maskKeys.remove(0);
                draft.insert(t, test.polygonAt(t));
                try {
                    display(t);
                } catch (...) {
                    draft.remove(t);
                    throw;
                }
            } catch (const std::exception &e) {
                error->setText(QString::fromUtf8(e.what()));
            }
        });
        QObject::connect(drop, &QPushButton::clicked, &editor, [&] {
            int t = active;
            if (!t)
                return;
            auto old = draft.take(t);
            try {
                display(0);
                curves.handleKeys.remove(t);
            } catch (const std::exception &e) {
                draft.insert(t, old);
                error->setText(QString::fromUtf8(e.what()));
            }
        });
        QObject::connect(clear, &QPushButton::clicked, &editor, [&] {
            pad->points.clear();
            pad->handles.clear();
            pad->incoming.clear();
            pad->update();
        });
        QObject::connect(buttons, &QDialogButtonBox::rejected, &editor, &QDialog::reject);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &editor, [&] {
            try {
                record();
                VideoStyle test;
                test.mask = "Polygon";
                test.polygon = draft.value(0);
                test.maskKeys = draft;
                test.maskKeys.remove(0);
                test.validate();
                polygon = test.polygon;
                handles = curves.handles;
                incoming = curves.incoming;
                handleKeys = curves.handleKeys;
                maskKeys = test.maskKeys;
                mask->setCurrentText("Polygon");
                editor.accept();
            } catch (const std::exception &e) {
                error->setText(QString::fromUtf8(e.what()));
            }
        });
        editor.exec();
    });
    QObject::connect(load, &QPushButton::clicked, &d, [&] {
        auto path =
            QFileDialog::getOpenFileName(&d, "Load appearance", {}, "Omega appearance (*.ozlook)");
        if (path.isEmpty())
            return;
        try {
            fill(VideoStyle::loadPreset(path));
        } catch (const std::exception &e) {
            msg->setText(QString::fromUtf8(e.what()));
        }
    });
    QObject::connect(save, &QPushButton::clicked, &d, [&] {
        try {
            auto a = read();
            QFileDialog picker(&d, "Save appearance");
            picker.setAcceptMode(QFileDialog::AcceptSave);
            picker.setNameFilter("Omega appearance (*.ozlook)");
            picker.setDefaultSuffix("ozlook");
            if (!picker.exec())
                return;
            auto path = picker.selectedFiles().first();
            check(path.endsWith(".ozlook", Qt::CaseInsensitive), "Use the .ozlook extension");
            a.savePreset(path);
            msg->setText("Appearance preset saved.");
        } catch (const std::exception &e) {
            msg->setText(QString::fromUtf8(e.what()));
        }
    });
    QObject::connect(bar->button(QDialogButtonBox::Reset), &QPushButton::clicked, &d,
                     [&] { fill(VideoStyle{}); });
    QObject::connect(bar, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(bar, &QDialogButtonBox::accepted, &d, [&] {
        try {
            style = read();
            d.accept();
        } catch (const std::exception &e) {
            msg->setText(QString::fromUtf8(e.what()));
        }
    });
    d.exec();
}
inline bool videoDialog(QWidget *parent, Project &p, int &frame, int index) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Video layer");
    dialog.setMinimumWidth(410);
    auto form = new QFormLayout(&dialog);
    auto tip = new QLabel("Place a silent clip above the artwork and below captions. Choose an upright "
                          "H.264 MP4 or VP9 WebM up to 128 MiB. Use the WAV tracks for sound.");
    tip->setWordWrap(true);
    form->addRow(tip);
    const bool adding = index < 0;
    auto v = adding ? VideoLayer{} : p.clips.at(index);
    auto name = new QLabel(QFileInfo(v.file).fileName());
    auto choose = new QPushButton("Choose video…");
    auto remove = new QPushButton("Remove layer");
    remove->setEnabled(!adding);
    form->addRow(choose, remove);
    form->addRow(name);
    auto start = new QSpinBox;
    auto length = new QSpinBox;
    start->setRange(0, p.count() - 1);
    start->setValue(v.file.isEmpty() ? frame : v.first);
    length->setRange(1, qMin(30 * p.fps, p.count()));
    length->setValue(v.last - v.first);
    auto trim = number(v.trim, 0, 86400, 3);
    auto x = number(v.x * 100, 0, 100), y = number(v.y * 100, 0, 100);
    auto scale = number(v.scale * 100, 5, 100), opacity = number(v.opacity * 100, 0, 100);
    auto order = new QSpinBox;
    order->setRange(1, int(p.clips.size()) + int(adding));
    order->setValue(adding ? order->maximum() : index + 1);
    form->addRow("Layer (1 = back)", order);
    form->addRow("First frame", start);
    form->addRow("Duration (frames)", length);
    form->addRow("Source trim (seconds)", trim);
    form->addRow("Center X (%)", x);
    form->addRow("Center Y (%)", y);
    form->addRow("Fit inside canvas (%)", scale);
    form->addRow("Opacity (%)", opacity);
    auto appearance = new QPushButton("Appearance…");
    form->addRow("Transform and color", appearance);
    auto motion = new QPushButton;
    auto labelMotion = [&] { motion->setText(QString("Edit motion · %1 keys").arg(v.motion.size())); };
    labelMotion();
    form->addRow("Video keyframes", motion);
    QObject::connect(motion, &QPushButton::clicked, &dialog, [&] {
        QDialog d(&dialog);
        d.setWindowTitle("Video keyframes");
        auto layout = new QVBoxLayout(&d);
        layout->addWidget(new QLabel("Spin adds degrees to the base rotation. Each curve controls how "
                                     "the clip reaches that key."));
        auto table = new QTableWidget(0, 7);
        table->setHorizontalHeaderLabels(
            {"Time %", "Center X %", "Center Y %", "Fit %", "Opacity %", "Curve", "Spin °"});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->verticalHeader()->setDefaultSectionSize(38);
        layout->addWidget(table);
        auto append = [&](VideoKey k) {
            int r = table->rowCount();
            table->insertRow(r);
            table->setCellWidget(r, 0, number(k.percent, 1, 100, 0));
            table->setCellWidget(r, 1, number(k.x * 100, 0, 100));
            table->setCellWidget(r, 2, number(k.y * 100, 0, 100));
            table->setCellWidget(r, 3, number(k.scale * 100, 5, 100));
            table->setCellWidget(r, 4, number(k.opacity * 100, 0, 100));
            auto curve = new QComboBox;
            curve->addItems(VideoKey::curves());
            curve->setCurrentText(k.curve);
            table->setCellWidget(r, 5, curve);
            table->setCellWidget(r, 6, number(k.spin, -1440, 1440));
            table->setCurrentCell(r, 0);
            table->scrollToBottom();
        };
        for (auto k : v.motion)
            append(k);
        auto bar = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        auto add = bar->addButton("Add key", QDialogButtonBox::ActionRole);
        auto del = bar->addButton("Remove row", QDialogButtonBox::ActionRole);
        layout->addWidget(bar);
        auto value = [&](int r, int c) {
            return static_cast<QDoubleSpinBox *>(table->cellWidget(r, c))->value();
        };
        QObject::connect(add, &QPushButton::clicked, &d, [&] {
            if (table->rowCount() >= 100)
                return;
            int time = 100;
            while (time > 0) {
                bool taken = false;
                for (int i = 0; i < table->rowCount(); ++i)
                    taken |= value(i, 0) == time;
                if (!taken)
                    break;
                time = time > 10 ? time - 10 : time - 1;
            }
            append({qMax(1, time), x->value() / 100, y->value() / 100, scale->value() / 100,
                    opacity->value() / 100});
        });
        QObject::connect(del, &QPushButton::clicked, &d,
                         [&] { table->removeRow(table->currentRow()); });
        QObject::connect(bar, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        QObject::connect(bar, &QDialogButtonBox::accepted, &d, [&] {
            QMap<int, VideoKey> keys;
            for (int r = 0; r < table->rowCount(); ++r) {
                int at = int(value(r, 0));
                if (keys.contains(at)) {
                    QMessageBox::warning(&d, "Duplicate time", "Choose a distinct time for each key.");
                    return;
                }
                keys.insert(at, {at, value(r, 1) / 100, value(r, 2) / 100, value(r, 3) / 100,
                                 value(r, 4) / 100,
                                 static_cast<QComboBox *>(table->cellWidget(r, 5))->currentText(),
                                 value(r, 6)});
            }
            v.motion = keys.values();
            labelMotion();
            d.accept();
        });
        d.resize(880, 370);
        d.exec();
    });
    auto effect = new QComboBox;
    effect->addItems(VideoLayer::effects());
    effect->setCurrentText(v.effect);
    auto duration = new QSpinBox;
    duration->setRange(1, qMax(1, length->value() / 2));
    duration->setValue(v.transitionFrames ? v.transitionFrames : qMax(1, p.fps / 4));
    auto refresh = [&] {
        duration->setMaximum(qMax(1, length->value() / 2));
        duration->setEnabled(effect->currentIndex() != 0);
    };
    QObject::connect(length, &QSpinBox::valueChanged, &dialog, refresh);
    QObject::connect(effect, &QComboBox::currentIndexChanged, &dialog, refresh);
    refresh();
    form->addRow("Entrance and exit", effect);
    form->addRow("Frames per transition", duration);
    auto errors = new QLabel;
    errors->setWordWrap(true);
    form->addRow(errors);
    QObject::connect(choose, &QPushButton::clicked, &dialog, [&] {
        auto f = QFileDialog::getOpenFileName(&dialog, "Video layer", {}, "Video (*.mp4 *.webm)");
        if (f.isEmpty())
            return;
        try {
            auto meta = probeVideo(f);
            v.file = f;
            name->setText(QFileInfo(f).fileName());
            trim->setValue(0);
            length->setValue(qMin(p.count() - start->value(), qMax(1, int(meta.duration * p.fps))));
            errors->clear();
        } catch (const std::exception &e) {
            errors->setText(QString::fromUtf8(e.what()));
        }
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        if (!adding)
            p.clips.removeAt(index);
        dialog.accept();
    });
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto buildDraft = [&](const VideoStyle &style) {
        check(!v.file.isEmpty(), "Choose a clip first.");
        auto meta = probeVideo(v.file);
        v.first = start->value();
        v.last = v.first + length->value();
        v.trim = trim->value();
        check(v.last <= p.count(), "The video layer extends beyond the timeline.");
        check(v.trim + (length->value() - 1) / double(p.fps) < meta.duration,
              "Reduce duration or source trim.");
        v.x = x->value() / 100;
        v.y = y->value() / 100;
        v.scale = scale->value() / 100;
        v.opacity = opacity->value() / 100;
        v.hash = digest(v.file);
        v.effect = effect->currentText();
        v.transitionFrames = effect->currentIndex() ? duration->value() : 0;
        auto edited = p;
        if (!adding)
            edited.clips.removeAt(index);
        edited.clips.insert(order->value() - 1, v);
        edited.clips[order->value() - 1].style = style;
        edited.validate();
        return edited;
    };
    QObject::connect(appearance, &QPushButton::clicked, &dialog, [&] {
        appearanceDialog(
            &dialog, v.style,
            [&](VideoStyle a) {
                auto draft = buildDraft(a);
                auto size = QSize(draft.w, draft.h).scaled(440, 248, Qt::KeepAspectRatio);
                return ImagePipe::frame(draft, (v.first + v.last - 1) / 2, size, true);
            },
            [&](VideoStyle crop, int percent) {
                auto draft = buildDraft(crop);
                auto clip = draft.clips[order->value() - 1];
                clip.trim += qRound((clip.last - clip.first - 1) * percent / 100.) / double(p.fps);
                clip.last = clip.first + 1;
                clip.scale = 1;
                VideoReader reader;
                auto image = reader.read(clip, p.fps, 0, {960, 640}, false);
                return image.copy(crop.crop(image.size()).toAlignedRect());
            },
            [&](QWidget *parent, VideoStyle a) {
                auto draft = buildDraft(a);
                return followMask(parent, draft.clips.at(order->value() - 1), p.fps);
            });
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        try {
            auto edited = buildDraft(v.style);
            p = edited;
            frame = v.first;
            dialog.accept();
        } catch (const std::exception &e) {
            errors->setText(QString::fromUtf8(e.what()));
        }
    });
    return dialog.exec() == QDialog::Accepted;
}
inline bool audioDialog(QWidget *parent, Project &p, int frame, bool second = false) {
    auto &track = second ? p.backing : p.audio;
    QDialog dialog(parent);
    dialog.setWindowTitle(second ? "Track 2 • Soundtrack" : "Track 1 • Narration");
    auto form = new QFormLayout(&dialog);
    auto guide =
        new QLabel("Choose a local WAV you have rights to use. MP4 and WebM export mix this track "
                   "at 48 kHz. Space previews narration. Preview volume does not change the export.");
    guide->setWordWrap(true);
    form->addRow(guide);
    auto choose = new QPushButton("Choose WAV…");
    auto remove = new QPushButton("Clear track");
    auto name = new QLabel(QFileInfo(track.file).fileName());
    form->addRow(choose, remove);
    form->addRow(name);
    QString path = track.file;
    QObject::connect(choose, &QPushButton::clicked, &dialog, [&] {
        auto f = QFileDialog::getOpenFileName(&dialog, "Narration", {}, "PCM audio (*.wav)");
        if (!f.isEmpty()) {
            path = f;
            name->setText(QFileInfo(path).fileName());
        }
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        path.clear();
        name->clear();
    });
    auto trim = number(track.trim, 0, 86400, 3), delay = number(track.delay, 0, p.seconds, 3),
         fade = number(track.fade, 0, p.seconds, 3), gain = number(track.gain, -60, 12);
    form->addRow("Trim start (s)", trim);
    form->addRow("Start on timeline (s)", delay);
    auto here = new QPushButton("Start at playhead");
    QObject::connect(here, &QPushButton::clicked, &dialog,
                     [&] { delay->setValue(double(frame) / p.fps); });
    form->addRow("", here);
    form->addRow("Fade in / out (s)", fade);
    form->addRow("Gain (dB)", gain);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        try {
            if (path.isEmpty()) {
                track = {};
                if (!second && !p.backing.file.isEmpty()) {
                    p.audio = p.backing;
                    p.backing = {};
                }
            } else {
                validateAudio(path);
                QFile source(path);
                check(source.open(QIODevice::ReadOnly), "Cannot open WAV");
                auto wav = waveFormat(source);
                check(qRound64(trim->value() * wav.rate) < wav.frames,
                      "Trim starts after the WAV ends.");
                track = {path,           digest(path),  trim->value(),
                         delay->value(), gain->value(), fade->value()};
            }
            p.validate();
            dialog.accept();
        } catch (const std::exception &e) {
            QMessageBox::warning(&dialog, "Audio", e.what());
        }
    });
    return dialog.exec() == QDialog::Accepted;
}
} // namespace oz
