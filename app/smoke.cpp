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

bool Editor::alignmentSmoke(QString file, bool perspective) {
    QTemporaryDir temp;
    if (file.isEmpty())
        file = temp.filePath("alignment.png");
    if (steps().size() < 2 || !temp.isValid() || QFileInfo::exists(file))
        return false;
    auto before = project.json();
    bool automatic = perspective && steps()[0].quad.isEmpty();
    alignPortal(file, perspective);
    QEventLoop loop;
    QTimer poll, deadline;
    connect(&poll, &QTimer::timeout, &loop, [&] {
        if (project.json() != before)
            loop.quit();
    });
    connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
    poll.start(50);
    deadline.start(15000);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    auto after = project.json();
    if (before == after || !QFileInfo::exists(file) ||
        (perspective ? (steps()[0].quad.size() != 4 ||
                        (automatic ? QLineF(steps()[0].quad.first(), QPointF(.3, .2)).length() > .01
                                   : steps()[0].seam == std::array<double, 3>{}))
                     : (steps()[0].transition != "Feather" || steps()[0].feather <= 0)))
        return false;
    history(true);
    if (before != project.json())
        return false;
    history(false);
    return project.json() == after;
}

bool Editor::flightSmoke(QString shot) {
    if (steps().empty() || shot.isEmpty() || QFileInfo::exists(shot))
        return false;
    auto draft = project;
    auto image = ImagePipe::frame(isolatedScene(project, 0), 0, {640, 360});
    auto &move = draft.steps()[0];
    move.flight.eye = {{250, {-.55, .3, .22}}, {540, {.22, -.48, .6}}, {760, {.63, .12, .18}}};
    move.flight.aim = {{350, {.36, .28, .15}}, {620, {-.18, -.15, -.05}}};
    return optics(this, draft, 0, image, shot, true) && draft.steps()[0].flight.eye.size() == 3;
}

bool Editor::opticsSmoke(QString shot) {
    if (steps().empty() || shot.isEmpty() || QFileInfo::exists(shot))
        return false;
    auto draft = project;
    auto image = ImagePipe::frame(isolatedScene(project, 0), 0, {640, 360});
    return optics(this, draft, 0, image, shot) && draft.steps()[0].rig.v[Rig::Orbit] == .65;
}

bool Editor::studioSmoke(const QString &shot) {
    if (steps().empty() || shot.isEmpty() || QFileInfo::exists(shot))
        return false;
    int frame = 0;
    auto draft = project;
    draft.steps()[0].keys.clear();
    if (!cinematic(this, draft, 0, frame, shot))
        return false;
    auto s = draft.steps().first();
    return s.keys.size() == 1 && qAbs(s.keys[0].at - .63) < .001 && s.keys[0].dy != 0 &&
           s.ramp == .65 && frame == keyFrame(draft, Route(draft), 0, s.keys[0].at);
}

