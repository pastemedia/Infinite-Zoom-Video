#include "perspective.h"
#include "alignreview.h"
#include "controls.h"
#include <QCheckBox>
#include <QMouseEvent>
namespace oz {
class PointBoard final : public QWidget {
    QImage image;
    int active = -1;
    QRectF bounds() const {
        QSize s = image.size().scaled(size() - QSize(32, 32), Qt::KeepAspectRatio);
        return QRectF(QPointF((width() - s.width()) * .5, (height() - s.height()) * .5), s);
    }
    QPointF pixel(QPointF pt) const {
        auto b = bounds();
        return b.topLeft() + QPointF(pt.x() * b.width(), pt.y() * b.height());
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#10161e"));
        p.drawImage(bounds(), image);
        if (!heat.isNull()) {
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(bounds(), heat);
        }
        p.setPen(QPen(QColor("#10161e"), 1));
        p.setBrush(QColor("#74fff0"));
        for (auto point : features)
            p.drawEllipse(pixel(point), 3, 3);
        p.setBrush(Qt::NoBrush);
        QPolygonF poly;
        for (auto pt : pins)
            poly << pixel(pt);
        p.setPen(QPen(Qt::black, 3));
        p.drawPolygon(poly);
        p.setPen(QPen(Qt::white, 1));
        p.drawPolygon(poly);
        const QColor colors[] = {"#61ecda", "#ffc567", "#ff96b1", "#a9bcff"};
        p.setPen(QPen(QColor("#10161e"), 2));
        for (int i = 0; i < 4; i++) {
            p.setBrush(colors[i]);
            p.drawEllipse(poly[i], 11, 11);
            p.drawText(QRectF(poly[i] - QPointF(11, 11), QSizeF(22, 22)), Qt::AlignCenter,
                       QString::number(i + 1));
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton)
            return;
        double best = 16;
        for (int i = 0; i < 4; i++) {
            auto d = QLineF(pixel(pins[i]), e->position()).length();
            if (d < best) {
                active = i;
                best = d;
            }
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (active < 0)
            return;
        auto b = bounds();
        auto v = e->position() - b.topLeft();
        pins[active] = {qBound(0., v.x() / b.width(), 1.), qBound(0., v.y() / b.height(), 1.)};
        update();
        changed();
    }
    void mouseReleaseEvent(QMouseEvent *) override { active = -1; }

  public:
    PointBoard(QImage im, QPolygonF points) : image(im), pins(points) {
        setMinimumSize(320, 200);
        setCursor(Qt::CrossCursor);
    }
    QPolygonF pins, features;
    QImage heat;
    std::function<void()> changed;
};
std::optional<Step> reviewPerspective(QWidget *owner, Project p, int index,
                                      const PortalPair &pair, const QString &shot) {
    const auto before = p.steps().at(index);
    Step draft = before;
    const QPolygonF unit{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    QDialog dialog(owner);
    dialog.setWindowTitle("Perspective and edge colors");
    auto layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel("Drag the parent corners to frame the child, or match numbered "
                                 "landmarks on both images clockwise."));
    auto grid = new QGridLayout;
    grid->setRowStretch(1, 1);
    layout->addLayout(grid, 1);
    auto parent = new PointBoard(pair.parent, corners(before)),
         child = new PointBoard(pair.child, unit);
    grid->addWidget(new QLabel("PARENT    /    Destination"), 0, 0);
    grid->addWidget(new QLabel("CHILD    /    Source"), 0, 1);
    grid->addWidget(parent, 1, 0);
    grid->addWidget(child, 1, 1);
    const auto &fit = pair.registration;
    auto detection = new QHBoxLayout;
    layout->addLayout(detection);
    auto suggest = new QPushButton("Fit matched points");
    suggest->setEnabled(!fit.quad.isEmpty());
    auto dots = new QCheckBox("Show points");
    dots->setEnabled(suggest->isEnabled());
    auto heat = new QCheckBox("Edge map");
    detection->addWidget(suggest);
    detection->addWidget(new QLabel(fit.quad.isEmpty()
                                        ? fit.reason
                                        : QString("%1 matches   •   %2 px mean error on 384 grid")
                                              .arg(fit.child.size())
                                              .arg(fit.error, 0, 'f', 2)),
                         1);
    detection->addWidget(dots);
    detection->addWidget(heat);
    auto row = new QHBoxLayout;
    layout->addLayout(row);
    auto match = new QCheckBox("Match edge colors");
    auto strength = new QSlider(Qt::Horizontal);
    strength->setRange(0, 100);
    strength->setValue(100);
    auto amount = new QLabel;
    auto reset = new QPushButton("Use rectangle"), restore = new QPushButton("Restore");
    for (QWidget *w : QList<QWidget *>{match, strength, amount, reset, restore})
        row->addWidget(w);
    auto status = new QLabel;
    status->setWordWrap(true);
    layout->addWidget(status);
    auto preview = new QLabel("Preview the transition");
    preview->setAlignment(Qt::AlignCenter);
    preview->setFixedSize(320, 180);
    preview->setStyleSheet("background:#10161e;");
    auto lower = new QHBoxLayout;
    layout->addLayout(lower);
    lower->addWidget(preview);
    auto actions = new QVBoxLayout;
    lower->addLayout(actions, 1);
    auto time = new QSlider(Qt::Horizontal);
    time->setRange(0, 100);
    auto render = new QPushButton;
    actions->addWidget(time);
    actions->addWidget(render);
    auto metric = new QLabel;
    metric->setWordWrap(true);
    metric->setMinimumHeight(54);
    metric->setTextFormat(Qt::RichText);
    actions->addWidget(metric);
    actions->addStretch();
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    actions->addWidget(buttons);
    bool moved = false, retain = true;
    auto refresh = [&] {
        preview->setText("Preview the transition");
        render->setText(QString("Preview at %1%").arg(time->value()));
        strength->setEnabled(match->isChecked());
        amount->setText(QString("%1%").arg(strength->value()));
        child->heat = {};
        metric->clear();
        bool valid = false;
        try {
            if (moved)
                draft.quad = solvePortal(child->pins, parent->pins);
            draft.seam = {};
            if (match->isChecked()) {
                draft.seam = retain ? before.seam : seamCorrection(pair.parent, pair.child, draft);
                for (auto &v : draft.seam)
                    v *= strength->value() / 100.;
            }
            status->setText(QString("%1   •   RGB correction in stops    %2    %3    %4")
                                .arg(draft.quad.isEmpty() ? "Rectangle" : "Perspective")
                                .arg(draft.seam[0], 0, 'f', 2)
                                .arg(draft.seam[1], 0, 'f', 2)
                                .arg(draft.seam[2], 0, 'f', 2));
            auto report = edgeReport(pair.parent, pair.child, draft);
            if (heat->isChecked())
                child->heat = report.heat;
            metric->setText(report.count
                                ? QString("Mean edge difference (0–255)    %1 → %2%3")
                                      .arg(report.before, 0, 'f', 1)
                                      .arg(report.after, 0, 'f', 1)
                                      .arg(heat->isChecked()
                                               ? "<br><span style='color:#54decb'>Low &lt;12</span>   "
                                                 "·   <span style='color:#ffbf62'>Medium 12 to &lt;32</span>  "
                                                 " ·   <span style='color:#ff758b'>High ≥32</span>"
                                               : "")
                                : QString("No edge samples in the current mask."));
            valid = true;
        } catch (const std::exception &e) {
            status->setText(e.what());
        }
        child->update();
        render->setEnabled(valid);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(valid);
    };
    parent->changed = child->changed = [&] {
        moved = true;
        retain = false;
        refresh();
    };
    auto init = [&](bool rectangle) {
        draft = before;
        if (rectangle) {
            draft.quad.clear();
            draft.seam = {};
        }
        moved = false;
        retain = true;
        parent->pins = corners(draft);
        child->pins = unit;
        parent->update();
        child->update();
        match->setChecked(draft.seam != std::array<double, 3>{});
        strength->setValue(100);
        refresh();
    };
    QObject::connect(heat, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(dots, &QCheckBox::toggled, &dialog, [&](bool on) {
        child->features = on ? fit.child : QPolygonF{};
        parent->features = on ? fit.parent : QPolygonF{};
        child->update();
        parent->update();
    });
    QObject::connect(suggest, &QPushButton::clicked, &dialog, [&] {
        parent->pins = fit.quad;
        child->pins = unit;
        parent->update();
        dots->setChecked(true);
        parent->changed();
    });
    QObject::connect(reset, &QPushButton::clicked, &dialog, [&] { init(true); });
    QObject::connect(restore, &QPushButton::clicked, &dialog, [&] { init(false); });
    QObject::connect(match, &QCheckBox::clicked, &dialog, [&] {
        retain = false;
        refresh();
    });
    for (auto slider : {strength, time})
        QObject::connect(slider, &QSlider::valueChanged, &dialog, refresh);
    QObject::connect(render, &QPushButton::clicked, &dialog, [&] {
        try {
            Project test = p;
            test.mode = "Forward";
            test.captions.clear();
            auto start = draft, next = test.steps().at((index + 1) % test.steps().size());
            start.hold = next.hold = 0;
            test.steps() = {start, next};
            auto size = QSize(p.w, p.h).scaled(preview->size(), Qt::KeepAspectRatio);
            preview->setPixmap(QPixmap::fromImage(
                ImagePipe::frame(test, (test.count() - 1) * time->value() / 100, size)));
        } catch (const std::exception &e) {
            status->setText(e.what());
            buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
        }
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    init(false);
    dialog.resize(940, 660);
    if (!shot.isEmpty())
        QTimer::singleShot(100, &dialog, [&] {
            heat->setChecked(true);
            if (before.quad.isEmpty()) {
                if (!suggest->isEnabled()) {
                    qWarning() << fit.reason;
                    dialog.reject();
                    return;
                }
                suggest->click();
            } else {
                parent->pins[0] += QPointF(.005, .005);
                parent->changed();
                if (match->isChecked())
                    match->click();
                match->click();
                strength->setValue(90);
            }
            if (child->heat.isNull()) {
                dialog.reject();
                return;
            }
            render->click();
            dialog.layout()->activate();
            if (!preview->pixmap().isNull() && !QFileInfo::exists(shot) && dialog.grab().save(shot))
                dialog.accept();
            else
                dialog.reject();
        });
    if (dialog.exec() == QDialog::Accepted)
        return draft;
    return {};
}
} // namespace oz
