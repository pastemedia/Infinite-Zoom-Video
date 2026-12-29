#include "core/studio.h"
#include <csignal>
namespace oz {
static volatile std::sig_atomic_t stopped = 0;
static void interrupt(int) {
    stopped = 1;
}
static int status;
static void cancelled() {
    if (stopped) {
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
        if (stopped) {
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
        if (cmd == "inspect") {
            info(p.json());
            return 0;
        }
        status = 3;
        Arr hashes;
        for (auto &s : p.scenes) {
            auto asset = importAsset(s.file);
            check(s.hash.isEmpty() || s.hash == asset.hash, "Changed asset: " + s.file);
            hashes << asset.hash;
            for (auto &l : s.overlays)
                hashes << importAsset(l).hash;
        }
        if (cmd == "validate") {
            for (auto it = p.routes.begin(); it != p.routes.end(); ++it) {
                p.active = it.key();
                Route verify(p);
            }
            info({{"valid", true}, {"frames", p.count()}});
            return 0;
        }
        status = 2;
        check(cmd == "render", "Use validate, inspect or render --project folder.ozm");
        auto preset = arg("preset", "1080p-webm");
        bool png = preset == "png-sequence";
        QSize size(p.w, p.h);
        status = 4;
        if (!png) {
            check(preset == "720p-webm" || preset == "1080p-webm", "Unsupported preset");
            int side = preset == "720p-webm" ? 1280 : 1920;
            size.scale(side, side, Qt::KeepAspectRatio);
            size.setWidth(size.width() & ~1);
            size.setHeight(size.height() & ~1);
            check(run("ffmpeg", {"-hide_banner", "-encoders"}).contains("libvpx-vp9"),
                  "VP9 unavailable. Use png-sequence.");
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
        Obj identity{{"project", p.json()},
                     {"hashes", hashes},
                     {"preset", preset},
                     {"renderer", QString("2-") + qVersion()}};
        QByteArray key =
            QCryptographicHash::hash(QJsonDocument(identity).toJson(), QCryptographicHash::Sha256)
                .toHex();
        Arr done;
        if (QFile::exists(manifest)) {
            auto m = QJsonDocument::fromJson(readFile(manifest)).object();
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
        for (int n = 0; n < p.count(); n++) {
            cancelled();
            QString file = filename(n);
            if (n < done.size() && !QFileInfo(file).isSymLink() && QFile::exists(file) &&
                digest(file) == done.at(n).toString())
                continue;
            check(QStorageInfo(job).bytesAvailable() > qint64(size.width()) * size.height() * 5,
                  "Scratch disk full");
            status = 7;
            auto img = renderer.frame(p, route, n, size);
            status = 6;
            QSaveFile f(file);
            check(f.open(QIODevice::WriteOnly) && img.save(&f, "PNG", 10) && f.commit(),
                  "Frame write failed");
            if (n < done.size())
                done[n] = digest(file);
            else
                done.append(digest(file));
            if ((n + 1) % 60 == 0 || n == p.count() - 1)
                checkpoint();
            if (n % 5 == 0 || n == p.count() - 1)
                info({{"frame", n + 1}, {"total", p.count()}, {"elapsedMs", timer.elapsed()}});
        }
        cancelled();
        int source = 0;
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
        run("ffmpeg", {"-nostdin",
                       "-v",
                       "error",
                       "-y",
                       "-framerate",
                       QString::number(p.fps),
                       "-i",
                       job + "/%06d.png",
                       "-frames:v",
                       QString::number(p.count()),
                       "-vf",
                       "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p",
                       "-colorspace",
                       "bt709",
                       "-color_primaries",
                       "bt709",
                       "-color_trc",
                       "iec61966-2-1",
                       "-c:v",
                       "libvpx-vp9",
                       "-deadline",
                       "realtime",
                       "-cpu-used",
                       "6",
                       "-threads",
                       "4",
                       "-row-mt",
                       "1",
                       "-crf",
                       "25",
                       "-b:v",
                       "0",
                       "-f",
                       "webm",
                       tmp});
        auto probe =
            run("ffprobe", {"-v", "error", "-count_frames", "-show_streams", "-of", "json", tmp});
        auto stream = QJsonDocument::fromJson(probe).object()["streams"].toArray().at(0).toObject();
        check(stream["codec_name"] == "vp9" && stream["width"].toInt() == size.width() &&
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
        info({{"output", out}, {"elapsedMs", timer.elapsed()}});
        return 0;
    } catch (const std::exception &e) {
        QTextStream(stderr) << e.what() << Qt::endl;
        return status;
    }
}
} // namespace oz