bool Editor::cameraSmoke(const QString &shot) {
    if (steps().size() != 3 || (!shot.isEmpty() && QFileInfo::exists(shot)))
        return false;
    steps()[0].hold = .25;
    steps()[1].weight = 2;
    auto before = project.json();
    bool ok = false;
    QTimer::singleShot(300, this, [&] {
        auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d)
            return;
        auto preset = d->findChild<QComboBox *>("cameraPreset");
        auto count = d->findChild<QSpinBox *>();
        auto depth = d->findChild<QDoubleSpinBox *>("cameraDepth");
        auto compare = d->findChild<QPushButton *>("compareDepth");
        auto frame = d->findChild<QSlider *>("cameraFrame");
        auto wipe = d->findChild<QSlider *>("cameraWipe");
        auto image = d->findChild<QLabel *>("cameraPreview");
        if (!preset || !count || !depth || !compare || !frame || !wipe || !image) {
            d->reject();
            return;
        }
        count->setValue(3);
        depth->setValue(1.76);
        preset->setCurrentText("Spiral out");
        frame->setValue(71);
        compare->click();
        QTimer::singleShot(750, d, [&, d, wipe, image] {
            wipe->setValue(0);
            auto right = image->pixmap().toImage();
            wipe->setValue(100);
            auto left = image->pixmap().toImage();
            wipe->setValue(50);
            // Exclude the corner labels when checking the two image samples.
            QRect area(0, 40, left.width(), left.height() - 40);
            ok = wipe->isVisible() && !left.isNull() && right.size() == left.size() &&
                 left.copy(area) != right.copy(area) && (shot.isEmpty() || d->grab().save(shot));
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
    });
    endlessCamera();
    if (!ok || timeline->value() != 71 || project.endless.cycles != 3 || !project.endless.outward ||
        project.endless.depth[0] != 1.76 || project.endless.parallax != 1 ||
        steps()[0].hold != .25 || steps()[1].weight != 2)
        return false;
    auto applied = project.json();
    history(true);
    if (project.json() != before)
        return false;
    history(false);
    if (project.json() != applied)
        return false;
    QTimer::singleShot(200, this, [] {
        if (auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            d->findChild<QSlider *>("cameraFrame")->setValue(12);
            d->findChild<QSpinBox *>()->setValue(8);
            d->reject();
        }
    });
    endlessCamera();
    return project.json() == applied && timeline->value() == 71;
}

bool Editor::searchSmoke() {
    if (list->count() != 3 || row() != 0)
        return false;
    search->setText("ember");
    if (row() != 1 || list->isRowHidden(1) || !removeScene->isEnabled())
        return false;
    search->setText("no-matching-scene");
    if (row() != -1 || removeScene->isEnabled() || canvas->editing)
        return false;
    search->setText("Ember");
    refresh(0);
    if (row() != 1 || !list->isRowHidden(0) || !list->isRowHidden(2))
        return false;
    search->clear();
    return row() == 1 && !list->isRowHidden(0) && !list->isRowHidden(2);
}

bool Editor::demoSmoke(QString shot) {
    QTemporaryDir tmp;
    if (shot.isEmpty())
        shot = tmp.filePath("demos.png");
    if (!gallery(shot, true))
        return false;
    if (play->icon().isNull() || exportButton->icon().isNull() ||
        ribbon->sceneRows.size() != ribbon->ends.size())
        return false;
    for (int i : ribbon->sceneRows)
        if (!list->item(i) || list->item(i)->icon().isNull())
            return false;
    return !ribbon->sceneRows.empty();
}

bool Editor::gallerySmoke(const QString &shot) { return !shot.isEmpty() && gallery(shot); }

bool Editor::layersSmoke(QString shot) {
    if (project.clips.size() != 2)
        return false;
    auto initial = project.json();
    int w = ribbon->width();
    auto drop = project.clips.first().file;
    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(drop)});
    QPoint where(w / 4, ribbon->videoTop + 8);
    QDragEnterEvent enter(where, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(ribbon, &enter);
    QDropEvent release(where, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(ribbon, &release);
    if (project.clips.size() != 3)
        return false;
    int start = project.clips.last().first;
    auto drag = [&](double a, double b, int y = 48) {
        auto send = [&](QEvent::Type type, double at, Qt::MouseButton button,
                        Qt::MouseButtons buttons) {
            QPointF point(at, ribbon->videoTop + y);
            QMouseEvent event(type, point, ribbon->mapToGlobal(point), button, buttons,
                              Qt::NoModifier);
            QCoreApplication::sendEvent(ribbon, &event);
        };
        send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    };
    drag(.5 * w, .375 * w);
    auto moved = project.clips.last();
    if (moved.first >= start)
        return false;
    double left = moved.first * double(w) / project.count();
    drag(left + 1, left + w * .1);
    if (project.clips.last().trim <= 0)
        return false;
    history(true);
    history(true);
    history(true);
    magnify->setCurrentIndex(2);
    if (ribbon->width() < w * 2)
        return false;
    auto v = project.clips.first();
    if (v.transitionFrames >= 2) {
        double unit = double(ribbon->width()) / project.count();
        drag((v.first + v.transitionFrames) * unit, (v.first + 1) * unit, 3);
        if (project.clips.first().transitionFrames != 1)
            return false;
        history(true);
    }
    magnify->setCurrentIndex(0);
    QElapsedTimer wait;
    wait.start();
    auto ready = [&] {
        while (wait.elapsed() < 15000) {
            if (!needsFrame && !rendering && !ribbon->posters.value(0).isNull() &&
                !ribbon->posters.value(1).isNull())
                return true;
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 20);
            QThread::msleep(10);
        }
        return false;
    };
    if (!ready())
        return false;
    for (int i = 0; i < 2; ++i) {
        auto clip = project.clips[i];
        if (clip.motion.empty())
            continue;
        int old = clip.motion.first().percent;
        int target = old > 10 ? old - 10 : old + 1;
        double unit = double(ribbon->width()) / project.count();
        auto pixel = [&](int t) {
            return unit * (clip.first + (clip.last - clip.first - 1) * t / 100.);
        };
        drag(pixel(old), pixel(target), i * 20 + 15);
        if (canvas->layer != i || project.clips[i].motion.first().percent != target)
            return false;
        if (!shot.isEmpty() && (!ready() || QFileInfo::exists(shot) || !grab().save(shot)))
            return false;
        auto gesture = [&](QPointF a, QPointF b) {
            auto send = [&](QEvent::Type type, QPointF pt, Qt::MouseButton button,
                            Qt::MouseButtons buttons) {
                QMouseEvent e(type, pt, canvas->mapToGlobal(pt), button, buttons, Qt::NoModifier);
                QCoreApplication::sendEvent(canvas, &e);
            };
            send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
        };
        auto center = canvas->videoBox().center();
        gesture(center, center + QPointF(12, 0));
        if (project.clips[i].motion.first().x <= clip.motion.first().x)
            return false;
        auto box = canvas->videoBox();
        auto corner = canvas->appearance.transform(box.center()).map(box.bottomRight());
        gesture(corner, corner + (corner - box.center()) * .1);
        if (project.clips[i].motion.first().scale <= clip.motion.first().scale)
            return false;
        history(true);
        history(true);
        history(true);
        break;
    }
    return project.json() == initial;
}

