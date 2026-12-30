#pragma once
#include "controls.h"
#include "core/alignment.h"
#include "imagepipe.h"
#include <QComboBox>
#include <QMessageBox>
#include <QSlider>

namespace oz {
struct PortalPair {
    QImage parent, child;
    Alignment result;
    Registration registration;
    QString error;
};
inline PortalPair analyzePair(Project p, int index, const std::atomic_bool &cancel, bool match = true) {
    PortalPair pair;
    try {
        auto size = QSize(p.w, p.h).scaled(1280, 1280, Qt::KeepAspectRatio);
        int next = (index + 1) % p.steps().size();
        pair.parent = ImagePipe::frame(isolatedScene(p, index), 0, size);
        if (cancel)
            return pair;
        pair.child = ImagePipe::frame(isolatedScene(p, next), 0, size);
        if (match)
            pair.result = matchPortal(pair.parent, pair.child, cancel);
        else
            pair.registration = registerPortal(pair.parent, pair.child, p.steps()[index], cancel);
    } catch (const std::exception &e) {
        pair.error = QString::fromUtf8(e.what());
    }
    return pair;
}

inline std::optional<Step> reviewPortal(QWidget *owner, Project p, int index, const PortalPair &pair,
                                        const QString &testShot = {}) {
    QDialog dialog(owner);
    dialog.setWindowTitle("Align portal");
    auto layout = new QVBoxLayout(&dialog);
    const auto &match = pair.result;
    auto before = p.steps().at(index);
    Step initial = match.accepted ? match.placement(before) : before;
    auto headline = new QLabel(
        match.accepted
            ? QString("Suggested crop    •    %1% correlation    •    %2 of %3 detailed regions agree")
                  .arg(match.correlation * 100, 0, 'f', 1)
                  .arg(match.inliers)
                  .arg(match.samples)
            : "Manual placement    •    " + match.reason);
    headline->setStyleSheet(match.accepted ? "color:#71e3d6;font-weight:600" : "color:#ffbf70");
    headline->setWordWrap(true);
    layout->addWidget(headline);
    auto body = new QHBoxLayout;
    layout->addLayout(body);
    auto view = new QLabel;
    view->setFixedSize(560, 350);
    view->setAlignment(Qt::AlignCenter);
    view->setStyleSheet("background:#0e141b;");
    view->setAccessibleName("Portal comparison");
    body->addWidget(view);
    auto controls = new QFormLayout;
    body->addLayout(controls);
    auto mode = new QComboBox;
    mode->addItems({"Overlay", "Difference", "Parent only", "Child only"});
    auto opacity = new QSlider(Qt::Horizontal);
    opacity->setRange(0, 100);
    opacity->setValue(50);
    opacity->setAccessibleName("Overlay opacity");
    auto x = number(initial.x * 100, 0, 99.5, 4);
    auto y = number(initial.y * 100, 0, 99.5, 4);
    auto scale = number(initial.r * 100, .5, 95, 4);
    for (auto box : {x, y, scale})
        box->setSingleStep(.1);
    auto blend = new QComboBox;
    blend->addItems({"Hard", "Feather", "Dissolve"});
    blend->setCurrentText(initial.transition);
    auto feather = number(initial.feather, 0, 256);
    controls->addRow("Compare", mode);
    controls->addRow("Opacity", opacity);
    controls->addRow("Left %", x);
    controls->addRow("Top %", y);
    controls->addRow("Scale %", scale);
    controls->addRow("Blend", blend);
    controls->addRow("Feather px", feather);
    auto smooth = new QPushButton("Suggest feather");
    auto reset = new QPushButton("Restore original");
    auto suggestion = new QPushButton("Use suggested crop");
    controls->addRow(smooth);
    controls->addRow(reset);
    if (match.accepted)
        controls->addRow(suggestion);
    else
        delete suggestion;
    auto hint = new QLabel("In Difference view, dark areas match. Compare uses the full images. Test "
                           "the blend to include masks.");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto apply = buttons->addButton("Apply portal", QDialogButtonBox::AcceptRole);
    auto preview = buttons->addButton("Test blend at midpoint", QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    auto draft = [&] {
        Step step = before;
        step.x = x->value() / 100;
        step.y = y->value() / 100;
        step.r = scale->value() / 100;
        if (step.x != before.x || step.y != before.y || step.r != before.r)
            step.seam = {};
        step.transition = blend->currentText();
        step.feather = feather->value();
        return step;
    };
    auto draw = [&] {
        auto step = draft();
        bool valid = step.x + step.r <= 1.00000001 && step.y + step.r <= 1.00000001;
        apply->setEnabled(valid);
        preview->setEnabled(valid);
        feather->setEnabled(step.transition == "Feather");
        opacity->setEnabled(mode->currentIndex() == 0);
        auto image = pair.parent.scaled(view->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QRectF portal(step.x * image.width(), step.y * image.height(), step.r * image.width(),
                      step.r * image.height());
        if (mode->currentIndex() == 3) {
            painter.drawImage(image.rect(), pair.child);
        } else {
            if (mode->currentIndex() == 1)
                painter.setCompositionMode(QPainter::CompositionMode_Difference);
            if (mode->currentIndex() == 0)
                painter.setOpacity(opacity->value() / 100.);
            if (mode->currentIndex() != 2)
                painter.drawImage(portal, pair.child);
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            painter.setOpacity(1);
            painter.setPen(QPen(QColor(valid ? "#71e3d6" : "#ff806f"), 2));
            painter.drawRect(portal);
        }
        painter.end();
        view->setPixmap(QPixmap::fromImage(image));
        hint->setText(
            valid ? "Dark areas in Difference view match. Test the blend to see the mask and camera "
                    "motion."
                  : "Keep the entire portal inside the parent. Reduce the scale or move it inward.");
    };
    for (auto box : {x, y, scale, feather})
        QObject::connect(box, &QDoubleSpinBox::valueChanged, &dialog, draw);
    QObject::connect(mode, &QComboBox::currentIndexChanged, &dialog, draw);
    QObject::connect(opacity, &QSlider::valueChanged, &dialog, draw);
    QObject::connect(blend, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (blend->currentText() == "Feather" && !feather->value())
            feather->setValue(16);
        draw();
    });
    if (match.accepted)
        QObject::connect(suggestion, &QPushButton::clicked, &dialog, [&] {
            x->setValue(match.x * 100);
            y->setValue(match.y * 100);
            scale->setValue(match.scale * 100);
            draw();
        });
    QObject::connect(reset, &QPushButton::clicked, &dialog, [&] {
        x->setValue(before.x * 100);
        y->setValue(before.y * 100);
        scale->setValue(before.r * 100);
        blend->setCurrentText(before.transition);
        feather->setValue(before.feather);
        draw();
    });
    QObject::connect(smooth, &QPushButton::clicked, &dialog, [&] {
        blend->setCurrentText("Feather");
        feather->setValue(qBound(1, qRound(qMin(p.w, p.h) * scale->value() * .00045), 96));
        draw();
    });
    bool tested = false;
    QObject::connect(preview, &QPushButton::clicked, &dialog, [&] {
        try {
            Project test = p;
            test.mode = "Forward";
            test.captions.clear();
            auto step = draft();
            step.hold = 0;
            auto next = test.steps().at((index + 1) % test.steps().size());
            next.hold = 0;
            test.steps() = {step, next};
            auto size = QSize(p.w, p.h).scaled(view->size(), Qt::KeepAspectRatio);
            view->setPixmap(QPixmap::fromImage(ImagePipe::frame(test, test.count() / 2, size)));
            tested = true;
            hint->setText(
                "Midpoint of this pair in isolation. Change a setting to return to comparison.");
        } catch (const std::exception &e) {
            hint->setText(e.what());
        }
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    draw();
    if (!testShot.isEmpty())
        QTimer::singleShot(100, &dialog, [&] {
            smooth->click();
            preview->click();
            mode->setCurrentIndex(1);
            mode->setCurrentIndex(0);
            if (tested && match.accepted && !QFileInfo::exists(testShot) &&
                dialog.grab().save(testShot))
                dialog.accept();
            else
                dialog.reject();
        });
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return draft();
}
} // namespace oz
