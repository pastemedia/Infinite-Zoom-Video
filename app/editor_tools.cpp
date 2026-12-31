#include "editor.h"
#include "cinematic.h"
#include "controls.h"
#include "core/alignment.h"
#include "core/automation.h"
#include "core/history.h"
#include "core/recipe.h"
#include "exportprofile.h"
#include "imagepipe.h"
#include "junction.h"
#include "matte.h"
#include "perspective.h"
#include "portals.h"
#include <QActionGroup>
#include <QBoxLayout>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeySequenceEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QToolBar>
#include <QTreeWidget>

namespace oz {

bool Editor::gallery(QString shot, bool demos) {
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

void Editor::alignPortal(QString testShot, bool perspective) {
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

void Editor::endlessCamera() {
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

void Editor::quickLoop() {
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

void Editor::layerTree() {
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

void Editor::optimizeLoop() {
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

void Editor::studio() {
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

void Editor::photoDepth(bool place, QString operation, int category) {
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

void Editor::checkLoop() {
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

void Editor::inspectMove() {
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

void Editor::review() {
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

void Editor::graph() {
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

void Editor::generate(bool expand, QString shot, bool neural) {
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

void Editor::startExport(QStringList command, const Project *state) {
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
    exportBar->setRange(0, 0);
    exportBar->show();
    note("Validating sources…");
}

void Editor::batchExport() {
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
    if (streamExport && streamExport->isChecked())
        command << "--stream";
    guard([&] {
        startExport(command);
        batchFolder = folder;
    });
}

void Editor::exportJob(bool enqueue) {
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
        QDialog dialog(this);
        dialog.setWindowTitle(enqueue || worker.state() != QProcess::NotRunning ? "Queue export"
                                                                                : "Export");
        dialog.resize(520, 320);
        auto layout = new QVBoxLayout(&dialog);
        auto form = new QFormLayout;
        layout->addLayout(form);

        auto presetBox = new QComboBox;
        presetBox->addItems(ExportProfile::names());
        presetBox->setCurrentText("1080p-mp4");
        form->addRow("Profile", presetBox);

        auto summary = new QLabel;
        summary->setStyleSheet("color:#a7b4cc;");
        form->addRow("Details", summary);

        auto destRow = new QHBoxLayout;
        auto destEdit = new QLineEdit;
        destEdit->setPlaceholderText("Choose output file or sequence folder…");
        auto browse = new QPushButton("Browse…");
        destRow->addWidget(destEdit, 1);
        destRow->addWidget(browse);
        form->addRow("Destination", destRow);

        auto streamCheck = new QCheckBox("Stream directly to FFmpeg (zero PNG scratch, not resumable)");
        streamCheck->setChecked(streamExport && streamExport->isChecked());
        form->addRow("", streamCheck);

        auto gpuCheck = new QCheckBox("Render artwork with OpenGL");
        gpuCheck->setChecked(gpuExport && gpuExport->isChecked());
        form->addRow("", gpuCheck);

        auto encBox = new QComboBox;
        const QStringList encFlags{"", "--nvenc", "--qsv", "--amf", "--cpu-encode"};
        encBox->addItems(
            {"Automatic at 4K", "NVIDIA NVENC", "Intel Quick Sync", "AMD AMF", "Software CPU"});
        encBox->setCurrentIndex(qMax(0, encFlags.indexOf(encoder)));
        form->addRow("MP4 encoder", encBox);

        auto jobsSpin = new QSpinBox;
        jobsSpin->setRange(1, 8);
        jobsSpin->setValue(qBound(1, QThread::idealThreadCount(), 4));
        jobsSpin->setToolTip("Parallel isolated CPU render workers (applies to non-GPU artwork projects).");
        form->addRow("CPU workers", jobsSpin);

        auto estimate = new QLabel;
        estimate->setWordWrap(true);
        layout->addWidget(estimate);

        auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        auto startBtn = buttons->button(QDialogButtonBox::Ok);
        startBtn->setText(enqueue || worker.state() != QProcess::NotRunning ? "Add to queue"
                                                                            : "Start export");
        layout->addWidget(buttons);

        auto refreshDialog = [&] {
            auto preset = presetBox->currentText();
            auto profile = ExportProfile::resolve(preset, {project.w, project.h});
            bool isPng = profile.suffix.isEmpty();
            bool isMp4 = profile.suffix == ".mp4";
            bool isAlpha = preset == "alpha-4444";
            QString codec = isPng ? "PNG sequence"
                            : isMp4 ? "H.264 / AAC"
                            : isAlpha ? "ProRes 4444 Alpha (MOV)"
                            : profile.suffix == ".mov" ? "ProRes 422 10-bit (MOV)"
                                                       : "VP9 / Opus (WebM)";
            summary->setText(QString("%1 × %2  ·  %3 frames @ %4 fps  ·  %5")
                                 .arg(profile.size.width())
                                 .arg(profile.size.height())
                                 .arg(project.count())
                                 .arg(project.fps)
                                 .arg(codec));
            streamCheck->setEnabled(!isPng);
            if (isPng)
                streamCheck->setChecked(false);
            encBox->setEnabled(isMp4);
            gpuCheck->setEnabled(!isAlpha);
            if (isAlpha)
                gpuCheck->setChecked(false);
            jobsSpin->setEnabled(!gpuCheck->isChecked() && project.clips.empty() &&
                                 profile.size.width() <= 3840 && profile.size.height() <= 3840);
            if (!destEdit->text().isEmpty() && !isPng) {
                auto current = destEdit->text();
                for (const auto &ext : {".mp4", ".webm", ".mov"})
                    if (current.endsWith(ext, Qt::CaseInsensitive) &&
                        QString(ext) != profile.suffix) {
                        current.chop(QString(ext).size());
                        destEdit->setText(current + profile.suffix);
                        break;
                    }
            }
            qint64 rawBytes =
                qint64(profile.size.width()) * profile.size.height() * 4 * project.count();
            if (!isPng && streamCheck->isChecked()) {
                estimate->setText("Direct streaming writes no PNG frame checkpoints. Fast and low "
                                  "disk usage; cannot resume if cancelled.");
            } else {
                estimate->setText(
                    QString("Checkpointed mode: allow up to %1 GiB for intermediate PNG frames, "
                            "plus space for tiles and finished output.")
                        .arg(rawBytes / 1073741824., 0, 'f', 2));
            }
            startBtn->setEnabled(!destEdit->text().trimmed().isEmpty());
        };

        connect(browse, &QPushButton::clicked, &dialog, [&] {
            auto profile = ExportProfile::resolve(presetBox->currentText(), {project.w, project.h});
            auto suffix = profile.suffix;
            auto chosen = QFileDialog::getSaveFileName(
                &dialog, "Choose new output",
                suffix.isEmpty() ? QString("Frames") : "Journey" + suffix,
                suffix.isEmpty() ? QString() : "Video (*" + suffix + ")");
            if (chosen.isEmpty())
                return;
            if (!suffix.isEmpty() && !chosen.endsWith(suffix, Qt::CaseInsensitive))
                chosen += suffix;
            destEdit->setText(chosen);
        });
        connect(presetBox, &QComboBox::currentTextChanged, &dialog, refreshDialog);
        connect(streamCheck, &QCheckBox::toggled, &dialog, refreshDialog);
        connect(gpuCheck, &QCheckBox::toggled, &dialog, refreshDialog);
        connect(destEdit, &QLineEdit::textChanged, &dialog, refreshDialog);
        refreshDialog();

        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted)
            return;

        QString preset = presetBox->currentText();
        auto profile = ExportProfile::resolve(preset, {project.w, project.h});
        QString out = destEdit->text().trimmed();
        if (!profile.suffix.isEmpty() && !out.endsWith(profile.suffix, Qt::CaseInsensitive))
            out += profile.suffix;
        const bool useStream = !profile.suffix.isEmpty() && streamCheck->isChecked();
        if (streamExport && !profile.suffix.isEmpty())
            streamExport->setChecked(useStream);
        if (gpuExport && preset != "alpha-4444")
            gpuExport->setChecked(gpuCheck->isChecked());
        encoder = encFlags.value(encBox->currentIndex());

        QStringList args = {"render", "--preset", preset, "--out", out,
                            useStream ? "--stream" : "--resume"};
        if (jobsSpin->isEnabled())
            args << "--jobs" << QString::number(jobsSpin->value());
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

void Editor::commandPalette() {
    QDialog dialog(this);
    dialog.setWindowTitle("Command palette");
    dialog.resize(520, 380);
    auto layout = new QVBoxLayout(&dialog);
    auto query = new QLineEdit;
    query->setPlaceholderText("Type a command (e.g. camera, export, depth, loop, shortcuts)…");
    auto results = new QListWidget;
    layout->addWidget(query);
    layout->addWidget(results, 1);

    struct Entry {
        QString label;
        QAction *action;
    };
    QList<Entry> entries;
    std::function<void(QMenu *, const QString &)> collect = [&](QMenu *menu, const QString &prefix) {
        if (!menu)
            return;
        for (auto *act : menu->actions()) {
            if (act->isSeparator() || !act->isEnabled())
                continue;
            QString clean = act->text().remove('&');
            if (act->menu()) {
                collect(act->menu(), prefix.isEmpty() ? clean : prefix + " › " + clean);
                continue;
            }
            QString key = act->shortcut().toString(QKeySequence::NativeText);
            QString full = (prefix.isEmpty() ? clean : prefix + " › " + clean) +
                           (key.isEmpty() ? QString() : "    [" + key + "]");
            entries.append({full, act});
        }
    };
    for (auto *menuAction : menuBar()->actions())
        collect(menuAction->menu(), menuAction->text().remove('&'));

    auto rebuild = [&](const QString &filter) {
        results->clear();
        auto terms = filter.trimmed().split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < entries.size(); ++i) {
            bool ok = true;
            for (const auto &term : terms)
                if (!entries[i].label.contains(term, Qt::CaseInsensitive)) {
                    ok = false;
                    break;
                }
            if (ok) {
                auto *item = new QListWidgetItem(entries[i].label);
                item->setData(Qt::UserRole, i);
                results->addItem(item);
            }
        }
        if (results->count() > 0)
            results->setCurrentRow(0);
    };
    rebuild({});

    QAction *chosen = nullptr;
    auto activate = [&] {
        auto *item = results->currentItem();
        if (!item)
            return;
        int idx = item->data(Qt::UserRole).toInt();
        if (idx >= 0 && idx < entries.size()) {
            chosen = entries[idx].action;
            dialog.accept();
        }
    };
    connect(query, &QLineEdit::textChanged, &dialog, rebuild);
    connect(query, &QLineEdit::returnPressed, &dialog, activate);
    connect(results, &QListWidget::itemActivated, &dialog, [&](QListWidgetItem *) { activate(); });
    auto down = new QShortcut(QKeySequence(Qt::Key_Down), query);
    connect(down, &QShortcut::activated, &dialog, [&] {
        if (results->count() > 0)
            results->setCurrentRow(qMin(results->count() - 1, results->currentRow() + 1));
    });
    auto up = new QShortcut(QKeySequence(Qt::Key_Up), query);
    connect(up, &QShortcut::activated, &dialog, [&] {
        if (results->count() > 0)
            results->setCurrentRow(qMax(0, results->currentRow() - 1));
    });
    query->setFocus();
    if (dialog.exec() == QDialog::Accepted && chosen)
        chosen->trigger();
}

} // namespace oz
