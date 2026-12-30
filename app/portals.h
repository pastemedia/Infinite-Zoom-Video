#pragma once
#include "controls.h"
#include "core/automation.h"
#include <QComboBox>
#include <QListWidget>
#include <QMessageBox>
namespace oz {
inline bool portalEditor(QWidget *parent, Project &draft, int i) {
    QDialog d(parent);
    d.setWindowTitle("Portal destinations");
    auto root = new QVBoxLayout(&d);
    root->addWidget(new QLabel(
        "Add a view into another scene. Follow creates a branch and keeps the original route."));
    auto preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    root->addWidget(preview);
    auto bar = new QHBoxLayout;
    root->addLayout(bar);
    auto list = new QListWidget;
    list->setMaximumHeight(115);
    bar->addWidget(list);
    auto form = new QFormLayout;
    bar->addLayout(form);
    auto target = new QComboBox;
    form->addRow("Destination", target);
    for (auto &scene : draft.scenes)
        target->addItem(QFileInfo(scene.file).fileName(), scene.id);
    QList<QDoubleSpinBox *> fields;
    for (auto title : {"Left %", "Top %", "Size %"}) {
        auto box = new QDoubleSpinBox;
        box->setRange(0, 100);
        form->addRow(title, box);
        fields << box;
    }
    fields[2]->setRange(.5, 95);
    auto commands = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto add = commands->addButton("Add portal", QDialogButtonBox::ActionRole);
    auto remove = commands->addButton("Remove", QDialogButtonBox::ActionRole);
    auto follow = commands->addButton("Follow on branch", QDialogButtonBox::ActionRole);
    root->addWidget(commands);
    auto &ports = draft.steps()[i].portals;
    bool busy = false;
    auto show = [&] {
        try {
            auto p = draft;
            p.routes[p.active] = {draft.routes.value(draft.active).at(i)};
            p.mode = "Forward";
            p.steps()[0].hold = 0;
            p.clips.clear();
            p.captions.clear();
            p.shutter = 0;
            auto size = QSize(p.w, p.h).scaled(630, 335, Qt::KeepAspectRatio);
            auto pic = ImagePipe::frame(p, 0, size, true);
            QPainter q(&pic);
            q.setPen(QPen(QColor("#65e2d2"), 2, Qt::DashLine));
            q.drawPolygon(placement(p.steps()[0], size).map(QPolygonF(QRectF(QPointF(), size))));
            if (list->currentRow() >= 0) {
                auto v = ports[list->currentRow()];
                q.setPen(QPen(QColor("#ffd575"), 2));
                q.drawRect(QRectF(v.x * size.width(), v.y * size.height(), v.r * size.width(),
                                  v.r * size.height()));
            }
            q.end();
            preview->setPixmap(QPixmap::fromImage(pic));
        } catch (const std::exception &e) {
            preview->setText(e.what());
        }
    };
    auto select = [&](int n) {
        busy = true;
        remove->setEnabled(n >= 0);
        follow->setEnabled(n >= 0);
        add->setEnabled(ports.size() < 8);
        if (n >= 0) {
            auto v = ports[n];
            target->setCurrentIndex(target->findData(v.scene));
            fields[0]->setValue(100 * v.x);
            fields[1]->setValue(100 * v.y);
            fields[2]->setValue(100 * v.r);
        }
        busy = false;
        show();
    };
    auto refill = [&](int n) {
        QSignalBlocker block(list);
        list->clear();
        for (auto &v : ports)
            list->addItem(QFileInfo(draft.scenes.value(v.scene).file).fileName());
        list->setCurrentRow(n);
        select(n);
    };
    auto edit = [&] {
        int n = list->currentRow();
        if (busy || n < 0)
            return;
        auto &v = ports[n];
        v.scene = target->currentData().toString();
        v.r = fields[2]->value() / 100;
        v.x = qMin(1 - v.r, fields[0]->value() / 100);
        v.y = qMin(1 - v.r, fields[1]->value() / 100);
        list->item(n)->setText(target->currentText());
        select(n);
    };
    for (auto box : fields)
        QObject::connect(box, &QDoubleSpinBox::editingFinished, &d, edit);
    QObject::connect(target, &QComboBox::currentIndexChanged, &d, edit);
    QObject::connect(list, &QListWidget::currentRowChanged, &d, select);
    QObject::connect(add, &QPushButton::clicked, &d, [&] {
        ports.append({target->currentData().toString(), .04 + .23 * (ports.size() % 4),
                      ports.size() < 4 ? .04 : .74, .21});
        refill(int(ports.size() - 1));
    });
    QObject::connect(remove, &QPushButton::clicked, &d, [&] {
        ports.removeAt(list->currentRow());
        refill(int(ports.size() - 1));
    });
    QObject::connect(follow, &QPushButton::clicked, &d, [&] {
        auto route = draft.steps().mid(0, i + 1);
        auto &last = route.last();
        auto v = last.portals.takeAt(list->currentRow());
        last.quad.clear();
        last.mask.clear();
        last.seam = {};
        last.x = v.x;
        last.y = v.y;
        last.r = v.r;
        Step child;
        child.scene = v.scene;
        route << child;
        try {
            auto copy = draft;
            addRoute(copy, "Portal", route);
            draft = copy;
            d.accept();
        } catch (const std::exception &e) {
            QMessageBox::warning(&d, "Portal", e.what());
        }
    });
    QObject::connect(commands, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(commands, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    refill(ports.empty() ? -1 : 0);
    return d.exec() == QDialog::Accepted;
}
} // namespace oz
