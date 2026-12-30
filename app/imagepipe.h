#pragma once
#include "core/studio.h"
#include "glstack.h"
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QThreadStorage>
#include <QtOpenGL/QOpenGLFramebufferObject>
#include <QtOpenGL/QOpenGLPaintDevice>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace oz {
// One bounded request and response at a time. No complex image format is
// decoded on receipt by the editor. Pipe data is a raw RGB32 image.
struct ImageResult {
    QImage image;
    QString hash;
    QSize original;
};
inline int serveImages(bool gpu = false) {
#ifdef Q_OS_WIN
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    QFile input, output;
    if (!input.open(stdin, QIODevice::ReadOnly | QIODevice::Unbuffered) ||
        !output.open(stdout, QIODevice::WriteOnly))
        return 6;
    // The isolated worker owns its GL context on its main thread. Only the
    // rasterization target changes. Scene traversal and grading stay shared.
    QOpenGLContext context;
    QOffscreenSurface surface;
    // Cache color texture and stencil attachments by layer dimensions.
    QCache<quint64, QOpenGLFramebufferObject> targets(96 * 1024);
    std::unique_ptr<GLStack> stack;
    Renderer renderer;
    renderer.cacheVideo = true;
    if (gpu) {
        if (!context.create())
            return 7;
        surface.setFormat(context.format());
        surface.create();
        if (!surface.isValid() || !context.makeCurrent(&surface))
            return 7;
        stack = std::make_unique<GLStack>();
        renderer.acceleratedStack = [&](QSize size, const QList<QPointF> &count,
                                        const Renderer::PaintPlane &draw) {
            return stack->render(size, count, draw);
        };
        renderer.acceleratedLayer = [&](QSize size, const Renderer::Draw &draw) {
            quint64 key = (quint64(size.width()) << 32) | size.height();
            auto target = targets.object(key);
            if (!target) {
                target =
                    new QOpenGLFramebufferObject(size, QOpenGLFramebufferObject::CombinedDepthStencil);
                check(targets.insert(key, target, qMax(1, size.width() * size.height() / 128)),
                      "Layer exceeds GPU budget");
            }
            check(target->isValid() && target->bind(), "OpenGL layer unavailable");
            auto gl = context.functions();
            gl->glDisable(GL_SCISSOR_TEST);
            gl->glClearColor(0, 0, 0, 0);
            gl->glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            QOpenGLPaintDevice device(size);
            {
                QPainter painter(&device);
                check(painter.isActive(), "OpenGL painter unavailable");
                draw(painter);
            }
            auto image = target->toImage();
            target->release();
            return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        };
    }
    while (true) {
        auto line = input.readLine(32 << 20);
        if (line.isEmpty())
            break;
        auto o = QJsonDocument::fromJson(line).object();
        QImage image;
        Obj response;
        try {
            auto file = o["file"].toString();
            if (!file.isEmpty()) {
                auto original = assetSize(file);
                response["width"] = original.width();
                response["height"] = original.height();
                if (o["hash"].toBool())
                    response["hash"] = digest(file);
                image = renderer.thumb(file, {104, 64});
            } else {
                auto p = Project::parse(o["project"].toObject(), QDir::current());
                QSize size(o["width"].toInt(), o["height"].toInt());
                check(!size.isEmpty() && size.width() <= 3840 && size.height() <= 3840 &&
                          qint64(size.width()) * size.height() <= 8294400,
                      "Invalid preview size");
                renderer.draftJpeg = o["draft"].toBool();
                image = renderer.frame(p, Route(p), o["frame"].toInt(), size);
            }
            check(!image.isNull(), "Image unavailable");
            response["bytes"] = double(image.sizeInBytes());
        } catch (const std::exception &e) {
            response["error"] = QString::fromUtf8(e.what());
            image = {};
        }
        if (output.write(QJsonDocument(response).toJson(QJsonDocument::Compact) + '\n') < 0)
            return 6;
        if (!image.isNull() && output.write(reinterpret_cast<const char *>(image.constBits()),
                                            image.sizeInBytes()) != image.sizeInBytes())
            return 6;
        if (!output.flush())
            return 6;
    }
    return 0;
}

class ImagePipe {
    QProcess proc;
    bool gpu = false;
    void fail() {
        proc.kill();
        proc.waitForFinished(2000);
        check(false, "Image worker stopped or timed out. Check the source and try again.");
    }

  public:
    explicit ImagePipe(bool accelerated = false) : gpu(accelerated) {}
    ~ImagePipe() {
        if (proc.state() != QProcess::NotRunning) {
            proc.closeWriteChannel();
            if (!proc.waitForFinished(1500)) {
                proc.kill();
                proc.waitForFinished(1000);
            }
        }
    }
    ImageResult query(Obj request, QSize expected) {
        if (proc.state() == QProcess::NotRunning) {
            if (gpu && qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen") {
                // Export itself uses the offscreen platform. A GL worker needs the native driver.
                auto env = QProcessEnvironment::systemEnvironment();
                env.remove("QT_QPA_PLATFORM");
                proc.setProcessEnvironment(env);
            }
            proc.start(QCoreApplication::applicationFilePath(),
                       {gpu ? "image-worker-gl" : "image-worker"});
            if (!proc.waitForStarted())
                fail();
        }
        auto bytes = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
        check(bytes.size() < 32 * 1024 * 1024, "Preview request too large");
        if (proc.write(bytes) != bytes.size())
            fail();
        while (!proc.canReadLine())
            if (!proc.waitForReadyRead(gpu ? 120000 : 30000))
                fail();
        auto result = QJsonDocument::fromJson(proc.readLine()).object();
        if (result.contains("error"))
            throw std::runtime_error(result["error"].toString().toStdString());
        QImage image(expected, QImage::Format_RGB32);
        if (image.isNull() || result["bytes"].toInt() != image.sizeInBytes())
            fail();
        qint64 pos = 0;
        while (pos < image.sizeInBytes()) {
            auto n = proc.read(reinterpret_cast<char *>(image.bits()) + pos, image.sizeInBytes() - pos);
            if (n < 0 || (!n && !proc.waitForReadyRead(30000)))
                fail();
            pos += n;
        }
        return {image, result["hash"].toString(), {result["width"].toInt(), result["height"].toInt()}};
    }
    static ImagePipe &local(bool gpu = false) {
        static QThreadStorage<ImagePipe *> cpuPipe, gpuPipe;
        auto &instance = gpu ? gpuPipe : cpuPipe;
        if (!instance.hasLocalData())
            instance.setLocalData(new ImagePipe(gpu));
        return *instance.localData();
    }
    static ImageResult thumb(QString file, bool hash = false) {
        return local().query({{"file", file}, {"hash", hash}}, {104, 64});
    }
    static QImage frame(const Project &project, int n, QSize size, bool draft = false,
                        bool gpu = false) {
        return local(gpu)
            .query({{"project", project.json()},
                    {"frame", n},
                    {"draft", draft},
                    {"width", size.width()},
                    {"height", size.height()}},
                   size)
            .image;
    }
};
} // namespace oz
