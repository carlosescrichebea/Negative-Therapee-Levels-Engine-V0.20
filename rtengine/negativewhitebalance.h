/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include "procparams.h"
#include "colortemp.h"

namespace rtengine {

inline void captureNegativeWB(procparams::NegativeLevelsParams& negative, const procparams::WBParams& wb)
{
    negative.rawWBReference = wb;
    negative.hasRawWBReference = true;
    negative.rawWBReferencePending = false;
    negative.rawWBOffsets = {{0, 0, 0}};
}

inline std::pair<int, int> negativeWBOffsetLimits(const procparams::WBParams& reference, int axis)
{
    const double origin[] = {double(reference.temperature), reference.green, reference.equal};
    const double step[] = {50., 0.02, 0.02};
    const double minimum[] = {1500., 0.02, 0.5};
    const double maximum[] = {60000., 100., 2.};
    return {std::min(0, int(std::ceil((minimum[axis] - origin[axis]) / step[axis]))),
            std::max(0, int(std::floor((maximum[axis] - origin[axis]) / step[axis])))};
}

inline procparams::WBParams negativeWBFromOffsets(procparams::NegativeLevelsParams& negative,
                                                std::array<int, 3> offsets)
{
    auto result = negative.rawWBReference;
    const double origin[] = {double(result.temperature), result.green, result.equal};
    const double step[] = {50., 0.02, 0.02};
    double values[3];
    for (int i = 0; i < 3; ++i) {
        const auto limits = negativeWBOffsetLimits(negative.rawWBReference, i);
        negative.rawWBOffsets[i] = std::max(limits.first, std::min(limits.second, offsets[i]));
        values[i] = origin[i] + step[i] * negative.rawWBOffsets[i];
    }
    if (negative.rawWBOffsets != std::array<int, 3>{{0, 0, 0}}) {
        result.enabled = true;
        result.method = "Custom";
        result.temperature = std::lround(values[0]);
        result.green = values[1];
        result.equal = values[2];
    }
    return result;
}

// Repair an old saved reference or a WB supplied by a separately pasted profile.
// Compare the actual color controls rather than automatic-WB bookkeeping flags.
inline bool rebaseNegativeWBIfChanged(procparams::NegativeLevelsParams& negative,
                                      const procparams::WBParams& current)
{
    if (!negative.hasRawWBReference) {
        captureNegativeWB(negative, current);
        return false;
    }
    auto expectedState = negative;
    const auto expected = negativeWBFromOffsets(expectedState, negative.rawWBOffsets);
    if (expected.enabled == current.enabled && expected.method == current.method
        && std::abs(double(expected.temperature) - current.temperature) <= 1.
        && std::abs(expected.green - current.green) < 1e-5
        && std::abs(expected.equal - current.equal) < 1e-5
        && std::abs(expected.tempBias - current.tempBias) < 1e-5
        && expected.observer == current.observer) return false;
    captureNegativeWB(negative, current);
    return true;
}

} // namespace rtengine
