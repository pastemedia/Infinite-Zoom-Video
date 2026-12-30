#include "app/framecache.h"
#include "app/narration.h"
#include "core/alignment.h"
#include "core/history.h"
#include "core/automation.h"
#include "core/studio.h"
using namespace oz;
static void fails(std::function<void()> f) {
    try {
        f();
    } catch (std::exception &) {
        return;
    }
    throw std::runtime_error("Expected rejection");
}
static void trackingTests(const QTemporaryDir &dir) {
#ifndef Q_OS_WIN
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty() ||
        QStandardPaths::findExecutable("ffprobe").isEmpty())
        return;
    VideoLayer clip;
    clip.file = dir.filePath("moving.webm");
    check(QProcess::execute("ffmpeg",
                            {"-v", "error", "-f", "lavfi", "-i", "color=s=320x180:r=24:d=2", "-f",
                             "lavfi", "-i", "smptebars=s=64x48:r=24:d=2", "-filter_complex",
                             "[0:v][1:v]overlay=x=40+2*n:y=50:eval=frame:shortest=1", "-c:v",
                             "libvpx-vp9", "-deadline", "realtime", clip.file}) == 0,
          "Generate tracking fixture");
    clip.hash = digest(clip.file);
    clip.last = 48;
    clip.style.mask = "Polygon";
    clip.style.polygon = {{.14, .29}, {.32, .29}, {.32, .53}, {.14, .53}};
    auto keys = trackPolygon(clip, 24, {});
    check(keys.size() == 16 && keys.lastKey() == 100 &&
              qAbs(keys.last().first().x() - .14 - 94. / 320) < .015,
          "Track moving pattern");
    check(trackPolygon(clip, 24, [](int) { return false; }).empty(), "Cancel tracking");
    clip.style.polygon = {{.73, .1}, {.99, .1}, {.99, .9}, {.73, .9}};
    fails([&] { trackPolygon(clip, 24, {}); });
    // A 24 px cut in the trajectory requires the wider recovery search.
    for (int i = 0; i < 25; ++i) {
        QImage frame(320, 180, QImage::Format_RGB32);
        frame.fill(Qt::black);
        QPainter painter(&frame);
        painter.translate(130 + i + (i >= 12 ? 24 : 0), 90);
        painter.rotate(i);
        painter.scale(1 + i * .01, 1 + i * .01);
        for (int y = -3; y < 3; ++y)
            for (int x = -4; x < 4; ++x) {
                int g = 35 + ((x + 4) * 113 + (y + 3) * 61 + x * y * 17 + 512) % 210;
                painter.fillRect(10 * x, 10 * y, 10, 10, QColor(g, g, g));
            }
        painter.end();
        check(frame.save(dir.filePath(QString("target%1.png").arg(i))), "Save tracking pattern");
    }
    clip.file = dir.filePath("rotation.webm");
    check(QProcess::execute("ffmpeg",
                            {"-v", "error", "-framerate", "24", "-i", dir.filePath("target%d.png"),
                             "-c:v", "libvpx-vp9", "-deadline", "realtime", clip.file}) == 0,
          "Encode rotating pattern");
    clip.hash = digest(clip.file);
    clip.last = 25;
    clip.style.polygon = {{90. / 320, 60. / 180},
                          {170. / 320, 60. / 180},
                          {170. / 320, 120. / 180},
                          {90. / 320, 120. / 180}};
    keys = trackPolygon(clip, 24, {});
    auto end = QTransform::fromScale(320, 180).map(keys.last());
    auto edge = QLineF(end[0], end[1]);
    check(qAbs(edge.length() - 99.2) < 4 && qAbs(edge.angle() - 336) < 3 &&
              QLineF(end.boundingRect().center(), {178, 90}).length() < 3,
          "Rotation, scale and recovery");
    for (auto t : keys.keys())
        if (t <= 50)
            clip.style.maskKeys.insert(t, keys.value(t));
    auto resumed = trackPolygon(clip, 24, {});
    check(resumed.lastKey() == 100 && resumed.size() <= 16, "Resume tracking");
    for (auto t : clip.style.maskKeys.keys())
        check(resumed.value(t) == keys.value(t), "Earlier pose changed");
    clip.style.maskKeys = keys;
    fails([&] { trackPolygon(clip, 24, {}); });
#else
    Q_UNUSED(dir)
