/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "negativelevels.h"

namespace rtengine {

// Histogram bins represent positive, gamma-encoded working-space luminance.
// Use one curve for luminance and a common RGB gain, preserving channel ratios.
template<typename Histogram>
bool estimateFilmNegativeLevels(const Histogram& histogram, unsigned size, double& black, double& white, double& gamma)
{
    black = 0.;
    white = 1.;
    gamma = 1.;
    if (size < 2) return false;
    std::uint64_t total = 0;
    for (unsigned i = 0; i < size; ++i) total += histogram[i];
    if (!total) return false;
    const auto tail = total / 1000;
    unsigned low = 0, high = size - 1, median = 0;
    std::uint64_t count = histogram[low];
    while (low < high && count <= tail) count += histogram[++low];
    count = histogram[high];
    while (high > low && count <= tail) count += histogram[--high];
    // Flat images have no reliable endpoints; do not amplify binning noise.
    if (high <= low + 1) return false;
    black = double(low) / size;
    white = double(high + 1) / size;
    count = histogram[0];
    while (median < size - 1 && count < (total + 1) / 2) count += histogram[++median];
    const double middle = ((median + 0.5) / size - black) / (white - black);
    // Only lift a dark median; retain scenes that are already bright.
    if (middle > 0.01 && middle < 0.5) gamma = std::min(4., std::log(middle) / std::log(0.5));
    return true;
}

template<typename Histogram>
bool estimateFilmNegativeLevels(const Histogram& histogram, double& black, double& white, double& gamma)
{
    return estimateFilmNegativeLevels(histogram, histogram.size(), black, white, gamma);
}

} // namespace rtengine
