#pragma once
#include "studio.h"
namespace oz {
// Data-only extensions. No references to files, processes or network resources.
inline Project recipe(Project p, const Obj &spec) {
    auto ops = spec["operations"].toArray();
    check(spec["omegaRecipe"].toInt() == 1 && !ops.empty() && ops.size() <= 128,
          "Invalid Omega recipe");
    for (auto op : ops) {
        auto obj = op.toObject();
        int step = obj["step"].toInt(-1);
        check(step >= 0 && step <= p.steps().size(), "Choose step 0 for all or a one-based step");
        auto values = obj["set"].toObject();
        check(!values.empty(), "Missing recipe settings");
        for (int i = 0; i < p.steps().size(); ++i) {
            if (step && step != i + 1)
                continue;
            auto &s = p.steps()[i];
            QMap<QString, double *> fields{{"panX", &s.panX},
                                           {"panY", &s.panY},
                                           {"rotation", &s.rotation},
                                           {"ramp", &s.ramp},
                                           {"curve", &s.flight.curve},
                                           {"orbit", &s.rig.v[Rig::Orbit]},
                                           {"dolly", &s.rig.v[Rig::Dolly]},
                                           {"aperture", &s.rig.v[Rig::Aperture]}};
            QStringList fx = {"spiral", "distortion", "squeeze", "stabilize", "fog",  "dust",
                              "rain",   "snow",       "rays",    "shade",     "bokeh"};
            for (int k = 0; k < fx.size(); k++)
                fields.insert(fx[k], &s.flight.fx[k]);
            for (auto it = values.begin(); it != values.end(); ++it) {
                if (it.key() == "dollyZoom" || it.key() == "autofocus") {
                    check(it.value().isBool(), "Tracking expects true or false");
                    (it.key() == "autofocus" ? s.flight.autofocus : s.flight.dollyZoom) =
                        it.value().toBool();
                } else {
                    check(fields.contains(it.key()) && it.value().isDouble(),
                          "Unknown recipe control or invalid number: " + it.key());
                    *fields[it.key()] = it.value().toDouble();
                }
            }
        }
    }
    p.validate();
    Route verify(p);
    return p;
}
} // namespace oz
