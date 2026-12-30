#pragma once
#include "studio.h"
#include <atomic>

namespace oz {
struct Registration {
    QPolygonF child, parent, quad;
    double error = 0;
    QString reason;
};
Registration registerPortal(const QImage &, const QImage &, Step, const std::atomic_bool &);
struct Alignment {
    bool accepted = false;
    double x = 0, y = 0, scale = 0, correlation = 0;
    int inliers = 0, samples = 0, quadrants = 0;
    QString reason;
    Step placement(const Step &before) const;
};
Project isolatedScene(const Project &, int index);
Alignment matchPortal(const QImage &parent, const QImage &child, const std::atomic_bool &cancel);
} // namespace oz
