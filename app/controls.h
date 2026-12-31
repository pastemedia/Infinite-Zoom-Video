#pragma once
#include "core/studio.h"
#include "imagepipe.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QProgressDialog>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <atomic>
#include <optional>

#include "visuals.h"
namespace oz {
inline QDoubleSpinBox *number(double value, double lo, double hi, int decimals = 2) {
    auto b = new QDoubleSpinBox;
    b->setDecimals(decimals);
    b->setRange(lo, hi);
    b->setValue(value);
    b->setKeyboardTracking(false);
    return b;
}
int keyFrame(const Project &p, const Route &r, int index, double position);
bool endlessDialog(QWidget *parent, Project &project, int &frame);
bool motionDialog(QWidget *parent, Project &p, int index, QString shot = {});
bool captionDialog(QWidget *parent, Project &p, int frame);
bool videoDialog(QWidget *parent, Project &p, int &frame, int index);
bool audioDialog(QWidget *parent, Project &p, int frame, bool second = false);
} // namespace oz
