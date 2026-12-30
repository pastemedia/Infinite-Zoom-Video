#pragma once
#include "studio.h"

namespace oz::history {
// Legacy numeric names can be opened but are never owned by the retention policy.
inline QFileInfoList list(const QDir &dir, bool recoveryOnly = false, bool legacy = true) {
    static const QRegularExpression owned("^omega-(auto|save)-[0-9]{13}-[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-"
                                          "f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\\.json$");
    static const QRegularExpression old("^[0-9]{13}\\.json$");
    QFileInfoList result;
    const auto files = dir.entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Time);
    for (const auto &entry : files) {
        auto name = entry.fileName();
        auto match = owned.match(name);
        if ((match.hasMatch() && (!recoveryOnly || match.captured(1) == "auto")) ||
            (legacy && old.match(name).hasMatch()))
            result.append(entry);
    }
    return result;
}
inline QString store(const QDir &dir, const Project &project, bool automatic) {
    check(dir.mkpath("."), "Cannot create project history");
    auto bytes = QJsonDocument(project.json(dir.absolutePath())).toJson(QJsonDocument::Compact);
    check(bytes.size() <= 16777216, "Snapshot exceeds the project size limit");
    auto existing = list(dir, false, false);
    const QString prefix = automatic ? "omega-auto-" : "omega-save-";
    if (!existing.empty()) {
        const auto &latest = existing.first();
        if (latest.fileName().startsWith(prefix) && latest.size() == bytes.size() &&
            (!automatic || !QFileInfo::exists(dir.filePath("../project.json")) ||
             latest.lastModified() > QFileInfo(dir.filePath("../project.json")).lastModified())) {
            QFile file(latest.absoluteFilePath());
            if (file.open(QIODevice::ReadOnly) && file.read(bytes.size()) == bytes)
                return latest.absoluteFilePath();
        }
    }
    auto path = dir.filePath(prefix + QString::number(QDateTime::currentMSecsSinceEpoch()) + "-" +
                             uuid() + ".json");
    writeFile(path, bytes);
    // Prune only after a successful atomic write. Never unlink the new snapshot on timestamp ties.
    while (existing.size() >= 30)
        QFile::remove(existing.takeLast().absoluteFilePath());
    return path;
}
} // namespace oz::history
