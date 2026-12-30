#pragma once
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QHash>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QSvgRenderer>
#include <functional>

namespace oz {
// Render local line art at both desktop densities. No symbol font is required.
inline QIcon glyph(const QString &name, QString color = "#cad5ef") {
    static const QHash<QString, QString> paths = {
        {"New", "M12 4v16M4 12h16"},
        {"Open", "M3 19V5h7l2 3h8v3M3 19l3-8h16l-3 8Z"},
        {"Recent", "M3 11a9 9 0 1 1 2 7M3 5v6h6M12 7v5l4 2"},
        {"Save", "M4 3h13l4 4v14H3V3h1M8 3v6h8V3M7 21v-7h10v7"},
        {"Save as", "M11 20H3V3h13l4 4v3M8 3v6h7V3M13 17l6-6 3 3-6 6-4 1Z"},
        {"Package", "M3 7l9-5 9 5v10l-9 5-9-5ZM3 7l9 5 9-5M12 12v10M8 5l9 5"},
        {"Undo", "M9 5l-6 6 6 6M3 11h11q7 0 7 8"},
        {"Redo", "M15 5l6 6-6 6M21 11H10q-7 0-7 8"},
        {"Export", "M4 14v6h16v-6M12 15V3M6 9l6-6 6 6"},
        {"Import artwork", "M3 4h12v4M3 4v16h18v-7M3 17l6-6 5 5 3-3 4 4M19 3v7M15.5 6.5h7"},
        {"Open demo", "M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z"},
        {"Branch", "M6 4v16M6 16q12 0 12-9M14 7l4-4 4 4"},
        {"Search", "M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0M15 15l6 6"},
        {"Up", "M5 15l7-7 7 7"},
        {"Down", "M5 9l7 7 7-7"},
        {"Remove", "M3 6h18M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7M14 10v7"},
        {"Reuse scene", "M8 8h13v13H8zM4 16H3V3h13v1"},
        {"Route map", "M3 6l6-3 6 3 6-3v15l-6 3-6-3-6 3zM9 3v15M15 6v15"},
        {"Check quality", "M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M8 12l3 3 6-6"},
        {"Play", "M6 3l14 9-14 9z"},
        {"Pause", "M8 4v16M16 4v16"},
        {"Edit portal", "M3 9V3h6M15 3h6v6M21 15v6h-6M9 21H3v-6M8 8h8v8H8z"},
        {"Keys", "M12 3l9 9-9 9-9-9zM12 9v6M9 12h6"},
        {"Align…", "M19 12a7 7 0 1 1-14 0 7 7 0 1 1 14 0M12 2v6M12 16v6M2 12h6M16 12h6"},
        {"Endless…", "M12 12C9 5 2 5 2 12s7 7 10 0 10-7 10 0-7 7-10 0Z"},
        {"Check loop", "M3 10q0-6 6-6h10l-3-3M19 4l-3 3M21 14q0 6-6 6H5l3 3M5 20l3-3"},
        {"Video…", "M3 5h13v14H3zM16 10l6-4v12l-6-4"},
        {"Captions", "M3 5h18v14H3zM7 10h4M14 10h3M7 14h10"},
        {"Narration", "M9 5a3 3 0 1 1 6 0v6a3 3 0 1 1-6 0zM5 11a7 7 0 0 0 14 0M12 18v4M8 22h8"},
        {"Track 2", "M3 10v4M7 6v12M12 2v20M17 6v12M21 10v4"},
        {"Slow orbit", "M22 12a10 6 0 1 1-20 0 10 6 0 1 1 20 0M16 3l4 4-5 2"},
        {"Side drift", "M2 12h20M7 7l-5 5 5 5M17 7l5 5-5 5"},
        {"Dolly through", "M3 3h18v18H3zM8 8h8v8H8zM3 3l5 5M21 21l-5-5"},
        {"Spiral out", "M12 12q0-3 3-2t1 6q-5 5-10-1t2-11q9-5 14 6"},
        {"Pure zoom", "M3 3h18v18H3zM7 12h10M12 7v10"}};
    if (!paths.contains(name))
        return {};
    QSvgRenderer svg(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path "
                             "stroke='%1' stroke-width='1.85' fill='%2' stroke-linejoin='round' "
                             "stroke-linecap='round' d='%3'/></svg>")
                         .arg(color, name == "Play" ? color : "none", paths.value(name))
                         .toUtf8());
    QIcon icon;
    for (int scale : {1, 2}) {
        QPixmap pm(16 * scale, 16 * scale);
        pm.fill(Qt::transparent);
        QPainter painter(&pm);
        svg.render(&painter);
        painter.end();
        pm.setDevicePixelRatio(scale);
        icon.addPixmap(pm);
    }
    return icon;
}

