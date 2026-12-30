#include "bridge.h"
#include "core/alignment.h"
#include "core/automation.h"
#include "core/recipe.h"
#include "core/studio.h"
#include "depth.h"
#include "exportprofile.h"
#include "imagepipe.h"
#include "narration.h"
#include <csignal>
#include <exception>
namespace oz {
static volatile std::sig_atomic_t stopped = 0;
static void interrupt(int) {
    stopped = 1;
}
static int status;
static QString control;
static QString signalFile() {
    if (control.isEmpty() || !QFileInfo::exists(control))
        return {};
    QFile f(control);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.read(64)).trimmed();
}
static void cancelled() {
    if (stopped || signalFile() == "cancel") {
        status = 5;
        check(false, "Cancelled");
    }
}
static QByteArray run(QString name, QStringList args) {
    QProcess proc;
#ifdef Q_OS_WIN
    name = QCoreApplication::applicationDirPath() + "/" + name + ".exe";
#endif
    proc.start(name, args);
    check(proc.waitForStarted(), "Cannot start " + name);
    while (!proc.waitForFinished(250) && proc.state() != QProcess::NotRunning) {
        if (stopped || signalFile() == "cancel") {
            proc.kill();
            proc.waitForFinished();
            cancelled();
        }
    }
    check(proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0,
          QString::fromUtf8(proc.readAllStandardError()));
    return proc.readAllStandardOutput();
}
static void info(Obj o) {
    QTextStream(stdout) << QJsonDocument(o).toJson(QJsonDocument::Compact) << Qt::endl;
}
int cli(QStringList args) {
    std::signal(SIGINT, interrupt);
    std::signal(SIGTERM, interrupt);
    try {
        status = 2;
        auto arg = [&](QString key, QString fallback = QString()) {
            int i = args.indexOf("--" + key);
            return i < 0 ? fallback : args.value(i + 1);
        };
        control = arg("control");
        auto cmd = args.value(1);
        auto path = arg("project");
        if (cmd == "unpack" || cmd == "package") {
            status = 6;
            auto output = arg("out");
            check(!output.isEmpty() && !QFileInfo::exists(output), "Choose a new output");
            if (cmd == "unpack")
                unpack(path, output);
            else
                bundle(Project::read(path), output);
            return 0;
        }
        auto p = Project::read(path);
        p.active = arg("route", p.active);
        Route route(p);
        if (cmd == "template" || cmd == "apply-template") {
            QString dest = arg("out");
            check(!dest.isEmpty() && !QFileInfo::exists(dest), "Choose a new output file");
            if (cmd == "template") {
                check(dest.endsWith(".ozt", Qt::CaseInsensitive), "Choose a .ozt file");
                writeFile(dest, QJsonDocument(makeTemplate(p)).toJson());
            } else {
                check(dest.endsWith(".ozmp", Qt::CaseInsensitive), "Choose a .ozmp file");
                auto spec = QJsonDocument::fromJson(readFile(arg("template"))).object();
                p = applyTemplate(p, spec);
                status = 6;
                bundle(p, dest);
            }
            info({{"output", dest}, {"steps", int(p.steps().size())}});
            return 0;
        }
        if (cmd == "recipe") {
            auto target = arg("out");
            check(target.endsWith(".ozmp", Qt::CaseInsensitive) && !QFileInfo::exists(target),
                  "Choose a new package");
            auto result = recipe(p, QJsonDocument::fromJson(readFile(arg("recipe"), 65536)).object());
            bundle(result, target);
            info({{"output", target}});
            return 0;
        }
        if (cmd == "inspect") {
            info(p.json());
            return 0;
        }
        if (cmd == "batch") {
            auto presets = arg("presets", "1080p-mp4").split(',');
            check(!presets.removeDuplicates(), "Duplicate batch preset");
            QStringList routes =
                args.contains("--all-routes") ? p.routes.keys() : QStringList{p.active};
            QString output = arg("out");
            check(!output.isEmpty(), "Choose a new batch directory");
            QDir folder(QFileInfo(output).absoluteFilePath());
            Arr jobs;
            int number = 0;
            for (const auto &name : routes) {
                p.active = name;
                Route verify(p);
                ++number;
                for (auto preset : presets) {
                    auto profile = ExportProfile::resolve(preset, {p.w, p.h});
                    auto file = QString("route-%1-%2").arg(number, 3, 10, QChar('0')).arg(preset) +
                                profile.suffix;
                    jobs.append(Obj{
                        {"route", name}, {"preset", preset}, {"file", file}, {"status", "pending"}});
                }
            }
            cancelled();
            status = 6;
            check(QDir().mkdir(folder.absolutePath()),
                  "Batch requires a new folder under an existing directory");
            QTemporaryDir snapshot;
            check(snapshot.isValid(), "No scratch directory");
            auto save = [&] { writeFile(folder.filePath("batch.json"), QJsonDocument(jobs).toJson()); };
            save();
            for (int j = 0; j < jobs.size(); ++j) {
                cancelled();
                auto job = jobs.at(j).toObject();
                p.active = job["route"].toString();
                p.save(snapshot.path());
                job["status"] = "running";
                jobs[j] = job;
                save();
                info({{"stage", "batch"},
                      {"index", j + 1},
                      {"jobs", int(jobs.size())},
                      {"file", job["file"]}});
                // Run the same renderer sequentially. Snapshot routes instead of
                // interpolating user-entered route names into filenames or flags.
                QStringList command = {args.first(), "render",
                                       "--project",  snapshot.path(),
                                       "--preset",   job["preset"].toString(),
                                       "--out",      folder.filePath(job["file"].toString())};
                if (!control.isEmpty())
                    command << "--control" << control;
                if (args.contains("--gpu"))
                    command << "--gpu";
                for (auto flag : {"--cpu-encode", "--nvenc", "--qsv", "--amf"})
                    if (args.contains(flag))
                        command << flag;
                int code = cli(command);
                status = 6;
                job["status"] = code == 0 ? "complete" : code == 5 ? "cancelled" : "failed";
                jobs[j] = job;
                save();
                if (code)
                    return code;
            }
            info({{"stage", "complete"}, {"output", folder.absolutePath()}});
            return 0;
        }
        status = 3;
        Arr hashes, warnings;
        for (auto &video : p.clips) {
            auto meta = probeVideo(video.file);
            check(video.trim + (video.last - video.first - 1) / double(p.fps) < meta.duration,
                  "Video is shorter than the selected interval");
            check(digest(video.file) == video.hash, "Video changed. Choose the clip again.");
            hashes << video.hash;
        }
        for (const auto &track : {p.audio, p.backing})
            if (!track.file.isEmpty()) {
                validateAudio(track.file);
                QString hash = digest(track.file);
                check(hash == track.hash, "Audio changed. Relink the WAV.");
                hashes << hash;
            }

        for (auto &s : p.scenes) {
            auto asset = importAsset(s.file);
            check(s.hash.isEmpty() || s.hash == asset.hash, "Changed asset: " + s.file);
            hashes << asset.hash;
            if (!s.file.endsWith(".svg", Qt::CaseInsensitive)) {
                auto sz = assetSize(s.file);
                QString label = QFileInfo(s.file).fileName();
                if (sz.width() < p.w || sz.height() < p.h)
                    warnings.append(label + " is smaller than the canvas");
                if (std::abs(double(sz.width()) * p.h / (sz.height() * double(p.w)) - 1) > .04)
                    warnings.append(label + (s.fit ? " has letterboxing" : " will be cropped"));
            }

            for (auto &l : s.overlays)
                hashes << importAsset(l).hash;
        }
        if (cmd == "journey" || cmd == "expand" || cmd == "depth") {
            status = 2;
            auto output = arg("out");
            bool mapOnly = cmd == "depth" && args.contains("--map-only");
            check(output.endsWith(mapOnly ? ".png" : ".ozmp", Qt::CaseInsensitive) &&
                      !QFileInfo::exists(output),
                  "Choose a new output");
            Renderer renderer;
            std::atomic_bool cancel = false;
            QTemporaryDir temp;
            check(temp.isValid(), "No scratch directory");
            auto image = [&](int i) {
                cancelled();
                auto one = isolatedScene(p, i);
                QSize size(p.w, p.h);
                if (cmd == "journey")
                    size.scale(960, 960, Qt::KeepAspectRatio);
                return renderer.frame(one, Route(one), 0, size);
            };
            Obj result;
            if (cmd == "journey") {
                auto draft = planJourney(p, image, cancel);
                addRoute(p, "Automatic", draft.steps);
                result = {{"aligned", draft.aligned}, {"focused", draft.focused}, {"kept", draft.kept}};
            } else {
                int index = arg("step", "1").toInt();
                check(index > 0 && index <= p.steps().size(), "Choose a valid one-based step");
                --index;
                if (cmd == "expand" && args.contains("--bridge")) {
                    check(index + 1 < p.steps().size() || p.mode == "Loop",
                          "Select a scene with a child");
                    makeBridge(p, index, image(index), image((index + 1) % p.steps().size()),
                               temp.filePath("Bridge.png"), cancel);
                } else if (cmd == "depth") {
                    double threshold = arg("threshold", "50").toDouble();
                    check(threshold >= 10 && threshold <= 90, "Depth threshold must be 10 to 90");
                    auto source = image(index);
                    int category = arg("category", "0").toInt();
                    check(category >= 0 && category <= 21, "Unknown segmentation category");
                    if (mapOnly) {
                        QSaveFile target(output);
                        check(target.open(QIODevice::WriteOnly) &&
                                  relativeDepth(source, category).save(&target, "PNG") &&
                                  target.commit(),
                              "Cannot save depth map");
                        return 0;
                    }
                    QImage map;
                    if (args.contains("--depth-map")) {
                        QImageReader reader(arg("depth-map"), "PNG");
                        check(reader.size() == source.size() && reader.read(&map),
                              "Invalid depth map dimensions");
                        map = map.convertToFormat(QImage::Format_Grayscale8);
                    }
                    if (category && map.isNull())
                        map = relativeDepth(source, category);
                    depthRoute(p, index, source, temp.path(), qRound(2.55 * threshold), map,
                               args.contains("--remove"),
                               arg("layers", args.contains("--planes") ? "3" : "2").toInt());
                } else {
                    auto outer = expandArtwork(image(index), cancel, args.contains("--neural"));
                    insertExpansion(p, index, outer, temp.filePath("expansion.png"));
                }
            }
            cancelled();
            status = 6;
            bundle(p, output);
            result["output"] = output;
            result["route"] = p.active;
            info(result);
            return 0;
        }
        if (cmd == "align") {
            status = 2;
            bool ok = false;
            int index = arg("step", "1").toInt(&ok);
            check(ok && index >= 1 && p.steps().size() > 1 && index <= p.steps().size() &&
                      (index < p.steps().size() || p.mode == "Loop"),
                  "Choose a one-based step with a child");
            Renderer renderer;
            auto size = QSize(p.w, p.h).scaled(1280, 1280, Qt::KeepAspectRatio);
            auto image = [&](int i) {
                auto single = isolatedScene(p, i);
                return renderer.frame(single, Route(single), 0, size);
            };
            std::atomic_bool cancel = false;
            cancelled();
            auto match = matchPortal(image(index - 1), image(index % p.steps().size()), cancel);
            cancelled();
            Obj result{{"accepted", match.accepted},       {"reason", match.reason},
                       {"correlation", match.correlation}, {"inliers", match.inliers},
                       {"samples", match.samples},         {"quadrants", match.quadrants}};
            if (match.accepted) {
                result["x"] = match.x;
                result["y"] = match.y;
                result["scale"] = match.scale;
            }
            info(result);
            return 0;
        }
        if (cmd == "validate") {
            for (auto it = p.routes.begin(); it != p.routes.end(); ++it) {
                p.active = it.key();
                Route verify(p);
            }
            for (auto &t : route.steps) {
                if (std::abs(t.rotation) > 0)
                    warnings.append("Rotation may expose a canvas edge");
                if (t.r > .7)
                    warnings.append("Slow zoom may require additional nested detail");
            }
            info({{"valid", true}, {"frames", p.count()}, {"warnings", warnings}});
            return 0;
        }
        status = 2;
        check(cmd == "render", "Use validate, inspect or render --project folder.ozm");
        auto preset = arg("preset", "1080p-webm");
        status = 4;
        auto profile = ExportProfile::resolve(preset, {p.w, p.h});
        bool png = profile.suffix.isEmpty(), mp4 = profile.suffix == ".mp4";
        bool mov = profile.suffix == ".mov", alpha = preset == "alpha-4444";
        check(!alpha || !p.clips.empty() || !p.captions.empty(),
              "Alpha export requires captions or timed video layers");
        QSize size = profile.size;
        QString videoEncoder = "libvpx-vp9";
        if (mov)
            videoEncoder = "prores_ks";
        QString audioEncoder = (mp4 || mov) ? "aac" : "libopus";
        if (!png) {
            auto capabilities = run("ffmpeg", {"-hide_banner", "-encoders"});
            auto available = [&](const QString &name) {
                return capabilities.contains(" " + name.toUtf8() + " ");
            };
            if (mp4)
                videoEncoder = available("libopenh264") ? "libopenh264" : "libx264";
            check(available(videoEncoder), mov   ? "ProRes encoder unavailable"
                                           : mp4 ? "H.264 unavailable. Try WebM or PNG."
                                                 : "VP9 unavailable. Use png-sequence.");
            check(p.audio.file.isEmpty() || available(audioEncoder),
                  "Missing audio encoder: " + audioEncoder);
        }
        status = 6;
        check(!arg("out").isEmpty(), "Specify --out");
        auto out = QFileInfo(arg("out")).absoluteFilePath();
        auto job = out + ".job";
        check(!QFileInfo::exists(out), "Destination exists. Choose a new filename.");
        bool resume = args.contains("--resume");
        check(!QFileInfo::exists(job) || (resume && QFileInfo(job + "/manifest.json").isFile()),
              "Existing scratch directory. Resume a known job or choose another output");
        check(!QFileInfo(job).isSymLink() && QDir().mkpath(job), "Cannot create job");
        QLockFile lock(job + "/worker.lock");
        check(lock.tryLock(), "Job busy");
        QString manifest = job + "/manifest.json";
        bool gpu = !alpha && args.contains("--gpu");
        QImage initial;
        if (gpu) {
            try {
                initial = ImagePipe::frame(p, 0, size, false, true);
            } catch (const std::exception &) {
                gpu = false;
                info({{"stage", "cpu-fallback"}});
            }
        }
        if (gpu)
            info({{"stage", "rendering"}, {"backend", gpu ? "OpenGL" : "CPU"}});
        Obj identity{{"project", p.json()},
                     {"hashes", hashes},
                     {"preset", preset},
                     {"renderer", QString(gpu ? "gl8-" : "8-") + qVersion()}};
        QByteArray key =
            QCryptographicHash::hash(QJsonDocument(identity).toJson(), QCryptographicHash::Sha256)
                .toHex();
        Arr done;
        if (QFile::exists(manifest)) {
            auto m = QJsonDocument::fromJson(readFile(manifest, 64 << 20)).object();
            check(m["key"].toString() == key, "Project or assets changed. Choose a new destination.");
            done = m["frames"].toArray();
        }
        auto checkpoint = [&] {
            writeFile(manifest, QJsonDocument(Obj{{"key", QString::fromLatin1(key)},
                                                  {"frames", done},
                                                  {"snapshot", identity}})
                                    .toJson(QJsonDocument::Compact));
        };
        checkpoint();
        Renderer renderer;
        QElapsedTimer timer;
        timer.start();
        auto filename = [&](int n) { return job + QString("/%1.png").arg(n, 6, 10, QChar('0')); };
        // Bound the pipeline to one outstanding PNG. Only committed images can
        // enter checkpoints, and the writer never accesses the renderer or manifest.
        QString hash;
        std::exception_ptr writeError;
        QSemaphore finished;
        QThreadPool writer;
        writer.setMaxThreadCount(1);
        int writing = -1;
        auto finishWrite = [&] {
            if (writing < 0)
                return;
            status = 6;
            finished.acquire();
            if (writeError)
                std::rethrow_exception(writeError);
            if (writing < done.size())
                done[writing] = hash;
            else
                done.append(hash);
            if ((writing + 1) % 60 == 0 || writing == p.count() - 1)
                checkpoint();
            if (writing % 5 == 0 || writing == p.count() - 1)
                info({{"frame", writing + 1}, {"total", p.count()}, {"elapsedMs", timer.elapsed()}});
            writing = -1;
        };
        for (int n = 0; n < p.count(); n++) {
            auto signal = signalFile();
            if (stopped || signal == "cancel" || signal == "pause") {
                finishWrite();
                checkpoint();
                if (signal == "pause" && !stopped) {
                    info({{"stage", "paused"}, {"completed", n}});
                    while (signalFile() == "pause" && !stopped)
                        QThread::msleep(100);
                }
                cancelled();
            }
            QString file = filename(n);
            if (n < done.size() && !QFileInfo(file).isSymLink() && QFile::exists(file) &&
                digest(file) == done.at(n).toString())
                continue;
            status = 7;
            renderer.mediaOnly = alpha;
            auto img = !gpu     ? renderer.frame(p, route, n, size)
                       : n == 0 ? std::move(initial)
                                : ImagePipe::frame(p, n, size, false, true);
            finishWrite();
            check(QStorageInfo(job).bytesAvailable() > qint64(size.width()) * size.height() * 5,
                  "Scratch disk full");
            status = 6;
            writing = n;
            writer.start([img, file, png, &hash, &writeError, &finished] {
                try {
                    QSaveFile f(file);
                    check(f.open(QIODevice::WriteOnly) && img.save(&f, "PNG", png ? 10 : 90) &&
                              f.commit(),
                          "Frame write failed");
                    hash = digest(file);
                } catch (...) {
                    writeError = std::current_exception();
                }
                finished.release();
            });
        }
        finishWrite();
        cancelled();
        int source = 0;
        for (auto &video : p.clips)
            check(hashes.at(source++).toString() == digest(video.file), "Video changed during export");
        for (const auto &track : {p.audio, p.backing})
            if (!track.file.isEmpty())
                check(hashes.at(source++).toString() == digest(track.file),
                      "Audio changed during export");
        for (auto &s : p.scenes) {
            check(hashes.at(source++).toString() == digest(s.file), "Source changed during export");
            for (auto &l : s.overlays)
                check(hashes.at(source++).toString() == digest(l), "Overlay changed");
        }
        if (png) {
            lock.unlock();
            check(QDir().rename(job, out), "Cannot publish sequence");
            return 0;
        }
        status = 7;
        QString tmp = job + "/video.partial";
        check(!QFileInfo(tmp).isSymLink(), "Invalid temporary path");
        info({{"stage", "encoding"}});
        QStringList encode{
            "-nostdin",       "-v", "error", "-y", "-framerate", QString::number(p.fps), "-i",
            job + "/%06d.png"};
        QTemporaryFile mix(job + "/mix-XXXXXX.wav");
        if (!p.backing.file.isEmpty()) {
            Narration audio(p.audio, p.backing, p.seconds);
            const quint32 bytes = quint32(audio.length * 4);
            check(QStorageInfo(job).bytesAvailable() > bytes + 44 && mix.open(),
                  "Cannot allocate stereo mix");
            QDataStream wav(&mix);
            wav.setByteOrder(QDataStream::LittleEndian);
            wav.writeRawData("RIFF", 4);
            wav << quint32(bytes + 36);
            wav.writeRawData("WAVEfmt ", 8);
            wav << quint32(16) << quint16(1) << quint16(2) << quint32(48000) << quint32(192000)
                << quint16(4) << quint16(16);
            wav.writeRawData("data", 4);
            wav << bytes;
            std::array<float, 8192> block;
            std::array<qint16, 8192> pcm;
            for (qint64 t = 0; t < audio.length; t += 4096) {
                cancelled();
                int count = int(qMin<qint64>(4096, audio.length - t));
                audio.render(block.data(), count, t, false, 1);
                for (int i = 0; i < count * 2; ++i)
                    pcm[i] = qToLittleEndian(qint16(qRound(block[i] * 32767)));
                check(mix.write(reinterpret_cast<const char *>(pcm.data()), count * 4) == count * 4,
                      "Mix write failed");
            }
            check(wav.status() == QDataStream::Ok && mix.flush(), "Stereo mix failed");
            mix.close();
            encode << "-i" << mix.fileName() << "-map" << "0:v:0" << "-map" << "1:a:0" << "-c:a"
                   << audioEncoder << "-b:a" << "160k";
        } else if (!p.audio.file.isEmpty()) {
            auto a = p.audio;
            auto number = [](double n) { return QString::number(n, 'f', 6); };
            QString filter = "atrim=start=" + number(a.trim) +
                             ",asetpts=PTS-STARTPTS,aresample=48000,volume=" + number(a.gain) +
                             "dB,adelay=" + QString::number(qRound(a.delay * 1000)) +
                             ":all=1,apad,atrim=end_sample=" + QString::number(p.seconds * 48000);
            if (a.fade > 0)
                filter += ",afade=t=in:st=" + number(a.delay) + ":d=" + number(a.fade) +
                          ",afade=t=out:st=" + number(p.seconds - a.fade) + ":d=" + number(a.fade);
            encode << "-i" << a.file << "-map" << "0:v:0" << "-map" << "1:a:0" << "-af" << filter
                   << "-c:a" << audioEncoder << "-b:a" << "128k";
        }
        encode << "-t" << QString::number(p.seconds);
        encode += QStringList{"-vf",
                              QString("scale=out_color_matrix=bt709:out_range=tv,format=") +
                                  (alpha ? "yuva444p10le"
                                   : mov ? "yuv422p10le"
                                         : "yuv420p"),
                              "-colorspace",
                              "bt709",
                              "-color_primaries",
                              "bt709",
                              "-color_trc",
                              "iec61966-2-1",
                              "-c:v",
                              videoEncoder,
                              "-threads",
                              "4"};
        const auto hardware = encode.indexOf("-c:v");
        if (mov) {
            encode << "-profile:v" << (alpha ? "4" : "2") << "-f" << "mov";
        } else if (mp4) {
            encode << "-g" << QString::number(p.fps * 2);
            if (videoEncoder == "libopenh264")
                encode << "-b:v"
                       << (preset == "720p-mp4"    ? "6M"
                           : preset == "2160p-mp4" ? "38M"
                                                   : "12M")
                       << "-allow_skip_frames"
                       << "0";
            else
                encode << "-preset" << "fast" << "-crf" << "18";
            encode << "-movflags" << "+faststart" << "-f" << "mp4";
        } else {
            encode << "-deadline" << "realtime" << "-cpu-used" << "6" << "-row-mt" << "1"
                   << "-crf" << "25" << "-b:v" << "0" << "-f" << "webm";
        }
        encode << tmp;
        bool encoded = false;
        QStringList engines;
        for (auto name : {"nvenc", "qsv", "amf"})
            if (args.contains("--" + QString(name)))
                engines << name;
        if (engines.isEmpty() && preset == "2160p-mp4")
            engines = {"nvenc", "qsv", "amf"};
        if (mp4 && !args.contains("--cpu-encode"))
            for (auto engine : engines) {
                QStringList hw = encode.mid(0, hardware);
                hw << "-c:v" << ("h264_" + engine);
                if (engine == "nvenc")
                    hw << "-preset" << "p5";
                hw << "-b:v" << (preset == "2160p-mp4" ? "38M" : "12M") << "-g"
                   << QString::number(p.fps * 2) << "-movflags" << "+faststart" << "-f" << "mp4" << tmp;
                try {
                    run("ffmpeg", hw);
                    encoded = true;
                    videoEncoder = "h264_" + engine;
                    break;
                } catch (const std::exception &) {
                    cancelled();
                    info({{"stage", "encoder-fallback"}, {"failed", engine}});
                }
            }
        if (!encoded)
            run("ffmpeg", encode);
        if (!p.backing.file.isEmpty())
            mix.remove();
        auto probe =
            run("ffprobe", {"-v", "error", "-count_frames", "-show_streams", "-of", "json", tmp});
        auto streams = QJsonDocument::fromJson(probe).object()["streams"].toArray();
        if (!p.audio.file.isEmpty()) {
            auto audio = streams.at(1).toObject();
            check(audio["codec_name"] == ((mp4 || mov) ? "aac" : "opus") &&
                      audio["sample_rate"].toString() == "48000" &&
                      audio["nb_read_frames"].toString().toInt() > 0,
                  "Audio verification failed");
        }
        auto stream = streams.at(0).toObject();
        check(stream["codec_name"] == (mov   ? "prores"
                                       : mp4 ? "h264"
                                             : "vp9") &&
                  (alpha ? stream["pix_fmt"].toString().startsWith("yuva444p")
                         : stream["pix_fmt"] == (mov ? "yuv422p10le" : "yuv420p")) &&
                  stream["width"].toInt() == size.width() &&
                  stream["height"].toInt() == size.height() &&
                  stream["nb_read_frames"].toString().toInt() == p.count() &&
                  stream["r_frame_rate"].toString() == QString::number(p.fps) + "/1",
              "Output verification failed");
        for (double t : {0., p.seconds - 1.5 / p.fps})
            check(!run("ffmpeg", {"-v", "error", "-ss", QString::number(t, 'f', 6), "-i", tmp,
                                  "-frames:v", "1", "-f", "rawvideo", "-"})
                       .isEmpty(),
                  "Cannot seek output");
        cancelled();
        status = 6;
        check(QFile::rename(tmp, out), "Cannot publish video");
        for (int n = 0; n < p.count(); n++)
            QFile::remove(filename(n));
        QFile::remove(manifest);
        lock.unlock();
        QDir().rmdir(job);
        info({{"output", out}, {"encoder", videoEncoder}, {"elapsedMs", timer.elapsed()}});
        return 0;
    } catch (const std::exception &e) {
        QTextStream(stderr) << e.what() << Qt::endl;
        return status;
    }
}
} // namespace oz
