#pragma once
#include "core/studio.h"
#include <QSlider>
#include <QTabWidget>
#include <QWidget>
#include <functional>

namespace oz {
class FlightView;
FlightView *flightPanel(QTabWidget *tabs, Step &s, QSlider *scrub, std::function<void()> refresh);
} // namespace oz
