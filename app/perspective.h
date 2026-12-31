#pragma once
#include "alignreview.h"
#include <QWidget>
#include <optional>

namespace oz {
std::optional<Step> reviewPerspective(QWidget *owner, Project p, int index,
                                      const PortalPair &pair, const QString &shot = {});
} // namespace oz
