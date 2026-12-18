/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "negativelevels.h"
#include "curves.h"
#include <utility>

namespace rtengine {

// Meter the selected positive after levels/output endpoints, before subsequent
// exposure and creative curves. Solve the existing Exposure brightness curve;
// no extra render stage or accumulated correction is introduced.
template<class Histogram>
bool estimateNegativeBrightness(const std::array<Histogram, 3>& histograms,
                                const std::array<double, 3>& black,
                                const std::array<double, 3>& white,
                                const std::array<double, 3>& gamma,
                                const std::array<double, 3>& outputBlack,
                                const std::array<double, 3>& outputWhite,
                                bool monochrome, int& brightness, bool shadows = false, bool highlights = false)
{
    std::vector<std::pair<double, double>> samples;
    size_t capacity = 0;
    for (const auto& histogram : histograms) capacity += histogram.size();
    samples.reserve(capacity);
    // Marginal RGB histograms are already available from the selected area.
    // Use weighted per-channel percentiles, rather than treating a saturated
    // color channel as a whole dark/bright scene. These are tonal estimates,
    // not a spatial luminance histogram or a measurement of film exposure/noise.
    constexpr unsigned bins = 1024;
    std::array<std::array<double, bins>, 3> distribution{};
    const auto smooth = [](double a, double b, double value) {
        const double t = std::max(0., std::min(1., (value - a) / (b - a)));
        return t * t * (3. - 2. * t);
    };
    double shadowSupport = 0., highlightSupport = 0.;
    const double weights[] = {0.2126, 0.7152, 0.0722};
    for (int c = 0; c < 3; ++c) {
        const int channel = monochrome ? 0 : c;
        double b = black[channel], w = white[channel], g = gamma[channel];
        sanitizeNegativeLevels(b, w, g);
        double ob = outputBlack[channel], ow = outputWhite[channel], unused = 1.;
        sanitizeNegativeLevels(ob, ow, unused);
        if (b != black[channel] || w != white[channel] || g != gamma[channel]
            || ob != outputBlack[channel] || ow != outputWhite[channel]) return false;
        const auto& h = histograms[c];
        if (h.size() < 2) return false;
        double total = 0.;
        for (const auto count : h) total += count;
        if (!total) return false;
        for (unsigned i = 0; i < h.size(); ++i) {
            if (!h[i]) continue;
            const double positive = 1. - (i + 0.5) / h.size();
            const double value = ob + (ow - ob) * applyNegativeLevels(positive, b, w, g, shadows, highlights);
            const double mass = double(h[i]) / total;
            samples.emplace_back(value, weights[c] * mass);
            distribution[c][std::min(bins - 1, unsigned(value * bins))] += mass;
            shadowSupport += weights[c] * mass * (1. - smooth(0.12, 0.35, value));
            highlightSupport += weights[c] * mass * smooth(0.65, 0.88, value);
        }
    }
    const auto percentile = [&](double fraction) {
        double result = 0.;
        for (int c = 0; c < 3; ++c) {
            double cumulative = 0.;
            for (unsigned i = 0; i < bins; ++i) {
                cumulative += distribution[c][i];
                if (cumulative + 1e-12 >= fraction || i == bins - 1) {
                    result += weights[c] * (i + 0.5) / bins;
                    break;
                }
            }
        }
        return result;
    };
    const auto mean = [&](int value) {
        double sum = 0.;
        if (!value) {
            for (const auto& sample : samples) sum += sample.first * sample.second;
        } else {
            DiagonalCurve curve(CurveFactory::brightnessCurvePoints(value));
            for (const auto& sample : samples)
                sum += std::max(0., std::min(1., curve.getVal(sample.first))) * sample.second;
        }
        return sum;
    };
    const double baseline = mean(0), median = percentile(0.5);
    const double lowKey = smooth(0.35, 0.70, shadowSupport) * (1. - smooth(0.20, 0.40, median));
    const double highKey = smooth(0.35, 0.70, highlightSupport) * smooth(0.60, 0.80, median);
    // Ordinary scenes receive a moderate pull toward mid-gray. A dominant dark
    // background should stay dark (with a small downward bias), and a dominant
    // bright background should not be turned gray. Smooth transitions prevent
    // a small selection/levels change from switching abruptly between modes.
    double target = 0.5 + 0.5 * (median - 0.5);
    target += lowKey * (0.9 * baseline - target);
    target += highKey * (baseline - target);
    const double minimum = mean(-100), maximum = mean(100);
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || maximum - minimum < 1e-5) return false;
    int low = -100, high = 100;
    while (high - low > 1) {
        const int middle = (low + high) / 2;
        if (mean(middle) < target) low = middle;
        else high = middle;
    }
    int candidate = std::abs(mean(low) - target) < std::abs(mean(high) - target) ? low : high;
    if (candidate > 0) {
        const double shadow = percentile(0.25), highlight = percentile(0.95);
        const auto safeLift = [&](int value) {
            if (!value) return true;
            DiagonalCurve curve(CurveFactory::brightnessCurvePoints(value));
            // Bound the lifting of the lower quartile, especially in low-key
            // scenes, and leave headroom in useful (not already clipped) lights.
            return !(shadow > 0.005 && shadow < 0.30
                     && curve.getVal(shadow) > shadow * (1.6 - 0.6 * lowKey))
                && !(highlight > 0.65 && highlight < 0.995
                     && curve.getVal(highlight) > std::min(0.995, highlight + 0.03));
        };
        low = 0; high = candidate;
        while (high - low > 1) {
            const int middle = (low + high) / 2;
            if (safeLift(middle)) low = middle;
            else high = middle;
        }
        candidate = safeLift(high) ? high : low;
    }
    brightness = candidate;
    return true;
}

} // namespace rtengine
