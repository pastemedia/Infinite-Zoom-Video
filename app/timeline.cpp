#include "timeline.h"
#include "visuals.h"

namespace oz {

int Ribbon::lane(double y) const { return y < videoTop ? -1 : int(y - videoTop) / laneHeight; }

QString Ribbon::dropped(const QMimeData *data) {
    auto urls = data->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile())
        return {};
    auto file = urls.first().toLocalFile();
    return file.endsWith(".mp4", Qt::CaseInsensitive) || file.endsWith(".webm", Qt::CaseInsensitive)
               ? file
               : QString();
}

void Ribbon::dragEnterEvent(QDragEnterEvent *e) {
    if (!ends.isEmpty() && clips.size() < VideoLayer::limit && !dropped(e->mimeData()).isEmpty()) {
        e->setDropAction(Qt::CopyAction);
        e->accept();
    }
}

void Ribbon::dropEvent(QDropEvent *e) {
    auto file = dropped(e->mimeData());
    if (file.isEmpty() || !addClip || ends.empty() || clips.size() >= VideoLayer::limit)
        return;
    e->setDropAction(Qt::CopyAction);
    e->accept();
    addClip(file, qBound(0, qRound(e->position().x() * total / qMax(1, width())), total - 1));
}

void Ribbon::mouseDoubleClickEvent(QMouseEvent *e) {
    int i = lane(e->position().y());
    if (i >= 0 && i < clips.size() && editClip) {
        drag = -1;
        videoDrag = false;
        editClip(i);
    }
}

Ribbon::Ribbon() {
    setAcceptDrops(true);
    setFixedHeight(60);
    setAccessibleName("Route timing and media tracks");
    setToolTip("Drop an MP4 or WebM here. Double-click a video lane to edit. Drag clips and "
               "captions to move. Drag either end to trim. Hold Shift to snap to a "
               "scene boundary or playhead. Drag gold tabs for transitions. Click a strip to "
               "position a layer. Drag green diamonds to retime keys.");
}

void Ribbon::mousePressEvent(QMouseEvent *e) {
    videoDrag = false;
    movingKey = -1;
    int i = lane(e->position().y());
    if (e->button() == Qt::LeftButton && i >= 0 && i < clips.size()) {
        const auto &v = clips[i];
        double x = e->position().x(), a = double(v.first) * width() / total,
               b = double(v.last) * width() / total;
        if (e->position().y() - videoTop - i * laneHeight >= laneHeight - 10) {
            double nearest = 6;
            for (int j = 0; j < v.motion.size(); ++j) {
                double px = (v.first + (v.last - v.first - 1) * v.motion[j].percent / 100.) *
                            width() / total;
                if (qAbs(px - x) < nearest) {
                    movingKey = j;
                    nearest = qAbs(px - x);
                }
            }
            if (movingKey >= 0) {
                drag = i;
                videoDrag = true;
                return;
            }
        }
        if (x >= a - 2 && x <= b + 2) {
            drag = i;
            videoDrag = true;
            original = {double(v.first) / total, double(v.last) / total};
            anchor = qRound(x);
            double grip = qMin(7., (b - a) / 3);
            handle = x <= a + grip ? -1 : x >= b - grip ? 1 : 0;
            double fade = double(v.transitionFrames) * width() / total;
            if (fade > 0 && e->position().y() - videoTop - i * laneHeight < 9) {
                if (qAbs(x - a - fade) <= 5)
                    handle = -2;
                else if (qAbs(x - b + fade) <= 5)
                    handle = 2;
            }
            return;
        }
    }
    if (e->button() == Qt::LeftButton && e->position().y() >= 41 && e->position().y() <= 51) {
        double x = e->position().x();
        for (int i = int(titles.size()) - 1; i >= 0; --i) {
            auto [left, right] = titles[i];
            double a = left * width(), b = right * width();
            if (x < a - 2 || x > b + 2)
                continue;
            drag = i;
            original = titles[i];
            anchor = qRound(x);
            double grip = qMin(6., (b - a) / 3);
            handle = x <= a + grip ? -1 : x >= b - grip ? 1 : 0;
            return;
        }
    }
    if (!ends.empty())
        seek(int(e->position().x()));
}