bool Editor::motionSmoke(QString shot) {
    QTemporaryDir temp;
    if (shot.isEmpty())
        shot = temp.filePath("motion.png");
    auto before = project.json();
    auto draft = project;
    if (draft.steps().size() < 2)
        return false;
    draft.captions = {{0, draft.count(), "Harbor light", .06, .8, "Rise"}};
    // Exercise the export worker at full size. A bitmap fallback can leave an empty box.
    const auto sample = ImagePipe::frame(draft, 25, {1920, 1080});
    int ink = 0;
    for (int y = 815; y < 915; ++y)
        for (int x = 650; x < 1270; ++x)
            if (qGray(sample.pixel(x, y)) > 245)
                ++ink;
    if (ink < 1500)
        return false;
    if (!motionDialog(this, draft, 0, shot) || draft.steps().first().keys.size() != 3)
        return false;
    for (auto name : {"Ellipse", "Rounded rectangle", "Hexagon", "Smooth current polygon"}) {
        draft.steps()[0].mask = shapeMask(name, draft.steps()[0].mask);
        draft.validate();
    }
    auto result = applyTemplate(project, makeTemplate(draft));
    change([&] { project = result; }, true, 0);
    auto after = project.json();
    history(true);
    if (project.json() != before)
        return false;
    history(false);
    if (!QFileInfo::exists(shot) || after != project.json() || after["schemaVersion"].toInt() != 4)
        return false;
    auto dragCaption = [&](double from, double to) {
        auto send = [&](QEvent::Type type, double x, Qt::MouseButton button,
                        Qt::MouseButtons buttons) {
            QPointF point(x, 46);
            QMouseEvent event(type, point, ribbon->mapToGlobal(point), button, buttons,
                              Qt::NoModifier);
            QCoreApplication::sendEvent(ribbon, &event);
        };
        send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    };
    double w = ribbon->width();
    dragCaption(w - 1, w * .65);
    int end = project.captions.first().last;
    if (end >= project.count() || end <= project.count() / 2)
        return false;
    dragCaption(.32 * w, .48 * w);
    auto moved = project.captions.first();
    if (moved.first <= 0 || moved.last - moved.first != end)
        return false;
    history(true);
    history(true);
    return project.json() == after;
}

