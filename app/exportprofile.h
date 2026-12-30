#pragma once
#include "core/studio.h"

namespace oz {
struct ExportProfile {
    QString suffix;
    QSize size;
    static QStringList names() {
        return {"1080p-webm", "720p-webm",    "2160p-webm", "1080p-mp4",
                "720p-mp4",   "png-sequence", "2160p-mp4"};
    }
    static ExportProfile resolve(const QString &name, QSize size) {
        check(names().contains(name), "Unsupported preset");
        if (name == "png-sequence")
            return {{}, size};
        int side = name.startsWith("720p-") ? 1280 : name.startsWith("2160p-") ? 3840 : 1920;
        size.scale(side, side, Qt::KeepAspectRatio);
        if (qint64(size.width()) * size.height() > 8294400)
            size.scale(2880, 2880, Qt::KeepAspectRatio);
        size.setWidth(size.width() & ~1);
        size.setHeight(size.height() & ~1);
        return {name.endsWith("-mp4") ? ".mp4" : ".webm", size};
    }
};
} // namespace oz
