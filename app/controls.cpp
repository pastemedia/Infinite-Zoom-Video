#include "controls.h"
namespace oz {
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
bool endlessDialog(QWidget *parent, Project &project, int &frame) {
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

int keyFrame(const Project &p, const Route &r, int index, double position) {
    double pos = r.position(index, position);
    if (p.mode == "Loop")
        pos = (r.endless.outward ? 1 - pos : pos) / r.endless.cycles;
    else if (p.mode == "Reverse")
        pos = 1 - pos;
    else if (p.mode == "Ping-pong")
        pos *= .5;
    return qBound(0, qRound(p.count() * pos), p.count() - 1);
}
bool motionDialog(QWidget *parent, Project &p, int index, QString shot) {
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
bool captionDialog(QWidget *parent, Project &p, int frame) {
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
} // namespace oz