inline void cover(QPainter &p, QRect r, const QPixmap &image) {
    if (image.isNull())
        return;
    p.save();
    QPainterPath path;
    path.addRoundedRect(r, 5, 5);
    p.setClipPath(path, Qt::IntersectClip);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QRect dst(QPoint(), image.size().scaled(r.size(), Qt::KeepAspectRatioByExpanding));
    dst.moveCenter(r.center());
    p.drawPixmap(dst, image);
    p.restore();
}

class Welcome final : public QWidget {
    static QStringList artwork(const QMimeData *data) {
        static const QStringList formats{"png", "jpg", "jpeg", "webp", "svg"};
        QStringList files;
        for (auto url : data->urls()) {
            if (!url.isLocalFile() ||
                !formats.contains(QFileInfo(url.toLocalFile()).suffix().toLower()))
                return {};
            files << url.toLocalFile();
        }
        return files;
    }
    void dragEnterEvent(QDragEnterEvent *event) override {
        if (!artwork(event->mimeData()).isEmpty() &&
            event->possibleActions().testFlag(Qt::CopyAction)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        }
    }
    void dropEvent(QDropEvent *event) override {
        auto files = artwork(event->mimeData());
        if (!files.isEmpty() && importFiles) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            importFiles(files);
        }
    }

  public:
    std::function<void(QStringList)> importFiles;
    Welcome() { setAcceptDrops(true); }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#0e101b"));
        p.drawRoundedRect(rect(), 12, 12);
        p.translate(width() / 2., height() / 2.);
        QRadialGradient glow(0, -52, 270);
        glow.setColorAt(0, QColor(114, 83, 229, 85));
        glow.setColorAt(1, Qt::transparent);
        p.setBrush(glow);
        p.drawEllipse(QPointF(0, -52), 270, 270);
        if (height() < 310)
            return;
        p.translate(0, -68);
        for (int i = 0; i < 8; ++i) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(173 + 9 * i, 154 + 11 * i, 255, 85 + 21 * i), 2));
            p.drawRoundedRect(QRectF(-62, -35, 124, 70), 10, 10);
            p.rotate(9);
            p.scale(.79, .79);
        }
    }
};

class SceneCard final : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &idx) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        auto r = o.rect.adjusted(1, 3, -2, -3);
        bool selected = o.state & QStyle::State_Selected;
        bool hover = o.state & QStyle::State_MouseOver;
        p->setPen(o.state & QStyle::State_HasFocus ? QColor("#e3dcff")
                  : selected                       ? QColor("#9884ff")
                                                   : QColor("#303442"));
        p->setBrush(QColor(selected ? "#322d53" : hover ? "#272b3b" : "#1c202d"));
        p->drawRoundedRect(r, 8, 8);
        QRect box(r.x() + 7, r.y() + 7, qBound(54, r.width() * 42 / 100, 104), r.height() - 14);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor("#10131d"));
        p->drawRoundedRect(box, 5, 5);
        cover(*p, box, idx.data(Qt::DecorationRole).value<QIcon>().pixmap(104, 64));
        QRect tag(box.left() + 3, box.top() + 3, 25, 17);
        p->setBrush(QColor(9, 12, 22, 220));
        p->drawRoundedRect(tag, 4, 4);
        QFont f = o.font;
        f.setPixelSize(11);
        f.setBold(true);
        p->setFont(f);
        p->setPen(Qt::white);
        p->drawText(tag, Qt::AlignCenter, QString("%1").arg(idx.row() + 1, 2, 10, QChar('0')));
        auto text = idx.data().toString().section("    ", -1);
        auto line = [&](int y, QString s) {
            QRect area(box.right() + 10, r.center().y() + y, r.right() - box.right() - 16, 20);
            p->drawText(area, Qt::AlignLeft | Qt::AlignVCenter,
                        p->fontMetrics().elidedText(s, Qt::ElideRight, area.width()));
        };
        f.setPixelSize(13);
        p->setFont(f);
        line(-21, text);
        f.setPixelSize(11);
        f.setBold(false);
        p->setFont(f);
        p->setPen(QColor(selected ? "#d0c8ff" : "#a7b1c9"));
        line(1, idx.data(Qt::UserRole + 1).toString());
        p->restore();
    }
};
} // namespace oz