#endif
}
static void audioTests(const QString &path) {
    QByteArray data;
    QDataStream wav(&data, QIODevice::WriteOnly);
    wav.setByteOrder(QDataStream::LittleEndian);
    wav.writeRawData("RIFF", 4);
    wav << quint32(32036);
    wav.writeRawData("WAVEfmt ", 8);
    wav << quint32(16) << quint16(1) << quint16(2) << quint32(8000) << quint32(32000) << quint16(4)
        << quint16(16);
    wav.writeRawData("data", 4);
    wav << quint32(32000);
    for (int i = 0; i < 8000; ++i)
        wav << qint16(i < 2000 ? 0 : 16384) << qint16(i < 2000 ? 0 : -8192);
    writeFile(path, data);
    validateAudio(path);
    Audio a{path, digest(path), .25, .25, 0, .125};
    auto sound = std::make_shared<Narration>(a, 1);
    check(sound->maximum == .5f && sound->peaks[512] == 0 && sound->peaks[2048] == .5f,
          "audio waveform");
    float buffer[4];
    sound->render(buffer, 2, 11999, false, 1);
    check(buffer[0] == 0 && buffer[2] == 0, "delayed fade start");
    sound->render(buffer, 2, 15000, false, 1);
    check(buffer[0] == .25f && buffer[1] == -.125f, "stereo fade and sample rate");
    sound->render(buffer, 2, 24000, false, .5f);
    check(buffer[0] == .25f && buffer[1] == -.125f, "monitor attenuation");
    sound->render(buffer, 2, 24000, false, 0);
    check(buffer[0] == 0 && buffer[1] == 0, "mute");
    sound->render(buffer, 2, 72000, true, 1);
    check(buffer[0] == .5f && buffer[1] == -.25f, "repeat from offset");
    sound->render(buffer, 2, 72000, false, 1);
    check(buffer[0] == 0 && buffer[1] == 0, "stop at end");
    sound->render(buffer, 2, 45000, false, 1);
    check(buffer[0] == .25f, "fade out");
    auto delayed = a;
    delayed.delay = .5;
    Narration mix(a, delayed, 1);
    mix.render(buffer, 2, 18000, false, 1);
    check(buffer[0] == .5f && buffer[1] == -.25f, "Track 2 delay");
    mix.render(buffer, 2, 36000, false, 1);
    check(buffer[0] == 1 && buffer[1] == -.5f, "Stereo sum");
    auto project = Project::read("examples/Window.ozm");
    project.audio = a;
    project.backing = delayed;
    auto json = project.json();
    check(json["schemaVersion"].toInt() == 6 && Project::parse(json, QDir::current()).json() == json,
          "Audio round trip");
    json["schemaVersion"] = 5;
    fails([&] { Project::parse(json, QDir::current()); });
    project.backing.gain = 20;
    fails([&] { project.validate(); });
    Monitor monitor;
    check(monitor.play(sound, 24000, true, true), "null playback device");
    QElapsedTimer timer;
    timer.start();
    while (monitor.position.load() == 24000 && timer.elapsed() < 1500)
        QThread::msleep(10);
    monitor.stop();
    check(!monitor.playing() && monitor.position.load() > 24000, "audio clock");
    a.gain = 12;
    Narration hot(a, 1);
    hot.render(buffer, 2, 24000, false, 1);
    check(hot.maximum > 1 && buffer[0] == 1, "clipping");
    a.trim = 1;
    fails([&] { Narration invalid(a, 1); });
    a.trim = 0;
    a.hash = "wrong";
    fails([&] { Narration invalid(a, 1); });
    data.chop(1);
    writeFile(path, data);
    fails([&] { validateAudio(path); });
}
static void alignmentTests() {
    auto artwork = [](unsigned seed) {
        QImage image(960, 960, QImage::Format_RGB32);
        image.fill(Qt::darkBlue);
        QPainter painter(&image);
        QRandomGenerator rng(seed);
        for (int i = 0; i < 2400; i++)
            painter.fillRect(rng.bounded(960), rng.bounded(960), rng.bounded(6, 70), rng.bounded(5, 55),
                             QColor::fromRgb(rng.generate()));
        return image;
    };
    std::atomic_bool cancel(false);
    auto parent = artwork(13);
    Step seed;
    seed.quad = {{.2, .2}, {.8, .2}, {.8, .8}, {.2, .8}};
    Step truth = seed;
    truth.quad = {{.225, .18}, {.79, .225}, {.825, .805}, {.185, .78}};
    QImage warped(parent.size(), parent.format());
    warped.fill(Qt::black);
    {
        QPainter paint(&warped);
        paint.setRenderHint(QPainter::SmoothPixmapTransform);
        paint.setTransform(placement(truth, parent.size()).inverted());
        paint.drawImage(0, 0, parent);
    }
    auto fit = registerPortal(parent, warped, seed, cancel);
    check(fit.quad.size() == 4, "Feature fit: " + fit.reason);
    for (int i = 0; i < 4; i++)
        check(QLineF(fit.quad[i], truth.quad[i]).length() < .007, "Corner accuracy");
    check(registerPortal(parent, artwork(33), seed, cancel).quad.isEmpty(), "Unrelated features");
    for (auto rect : {QRect(218, 162, 400, 400), QRect(0, 576, 384, 384), QRect(352, 70, 160, 160),
                      QRect(50, 20, 810, 810)}) {
        auto child =
            parent.copy(rect).scaled(960, 960, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        auto found = matchPortal(parent, child, cancel);
        check(found.accepted && std::abs(found.x * 960 - rect.x()) <= 2 &&
                  std::abs(found.y * 960 - rect.y()) <= 2 &&
                  std::abs(found.scale * 960 - rect.width()) <= 2,
              "Known crop: " + found.reason);
        Step step;
        step.panX = .3;
        step.transition = "Dissolve";
        auto next = found.placement(step);
        check(next.panX == .3 && next.transition == step.transition && step.x == .33,
              "Placement isolation");
    }
    auto patch = parent.copy(100, 100, 300, 300);
    QPainter painter(&parent);
    painter.drawImage(560, 520, patch);
    painter.end();
    auto ambiguous = matchPortal(parent, patch, cancel);
    check(!ambiguous.accepted, "Repeated crop must not auto-place");
    fails([&] { ambiguous.placement(Step{}); });
    check(!matchPortal(parent, artwork(222), cancel).accepted, "Unrelated pair");
    patch.fill(Qt::white);
    check(!matchPortal(parent, patch, cancel).accepted, "Flat artwork");
    cancel = true;
    check(!matchPortal(parent, parent, cancel).accepted, "Cancel alignment");
}
static void perspectiveTests(const QTemporaryDir &d) {
    auto p = Project::read("examples/Canal.ozm");
    auto folder = d.filePath("upgrade.ozm");
    p.save(folder);
    auto bytes = readFile(folder + "/project.json");
    check(p.json()["schemaVersion"].toInt() == 2, "rectangle compatibility");
    auto &s = p.steps()[0];
    s.quad = {{.24, .18}, {.73, .22}, {.76, .78}, {.21, .81}};
    QPolygonF interior{{.13, .12}, {.85, .15}, {.84, .88}, {.14, .87}};
    auto target = placement(s, {1, 1}).map(interior);
    auto result = solvePortal(interior, target);
    for (int j = 0; j < 4; j++)
        check(QLineF(result[j], s.quad[j]).length() < 1e-8, "landmark solution");
    fails([&] {
        auto bad = target;
        bad[3] = bad[0];
        solvePortal(interior, bad);
    });
    fails([&] {
        auto bad = target;
        bad.swapItemsAt(1, 2);
        validateQuad(bad);
    });
    fails([&] {
        auto bad = target;
        bad[1].setX(1.2);
        validateQuad(bad);
    });
    fails([&] { validateQuad({{.46, .15}, {.54, .15}, {.96, .82}, {.04, .82}}); });
    for (QSize size : {QSize(1920, 1080), QSize(1080, 1920)}) {
        for (int k = 0; k <= 100; k++) {
            auto tr = placement(s, size) * camera(s, size, k / 100.);
            for (auto v : QPolygonF(QRectF(0, 0, size.width(), size.height()))) {
                auto pt = tr.map(v);
                check(std::isfinite(pt.x()) && std::isfinite(pt.y()), "finite perspective");
                if (k == 100)
                    check(QLineF(pt, v).length() < .1, "perspective handoff");
            }
        }
    }
    QImage parent(320, 180, QImage::Format_RGB32), child = parent;
    parent.fill(qRgb(128, 139, 148));
    child.fill(qRgb(110, 120, 130));
    QImage black = parent;
    black.fill(Qt::black);
    fails([&] { seamCorrection(black, child, s); });
    QImage inconsistent = parent;
    {
        QPainter paint(&inconsistent);
        paint.fillRect(0, 0, 160, 180, QColor(40, 40, 40));
    }
    fails([&] { seamCorrection(inconsistent, child, s); });
    s.seam = seamCorrection(parent, child, s);
    auto report = edgeReport(parent, child, s);
    check(report.count == 1792 && report.before > 15 && report.after < 1 &&
              !qAlpha(report.heat.pixel(32, 32)),
          "Edge diagnostics");
    p.save(folder);
    check(readFile(folder + "/project.json.v2.bak") == bytes &&
              Project::read(folder).json() == p.json() && p.json()["schemaVersion"].toInt() == 3,
          "perspective upgrade");
    auto z = d.filePath("perspective.ozmp"), out = d.filePath("perspective.ozm");
    bundle(p, z);
    unpack(z, out);
    auto copy = Project::read(out);
    check(copy.steps()[0].quad == s.quad && copy.steps()[0].seam == s.seam, "portable perspective");
    auto bad = p.json();
    bad["schemaVersion"] = 2;
    fails([&] { Project::parse(bad, QDir::current()); });
    for (int j = 0; j < 2; j++) {
        auto &scene = p.scenes[p.steps()[j].scene];
        scene.file = d.filePath(QString("sample%1.png").arg(j));
        check((j ? child : parent).save(scene.file), "seam fixture");
        scene.hash = digest(scene.file);
    }
    Renderer renderer;
    auto first = renderer.frame(p, Route(p), 0, parent.size());
    auto last = renderer.frame(p, Route(p), p.count() - 1, parent.size());
    auto c = first.pixelColor(160, 90);
    check(qAbs(c.red() - 128) <= 2 && qAbs(c.green() - 139) <= 2 && qAbs(c.blue() - 148) <= 2 &&
              first.pixel(10, 10) == parent.pixel(10, 10),
          "linear correction and clip");
    check(qAbs(last.pixelColor(160, 90).red() - 110) <= 1, "release gain");
    s.seam[1] = .76;
    fails([&] { p.validate(); });
}
static void cacheTests(const QTemporaryDir &d) {
    FrameCache cache(1);
    QImage image(320, 256, QImage::Format_RGB32);
    image.fill(Qt::red);
    auto p = Project::read("examples/Canal.ozm");
    auto path = d.filePath("overlay.svg");
    writeFile(path, "first");
    p.scenes[p.steps().last().scene].overlays.append(path);
    auto put = [&](int n) {
        auto item = FrameCache::dependencies(p, n);
        item.image = image;
        cache.insert(n, item);
    };
    put(0);
    put(1);
    put(2);
    check(cache.lookup(0, image.size()) == image, "cached preview");
    put(3);
    check(cache.lookup(1, image.size()).isNull() && cache.kib() <= 1024, "preview LRU limit");
    check(cache.lookup(0, {160, 128}).isNull(), "preview resolution");
    writeFile(path, "changed revision");
    check(cache.lookup(0, image.size()).isNull(), "overlay invalidation");
    cache.clear();
    check(!cache.count(), "clear preview");
    p.mode = "Forward";
    auto last = p.steps().last();
    p.steps().append(last);
    p.steps()[0].weight = p.steps()[1].weight = 1;
    p.steps()[0].hold = p.steps()[1].hold = 0;
    p.shutter = 360;
    p.scenes[p.steps()[0].scene].overlays.append(d.filePath("previous.svg"));
    int cut = p.count() / 2;
    auto sample = FrameCache::dependencies(p, cut);
    check(sample.sources.size() == 4, "Shutter dependencies must cover adjacent scenes once");
    writeFile(d.filePath("previous.svg"), "relinked");
    check(!sample.current(), "Previous scene must invalidate a blurred cut");
}
static void creationTests(const QTemporaryDir &d) {
    std::atomic_bool cancel = false;
    auto p = Project::read("examples/Canal.ozm");
    p.w = 65;
    p.h = 71;
    QImage solid(p.w, p.h, QImage::Format_RGB32);
    solid.fill(qRgb(34, 100, 139));
    auto result = expandArtwork(solid, cancel);
    for (int y = 0; y < p.h; y++)
        for (int x = 0; x < p.w; x++)
            check(result.pixel(x, y) == solid.pixel(x, y), "Border changed constant color");
    auto original = p.json();
    auto file = d.filePath("new artwork.png");
    writeFile(file, "existing");
    fails([&] { insertExpansion(p, 0, result, file); });
    check(readFile(file) == "existing" && p.json() == original, "Expansion collision");
    insertExpansion(p, 0, result, d.filePath("outer.png"));
    check(p.steps().size() == 3 && p.steps()[0].r == .75 && p.routes["main"].size() == 2,
          "Expanded route");
    p.active = "main";
    p.mode = "Loop";
    p.steps()[1].keys.append({.5, .1, .1, .1, 5});
    auto read = [&](int) { return solid; };
    auto draft = planJourney(p, read, cancel);
    check(draft.focused == 1 && draft.kept == 1 && draft.steps[0].transition == "Dissolve" &&
              draft.steps[1].keys.size() == 1,
          "Fallback and preserved closure");
    check(addRoute(p, "Expanded", draft.steps) == "Expanded 2", "Unique route name");
    cancel = true;
    fails([&] { expandArtwork(solid, cancel); });
    fails([&] { planJourney(p, read, cancel); });
}
static void templateTests(const QTemporaryDir &d) {
    auto p = Project::read("examples/Window.ozm");
    auto dir = d.filePath("upgrade4.ozm");
    p.save(dir);
    auto old = readFile(dir + "/project.json");
    p.captions = {{0, 45, "Harbor", .06, .8, "Rise"}};
    p.steps()[0].keys = {{.4, 0, 0, .2, 5}};
    p.save(dir);
    check(p.json()["schemaVersion"].toInt() == 4 && readFile(dir + "/project.json.v3.bak") == old &&
              Project::read(dir).json() == p.json(),
          "Animated caption upgrade");
    auto bad = p.json();
    bad["schemaVersion"] = 3;
    fails([&] { Project::parse(bad, QDir::current()); });
    auto graded = p;
    auto &scene = graded.scenes[graded.steps()[0].scene];
    scene.saturation = 0;
    scene.gamma = 1.4;
    scene.contrast = 1.2;
    graded.save(dir);
    check(graded.json()["schemaVersion"].toInt() == 5 && Project::read(dir).json() == graded.json() &&
              QFile::exists(dir + "/project.json.v4.bak"),
          "Color upgrade");
    auto wrong = graded.json();
    wrong["schemaVersion"] = 4;
    fails([&] { Project::parse(wrong, QDir::current()); });
    check(applyTemplate(graded, makeTemplate(p)).scenes.value(scene.id).gamma == 1.4, "Preserve grade");
    scene.gamma = 0;
    fails([&] { graded.validate(); });
    auto spec = makeTemplate(p);
    auto bytes = QJsonDocument(spec).toJson();
    check(!bytes.contains(".svg") && !bytes.contains("seamStops") && !bytes.contains("scene") &&
              !bytes.contains("sha256"),
          "Template excludes media");
    auto target = Project::read("examples/Canal.ozm");
    auto applied = applyTemplate(target, spec);
    check(applied.active == "Template" &&
              applied.steps().first().scene == target.steps().first().scene &&
              applied.steps()[0].quad == p.steps()[0].quad && applied.steps()[0].keys.size() == 1 &&
              applied.captions.first().effect == "Rise",
          "Ordered template mapping");
    check(applied.routes["main"].first().x == target.steps().first().x && target.captions.empty(),
          "Original route");
    auto copy = applyTemplate(applied, spec);
    check(copy.active == "Template 2", "Template names");
    fails([&] { applyTemplate(Project::read("examples/Five.ozm"), spec); });
    p.captions[0].effect = "Unknown";
    fails([&] { p.validate(); });
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir d;
        check(d.isValid(), "temp");
        auto preset = d.filePath("roundtrip.ozlook");
        VideoStyle look;
        look.mask = "Polygon";
        look.polygon = {{.1, .1}, {.8, .1}, {.5, .9}};
        look.feather = .12;
        look.keyColor = "#11ff22";
        look.softness = .04;
        look.tolerance = .1;
        look.savePreset(preset);
        check(VideoStyle::loadPreset(preset) == look, "Appearance preset round trip");
        look.maskKeys.insert(80, QPolygonF{{.3, .1}, {.9, .1}, {.6, .9}});
        look.spill = .75;
        check(qAbs(look.polygonAt(40)[0].x() - .2) < 1e-6 &&
                  look.polygonAt(100) == look.maskKeys.last(),
              "Mask interpolation and hold");
        look.savePreset(preset);
        check(VideoStyle::loadPreset(preset) == look, "Animated preset persistence");
        fails([&] { VideoStyle::parse(look.json(), 12); });
        look.inverted = true;
        look.featherKeys = {{50, .32}, {90, .08}};
        check(qAbs(look.featherAt(25) - .22) < 1e-6 && look.featherAt(100) == .08,
              "Animated feather interpolation and hold");
        look.savePreset(preset);
        check(VideoStyle::loadPreset(preset) == look, "Preset v3 round trip");
        fails([&] { VideoStyle::parse(look.json(), 13); });
        MaskData part = look;
        part.operation = "Subtract";
        look.extraMasks.append(part);
        look.savePreset(preset);
        check(VideoStyle::loadPreset(preset) == look, "Stack preset v4");
        fails([&] { VideoStyle::parse(look.json(), 14); });
        look.evaluateMasks(40);
        check(look.extraMasks.first().polygon == look.polygon, "Pose time mismatch");
        VideoStyle curve;
        curve.mask = "Polygon";
        curve.polygon = {{.25, .25}, {.75, .25}, {.75, .75}, {.25, .75}};
        QRectF box(0, 0, 200, 100);
        auto plain = curve.shape(box);
        curve.handles = {{.16, 0}, {.16, 0}, {.16, 0}, {.16, 0}};
        check(curve.shape(box).contains({100, 21}) && !plain.contains({100, 21}), "Cubic edge");
        curve.expansion = .05;
        check(curve.shape(box).contains({100, 16}), "Positive expansion");
        curve.expansion = -.1;
        check(!curve.shape(box).contains({100, 25}) && curve.shape(box).contains({100, 50}),
              "Negative expansion");
        MaskData hole = curve;
        hole.operation = "Subtract";
        hole.expansion = -.2;
        curve.extraMasks.append(hole);
        curve.savePreset(preset);
        check(VideoStyle::loadPreset(preset) == curve, "Curve preset round trip");
        fails([&] { VideoStyle::parse(curve.json(), 15); });
        curve.handles.removeLast();
        fails([&] { curve.validate(); });
        VideoStyle control;
        control.mask = "Polygon";
        control.polygon = curve.polygon;
        control.handles = {{.1, 0}, {.1, 0}, {.1, 0}, {.1, 0}};
        control.incoming = {{.3, 0}, {.2, 0}, {.2, 0}, {.2, 0}};
        control.maskKeys[80] = control.polygon;
        control.handleKeys[80] = MaskData::pack(control.incoming, control.handles, 4);
        control.maskOpacity = .2;
        control.opacityKeys[80] = .8;
        control.endFeather = .14;
        control.verticalFeather = true;
        control.savePreset(preset);
        check(VideoStyle::loadPreset(preset) == control, "Control preset");
        fails([&] { VideoStyle::parse(control.json(), 16); });
        auto endPose = control;
        endPose.evaluateMasks(100);
        check(endPose.handles == control.incoming && endPose.incoming == control.handles &&
                  endPose.maskOpacity == .8,
              "Control endpoint");
        control.evaluateMasks(40);
        check(qAbs(control.handles[0].x() - .2) < 1e-6 && qAbs(control.incoming[1].x() - .15) < 1e-6 &&
                  qAbs(control.maskOpacity - .5) < 1e-6,
              "Control interpolation");
        writeFile(preset, "{}");
        fails([&] { VideoStyle::loadPreset(preset); });
        VideoLayer turn;
        turn.first = 10;
        turn.last = 31;
        turn.motion = {{100, .5, .5, .5, 1, "Linear", -720}};
        check(turn.at(10).spin == 0 && turn.at(15).spin == -180 && turn.at(30).spin == -720,
              "Signed rotation interpolation");
        templateTests(d);
        creationTests(d);
        cacheTests(d);
        perspectiveTests(d);
        alignmentTests();
        trackingTests(d);
        audioTests(d.filePath("preview.wav"));
        auto p = Project::read("examples/Journey.ozm");
        check(p.count() == 900, "frame count");
        auto endless = Project::read("examples/Endless.ozm");
        {
            auto orbit = Project::read("examples/Orbit.ozm");
            auto terminal = orbit;
            terminal.mode = "Forward";
            check(Route(terminal).position(terminal.steps().size() - 1, .28) == 1,
                  "Terminal plane preview");
            terminal.clips.append(VideoLayer{"cut.mp4", QString(64, '0')});
            auto cut = terminal.json();
            check(cut.contains("clips") && Project::parse(cut, QDir::current()).clips.size() == 1,
                  "Single video with spatial controls");
            auto data = orbit.json();
            check(data["schemaVersion"] == 22 && Project::parse(data, QDir::current()).json() == data,
                  "Plane mesh round trip");
            auto animated = applyTemplate(endless, makeTemplate(orbit));
            check(animated.steps()[0].flight == orbit.steps()[0].flight, "Tracking template");
            data["schemaVersion"] = 21;
            fails([&] { Project::parse(data, QDir::current()); });
            auto &control = orbit.scenes[orbit.steps().first().scene].planes[0].v;
            control[Plane::Count + 4] = 1.2;
            fails([&] { orbit.validate(); });
            auto movie = endless;
            movie.fps = 60;
            auto &shot = movie.steps().first();
            shot.flight.eye.insert(250, {.5, -.3, .1});
            shot.flight.aim.insert(750, {-.2, .3, -.1});
            shot.flight.fx[Flight::Spiral] = .1;
            auto sz = QSize(320, 180);
            check(Flight::sample(shot.flight.eye, .25)[0] == .5, "Spatial key interpolation");
            check(lens(shot, sz, 0).isIdentity() && lens(shot, sz, 1).isIdentity(),
                  "Spatial endpoints");
            check(!lens(shot, sz, .25).isIdentity(), "Spatial trajectory");
            auto spec = makeTemplate(movie);
            auto loaded = applyTemplate(endless, spec);
            check(loaded.fps == 60 && loaded.steps()[0].flight == shot.flight, "Spatial template");
            auto json = movie.json();
            check(json["schemaVersion"] == 21 && Project::parse(json, QDir::current()).json() == json,
                  "Schema 21 round trip");
            json["schemaVersion"] = 20;
            fails([&] { Project::parse(json, QDir::current()); });
            movie.secondRoute = "missing";
            fails([&] { movie.validate(); });
            movie.secondRoute.clear();
            movie.steps()[0].flight.eye[200] = {2, 0, 0};
            fails([&] { movie.validate(); });
        }
        {
            auto spatial = endless;
            auto &s = spatial.steps()[0];
            s.rig.v[Rig::Orbit] = .5;
            s.rig.v[Rig::Dolly] = .2;
            s.rig.v[Rig::Aperture] = .5;
            s.portals.append({spatial.steps()[1].scene, .05, .15, .2});
            s.keys = {{.5, 0, 0, .2, 0}};
            s.keys.first().in[0] = .4;
            check(qAbs(poseKey(s, .25).dx - .075) < 1e-8, "Bezier incoming tangent");
            for (double t : {0., 1.})
                check(lens(s, {640, 360}, t).isIdentity(), "Lens rebase");
            check(lens(s, {640, 360}, .5) != lens(s, {640, 360}, .5, 1), "Depth projection");
            auto json = spatial.json();
            check(json["schemaVersion"] == 20, "Spatial schema");
            auto parsed = Project::parse(json, QDir::current());
            check(parsed.json() == json, "Camera round trip");
            auto applied = applyTemplate(endless, makeTemplate(spatial));
            check(applied.steps()[0].rig == s.rig && applied.steps()[0].portals.isEmpty(),
                  "Portable camera");
            json["schemaVersion"] = 19;
            fails([&] { Project::parse(json, QDir::current()); });
            parsed.steps().first().portals.first().r = 1;
            fails([&] { parsed.validate(); });
            s.keys[0].out[0] = 10;
            fails([&] { spatial.validate(); });
        }
        for (double amount : {-1., .65, 1.}) {
            auto draft = endless;
            draft.steps()[0].ramp = amount;
            Route route(draft);
            double last = -1;
            for (int j = 0; j <= 200; j++) {
                double t = j / 200., u = route.progress(0, t);
                check(u > last && qAbs(route.position(0, u) -
                                       (route.ends[0] - route.moves[0] * (1 - t))) < 1e-7,
                      "Ramp inverse and monotonicity");
                last = u;
            }
            check(Project::parse(draft.json(), QDir::current()).steps()[0].ramp == amount,
                  "Ramp round trip");
            check(applyTemplate(endless, makeTemplate(draft)).steps()[0].ramp == amount,
                  "Ramp template");
            draft.steps()[0].ramp = 1.1;
            fails([&] { draft.validate(); });
        }
        auto cycleProject = endless;
        cycleProject.endless.cycles = 2;
        Route inward(cycleProject);
        cycleProject.endless.outward = true;
        Route outward(cycleProject);
        for (int n = 0; n < cycleProject.count() / 2; ++n) {
            auto a = inward.at(n);
            auto b = outward.at(cycleProject.count() / 2 - n);
            auto c = inward.at(n + cycleProject.count() / 2);
            check(a.index == b.index && qAbs(a.u - b.u) < 1e-9 && a.index == c.index && a.u == c.u,
                  "Repeating or reverse camera");
        }
        check(qAbs(inward.phase(-1) - inward.phase(cycleProject.count() - 1)) < 1e-12,
              "Negative shutter sample");
        auto spec = makeTemplate(cycleProject);
        check(applyTemplate(endless, spec).endless == cycleProject.endless, "Endless camera template");
        auto badFlow = cycleProject.json();
        badFlow["schemaVersion"] = 17;
        fails([&] { Project::parse(badFlow, QDir::current()); });
        cycleProject.endless.cycles = 13;
        fails([&] { cycleProject.validate(); });
        cycleProject.endless.cycles = 1;
        cycleProject.endless.depth[0] = 3;
        fails([&] { cycleProject.validate(); });
        auto old = d.filePath("old.ozm");
        QDir().mkpath(old);
        auto json = p.json();
        json["schemaVersion"] = 1;
        json.remove("captions");
        json.remove("audio");
        QByteArray oldBytes = QJsonDocument(json).toJson();
        writeFile(old + "/project.json", oldBytes);
        auto loaded = Project::read(old);
        loaded.steps()[0].keys.append({.25, .1, -.05, 1, 15});
        loaded.captions.append({0, 30, "Caption"});
        loaded.save(old);
        loaded.save(old);
        check(readFile(old + "/project.json.v1.bak") == oldBytes &&
                  Project::read(old).json() == loaded.json(),
              "v1 migration");
        auto move = loaded.steps()[0];
        auto original = move;
        original.keys.clear();
        check(camera(move, {640, 360}, 0) == camera(original, {640, 360}, 0) &&
                  camera(move, {640, 360}, 1) == camera(original, {640, 360}, 1) &&
                  camera(move, {640, 360}, .25) != camera(original, {640, 360}, .25),
              "motion endpoints");
        fails([&] {
            auto bad = loaded;
            bad.steps()[0].keys.append(CameraKey{.25});
            bad.validate();
        });
        fails([&] {
            auto bad = loaded;
            bad.captions[0].last = 901;
            bad.validate();
        });

        QSize sz(1920, 1080);
        for (auto s : p.steps()) {
            s.x = .14;
            s.y = .59;
            s.rotation = 45;
            auto product = placement(s, sz) * camera(s, sz, 1);
            for (QPointF v : {QPointF(0, 0), QPointF(1920, 1080), QPointF(802, 335)})
                check(QLineF(product.map(v), v).length() < .1, "rebase");
        }
        auto a = d.filePath("test.ozm");
        p.save(a);
        p.save(a);
        check(Project::read(a).json() == p.json() && QFile::exists(a + "/project.json.bak"),
              "round trip");
        {
            QDir folder(d.filePath("autosave"));
            check(folder.mkpath("."), "Create history");
            writeFile(folder.filePath("notes.json"), "personal");
            auto legacy = folder.filePath("1712345678912.json");
            writeFile(legacy, QJsonDocument(p.json(folder.absolutePath())).toJson());
            auto snapshot = p;
            for (int i = 0; i < 34; i++) {
                snapshot.seconds = 30 + i;
                history::store(folder, snapshot, false);
            }
            check(history::list(folder).size() == 31 && history::list(folder, true).size() == 1,
                  "Preserve legacy saves");
            auto latest = history::store(folder, p, true);
            check(history::store(folder, p, true) == latest, "Skip duplicate autosave");
            check(history::list(folder, false, false).size() == 30 &&
                      Project::read(latest).json() == p.json(),
                  "Snapshot round trip");
            check(readFile(folder.filePath("notes.json")) == "personal" && QFile::exists(legacy),
                  "History must preserve unrelated files");
        }
        auto z = d.filePath("test.ozmp");
        bundle(p, z);
        unpack(z, d.filePath("copy"));
        auto copy = Project::read(d.filePath("copy"));
        check(digest(copy.scenes.first().file) == copy.scenes.first().hash, "package");
        fails([&] { unpack(z, a); });
        fails([&] {
            auto q = p;
            q.steps()[0].r = 0;
            q.validate();
        });
        fails([&] {
            auto q = p;
            q.seconds = 0;
            q.validate();
        });
        fails([&] {
            auto q = p;
            q.steps()[0].scene = "missing";
            q.validate();
        });
        auto bad = d.filePath("bad.svg");
        writeFile(bad, "<svg><image href='https://example.org'/></svg>");
        fails([&] { importAsset(bad); });
        auto deep = p;
        auto step = deep.steps().first();
        deep.steps().fill(step, 1001);
        Route r(deep);
        for (int i = 0; i < 1000; i++) {
            auto pose = r.at((i + .5) * 900 / 1000);
            check(pose.index == i && std::isfinite(pose.u), "deep route");
        }
        auto loop = Project::read("examples/InfiniteBook.ozm");
        Route cycle(loop);
        Renderer renderer;
        auto frame = [&](double n) { return renderer.frame(loop, cycle, n, {320, 180}); };
        check(frame(0) == frame(300) && frame(299) != frame(0), "closed cycle");
        auto delta = [&](QImage a, QImage b) {
            double sum = 0;
            for (int i = 0; i < a.sizeInBytes(); i++)
                sum += std::abs(a.bits()[i] - b.bits()[i]);
            return sum / a.sizeInBytes();
        };
        double wrap = delta(frame(299), frame(0)), natural = delta(frame(0), frame(1));
        check(wrap <= natural * 2 + .5, "loop seam");
        auto view = [&](const Project &project, int n) {
            return renderer.frame(project, Route(project), n, {320, 180});
        };
        for (int n : {0, 96, 192}) {
            auto first = view(endless, n);
            auto last = view(endless, n - 1);
            double baseline =
                (delta(first, view(endless, n + 1)) + delta(last, view(endless, n - 2))) / 2;
            check(delta(first, last) <= baseline * 1.5 + .5, "Endless gate seam");
        }
        auto repeat = endless;
        repeat.endless.cycles = 2;
        repeat.endless.outward = true;
        check(view(repeat, 120) == view(repeat, 264) &&
                  delta(view(repeat, 120), view(endless, 48)) < .1,
              "Outward repeat");
        auto flat = endless;
        flat.endless.parallax = 0;
        check(view(flat, 48) != view(endless, 48), "Overlay depth");
        repeat.shutter = 180;
        check(view(repeat, 0) == view(repeat, 144), "Loop shutter wrap");
        QImage img(100, 80, QImage::Format_RGB32);
        img.fill(Qt::red);
        auto file = d.filePath("input.png");
        check(img.save(file), "image write");
        auto raster = importAsset(file);
        p.scenes[raster.id] = raster;
        p.steps()[0].scene = raster.id;
        check(renderer.frame(p, Route(p), 0, {320, 180}).pixelColor(1, 1) == Qt::red, "raster");
        p.scenes[raster.id].saturation = 0;
        auto gray = renderer.frame(p, Route(p), 0, {320, 180}).pixelColor(1, 1);
        check(gray.red() == 54 && gray.green() == 54 && gray.blue() == 54, "Rec.709 desaturation");
        QImage large(3072, 1728, QImage::Format_RGB32);
        large.fill(QColor("#76b5d8"));
        auto big = d.filePath("big.png");
        check(large.save(big), "pyramid fixture");
        auto t = importAsset(big);
        p.scenes[t.id] = t;
        p.routes[p.active] = {Step{t.id}};
        auto scaled = renderer.frame(p, Route(p), 0, {1354, 762});
        for (int y = 0; y < scaled.height(); y++)
            for (int x = 0; x < scaled.width(); x++)
                check(scaled.pixel(x, y) == large.pixel(0, 0), "tile seam");
        QString jpg = d.filePath("draft.jpg");
        check(large.save(jpg, "JPEG", 95), "JPEG preview fixture");
        auto photo = importAsset(jpg);
        p.scenes[photo.id] = photo;
        p.steps()[0].scene = photo.id;
        renderer.draftJpeg = true;
        auto draft = renderer.frame(p, Route(p), 0, {640, 360});
        check(draft.pixelColor(0, 0).blue() > 210 &&
                  draft == renderer.frame(p, Route(p), 0, {640, 360}),
              "Draft JPEG reuse");
        renderer.draftJpeg = false;
        check(delta(draft, renderer.frame(p, Route(p), 0, {640, 360})) < 2, "Draft and full JPEG");
        QImage poster(8100, 4100, QImage::Format_RGB32);
        poster.fill(QColor("#205da6"));
        QString huge = d.filePath("poster.jpg");
        check(poster.save(huge, "JPEG", 95), "Create large JPEG");
        poster = {};
        auto regional = importAsset(huge);
        p.scenes[regional.id] = regional;
        p.steps()[0].scene = regional.id;
        auto reduced = renderer.frame(p, Route(p), 0, {1280, 720});
        check(reduced.pixelColor(10, 10).blue() > 155 && reduced.pixelColor(1279, 719).blue() > 155,
              "regional JPEG");
        QTextStream(stdout)
            << "PASS  rebase, recovery, bundle, validation, 1000 steps, raster, SVG, loop " << wrap
            << " vs " << natural << Qt::endl;
    } catch (std::exception &e) {
        qCritical() << e.what();
        return 1;
    }
}
