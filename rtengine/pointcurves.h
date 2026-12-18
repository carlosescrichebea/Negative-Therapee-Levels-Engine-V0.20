/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <cmath>
#include <memory>
#include <mutex>
#include "curves.h"
#include "procparams.h"

namespace rtengine {

inline std::vector<double> safePointCurve(const std::vector<double>& curve)
{
    const std::vector<double> identity{DCT_Spline, 0., 0., 1., 1.};
    if (curve.size() < 5 || curve.size() > 513 || curve.size() % 2 == 0 || curve[0] != DCT_Spline) return identity;
    double previous = -1.;
    for (size_t i = 1; i < curve.size(); i += 2) {
        const double x = curve[i], y = curve[i + 1];
        if (!std::isfinite(x) || !std::isfinite(y) || x < 0. || x > 1.
            || y < 0. || y > 1. || x - previous < 1e-6) return identity;
        previous = x;
    }
    return curve;
}

// Immutable tables retained by the processor while their settings are unchanged.
// The sRGB-domain point curves
// map linear working-space samples through the same gamma as native RGB curves.
class PointCurveLUT {
    const procparams::PointCurvesParams settings;
    LUTf tables[3];
    std::array<int, 3> channels{{0, 1, 2}};
public:
    explicit PointCurveLUT(const procparams::PointCurvesParams& params) : settings(params) {
        if (!params.enabled) return;
        LUTf master;
        CurveFactory::RGBCurve(safePointCurve(params.curves[0]), master, 1);
        for (int c = 0; c < 3; ++c) {
            bool shared = false;
            for (int previous = 0; previous < c; ++previous) {
                if (params.curves[c + 1] == params.curves[previous + 1]) {
                    channels[c] = channels[previous]; shared = true; break;
                }
            }
            if (shared) continue;
            LUTf channel;
            CurveFactory::RGBCurve(safePointCurve(params.curves[c + 1]), channel, 1);
            if (!master && !channel) continue;
            tables[c](65536, 0);
            for (int i = 0; i < 65536; ++i) {
                const float value = master ? master[i] : float(i);
                tables[c][i] = channel ? channel[value] : value;
            }
        }
    }
    bool active() const { return bool(tables[0]) || bool(tables[1]) || bool(tables[2]); }
    bool matches(const procparams::PointCurvesParams& params) const { return settings == params; }
    std::size_t tableBytes() const {
        std::size_t bytes = 0;
        for (const auto& table : tables) if (table) bytes += table.getSize() * sizeof(float);
        return bytes;
    }
    float apply(int channel, float value) const {
        // Match native tone curves' out-of-gamut policy.
        const auto& table = tables[channels[channel]];
        return table && value >= 0.f && value <= 65535.f ? table[value] : value;
    }
};

// One entry per processor, shared safely with any detail readers. Replacing or
// disabling the cache cannot invalidate a table still used by another render.
class PointCurveCache {
    std::mutex mutex;
    std::shared_ptr<const PointCurveLUT> value;
public:
    std::shared_ptr<const PointCurveLUT> get(const procparams::PointCurvesParams& params) {
        std::lock_guard<std::mutex> lock(mutex);
        if (!params.enabled) { value.reset(); return {}; }
        if (!value || !value->matches(params)) value = std::make_shared<PointCurveLUT>(params);
        return value;
    }
};
} // namespace rtengine
