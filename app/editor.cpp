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

extern const QString filters = "Artwork (*.png *.jpg *.jpeg *.webp *.svg)";

void Editor::fitTracks() {
    int zoom = 1 << qMax(0, magnify->currentIndex());
    trackView->setHorizontalScrollBarPolicy(zoom == 1 ? Qt::ScrollBarAlwaysOff
                                                      : Qt::ScrollBarAlwaysOn);
    trackView->setVerticalScrollBarPolicy(trackHeight ? Qt::ScrollBarAsNeeded
                                                      : Qt::ScrollBarAlwaysOff);
    trackView->setFixedHeight(
        trackHeight ? qMax(60, trackHeight)
                    : ribbon->height() +
                          (zoom == 1 ? 0 : trackView->horizontalScrollBar()->sizeHint().height()));
    ribbon->setFixedWidth(qMin(32000, qMax(1, trackView->viewport()->width()) * zoom));
    trackView->horizontalScrollBar()->setValue(qRound(ribbon->pos * ribbon->width()) -
                                               trackView->viewport()->width() / 2);
}

void Editor::prepareAudio() {
    const auto a = project.audio, b = project.backing;
    const int seconds = project.seconds;
    auto key = QJsonDocument(
                   QJsonArray{b.file, b.hash, b.trim, b.delay, b.gain, b.fade,
                              b.file.isEmpty()
                                  ? 0.
                                  : double(QFileInfo(b.file).lastModified().toMSecsSinceEpoch()),
                              a.file, a.hash, a.trim, a.delay, a.gain, a.fade, seconds,
                              a.file.isEmpty()
                                  ? 0.
                                  : double(QFileInfo(a.file).lastModified().toMSecsSinceEpoch())})
                   .toJson();
    if (audioKey == key)
        return;
    audioKey = key;
    audioPool.clear();
    monitor.stop();
    ribbon->narration.reset();

    mute->setVisible(!a.file.isEmpty());
    volume->setVisible(!a.file.isEmpty());
    peakLabel->clear();
    if (a.file.isEmpty())
        return;
    peakLabel->setText("Loading WAV…");
    audioPool.start([this, a, b, key, seconds] {
        std::shared_ptr<Narration> clip;
        QString error;
        try {
            clip = std::make_shared<Narration>(a, b, seconds);
        } catch (const std::exception &e) {
            error = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(
            this,
            [this, clip, key, error] {
                if (key != audioKey)
                    return;
                if (!clip) {
                    peakLabel->setText("Audio unavailable");
                    note(error);
                    return;
                }
                ribbon->narration = clip;
                ribbon->update();
                peakLabel->setStyleSheet(clip->maximum > 1 ? "color:#ff806f" : "color:#64e1c0");
                peakLabel->setText(clip->maximum == 0
                                       ? "Silent WAV"
                                       : QString(clip->second ? "Mix ≤ %1%2 dBFS" : "%1%2 dBFS")
                                             .arg(clip->maximum > 1 ? "Hot  " : "Peak  ")
                                             .arg(20 * std::log10(clip->maximum), 0, 'f', 1));
                if (elapsed.isValid())
                    startAudio();
            },
            Qt::QueuedConnection);
    });
}

void Editor::startAudio() {
    if (!ribbon->narration)
        return;
    const qint64 at = qint64(base) * Narration::rate / project.fps +
                      (elapsed.isValid() ? elapsed.elapsed() * 48 : 0);
    lastAudio = -1;
    lastTick = 0;
    if (!monitor.play(ribbon->narration, at, project.mode == "Loop" || project.mode == "Ping-pong",
                      testOutput))
        note("No audio output device. Visual preview continues. Export audio is unaffected.");
}

void Editor::invalidateFrames() {
    ++epoch;
    frames.clear();
}

void Editor::guard(std::function<void()> f) {
    try {
        f();
    } catch (const std::exception &e) {
        QMessageBox::warning(this, "Omega Studio", e.what());
    }
}

void Editor::stop() {
    monitor.stop();
    if (elapsed.isValid() && project.shutter && quality->currentIndex() != 3) {
        invalidateFrames();
        request();
    }
    elapsed.invalidate();
    play->setText("Play");
    play->setAccessibleName("Play");
    play->setToolTip("Play (Space)");
    play->setIcon(glyph("Play", "#ffffff"));
}

void Editor::request() {
    if (canvas->layer >= 0 && (edit || elapsed.isValid() || timeline->value() != selectedFrame))
        canvas->deselect();
    needsFrame = true;
    version++;
    canvas->editing = edit && row() >= 0 && (row() + 1 < steps().size() || project.mode == "Loop");
    canvas->redraw();
}

void Editor::change(std::function<void()> f, bool rebuild, int select) {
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

void Editor::history(bool back) {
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

void Editor::videoPosters() {
    ribbon->posters = QList<QImage>(project.clips.size());
    posterIds.clear();
    for (int i = 0; i < project.clips.size(); ++i) {
        auto v = project.clips[i];
        QFileInfo src(v.file);
        QString id = QString::fromUtf8(
            QJsonDocument(Arr{v.file, v.hash, v.trim,
                              double(src.lastModified().toMSecsSinceEpoch()), double(src.size())})
                .toJson(QJsonDocument::Compact));
        posterIds.append(id);
        if (auto hit = posterCache.object(id)) {
            ribbon->posters[i] = *hit;
            continue;
        }
        if (loading.contains(id))
            continue;
        loading.insert(id);
        assets.start([this, id, v, fps = project.fps]() mutable {
            QImage img;
            try {
                v.last = v.first + 1;
                v.scale = 1;
                VideoReader reader;
                img = reader.read(v, fps, 0, {128, 72}, false);
            } catch (const std::exception &) {
            }
            QMetaObject::invokeMethod(
                this,
                [this, id, img] {
                    loading.remove(id);
                    if (img.isNull())
                        return;
                    posterCache.insert(id, new QImage(img));
                    for (int i = 0; i < posterIds.size(); ++i)
                        if (posterIds[i] == id)
                            ribbon->posters[i] = img;
                    ribbon->update();
                },
                Qt::QueuedConnection);
        });
    }
}

void Editor::selectVideo(int i, int j) {
    const auto &v = project.clips.at(i);
    int span = v.last - v.first - 1;
    int frame = j >= 0                        ? v.first + qRound(span * v.motion[j].percent / 100.)
                : v.active(timeline->value()) ? timeline->value()
                                              : v.first + span / 2;
    seek(frame);
    auto size = ribbon->posters.value(i).size();
    if (size.isEmpty()) {
        try {
            size = probeVideo(v.file).size;
        } catch (const std::exception &) {
            note("Cannot read video size.");
            return;
        }
    }
    selectedFrame = frame;
    auto pose = j >= 0 ? v.motion[j] : v.at(frame);
    if (j < 0)
        pose.percent = v.motion.empty() ? 0 : qRound(100. * (frame - v.first) / qMax(1, span));
    canvas->media = size;
    canvas->appearance = v.style;
    canvas->appearance.rotation += pose.spin;
    canvas->appearance.evaluateMasks(100. * (frame - v.first) / qMax(1, span));
    canvas->pose = pose;
    canvas->layer = i;
    canvas->setFocus();
    canvas->redraw();
    note("Drag the outline to move or a corner to resize. Animated clips record a key. Esc clears "
         "selection.");
}

void Editor::thumbs() {
    if (row() < 0 || syncing)
        return;
    int first = qMax(0, list->indexAt(QPoint(3, 3)).row());
    // Include offscreen rows when a short route fits in the timeline.
    if (list->count() <= 16)
        first = 0;
    int remaining = list->count() <= 16 ? 16 : list->viewport()->height() / 70 + 5;
    for (int i = first; i < list->count() && remaining; ++i) {
        if (list->count() > 16 && list->isRowHidden(i))
            continue;
        --remaining;
        auto item = list->item(i);
        if (!item->icon().isNull() || item->data(Qt::UserRole).toBool())
            continue;
        QString file = item->toolTip();
        QFileInfo info(file);
        auto key = file + "|" + QString::number(info.lastModified().toMSecsSinceEpoch());
        if (auto found = icons.object(key)) {
            item->setIcon(QPixmap::fromImage(*found));
            ribbon->update();
            continue;
        }
        if (pending.size() >= 2 || pending.contains(key))
            continue;
        pending.insert(key);
        assets.start([this, key, file] {
            ImageResult result;
            try {
                result = ImagePipe::thumb(file);
            } catch (const std::exception &) {
            }
            QMetaObject::invokeMethod(
                this,
                [this, file, key, result] {
                    pending.remove(key);
                    if (!result.image.isNull()) {
                        icons.insert(key, new QImage(result.image));
                        dimensions[file] = result.original;
                    } else {
                        for (int i = 0; i < list->count(); i++)
                            if (list->item(i)->toolTip() == file) {
                                auto item = list->item(i);
                                item->setData(Qt::UserRole, true);
                                item->setText("Missing or invalid • " + QFileInfo(file).fileName());
                            }
                    }
                    thumbs();
                },
                Qt::QueuedConnection);
        });
    }
}

void Editor::addFiles(QStringList files) {
    if (files.isEmpty())
        return;
    auto dlg = new QProgressDialog("Checking artwork…", "Cancel", 0, files.size(), this);
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setMinimumDuration(0);
    dlg->setValue(0);
    auto cancel = std::make_shared<std::atomic_bool>(false);
    connect(dlg, &QProgressDialog::canceled, this, [cancel] { *cancel = true; });
    int current = generation;
    assets.start([this, files, current, dlg, cancel] {
        QList<Scene> batch;
        QString error;
        try {
            for (auto &f : files) {
                if (*cancel)
                    break;
                auto result = ImagePipe::thumb(f, true);
                Scene a;
                a.file = f;
                a.hash = result.hash;
                batch << a;
                QMetaObject::invokeMethod(
                    this,
                    [this, dlg, f, result, n = int(batch.size())] {
                        dimensions[f] = result.original;
                        dlg->setValue(n);
                    },
                    Qt::QueuedConnection);
            }
        } catch (const std::exception &e) {
            error = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(
            this,
            [this, current, batch, error, dlg, cancel] {
                dlg->deleteLater();
                if (*cancel || generation != current)
                    return;
                if (!error.isEmpty()) {
                    note(error);
                    return;
                }
                change(
                    [&] {
                        for (const auto &a : batch) {
                            project.scenes[a.id] = a;
                            steps().append(Step{a.id});
                        }
                    },
                    true, qMax(0, row()));
                backup();
                note(QString("Imported %1 scenes. Select a scene, then drag its portal.")
                         .arg(batch.size()));
            },
            Qt::QueuedConnection);
    });
}

void Editor::filterScenes() {
    const auto term = search->text().trimmed();
    int first = -1;
    for (int i = 0; i < list->count(); ++i) {
        auto item = list->item(i);
        bool match = term.isEmpty() || item->text().contains(term, Qt::CaseInsensitive) ||
                     QFileInfo(item->toolTip()).fileName().contains(term, Qt::CaseInsensitive);
        item->setHidden(!match);
        if (match && first < 0)
            first = i;
    }
    if (row() < 0 || list->isRowHidden(row()))
        list->setCurrentRow(first);
    if (first < 0 && list->count())
        note("No matching scene. Clear the search to see all scenes.");
    else if (statusBar()->currentMessage().startsWith("No matching scene."))
        statusBar()->clearMessage();
    thumbs();
}

void Editor::refresh(int index) {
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
        item->setSizeHint({145, 78});
        int layers = 1 + project.scenes[s.scene].overlays.size();
        item->setData(Qt::UserRole + 1, QString("%1  ·  %2 %3")
                                            .arg(QFileInfo(f).suffix().toUpper())
                                            .arg(layers)
                                            .arg(layers == 1 ? "layer" : "layers"));
        if (!QFileInfo::exists(f))
            item->setText("Missing • " + QFileInfo(f).fileName());
    }
    if (n)
        list->setCurrentRow(qBound(0, index, n - 1));
    filterScenes();
    syncing = false;
    sync();
    thumbs();
    QTimer::singleShot(0, this, [this] { thumbs(); });
}

void Editor::sync() {
    invalidateFrames();
    syncing = true;
    removeScene->setEnabled(row() >= 0 && !list->isRowHidden(row()));
    welcome->setVisible(steps().isEmpty());
    canvas->noMatch = !steps().isEmpty() && row() < 0;
    canvas->setVisible(!steps().isEmpty());
    title->setText(path.isEmpty() ? "Untitled journey" : QFileInfo(path).baseName());
    setWindowTitle(title->text() + (dirty ? " *" : "") + "  |  Omega Infinite Zoom Studio");
    timeline->setRange(0, project.count() - 1);
    canvas->aspect = {project.w, project.h};
    blur->setCurrentIndex(blur->findData(project.shutter));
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
        for (auto k : {"Left", "Top", "Scale"})
            fields[k]->setEnabled(s.quad.isEmpty());
        canvas->vertex = -1;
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
                                                 {"Warmth", scene().warmth},
                                                 {"Contrast", scene().contrast},
                                                 {"Saturation", scene().saturation},
                                                 {"Gamma", scene().gamma}}
                               .asKeyValueRange())
            fields[k]->setValue(v);
    } else
        canvas->image = {};
    ribbon->labels.clear();
    ribbon->sceneRows.clear();
    ribbon->ends.clear();
    ribbon->markers.clear();
    ribbon->drag = -1;
    ribbon->total = project.count();
    canvas->deselect();
    ribbon->clips = project.clips;
    videoPosters();
    ribbon->videoDrag = false;
    ribbon->fps = project.fps;
    ribbon->videoTop = project.audio.file.isEmpty() ? 53 : 92;
    ribbon->setFixedHeight(ribbon->videoTop + int(project.clips.size()) * ribbon->laneHeight + 20);
    fitTracks();
    ribbon->titles.clear();
    for (auto &c : project.captions)
        ribbon->titles.append(
            {double(c.first) / project.count(), double(c.last) / project.count()});
    prepareAudio();
    if (!steps().empty()) {
        Route r(project);
        double last = 0;
        auto append = [&](int i, double end) {
            ribbon->sceneRows << i;
            ribbon->labels << QString("%1  ·  %2s")
                                  .arg(i + 1, 2, 10, QChar('0'))
                                  .arg((end - last) * project.seconds, 0, 'f', 1);
            ribbon->ends << end;
            last = end;
        };
        int count = r.ends.size();
        for (int i = 0; i < count; i++) {
            QList<double> times;
            for (const auto &k : r.steps[i].keys)
                times << k.at;
            for (auto path : {&r.steps[i].flight.eye, &r.steps[i].flight.aim})
                for (auto k : path->keys())
                    times << k / 1000.;
            for (double t : times) {
                double pos = r.position(i, t);
                if (r.mode == "Loop") {
                    for (int cycle = 0; cycle < r.endless.cycles; ++cycle)
                        ribbon->markers
                            << (cycle + (r.endless.outward ? 1 - pos : pos)) / r.endless.cycles;
                } else if (r.mode == "Ping-pong")
                    ribbon->markers << pos / 2 << 1 - pos / 2;
                else
                    ribbon->markers << (r.mode == "Reverse" ? 1 - pos : pos);
            }
        }
        std::sort(ribbon->markers.begin(), ribbon->markers.end());
        if (!count)
            append(0, 1);
        else if (r.mode == "Loop") {
            for (int cycle = 0; cycle < r.endless.cycles; ++cycle) {
                for (int j = 0; j < count; ++j) {
                    int i = r.endless.outward ? count - 1 - j : j;
                    double end = r.endless.outward ? 1 - (i ? r.ends[i - 1] : 0) : r.ends[i];
                    append(i, (cycle + end) / r.endless.cycles);
                }
            }
        } else if (r.mode == "Reverse") {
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
    tracks->setText(
        QString("%1 captions   •   %2")
            .arg(project.captions.size())
            .arg(project.audio.file.isEmpty()
                     ? "Silent"
                     : fontMetrics().elidedText(QFileInfo(project.audio.file).fileName(),
                                                Qt::ElideMiddle, 250)));
    syncing = false;
    request();
}

QSize Editor::previewSize() const {
    QSize size(project.w, project.h);
    int mode = quality->currentIndex();
    if (mode != 3) {
        int side = mode == 0 ? adaptiveSide : mode == 1 ? 960 : 1280;
        if (qMax(size.width(), size.height()) > side)
            size.scale(side, side, Qt::KeepAspectRatio);
    }
    return size;
}

void Editor::present(const QImage &image, int frame, bool cached) {
    if (elapsed.isValid()) {
        if (lastShown >= 0 && frame > lastShown)
            dropped += frame - lastShown - 1;
        ++shown;
        lastShown = frame;
        qualityInfo->setText(QString("%1 fps · %2 skipped · %3 cached")
                                 .arg(1000. * shown / qMax<qint64>(1, elapsed.elapsed()), 0, 'f', 1)
                                 .arg(dropped)
                                 .arg(hits));
    } else
        qualityInfo->clear();
    canvas->captions = project.captions;
    canvas->captionFrame = frame;
    canvas->captionRate = project.fps;
    canvas->image = image;
    canvas->redraw();
    if (cached)
        ++cacheReads;
}

void Editor::preview() {
    if (row() < 0 || (!needsFrame && (!elapsed.isValid() || rendering)))
        return;
    QSize size = previewSize();
    int frame = timeline->value();
    if (!edit && needsFrame) {
        auto image = frames.lookup(frame, size);
        if (!image.isNull()) {
            needsFrame = false;
            ++hits;
            present(image, frame, true);
        }
    }
    if (rendering)
        return;
    bool ahead = !needsFrame;
    if (ahead) {
        if (!elapsed.isValid() || edit)
            return;
        int offset = 1;
        // Limit speculative decoding by pixel cost and keep the audio clock authoritative.
        int horizon =
            qBound(2, (canvas->surface ? 6000000 : 3000000) / (size.width() * size.height()),
                   canvas->surface ? 12 : 6);
        for (; offset <= horizon; offset++) {
            frame = timeline->value() + offset;
            if (frame >= project.count()) {
                if (project.mode != "Loop" && project.mode != "Ping-pong")
                    return;
                frame %= project.count();
            }
            if (!frames.contains(frame, size))
                break;
        }
        if (offset > horizon)
            return;
    }
    needsFrame = false;
    Project p = project;
    if (edit) {
        auto &v = p.steps();
        p.endless = {};
        p.secondRoute.clear();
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
    if (edit) {
        p.clips.clear();
        p.shutter = 0;
    }
    // Proxy playback prioritizes timing. A paused frame and Full always
    // use the project shutter, so drop proxy cache entries on Play and Stop.
    if (elapsed.isValid() && quality->currentIndex() != 3)
        p.shutter = 0;
    // Keep artwork and animated text separate for native OpenGL compositing.
    p.captions.clear();
    rendering = true;
    previewPool.start([this, p, size, frame, ahead, gpu = bool(canvas->surface) && !glFailed,
                       editing = edit, ticket = version, revision = epoch] {
        FrameCache::Entry item;
        QElapsedTimer cost;
        cost.start();
        QString error;
        try {
            if (!editing)
                item = FrameCache::dependencies(p, frame);
            try {
                item.image = ImagePipe::frame(p, frame, size, size != QSize(p.w, p.h), gpu);
            } catch (const std::exception &) {
                if (!gpu)
                    throw;
                QMetaObject::invokeMethod(
                    this,
                    [this, revision] {
                        if (revision != epoch)
                            return;
                        glFailed = true;
                        accelerated->setChecked(false);
                        canvas->accelerate(false);
                        invalidateFrames();
                        request();
                        note("OpenGL layer failed. Switched to CPU preview.");
                    },
                    Qt::QueuedConnection);
                throw;
            }
            if (!item.current())
                item.image = {};
        } catch (const std::exception &e) {
            error = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(
            this,
            [this, item, error, frame, size, ahead, editing, ticket, revision,
             ms = cost.elapsed()] {
                rendering = false;
                if (revision != epoch || size != previewSize())
                    return;
                if (!editing && !item.image.isNull())
                    frames.insert(frame, item);
                // Never present a speculative frame ahead of the audio clock.
                if (ahead) {
                    if (needsFrame ||
                        (error.isEmpty() && !item.image.isNull() && elapsed.isValid()))
                        preview();
                    return;
                }
                if (ticket != version && (!elapsed.isValid() || editing || !needsFrame))
                    return;
                if (!error.isEmpty()) {
                    stop();
                    note(error);
                    return;
                }
                if (item.image.isNull()) {
                    request();
                    return;
                }
                if (elapsed.isValid() && quality->currentIndex() == 0 && !project.hasClip(frame)) {
                    const auto budget = 1000 / project.fps;
                    if (ms > budget * 1.25)
                        adaptiveSide = qMax(480, adaptiveSide - 160);
                    else if (ms < budget * .55)
                        adaptiveSide = qMin(1280, adaptiveSide + 80);
                }
                present(item.image, frame, false);
                if (elapsed.isValid() || needsFrame)
                    preview();
            },
            Qt::QueuedConnection);
    });
}

bool Editor::discard() {
    return !dirty || QMessageBox::question(this, "Unsaved edits", "Discard unsaved edits?") ==
                         QMessageBox::Yes;
}

void Editor::remember(QString file) {
    if (QCoreApplication::arguments().value(2).endsWith("-test"))
        return;
    file = QFileInfo(file).absoluteFilePath();
    auto paths = recent.value("projects").toStringList();
    paths.removeAll(file);
    paths.prepend(file);
    recent.setValue("projects", paths.mid(0, 12));
}

void Editor::load(QString f, bool demo) {
    if (f.isEmpty() || !discard())
        return;
    guard([&] {
        if (f.endsWith(".ozmp", Qt::CaseInsensitive)) {
            auto d = f.left(f.size() - 1);
            if (QFileInfo::exists(d)) {
                auto alternate = QFileDialog::getSaveFileName(
                    this, "Extract into a new project folder", d + "-copy.ozm", "Project (*.ozm)");
                if (alternate.isEmpty())
                    return;
                d = alternate;
            }
            unpack(f, d);
            f = d;
        }
        QString dir = QFileInfo(f).isDir() ? f : QFileInfo(f).absolutePath();
        QDir recovery(dir + "/autosave");
        auto files = oz::history::list(recovery, true);
        bool recover =
            !files.empty() &&
            files.first().lastModified() > QFileInfo(dir + "/project.json").lastModified() &&
            QMessageBox::question(this, "Recovery", "Open newer autosave?") == QMessageBox::Yes;
        auto p = Project::read(recover ? files.first().absoluteFilePath() : f);
        Route verify(p);
        stop();
        ++generation;
        search->clear();
        project = p;
        path = demo ? QString() : dir;
        dirty = recover;
        if (!demo)
            remember(f);
        edit = true;
        undo.clear();
        redo.clear();
        refresh();
        note("Select a scene to edit its portal. Drag the lower-right handle to resize.");
    });
}

void Editor::save(bool as) {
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
        if (QFileInfo::exists(dir + "/project.json")) {
            auto prev = Project::read(dir);
            QDir hist(dir + "/autosave");
            oz::history::store(hist, prev, false);
        }
        project.save(dir);
        path = dir;
        dirty = false;
        sync();
        remember(dir);
        note("Saved " + dir);
    });
}

void Editor::versions(bool last) {
    auto folder = last ? recent.value("lastSnapshot").toString() : path + "/autosave";
    if (folder.isEmpty() || (!last && path.isEmpty())) {
        note("Save the project to start local history.");
        return;
    }
    auto files = oz::history::list(QDir(folder), last);
    if (files.isEmpty()) {
        note("No saved versions yet.");
        return;
    }
    QStringList options;
    for (auto &f : files)
        options << f.lastModified().toString("ddd d MMM yyyy    HH:mm:ss.zzz") + "    " +
                       f.completeBaseName();
    int at = 0;
    if (last) {
        const QString savedPath = recent.value("lastSnapshotFile").toString();
        for (int i = 0; i < files.size(); i++)
            if (files.at(i).absoluteFilePath() == savedPath) {
                at = i;
                break;
            }
    } else {
        auto pick = QInputDialog::getItem(this, "Project history", "Restore a version as an edit",
                                          options, 0, false);
        at = options.indexOf(pick);
    }
    if (at < 0)
        return;
    guard([&] {
        auto saved = Project::read(files[at].absoluteFilePath());
        Route verify(saved);
        if (last && !discard())
            return;
        if (last) {
            ++generation;
            search->clear();
            path.clear();
            undo.clear();
            redo.clear();
            project = saved;
            dirty = true;
            stop();
            refresh(0);
        } else
            change([&] { project = saved; }, true, 0);
        note("Snapshot restored. Save to keep this version.");
    });
}

void Editor::backup() {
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
        auto latest = oz::history::store(d, project, true);
        if (recent.value("lastSnapshotFile").toString() != latest) {
            recent.setValue("lastSnapshot", d.absolutePath());
            recent.setValue("lastSnapshotFile", latest);
            recent.sync();
        }
    } catch (const std::exception &e) {
        note(e.what());
    }
}

void Editor::seek(int frame) {
    stop();
    edit = false;
    timeline->setValue(qBound(0, frame, project.count() - 1));
    request();
}

void Editor::closeEvent(QCloseEvent *e) {
    if (worker.state() != QProcess::NotRunning) {
        note("Finish or cancel the export before closing.");
        e->ignore();
        return;
    }
    if (!discard())
        e->ignore();
}

Editor::~Editor() {
    stop();
    audioPool.waitForDone();
    previewPool.waitForDone();
    assets.waitForDone();
}
} // namespace oz
