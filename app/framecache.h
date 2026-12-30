#pragma once
#include "core/studio.h"

namespace oz {
// Owned by the UI thread. The editor resets the cache on project edits.
// A frame only depends on the visible branch and bounded visible descendants.
class FrameCache {
    struct Source {
        QString path;
        qint64 bytes, modified;
        bool current() const {
            QFileInfo file(path);
            if (!file.isFile())
                return bytes < 0;
            return file.size() == bytes && file.lastModified().toMSecsSinceEpoch() == modified;
        }
    };

  public:
    struct Entry {
        QImage image;
        QList<Source> sources;
        bool current() const {
            return std::all_of(sources.cbegin(), sources.cend(),
                               [](const Source &s) { return s.current(); });
        }
    };
    static Entry dependencies(const Project &project, int frame) {
        Entry result;
        QSet<QString> seen;
        auto remember = [&](const QString &path) {
            if (seen.contains(path))
                return;
            seen.insert(path);
            QFileInfo file(path);
            result.sources.append(Source{path, file.isFile() ? file.size() : -1,
                                         file.lastModified().toMSecsSinceEpoch()});
        };
        for (const auto &v : project.clips)
            if (v.active(frame))
                remember(v.file);
        auto artwork = [&](const Scene &scene) {
            remember(scene.file);
            for (const auto &path : scene.overlays)
                remember(path);
        };
        auto visit = [&](const Route &route) {
            // Include both sides of a scene boundary during the shutter interval.
            QSet<int> starts;
            int samples = project.shutter ? 4 : 1;
            for (int i = 0; i < samples; i++) {
                double time = frame + ((i + .5) / samples - .5) * project.shutter / 360.;
                if (time < 0 && route.mode == "Loop")
                    time += project.count();
                int start = route.at(qMax(0., time)).index;
                if (starts.contains(start))
                    continue;
                starts.insert(start);
                for (int depth = 0; depth < route.steps.size(); depth++) {
                    int index = (start + depth) % route.steps.size();
                    const auto &step = route.steps.at(index);
                    artwork(project.scenes.constFind(step.scene).value());
                    for (const auto &port : step.portals)
                        artwork(project.scenes.constFind(port.scene).value());
                    if ((index + 1 == route.steps.size() && route.mode != "Loop") ||
                        (depth && step.transition == "Dissolve"))
                        break;
                }
            }
        };
        visit(Route(project));
        if (!project.secondRoute.isEmpty() && project.secondRoute != project.active) {
            auto other = project;
            other.active = project.secondRoute;
            visit(Route(other));
        }
        return result;
    }
    explicit FrameCache(int mib = 96) : frames(mib * 1024) {}
    void clear() { frames.clear(); }
    int count() const { return int(frames.size()); }
    int kib() const { return int(frames.totalCost()); }
    void insert(int frame, Entry entry) {
        if (entry.image.isNull())
            return;
        auto cost = (entry.image.sizeInBytes() + 1023) / 1024;
        frames.insert(frame, new Entry(std::move(entry)), cost);
    }
    bool contains(int frame, QSize size) const {
        const auto *entry = frames.object(frame);
        return entry && entry->image.size() == size;
    }
    QImage lookup(int frame, QSize size) {
        auto entry = frames.object(frame);
        if (!entry || entry->image.size() != size)
            return {};
        if (!entry->current()) {
            frames.remove(frame);
            return {};
        }
        return entry->image;
    }

  private:
    QCache<int, Entry> frames;
};
} // namespace oz