void Ribbon::mouseMoveEvent(QMouseEvent *e) {
    if (drag >= 0 && drag < (videoDrag ? clips.size() : titles.size())) {
        if (videoDrag && movingKey >= 0) {
            auto &v = clips[drag];
            auto &keys = v.motion;
            if (v.last - v.first > 1) {
                int t = qRound(100 * (e->position().x() * total / width() - v.first) /
                               (v.last - v.first - 1));
                keys[movingKey].percent =
                    qBound(movingKey ? keys[movingKey - 1].percent + 1 : 1, t,
                           movingKey + 1 < keys.size() ? keys[movingKey + 1].percent - 1 : 100);
                setToolTip(QString("Key %1%").arg(keys[movingKey].percent));
                update();
            }
            return;
        }
        int first = qRound(original.first * total), last = qRound(original.second * total);
        if (videoDrag && qAbs(handle) == 2) {
            int cursor = qRound(e->position().x() * total / qMax(1, width()));
            auto &clip = clips[drag];
            clip.transitionFrames =
                qBound(1, handle < 0 ? cursor - first : last - cursor, (last - first) / 2);
            setToolTip(QString("%1 · %2 frames").arg(clip.effect).arg(clip.transitionFrames));
            update();
            return;
        }
        int delta = qRound((e->position().x() - anchor) * total / qMax(1, width()));
        if (e->modifiers() & Qt::ShiftModifier) {
            int edge = handle > 0 ? last : first;
            int target = edge + delta;
            int snap = qRound(pos * total);
            for (double end : ends)
                if (qAbs(qRound(end * total) - target) < qAbs(snap - target))
                    snap = qRound(end * total);
            if (qAbs(target) * double(width()) / total < 10)
                snap = 0;
            if (qAbs(snap - target) * double(width()) / total <= 10)
                delta = snap - edge;
        }
        if (handle < 0)
            first = qBound(0, first + delta, last - 1);
        else if (handle > 0)
            last = qBound(first + 1, last + delta, total);
        else {
            delta = qBound(-first, delta, total - last);
            first += delta;
            last += delta;
        }
        if (videoDrag) {
            clips[drag].first = first;
            clips[drag].last = last;
        } else
            titles[drag] = {double(first) / total, double(last) / total};
        setToolTip(QString("Frames %1–%2").arg(first).arg(last - 1));
        update();
        return;
    }
    if (e->buttons() & Qt::LeftButton && !ends.empty())
        seek(int(e->position().x()));
}

void Ribbon::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton || drag < 0)
        return;
    int i = drag;
    drag = -1;
    if (videoDrag) {
        videoDrag = false;
        if (i < clips.size() && moveClip) {
            if (movingKey >= 0) {
                int j = movingKey;
                movingKey = -1;
                retimeKey(i, j, clips[i].motion[j].percent);
                return;
            }
            if (qAbs(handle) == 2 && transition) {
                transition(i, clips[i].transitionFrames);
                update();
                return;
            }
            int first = clips[i].first, last = clips[i].last;
            if (first != qRound(original.first * total) || last != qRound(original.second * total))
                moveClip(i, first, last, handle);
            else if (!handle)
                selectLayer(i, -1);
        }
    } else if (i < titles.size() && titles[i] != original && retime)
        retime(i, qRound(titles[i].first * total), qRound(titles[i].second * total));
    update();
}