bool Editor::generationSmoke(QString shot) {
    QTemporaryDir tmp;
    if (shot.isEmpty())
        shot = tmp.filePath("review.png");
    auto original = project.json();
    generate(false, shot);
    QEventLoop loop;
    QTimer poll;
    connect(&poll, &QTimer::timeout, &loop, [&] {
        if (project.json() != original)
            loop.quit();
    });
    poll.start(50);
    QTimer::singleShot(15000, &loop, &QEventLoop::quit);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (!QFileInfo::exists(shot) || project.active != "Automatic" ||
        qAbs(steps().first().x - .3) > .005)
        return false;
    auto generated = project.json();
    history(true);
    if (project.json() != original)
        return false;
    history(false);
    return project.json() == generated;
}

bool Editor::previewSmoke(bool gpu, const QString &shot) {
    if (steps().size() < 2 || (!shot.isEmpty() && QFileInfo::exists(shot)))
        return false;
    auto before = project.json();
    auto waitFor = [&](std::function<bool()> condition) {
        QElapsedTimer timeout;
        timeout.start();
        while (!condition() && timeout.elapsed() < 5000) {
            QEventLoop loop;
            QTimer::singleShot(15, &loop, &QEventLoop::quit);
            loop.exec(QEventLoop::ExcludeUserInputEvents);
        }
        return condition();
    };
    if (gpu && !canvas->accelerate(true))
        return false;
    if (QGuiApplication::platformName() == "offscreen" && canvas->accelerate(true))
        return false;
    quality->setCurrentIndex(3);
    seek(1);
    if (!waitFor([&] { return !needsFrame && !rendering && frames.count() > 0; }))
        return false;
    auto first = canvas->image;
    if (first.size() != QSize(project.w, project.h))
        return false;
    seek(3);
    if (!waitFor([&] { return !needsFrame && !rendering && frames.count() == 2; }))
        return false;
    auto reads = cacheReads;
    seek(1);
    preview();
    if (cacheReads != reads + 1 || canvas->image != first)
        return false;
    if (gpu) {
        if (!canvas->surface || glFailed)
            return false;
        auto reference = project;
        reference.captions.clear();
        auto cpu = ImagePipe::frame(reference, 1, first.size());
        double delta = 0;
        for (int y = 0; y < cpu.height(); y += 4)
            for (int x = 0; x < cpu.width(); x += 4) {
                QRgb a = cpu.pixel(x, y), b = first.pixel(x, y);
                delta += qAbs(qRed(a) - qRed(b)) + qAbs(qGreen(a) - qGreen(b)) +
                         qAbs(qBlue(a) - qBlue(b));
            }
        delta /= 3. * ((cpu.width() + 3) / 4) * ((cpu.height() + 3) / 4);
        qInfo() << "OpenGL mean channel difference" << delta;
        if (delta > 5)
            return false;
        auto pixels = canvas->surface->grabFramebuffer();
        auto oldCaptions = canvas->captions;
        canvas->captions = {{0, 100, "GL caption", .08, .5, "Static"}};
        canvas->surface->repaint();
        auto withText = canvas->surface->grabFramebuffer();
        canvas->captions = oldCaptions;
        canvas->redraw();
        if (withText.isNull() || withText == pixels || pixels.isNull() ||
            pixels.pixelColor(pixels.width() / 2, pixels.height() / 2) == pixels.pixelColor(0, 0))
            return false;
    }
    quality->setCurrentIndex(1);
    if (frames.count() != 0)
        return false;
    play->click();
    bool ok = waitFor([&] { return shown >= 10 && timeline->value() > 9; });
    if (!ok)
        qWarning() << "Playback deadline missed" << shown << "frames shown," << dropped
                   << "skipped, timeline" << timeline->value();
    if (ok && !shot.isEmpty())
        ok = grab().save(shot);
    stop();
    if (!ok || !waitFor([&] { return !rendering && !needsFrame; }))
        return false;
    qInfo() << "Preview frames" << shown << "skipped" << dropped << "cache KiB" << frames.kib()
            << "hits" << cacheReads;

    if (gpu)
        canvas->accelerate(false);
    return project.json() == before && frames.kib() <= 96 * 1024;
}

