#pragma once
#include "core/alignment.h"
#include <QImage>
#include <QWidget>
#include <atomic>
#include <optional>

namespace oz {
struct PortalPair {
    QImage parent, child;
    Alignment result;
    Registration registration;
    QString error;
};
PortalPair analyzePair(Project p, int index, const std::atomic_bool &cancel, bool match = true);
std::optional<Step> reviewPortal(QWidget *owner, Project p, int index, const PortalPair &pair,
                                 const QString &testShot = {});
} // namespace oz
