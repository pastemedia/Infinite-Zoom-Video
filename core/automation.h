#pragma once
#include "alignment.h"

namespace oz {
struct JourneyDraft {
    QList<Step> steps;
    int aligned = 0, focused = 0, kept = 0;
};
using SceneReader = std::function<QImage(int)>;
JourneyDraft planJourney(Project, const SceneReader &, const std::atomic_bool &,
                         const std::function<void(int)> &progress = {});
QString addRoute(Project &, QString, QList<Step>);
QImage expandArtwork(const QImage &, const std::atomic_bool &, bool neural = false);
void insertExpansion(Project &, int, const QImage &, const QString &);
} // namespace oz