bool Editor::smoke() {
    if (canvas->image.isNull() || steps().size() < 3 || fields["Scale"]->visibleRegion().isEmpty())
        return false;
    if (!project.audio.file.isEmpty()) {
        if (!ribbon->narration)
            return false;
        testOutput = true;
        auto snapshotBefore = project.json();
        seek(project.count() / 3);
        int startFrame = timeline->value();
        play->click();
        mute->setChecked(true);
        bool ok = monitor.playing() && monitor.volume.load() == 0;
        QEventLoop loop;
        QTimer::singleShot(250, &loop, &QEventLoop::quit);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        mute->setChecked(false);
        ok = ok && timeline->value() > startFrame && monitor.volume.load() == 1 &&
             monitor.position.load() > qint64(startFrame) * Narration::rate / project.fps;
        stop();
        testOutput = false;
        if (!ok || monitor.playing() || snapshotBefore != project.json())
            return false;
    }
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

void scheduleSmokeTests(QApplication &app, Editor &editor) {
    if (app.arguments().value(2) == "--alignment-test" ||
        app.arguments().value(2) == "--perspective-test") {
        QTimer::singleShot(500, &editor, [&] {
            app.exit(editor.alignmentSmoke(app.arguments().value(3),
                                           app.arguments().value(2) == "--perspective-test")
                         ? 0
                         : 1);
        });
    }
    if (app.arguments().value(2) == "--preview-test" || app.arguments().value(2) == "--gl-test") {
        QTimer::singleShot(500, &editor, [&] {
            app.exit(editor.previewSmoke(app.arguments().at(2) == "--gl-test", app.arguments().value(3))
                         ? 0
                         : 1);
        });
    }
    if (app.arguments().value(2) == "--layers-test" || app.arguments().value(2) == "--gallery-test")
        QTimer::singleShot(500, &editor, [&] {
            bool result = app.arguments().value(2) == "--layers-test"
                              ? editor.layersSmoke(app.arguments().value(3))
                              : editor.gallerySmoke(app.arguments().value(3));
            app.exit(result ? 0 : 1);
        });
    if (app.arguments().value(2) == "--flight-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.flightSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--optics-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.opticsSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--studio-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.studioSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--camera-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.cameraSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--search-test")
        QTimer::singleShot(500, &editor, [&] { app.exit(editor.searchSmoke() ? 0 : 1); });
    if (app.arguments().value(2) == "--demo-test")
        QTimer::singleShot(700, &editor,
                           [&] { app.exit(editor.demoSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--motion-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.motionSmoke(app.arguments().value(3)) ? 0 : 1); });
    if (app.arguments().value(2) == "--journey-test")
        QTimer::singleShot(500, &editor,
                           [&] { app.exit(editor.generationSmoke(app.arguments().value(3)) ? 0 : 1); });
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
}

} // namespace oz