void Ribbon::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    int left = 0;
    for (int i = 0; i < ends.size(); i++) {
        int right = qRound(width() * ends[i]);
        QRect rect(left + 1, 4, right - left - 2, 36);
        if (rect.width() > 1) {
            p.setPen(Qt::NoPen);
            bool active = pos * width() >= left && pos * width() < right;
            p.setBrush(QColor(active ? "#493d81" : i % 2 ? "#293348" : "#2e2d44"));
            p.drawRoundedRect(rect, 5, 5);
            auto item = scenes ? scenes->item(sceneRows.value(i, -1)) : nullptr;
            auto area = rect.adjusted(6, 0, -6, 0);
            if (item && rect.width() >= 135 && !item->icon().isNull()) {
                cover(p, QRect(rect.x() + 3, rect.y() + 3, 54, 30), item->icon().pixmap(104, 64));
                area.setLeft(rect.left() + 64);
            }
            p.setPen(QColor("#e6e9ff"));
            auto text = labels[i];
            if (item && area.width() > 145)
                text = item->text() + "   ·   " + text.section("·", -1).trimmed();
            p.drawText(area, Qt::AlignCenter,
                       fontMetrics().elidedText(text, Qt::ElideRight, area.width()));
        }
        left = right;
    }
    p.setPen(Qt::NoPen);
    for (auto m : markers) {
        p.setBrush(QColor("#ffbf70"));
        double x = width() * m;
        p.drawPolygon(QPolygonF{{x - 5, 34}, {x, 29}, {x + 5, 34}, {x, 39}});
    }
    for (int i = 0; i < titles.size(); ++i) {
        auto c = titles[i];
        double x = c.first * width(), w = (c.second - c.first) * width();
        p.fillRect(QRectF(x, 42, qMax(1., w), 9), QColor(i == drag ? "#ffbd70" : "#a98ce5"));
        if (w >= 10)
            for (double edge : {x + 1, x + w - 3})
                p.fillRect(QRectF(edge, 43, 2, 7), QColor("#ede4ff"));
    }
    if (narration) {
        p.setRenderHint(QPainter::Antialiasing, false);
        p.fillRect(0, 52, width(), 38, QColor("#101921"));
        p.fillRect(0, 71, width(), 1, QColor("#2e4a50"));
        for (int x = 0; x < width(); ++x) {
            int lo = x * Narration::bins / width(), hi = (x + 1) * Narration::bins / width();
            float peak = 0;
            for (int i = lo; i < qMax(lo + 1, hi); i++)
                peak = qMax(peak, narration->peaks[i]);
            if (peak > 0) {
                int h = qMax(1, qRound(17 * qMin(1.f, peak)));
                p.fillRect(x, 71 - h, 1, 2 * h + 1,
                           peak > 1 ? QColor("#ff806f") : QColor("#64e1c0"));
            }
        }
        int cue = int(width() * narration->start / narration->length);
        p.fillRect(cue, 52, 2, 38, QColor("#95d4f5"));
        if (narration->second)
            p.fillRect(int(width() * narration->second->start / narration->length), 52, 2, 38,
                       QColor("#ff9f80"));
    }
    int bottom = videoTop;
    for (int i = 0; i < clips.size(); ++i) {
        const auto &video = clips[i];
        p.fillRect(0, bottom, width(), laneHeight - 2, QColor("#111923"));
        QRect band(qRound(double(video.first) * width() / total), bottom,
                   qMax(1, qRound(double(video.last - video.first) * width() / total)),
                   laneHeight - 2);
        p.fillRect(band, QColor(videoDrag && drag == i ? "#bd763c"
                                : i % 2                ? "#415990"
                                                       : "#235e82"));
        if (band.width() > 12) {
            int fade =
                qMin(band.width() / 2, qRound(double(video.transitionFrames) * width() / total));
            p.fillRect(band.left(), bottom, fade, laneHeight - 2, QColor(255, 255, 255, 40));
            p.fillRect(band.right() - fade + 1, bottom, fade, laneHeight - 2,
                       QColor(255, 255, 255, 40));
            for (int edge : {band.left() + 1, band.right() - 2})
                p.fillRect(edge, bottom + 3, 2, 12, QColor("#b6eaff"));
        }
        int inset = 5;
        if (band.width() > 85 && !posters.value(i).isNull()) {
            auto img = posters.at(i);
            QRect dest(band.left() + 5, bottom + 1, 32, 16);
            p.fillRect(dest, QColor("#111923"));
            auto sz = img.size().scaled(dest.size(), Qt::KeepAspectRatio);
            QRect thumb(QPoint(), sz);
            thumb.moveCenter(dest.center());
            p.drawImage(thumb, img);
            inset = 42;
        }
        p.setPen(QColor("#d5f0ff"));
        p.drawText(
            band.adjusted(inset, 0, -3, 0), Qt::AlignVCenter,
            fontMetrics().elidedText(QString("V%1   %2   %3")
                                         .arg(i + 1)
                                         .arg(video.effect, QFileInfo(video.file).fileName()),
                                     Qt::ElideMiddle, qMax(0, band.width() - inset - 5)));
        if (video.transitionFrames) {
            int fade = qRound(double(video.transitionFrames) * width() / total);
            for (int x : {band.left() + fade, band.right() + 1 - fade})
                p.fillRect(x - 3, bottom, 6, 7, QColor("#ffbd70"));
        }
        auto marker = [&](int t, int y, QColor color) {
            double x = (video.first + (video.last - video.first - 1) * t / 100.) * width() / total;
            p.fillRect(QRectF(x - 1.5, bottom + y, 3, 5), color);
        };
        for (const auto &m : video.style.extraMasks) {
            for (int t : m.maskKeys.keys())
                marker(t, 1, QColor("#ff92df"));
            for (int t : m.opacityKeys.keys())
                marker(t, 4, QColor("#ffdb69"));
            for (int t : m.featherKeys.keys())
                marker(t, 7, QColor("#9dcaff"));
        }
        for (int t : video.style.maskKeys.keys())
            marker(t, 1, QColor("#ff92df"));
        for (int t : video.style.opacityKeys.keys())
            marker(t, 4, QColor("#ffdb69"));
        for (int t : video.style.featherKeys.keys())
            marker(t, 7, QColor("#9dcaff"));
        for (auto k : video.motion) {
            double x =
                (video.first + (video.last - video.first - 1) * k.percent / 100.) * width() / total;
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#6fffd2"));
            p.drawPolygon(QPolygonF{{x - 4, bottom + laneHeight - 5.},
                                    {x, bottom + laneHeight - 9.},
                                    {x + 4, bottom + laneHeight - 5.},
                                    {x, bottom + laneHeight - 1.}});
            p.restore();
        }
        bottom += laneHeight;
    }
    p.setPen(QColor("#aab9ce"));
    int skip = qMax(1, int(std::ceil(84. * total / (fps * qMax(1, width())))));
    for (int t = 0; t * fps < total; t += skip) {
        int at = qRound(double(t * fps) * width() / total);
        p.drawLine(at, bottom + 2, at, bottom + 8);
        p.drawText(at + 4, bottom + 14,
                   QString("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0')));
    }
    p.setPen(QPen(QColor("#ffbd70"), 2));
    int x = int(width() * pos);
    p.drawLine(x, 0, x, height());
}

} // namespace oz
