#include "core/studio.h"
#include <QApplication>
#include <QBoxLayout>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QStatusBar>
#include <QThreadPool>
#include <QTreeWidget>
namespace oz {
const QString filters = "Artwork (*.png *.jpg *.jpeg *.webp *.svg)";
class Canvas : public QWidget {
  public:
    QImage image;
    QSize aspect{16, 9};
    Step portal, original;
    bool editing = false, resizeMode = false;
    QPointF origin;
    std::function<void(Step)> commit;
    QRectF area() const {
        QSize s = aspect.scaled(size() - QSize(36, 36), Qt::KeepAspectRatio);
        return QRectF((width() - s.width()) * .5, (height() - s.height()) * .5, s.width(), s.height());
    }
    QRectF box() const {
        auto a = area();
        return QRectF(a.x() + portal.x * a.width(), a.y() + portal.y * a.height(), portal.r * a.width(),
                      portal.r * a.height());
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#0d1015"));
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        auto a = area();
        if (image.isNull()) {
            p.setPen(QColor("#acb9c7"));
            p.drawText(rect(), Qt::AlignCenter, "Import artwork or open a demo to begin");
            return;
        }
        p.drawImage(a, image);
        if (editing) {
            auto b = box();
            p.setPen(QPen(QColor("#52e3cf"), 2));
            p.drawRect(b);
            p.fillRect(QRectF(b.bottomRight() - QPointF(6, 6), QSizeF(12, 12)), QColor("#52e3cf"));
            p.fillRect(QRectF(b.left() - 1, b.top() - 22, 76, 22), QColor("#52e3cf"));
            p.setPen(Qt::black);
            p.drawText(QRectF(b.left(), b.top() - 22, 74, 22), Qt::AlignCenter, "PORTAL");
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (!editing)
            return;
        original = portal;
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
        if (!editing)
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
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        if (editing)
            commit(portal);
    }
};
class Ribbon : public QWidget {
  public:
    QList<double> ends;
    QStringList labels;
    std::function<void(int)> seek;
    double pos = 0;
    Ribbon() { setFixedHeight(44); }
    void mousePressEvent(QMouseEvent *e) override {
        if (!ends.empty())
            seek(int(e->position().x()));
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
                p.setBrush(i % 2 ? QColor("#304758") : QColor("#284e50"));
                p.drawRoundedRect(rect, 4, 4);
                p.setPen(QColor("#d8f4ec"));
                p.drawText(rect, Qt::AlignCenter,
                           fontMetrics().elidedText(labels[i], Qt::ElideRight, rect.width() - 8));
            }
            left = right;
        }
        p.setPen(QPen(QColor("#ffbd70"), 2));
        int x = int(width() * pos);
        p.drawLine(x, 0, x, height());
    }
};
class Editor : public QMainWindow {
    Ribbon *ribbon = new Ribbon;
    Project project;
    QList<Project> undo, redo;
    QString path;
    bool dirty = false, syncing = false, edit = true, needsFrame = false;
    QListWidget *list = new QListWidget;
    Canvas *canvas = new Canvas;
    QSlider *timeline = new QSlider(Qt::Horizontal);
    QLabel *clock = new QLabel, *title = new QLabel, *routeInfo = new QLabel;
    QComboBox *mode = new QComboBox, *route = new QComboBox, *transition = new QComboBox,
              *quality = new QComboBox, *rate = new QComboBox, *format = new QComboBox;
    QMap<QString, QDoubleSpinBox *> fields;
    QPushButton *play, *exportButton;
    Renderer thumbs, viewer;
    QTimer tick, autosave;
    QElapsedTimer elapsed;
    int base = 0;
    // Only one preview is outstanding. Destroy the pool before the renderer.
    QThreadPool previewPool;
    bool rendering = false;
    quint64 version = 0, requested = 0;
    QProcess worker;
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
        elapsed.invalidate();
        play->setText("Play");
    }
    void request() {
        needsFrame = true;
        version++;
        canvas->editing = edit && row() >= 0 && (row() + 1 < steps().size() || project.mode == "Loop");
        canvas->update();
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
            try {
                item->setIcon(QPixmap::fromImage(thumbs.thumb(f, {88, 54})));
            } catch (...) {
                item->setText("Missing • " + QFileInfo(f).fileName());
            }
        }
        if (n)
            list->setCurrentRow(qBound(0, index, n - 1));
        syncing = false;
        sync();
    }
    void sync() {
        syncing = true;
        title->setText(path.isEmpty() ? "Untitled journey" : QFileInfo(path).baseName());
        setWindowTitle(title->text() + (dirty ? " *" : "") + "  |  Omega Infinite Zoom Studio");
        timeline->setRange(0, project.count() - 1);
        canvas->aspect = {project.w, project.h};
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
                                                     {"Warmth", scene().warmth}}
                                   .asKeyValueRange())
                fields[k]->setValue(v);
        } else
            canvas->image = {};
        ribbon->labels.clear();
        ribbon->ends.clear();
        if (!steps().empty()) {
            Route r(project);
            double last = 0;
            auto append = [&](int i, double end) {
                ribbon->labels << QString("%1  ·  %2s")
                                      .arg(i + 1, 2, 10, QChar('0'))
                                      .arg((end - last) * project.seconds, 0, 'f', 1);
                ribbon->ends << end;
                last = end;
            };
            int count = r.ends.size();
            if (!count)
                append(0, 1);
            else if (r.mode == "Reverse") {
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
        syncing = false;
        request();
    }
    void preview() {
        if (rendering || !needsFrame || row() < 0)
            return;
        needsFrame = false;
        requested = version;
        Project p = project;
        int frame = timeline->value();
        canvas->editing = edit && (row() + 1 < steps().size() || p.mode == "Loop");
        if (edit) {
            auto &v = p.steps();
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
        QSize size(p.w, p.h);
        if (quality->currentIndex() != 2) {
            int side = quality->currentIndex() ? 1280 : 960;
            size.scale(side, side, Qt::KeepAspectRatio);
        }
        rendering = true;
        previewPool.start([this, p, size, frame] {
            QImage image;
            QString error;
            try {
                image = viewer.frame(p, Route(p), frame, size);
            } catch (const std::exception &e) {
                error = QString::fromUtf8(e.what());
            }
            QMetaObject::invokeMethod(
                this,
                [this, image, error] {
                    rendering = false;
                    if (requested != version && !elapsed.isValid())
                        return;
                    if (!error.isEmpty()) {
                        stop();
                        note(error);
                    }
                    canvas->image = image;
                    canvas->update();
                },
                Qt::QueuedConnection);
        });
    }
    bool discard() {
        return !dirty || QMessageBox::question(this, "Unsaved edits", "Discard unsaved edits?") ==
                             QMessageBox::Yes;
    }
    void load(QString f) {
        if (f.isEmpty() || !discard())
            return;
        guard([&] {
            if (f.endsWith(".ozmp")) {
                auto d = f.left(f.size() - 1);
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
            project = p;
            path = dir;
            dirty = recover;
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
            project.save(dir);
            path = dir;
            dirty = false;
            sync();
            note("Saved " + dir);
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
            auto files = d.entryList({"*.json"}, QDir::Files, QDir::Name);
            while (files.size() > 10)
                QFile::remove(d.filePath(files.takeFirst()));
        } catch (const std::exception &e) {
            note(e.what());
        }
    }
    void checkLoop() {
        if (project.mode != "Loop" && project.mode != "Ping-pong") {
            note("Select Loop or Ping-pong in Direction first.");
            return;
        }
        guard([&] {
            Route r(project);
            Renderer test;
            auto size = QSize(project.w, project.h).scaled(480, 480, Qt::KeepAspectRatio);
            auto sample = [&](int n) { return test.frame(project, r, n, size); };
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
    void graph() {
        QDialog dialog(this);
        dialog.setWindowTitle("Route connections");
        dialog.resize(650, 440);
        auto layout = new QVBoxLayout(&dialog);
        auto tree = new QTreeWidget;
        layout->addWidget(tree);
        tree->setHeaderLabels({"Route / scene", "Portal destination", "Scale"});
        tree->setColumnWidth(0, 245);
        tree->setColumnWidth(1, 210);
        for (auto it = project.routes.begin(); it != project.routes.end(); ++it) {
            auto parent = new QTreeWidgetItem(tree, QStringList{it.key()});
            auto &v = it.value();
            for (int i = 0; i < v.size(); i++) {
                auto label = [&](int j) {
                    return QFileInfo(project.scenes.value(v[j].scene).file).fileName();
                };
                auto next = i + 1 < v.size() ? label(i + 1) : project.mode == "Loop" ? label(0) : "End";
                new QTreeWidgetItem(parent,
                                    QStringList{label(i), next, QString::number(v[i].r * 100) + "%"});
            }
            parent->setExpanded(true);
        }
        connect(tree, &QTreeWidget::itemDoubleClicked, &dialog, [&](QTreeWidgetItem *item, int) {
            if (!item->parent())
                return;
            route->setCurrentText(item->parent()->text(0));
            list->setCurrentRow(item->parent()->indexOfChild(item));
            dialog.accept();
        });
        dialog.exec();
    }
    void exportJob() {
        if (worker.state() != QProcess::NotRunning) {
            worker.terminate();
            QTimer::singleShot(1200, &worker, [this] {
                if (worker.state() != QProcess::NotRunning)
                    worker.kill();
            });
            return;
        }
        if (steps().empty())
            return;
        guard([&] {
            QString preset =
                QInputDialog::getItem(this, "Export", "Output profile",
                                      {"1080p-webm", "720p-webm", "png-sequence"}, 0, false);
            if (preset.isEmpty())
                return;
            auto out = QFileDialog::getSaveFileName(
                this, "Choose new output", preset == "png-sequence" ? "Frames" : "Journey.webm");
            if (out.isEmpty())
                return;
            QSize estimate(project.w, project.h);
            if (preset != "png-sequence") {
                int side = preset == "720p-webm" ? 1280 : 1920;
                estimate.scale(side, side, Qt::KeepAspectRatio);
            }
            qint64 total = qint64(estimate.width()) * estimate.height() * 4 * project.count();
            if (QMessageBox::question(this, "Confirm export",
                                      QString("%1 frames at %2 × %3. Allow up to %4 GiB for frame "
                                              "checkpoints, plus space for tiles and video. Continue?")
                                          .arg(project.count())
                                          .arg(estimate.width())
                                          .arg(estimate.height())
                                          .arg(total / 1073741824., 0, 'f', 2)) != QMessageBox::Yes)
                return;
            check(snapshot.isValid(), "No scratch directory");
            project.save(snapshot.path());
            progress.clear();
            worker.start(
                QCoreApplication::applicationFilePath(),
                {"render", "--project", snapshot.path(), "--preset", preset, "--out", out, "--resume"});
            check(worker.waitForStarted(), "Cannot launch worker");
            exportButton->setText("Cancel");
            note("Validating sources…");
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
    ~Editor() override { previewPool.waitForDone(); }
    bool smoke() {
        if (canvas->image.isNull() || steps().size() < 3)
            return false;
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
        resize(1320, 830);
        setMinimumSize(910, 630);
        auto root = new QWidget;
        setCentralWidget(root);
        auto layout = new QVBoxLayout(root);
        auto top = new QHBoxLayout;
        layout->addLayout(top);
        auto button = [&](QBoxLayout *l, QString name, auto fun, QString key = "") {
            auto b = new QPushButton(name);
            l->addWidget(b);
            connect(b, &QPushButton::clicked, this, fun);
            if (!key.isEmpty()) {
                b->setToolTip(key);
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
        top->addWidget(heading("  Ω   INFINITE ZOOM   "));
        top->addWidget(title);
        top->addStretch();
        button(
            top, "New",
            [&] {
                if (discard()) {
                    stop();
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
        button(top, "Save", [&] { save(); }, "Ctrl+S");
        button(top, "Save as", [&] { save(true); }, "Ctrl+Shift+S");
        button(top, "Package", [&] {
            auto f = QFileDialog::getSaveFileName(this, "Portable project", "Journey.ozmp");
            if (!f.isEmpty())
                guard([&] { bundle(project, f); });
        });
        button(top, "Undo", [&] { history(true); }, "Ctrl+Z");
        button(top, "Redo", [&] { history(false); }, "Ctrl+Shift+Z");
        exportButton = button(top, "Export", [&] { exportJob(); }, "Ctrl+E");
        exportButton->setObjectName("accent");
        auto split = new QSplitter;
        layout->addWidget(split, 1);
        auto left = new QWidget;
        split->addWidget(left);
        auto nav = new QVBoxLayout(left);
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
        list->setIconSize({76, 46});
        nav->addWidget(list, 1);
        connect(list, &QListWidget::currentRowChanged, this, [&](int r) {
            if (!syncing && r >= 0) {
                stop();
                edit = true;
                sync();
            }
        });
        button(
            nav, "+   Import artwork",
            [&] {
                auto files = QFileDialog::getOpenFileNames(this, "Import in order", {}, filters);
                if (files.empty())
                    return;
                change(
                    [&] {
                        for (auto &f : files) {
                            auto a = importAsset(f);
                            project.scenes[a.id] = a;
                            steps().append(Step{a.id});
                        }
                    },
                    true, qMax(0, row()));
                backup();
            },
            "Ctrl+I")
            ->setObjectName("accent");
        auto actions = new QHBoxLayout;
        nav->addLayout(actions);
        for (int dir : {-1, 1})
            button(actions, dir < 0 ? "Up" : "Down", [&, dir] {
                int r = row();
                if (r >= 0 && r + dir >= 0 && r + dir < steps().size())
                    change([&] { steps().move(r, r + dir); }, true, r + dir);
            });
        button(
            actions, "Remove",
            [&] {
                if (row() >= 0 &&
                    QMessageBox::question(this, "Scene", "Remove this route step?") == QMessageBox::Yes)
                    change([&] { steps().removeAt(row()); }, true);
            },
            "Delete");
        button(nav, "Reuse scene", [&] {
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
        button(nav, "Route connections", [&] { graph(); });
        button(nav, "Open demo", [&] {
            auto choice = QInputDialog::getItem(this, "Examples", "Choose an illustration",
                                                {"Journey", "InfiniteBook", "Five"}, 0, false);
            if (choice.isEmpty())
                return;
            auto root = QCoreApplication::applicationDirPath() + "/examples/";
            if (!QDir(root).exists())
                root = "examples/";
            load(root + choice + ".ozm");
            if (path == root + choice + ".ozm") {
                path.clear();
                sync();
            }
        });
        auto center = new QWidget;
        auto mid = new QVBoxLayout(center);
        split->addWidget(center);
        auto bar = new QHBoxLayout;
        mid->addLayout(bar);
        bar->addWidget(heading("COMPOSITION"));
        bar->addStretch();
        bar->addWidget(routeInfo);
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
                base = timeline->value() == timeline->maximum() ? 0 : timeline->value();
                elapsed.start();
                play->setText("Pause");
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
        button(transport, "Check loop", [&] { checkLoop(); });
        transport->addStretch();
        quality->addItems({"540p proxy", "720p proxy", "Full"});
        transport->addWidget(quality);
        connect(quality, &QComboBox::currentIndexChanged, this, [&] { request(); });
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto inspector = new QWidget;
        scroll->setWidget(inspector);
        split->addWidget(scroll);
        split->setSizes({240, 800, 260});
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
        combo("FPS", rate, {"24", "25", "30"}, [&](QString s) { project.fps = s.toInt(); });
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
        button(extra, "Edit polygon mask", [&] {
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
        auto layers = new QVBoxLayout;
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
                change([&] { scene().overlays << importAsset(f).file; });
        });
        button(layers, "Relink artwork", [&] {
            if (row() < 0)
                return;
            auto f = QFileDialog::getOpenFileName(this, "Relink", {}, filters);
            if (!f.isEmpty())
                change(
                    [&] {
                        auto a = importAsset(f);
                        scene().file = a.file;
                        scene().hash = a.hash;
                    },
                    true);
        });
        layout->addWidget(ribbon);
        ribbon->seek = [&](int x) {
            stop();
            edit = false;
            timeline->setValue(project.count() * x / qMax(1, ribbon->width()));
            request();
        };
        auto time = new QHBoxLayout;
        layout->addLayout(time);
        time->addWidget(heading("  TIMELINE   "));
        time->addWidget(timeline, 1);
        time->addWidget(clock);
        connect(timeline, &QSlider::sliderPressed, this, [&] { stop(); });
        connect(timeline, &QSlider::valueChanged, this, [&](int) {
            if (!syncing) {
                edit = false;
                request();
            }
        });
        connect(&tick, &QTimer::timeout, this, [&] {
            if (elapsed.isValid()) {
                int n = base + int(elapsed.elapsed() * project.fps / 1000);
                if (n >= project.count() && project.mode != "Loop" && project.mode != "Ping-pong") {
                    stop();
                    n = project.count() - 1;
                }
                timeline->setValue(n % project.count());
            }
            int n = timeline->value(), fps = project.fps;
            if (ribbon->pos != double(n) / project.count()) {
                ribbon->pos = double(n) / project.count();
                ribbon->update();
            }
            clock->setText(QString(" %1:%2:%3  ")
                               .arg(n / fps / 60, 2, 10, QChar('0'))
                               .arg(n / fps % 60, 2, 10, QChar('0'))
                               .arg(n % fps, 2, 10, QChar('0')));
            preview();
        });
        tick.start(16);
        connect(&autosave, &QTimer::timeout, this, [&] { backup(); });
        autosave.start(60000);
        connect(&worker, &QProcess::readyReadStandardOutput, this, [&] {
            progress += worker.readAllStandardOutput();
            while (progress.contains('\n')) {
                auto pos = progress.indexOf('\n');
                auto o = QJsonDocument::fromJson(progress.left(pos)).object();
                progress.remove(0, pos + 1);
                if (o.contains("frame"))
                    note(QString("Rendering %1 / %2").arg(o["frame"].toInt()).arg(o["total"].toInt()));
                else
                    note("Encoding and checking video…");
            }
        });
        connect(&worker, &QProcess::finished, this, [&](int code, QProcess::ExitStatus st) {
            exportButton->setText("Export");
            note(!code && st == QProcess::NormalExit
                     ? "Export complete"
                     : "Export interrupted. " +
                           QString::fromUtf8(worker.readAllStandardError()).left(200));
        });
        refresh();
        if (!file.isEmpty())
            load(file);
        note("Import artwork or open a demo. Space plays the journey. F returns to portal editing.");
    }
};
} // namespace oz
int main(int argc, char **argv) {
    if (argc > 1 && QStringList{"validate", "inspect", "render", "package", "unpack"}.contains(
                        QString::fromLocal8Bit(argv[1]))) {
        QCoreApplication app(argc, argv);
        return oz::cli(app.arguments());
    }
    QApplication app(argc, argv);
    app.setApplicationName("Omega Infinite Zoom Studio");
    app.setStyle("Fusion");
    app.setStyleSheet(R"(
 QWidget{background:#191e26;color:#dce4ed;font-size:13px;}
 QLabel#heading{color:#71e3d6;font-weight:700;font-size:12px;letter-spacing:1px;padding:7px 0;}
 QPushButton,QComboBox,QDoubleSpinBox{background:#29323e;padding:7px;border-radius:5px;border:1px solid #354150;}
 QPushButton:hover{background:#3c4a59;}QPushButton#accent{background:#54decb;color:#092321;font-weight:bold;}
 QListWidget,QScrollArea{border:0;}QListWidget::item{padding:7px;border-radius:5px;}
 QListWidget::item:selected{background:#254449;color:#91ffeb;}
 QScrollBar:vertical{background:#161b23;width:8px;}QScrollBar::handle:vertical{background:#40505e;border-radius:3px;min-height:28px;}
 QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0px;}QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:#151a20;}
 QSlider::groove:horizontal{background:#34424e;height:10px;border-radius:4px;}
 QSlider::sub-page:horizontal{background:#348378;}QSlider::handle:horizontal{background:#77f6dd;width:7px;margin:-5px 0;}
 QStatusBar{color:#aab7c9;}
 )");
    oz::Editor editor(app.arguments().value(1));
    editor.show();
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
    return app.exec();
}
