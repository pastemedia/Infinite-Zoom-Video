#include "studio.h"
#include <archive.h>
#include <archive_entry.h>
namespace oz {
void bundle(Project p, QString file) {
    p.validate();
    QSaveFile f(file);
    check(f.open(QIODevice::WriteOnly), "Cannot open package");
    std::unique_ptr<archive, decltype(&archive_write_free)> a(archive_write_new(), archive_write_free);
    archive_write_set_format_zip(a.get());
    check(archive_write_open(
              a.get(), &f, nullptr,
              [](archive *, void *ctx, const void *b, size_t n) -> la_ssize_t {
                  return static_cast<QIODevice *>(ctx)->write(static_cast<const char *>(b), n);
              },
              nullptr) == ARCHIVE_OK,
          "ZIP unavailable");
    QSet<QString> names;
    qint64 total = 0;
    auto add = [&](QString path, QByteArray bytes) {
        if (names.contains(path))
            return;
        names.insert(path);
        total += bytes.size();
        check(total <= 2147483648LL && names.size() <= 4097, "Package too large");
        std::unique_ptr<archive_entry, decltype(&archive_entry_free)> e(archive_entry_new(),
                                                                        archive_entry_free);
        archive_entry_set_pathname(e.get(), path.toUtf8().constData());
        archive_entry_set_filetype(e.get(), AE_IFREG);
        archive_entry_set_perm(e.get(), 0600);
        archive_entry_set_size(e.get(), bytes.size());
        check(archive_write_header(a.get(), e.get()) == ARCHIVE_OK &&
                  archive_write_data(a.get(), bytes.constData(), bytes.size()) == bytes.size(),
              "ZIP write failed");
    };
    auto embed = [&](QString &path) {
        auto hash = importAsset(path).hash;
        QString name = hash + "." + QFileInfo(path).suffix().toLower();
        add(name, readFile(path, 128 << 20));
        path = name;
        return hash;
    };
    for (auto &s : p.scenes) {
        s.hash = embed(s.file);
        for (auto &l : s.overlays)
            embed(l);
    }
    for (auto *track : {&p.audio, &p.backing})
        if (!track->file.isEmpty()) {
            validateAudio(track->file);
            track->hash = digest(track->file);
            QString name = track->hash + ".wav";
            add(name, readFile(track->file, 128 << 20));
            track->file = name;
        }
    if (!p.video.file.isEmpty()) {
        auto data = readFile(p.video.file, 128 << 20);
        check(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() == p.video.hash,
              "Video changed. Choose the clip again.");
        p.video.file = p.video.hash + "." + QFileInfo(p.video.file).suffix().toLower();
        add(p.video.file, data);
    }
    auto json = QJsonDocument(p.json()).toJson(QJsonDocument::Compact);
    check(json.size() <= 16777216, "Project too large");
    add("project.json", json);
    check(archive_write_close(a.get()) == ARCHIVE_OK && f.commit(), "Cannot commit package");
}
void unpack(QString file, QString dir) {
    dir = QFileInfo(dir).absoluteFilePath();
    check(!QFileInfo::exists(dir), "Choose a new project folder");
    QTemporaryDir temp(dir + ".XXXXXX");
    check(temp.isValid(), "Cannot create staging directory");
    std::unique_ptr<archive, decltype(&archive_read_free)> a(archive_read_new(), archive_read_free);
    archive_read_support_format_zip(a.get());
    check(archive_read_open_filename_w(a.get(), file.toStdWString().c_str(), 65536) == ARCHIVE_OK,
          "Invalid ZIP");
    qint64 total = 0;
    QSet<QString> allowed;
    archive_entry *e = nullptr;
    int rc;
    while ((rc = archive_read_next_header(a.get(), &e)) == ARCHIVE_OK) {
        QString name = QString::fromUtf8(archive_entry_pathname(e));
        auto size = archive_entry_size(e);
        check(archive_entry_filetype(e) == AE_IFREG && !archive_entry_symlink(e) &&
                  !archive_entry_hardlink(e) && size > 0 && size <= (128 << 20) &&
                  allowed.size() <= 4096 &&
                  (name == "project.json" ||
                   QRegularExpression("^[0-9a-f]{64}[.](png|jpe?g|svg|webp|wav|mp4|webm)\\z")
                       .match(name)
                       .hasMatch()),
              "Unsafe archive entry");
        total += size;
        QString path = temp.filePath(name);
        check(!allowed.contains(path) && total <= 2147483648LL, "Duplicate entry or archive too large");
        allowed.insert(path);
        QByteArray b(size, Qt::Uninitialized);
        char end;
        check(archive_read_data(a.get(), b.data(), size) == size &&
                  archive_read_data(a.get(), &end, 1) == 0,
              "Bad archive data");
        writeFile(path, b);
        if (name != "project.json")
            check(name.startsWith(digest(path)), "Corrupt asset");
    }
    check(rc == ARCHIVE_EOF, "Corrupt ZIP");
    auto p = Project::read(temp.path());
    for (auto &s : p.scenes)
        for (auto &l : QStringList{s.file} + s.overlays)
            check(allowed.contains(l) && !l.endsWith(".json"), "External package reference");
    for (auto *track : {&p.audio, &p.backing})
        if (!track->file.isEmpty())
            check(allowed.contains(track->file) && track->file.endsWith(".wav"),
                  "External audio reference");
    if (!p.video.file.isEmpty())
        check(allowed.contains(p.video.file) &&
                  QFileInfo(p.video.file).completeBaseName() == p.video.hash,
              "External or mismatched video");
    check(QDir().rename(temp.path(), dir), "Cannot install project");
    temp.setAutoRemove(false);
}
} // namespace oz
