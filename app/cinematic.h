#pragma once
#include "core/studio.h"
#include <QWidget>

namespace oz {
bool cinematic(QWidget *parent, Project &p, int index, int &frame, QString shot = {});
} // namespace oz
