#pragma once
#include "core/studio.h"
#include <QImage>
#include <QWidget>

namespace oz {
bool optics(QWidget *parent, Project &project, int index, const QImage &source,
            QString shot = {}, bool paths = false);
} // namespace oz
