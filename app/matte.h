#pragma once
#include "controls.h"
#include <QComboBox>
#include <QLabel>
#include <QMouseEvent>
#include <QSlider>
namespace oz {
class MatteBoard : public QWidget {
  public:
    QImage source, map;
    QList<QImage> history;
    QPointF last;
    int radius = 16, cutoff = 128, mode = 0;
    MatteBoard(QImage img, QImage depth) : source(img), map(depth) { setFixedSize(source.size()); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (mode == 2) {
            p.drawImage(rect(), map);
            return;
        }
        auto mask = map.scaled(size()).convertToFormat(QImage::Format_Grayscale8);
        auto result = source.convertToFormat(QImage::Format_RGB32);
        for (int y = 0; y < height(); y++) {
            auto rgb = reinterpret_cast<QRgb *>(result.scanLine(y));
            for (int x = 0; x < width(); x++) {
                auto c = rgb[x];
                if (mask.constScanLine(y)[x] >= cutoff)
                    rgb[x] = qRgb(qRed(c) * 2 / 3, (qGreen(c) * 2 + 255) / 3, (qBlue(c) * 2 + 200) / 3);
                else
                    rgb[x] = qRgb(qRed(c) / 2, qGreen(c) / 2, qBlue(c) / 2);
            }
        }
        p.drawImage(0, 0, result);
    }
    void stroke(QPointF next) {
        QPainter p(&map);
        p.scale(double(map.width()) / width(), double(map.height()) / height());
        p.setPen(QPen(mode == 0 ? Qt::white : Qt::black, radius * 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(last, next);
        last = next;
        update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (mode == 2)
            return;
        if (history.size() == 8)
            history.removeFirst();
        history << map;
        last = e->position();
        stroke(last + QPointF(.01, .01));
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (mode != 2 && e->buttons())
            stroke(e->position());
    }
};
inline bool editMatte(QWidget *parent, const Project &p, int index, QString file, int &threshold) {
    QDialog d(parent);
    d.setWindowTitle("Subject & depth");
    auto layout = new QVBoxLayout(&d);
    layout->addWidget(
        new QLabel("Mint areas move in front. Paint to refine the subject or change the cutoff."));
    auto size = QSize(p.w, p.h).scaled(740, 440, Qt::KeepAspectRatio);
    auto art = ImagePipe::frame(isolatedScene(p, index), 0, size);
    auto map = QImage(file).convertToFormat(QImage::Format_Grayscale8);
    check(!map.isNull(), "Cannot read depth map");
    auto board = new MatteBoard(art, map);
    layout->addWidget(board, 0, Qt::AlignCenter);
    auto bar = new QHBoxLayout;
    layout->addLayout(bar);
    auto tool = new QComboBox;
    tool->addItems({"Paint foreground", "Paint background", "View depth map"});
    bar->addWidget(tool);
    auto radius = new QSlider(Qt::Horizontal);
    radius->setRange(2, 75);
    radius->setValue(16);
    bar->addWidget(new QLabel("Brush"));
    bar->addWidget(radius);
    auto cut = new QSlider(Qt::Horizontal);
    cut->setRange(10, 90);
    cut->setValue(50);
    bar->addWidget(new QLabel("Cutoff"));
    bar->addWidget(cut);
    auto undo = new QPushButton("Undo stroke");
    bar->addWidget(undo);
    QObject::connect(tool, &QComboBox::currentIndexChanged, &d, [=](int i) {
        board->mode = i;
        board->update();
    });
    QObject::connect(radius, &QSlider::valueChanged, &d, [=](int v) { board->radius = v; });
    QObject::connect(cut, &QSlider::valueChanged, &d, [=](int v) {
        board->cutoff = qRound(2.55 * v);
        board->update();
    });
    QObject::connect(undo, &QPushButton::clicked, &d, [=] {
        if (!board->history.empty()) {
            board->map = board->history.takeLast();
            board->update();
        }
    });
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (!d.exec())
        return false;
    threshold = cut->value();
    check(board->map.save(file, "PNG"), "Cannot save edited depth");
    return true;
}
} // namespace oz
