#pragma once
#include "core/studio.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <optional>

namespace oz {
inline QDoubleSpinBox *number(double value, double lo, double hi, int decimals = 2) {
    auto b = new QDoubleSpinBox;
    b->setDecimals(decimals);
    b->setRange(lo, hi);
    b->setValue(value);
    b->setKeyboardTracking(false);
    return b;
}
class GridEditor : public QDialog {
    QVBoxLayout *body = new QVBoxLayout(this);

  public:
    QTableWidget *table = new QTableWidget;
    std::function<void()> insert, apply;
    GridEditor(QWidget *parent, QString title, QString guide, QStringList columns) : QDialog(parent) {
        setWindowTitle(title);
        resize(800, 400);
        auto label = new QLabel(guide);
        label->setWordWrap(true);
        body->addWidget(label);
        table->setColumnCount(columns.size());
        table->setHorizontalHeaderLabels(columns);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        body->addWidget(table);
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save);
        auto add = buttons->addButton("Add", QDialogButtonBox::ActionRole);
        auto remove = buttons->addButton("Remove row", QDialogButtonBox::ActionRole);
        connect(add, &QPushButton::clicked, this, [this] { insert(); });
        connect(remove, &QPushButton::clicked, this, [this] {
            int r = table->currentRow();
            if (r >= 0)
                table->removeRow(r);
        });
        connect(buttons, &QDialogButtonBox::accepted, this, [this] {
            try {
                apply();
                accept();
            } catch (const std::exception &e) {
                QMessageBox::warning(this, windowTitle(), e.what());
            }
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        body->addWidget(buttons);
    }
    double value(int i, int j) {
        return static_cast<QDoubleSpinBox *>(table->cellWidget(i, j))->value();
    }
    int append(std::initializer_list<QDoubleSpinBox *> cells) {
        int i = table->rowCount(), j = 0;
        table->insertRow(i);
        for (auto c : cells) {
            c->setAccessibleName(table->horizontalHeaderItem(j)->text());
            table->setCellWidget(i, j++, c);
        }
        table->setCurrentCell(i, 0);
        return i;
    }
};
inline bool motionDialog(QWidget *parent, Project &p, int index) {
    GridEditor grid(
        parent, "Camera keyframes",
        "Place keys by percentage of the zoom move. Pan is a percentage of the scene. Each stop "
        "doubles magnification. Keys add to the base path and ease back to neutral at each portal.",
        {"Position %", "Pan X %", "Pan Y %", "Zoom stops", "Angle °"});
    auto add = [&](CameraKey k) {
        grid.append({number(k.at * 100, .01, 99.99), number(k.dx * 100, -50, 50),
                     number(k.dy * 100, -50, 50), number(k.stops, 0, 4), number(k.angle, -180, 180)});
    };
    for (auto k : p.steps()[index].keys)
        add(k);
    grid.insert = [&] {
        QList<double> positions{0, 100};
        for (int i = 0; i < grid.table->rowCount(); i++)
            positions << grid.value(i, 0);
        std::sort(positions.begin(), positions.end());
        double best = 0, at = 0;
        for (int j = 1; j < positions.size(); j++)
            if (positions[j] - positions[j - 1] > best) {
                best = positions[j] - positions[j - 1];
                at = (positions[j] + positions[j - 1]) / 200;
            }
        add({at});
    };
    if (!grid.table->rowCount())
        grid.insert();
    grid.apply = [&] {
        QList<CameraKey> keys;
        for (int i = 0; i < grid.table->rowCount(); i++)
            keys.append({grid.value(i, 0) / 100, grid.value(i, 1) / 100, grid.value(i, 2) / 100,
                         grid.value(i, 3), grid.value(i, 4)});
        std::sort(keys.begin(), keys.end(), [](auto a, auto b) { return a.at < b.at; });
        p.steps()[index].keys = keys;
        p.validate();
    };
    return grid.exec() == QDialog::Accepted;
}
inline bool captionDialog(QWidget *parent, Project &p, int frame) {
    GridEditor grid(parent, "Captions",
                    QString("Frames are numbered from 0. End is exclusive. Double-click a text cell to "
                            "edit. The project has %1 frames.")
                        .arg(p.count()),
                    {"Start", "End", "Size %", "Y %", "Caption"});
    grid.resize(940, 410);
    auto add = [&](const Caption &c) {
        int i = grid.append({number(c.first, 0, p.count() - 1, 0), number(c.last, 1, p.count(), 0),
                             number(c.height * 100, 1.5, 18), number(c.y * 100, 10, 90)});
        grid.table->setItem(i, 4, new QTableWidgetItem(c.text));
    };
    for (auto c : p.captions)
        add(c);
    grid.insert = [&] {
        add({frame, qMin(p.count(), frame + 3 * p.fps), "Your caption"});
        grid.table->setCurrentCell(grid.table->rowCount() - 1, 4);
        grid.table->editItem(grid.table->currentItem());
    };
    if (!grid.table->rowCount())
        add({frame, qMin(p.count(), frame + 3 * p.fps), "Your caption"});
    grid.apply = [&] {
        p.captions.clear();
        for (int i = 0; i < grid.table->rowCount(); i++)
            p.captions.append({int(grid.value(i, 0)), int(grid.value(i, 1)),
                               grid.table->item(i, 4)->text(), grid.value(i, 2) / 100,
                               grid.value(i, 3) / 100});
        p.validate();
    };
    return grid.exec() == QDialog::Accepted;
}
inline bool audioDialog(QWidget *parent, Project &p, int frame) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Narration and soundtrack");
    auto form = new QFormLayout(&dialog);
    auto guide =
        new QLabel("Choose a local WAV you have rights to use. MP4 and WebM export mix this track "
                   "at 48 kHz. Space previews narration. Preview volume does not change the export.");
    guide->setWordWrap(true);
    form->addRow(guide);
    auto choose = new QPushButton("Choose WAV…");
    auto remove = new QPushButton("Clear track");
    auto name = new QLabel(QFileInfo(p.audio.file).fileName());
    form->addRow(choose, remove);
    form->addRow(name);
    QString path = p.audio.file;
    QObject::connect(choose, &QPushButton::clicked, &dialog, [&] {
        auto f = QFileDialog::getOpenFileName(&dialog, "Narration", {}, "PCM audio (*.wav)");
        if (!f.isEmpty()) {
            path = f;
            name->setText(QFileInfo(path).fileName());
        }
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        path.clear();
        name->clear();
    });
    auto trim = number(p.audio.trim, 0, 86400, 3), delay = number(p.audio.delay, 0, p.seconds, 3),
         fade = number(p.audio.fade, 0, p.seconds, 3), gain = number(p.audio.gain, -60, 12);
    form->addRow("Trim start (s)", trim);
    form->addRow("Start on timeline (s)", delay);
    auto here = new QPushButton("Start at playhead");
    QObject::connect(here, &QPushButton::clicked, &dialog,
                     [&] { delay->setValue(double(frame) / p.fps); });
    form->addRow("", here);
    form->addRow("Fade in / out (s)", fade);
    form->addRow("Gain (dB)", gain);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        try {
            if (path.isEmpty())
                p.audio = {};
            else {
                validateAudio(path);
                QFile source(path);
                check(source.open(QIODevice::ReadOnly), "Cannot open WAV");
                auto wav = waveFormat(source);
                check(qRound64(trim->value() * wav.rate) < wav.frames,
                      "Trim starts after the WAV ends.");
                p.audio = {path,           digest(path),  trim->value(),
                           delay->value(), gain->value(), fade->value()};
            }
            p.validate();
            dialog.accept();
        } catch (const std::exception &e) {
            QMessageBox::warning(&dialog, "Audio", e.what());
        }
    });
    return dialog.exec() == QDialog::Accepted;
}
} // namespace oz
