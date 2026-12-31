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
#include "optics.h"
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

extern const QString filters;

Editor::Editor(QString file) {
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
    tools->addAction("Camera studio…", QKeySequence("Ctrl+Shift+D"), this, [this] { studio(); });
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
        "3D lens, curves & presets…", QKeySequence("Ctrl+Shift+L"), this,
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
        });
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
    streamExport = tools->addAction("Stream video exports directly");
    streamExport->setCheckable(true);
    streamExport->setToolTip(
        "Pipe video frames directly to FFmpeg without writing PNG checkpoints (not resumable).");
    tools->addAction(
        "Automatic journey…", QKeySequence("Ctrl+Shift+J"), this, [&] { generate(false); });
    tools->addAction("Expand artwork…", this, [&] { generate(true); });
    tools->addAction("Batch export…", QKeySequence("Ctrl+Shift+E"), this, [&] { batchExport(); });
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
        "Camera keyframes and presets…", QKeySequence("Ctrl+K"), this, [&] { inspectMove(); });
    tools->addAction("Route map", QKeySequence("Ctrl+G"), this, [&] { graph(); });
    tools->addAction("Check project quality", QKeySequence("Ctrl+R"), this, [&] { review(); });
    tools->addAction(
        "Perspective and edge colors…", QKeySequence("Ctrl+Shift+P"), this,
        [&] { alignPortal({}, true); });
    tools->addAction("Align portal…", QKeySequence("Ctrl+Shift+A"), this, [&] { alignPortal(); });
    tools->addAction(
        "Endless camera…", QKeySequence("Ctrl+Shift+K"), this, [&] { endlessCamera(); });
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
        "Safe area", QKeySequence("Ctrl+L"), this,
        [&] {
            canvas->safe = !canvas->safe;
            canvas->redraw();
        });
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
        "Step back", QKeySequence("Ctrl+Left"), this, [&] { seek(timeline->value() - 1); });
    view->addAction(
        "Step forward", QKeySequence("Ctrl+Right"), this, [&] { seek(timeline->value() + 1); });
    view->addAction("First frame", QKeySequence("Home"), this, [&] { seek(0); });
    view->addAction("Last frame", QKeySequence("End"), this, [&] { seek(project.count() - 1); });
    auto help = menuBar()->addMenu("&Help");
    help->addAction(
        "Guided workflow", QKeySequence("F1"), this,
        [&] {
            QMessageBox::information(
                this, "Create a journey",
                "1. Import artwork or open a demo. Order scenes with Up and Down.\n2. Drag the "
                "cyan portal to frame the next scene. Resize from its corner. Arrow keys nudge the "
                "focused canvas. Shift increases the step.\n3. Set duration and direction. Ctrl+K "
                "adds camera keys.\n4. Press Space to play, F to edit. Run Ctrl+R to check "
                "quality.\n5. Save with Ctrl+S and export with Ctrl+E. Choose the same output to "
                "resume after interruption.");
        });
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
            dir < 0 ? "Previous motion key" : "Next motion key",
            QKeySequence(dir < 0 ? "Alt+Left" : "Alt+Right"), this,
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
            });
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
        "Full screen preview", QKeySequence("F11"), this,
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
        });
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
            spaces->itemText(i) + " workspace", QKeySequence(QString("F%1").arg(6 + i)), this,
            [spaces, i] { spaces->setCurrentIndex(i); });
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
    exportBar->setMaximumWidth(210);
    exportBar->setFixedHeight(16);
    exportBar->setTextVisible(true);
    exportBar->setStyleSheet(
        "QProgressBar{background:#1b2030;border:1px solid #34394c;border-radius:4px;"
        "text-align:center;color:#e6e9ff;font-size:11px;}"
        "QProgressBar::chunk{background:#7b61ee;border-radius:3px;}");
    exportBar->hide();
    statusBar()->addPermanentWidget(exportBar);
    view->addAction("Command palette…", QKeySequence("Ctrl+P"), this, [this] { commandPalette(); });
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
                note("Hardware encoder unavailable. Falling back to software…");
            else if (o["stage"] == "cpu-fallback")
                note("OpenGL unavailable. Continuing with CPU rendering.");
            else if (o["stage"] == "rendering")
                note("Rendering artwork with OpenGL…");
            else if (o["stage"] == "streaming") {
                exportBar->setRange(0, qMax(1, project.count()));
                exportBar->setValue(0);
                exportBar->show();
                note(batchLabel +
                     QString("Streaming directly via %1…").arg(o["encoder"].toString()));
            } else if (o["stage"] == "batch") {
                batchLabel = QString("Batch %1/%2  ·  %3  ·  ")
                                 .arg(o["index"].toInt())
                                 .arg(o["jobs"].toInt())
                                 .arg(o["file"].toString());
                pauseButton->show();
                exportBar->setRange(0, 0);
                exportBar->show();
                note(batchLabel + "Validating…");
            } else if (o["stage"] == "paused")
                note("Checkpoint saved. Export paused.");
            else if (o["stage"] == "encoding") {
                pauseButton->hide();
                exportBar->setRange(0, 0);
                exportBar->show();
                note(batchLabel + "Encoding and checking video…");
            } else if (o.contains("frame")) {
                int done = o["frame"].toInt(), total = qMax(1, o["total"].toInt());
                double ms = o["elapsedMs"].toDouble();
                exportBar->setRange(0, total);
                exportBar->setValue(done);
                exportBar->show();
                QString verb = o["stream"].toBool() ? "Streaming" : "Rendering";
                QString stats = QString("%1 %2 / %3").arg(verb).arg(done).arg(total);
                if (ms > 200 && done > 0) {
                    double rateFps = done * 1000.0 / ms;
                    int etaSec = qMax(0, qRound((total - done) / qMax(0.01, rateFps)));
                    stats += QString("  ·  %1 fps  ·  ETA %2s").arg(rateFps, 0, 'f', 1).arg(etaSec);
                }
                note(batchLabel + stats);
            } else
                note(batchLabel + "Encoding and checking video…");
        }
    });
    connect(&worker, &QProcess::finished, this, [&](int code, QProcess::ExitStatus st) {
        pauseButton->hide();
        exportBar->hide();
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

} // namespace oz
