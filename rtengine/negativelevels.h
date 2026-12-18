/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <array>
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace rtengine {

inline void sanitizeNegativeLevels(double& black, double& white, double& gamma)
{
    black = std::isfinite(black) ? std::max(0., std::min(0.9999, black)) : 0.;
    white = std::isfinite(white) ? std::max(black + 0.0001, std::min(1., white)) : 1.;
    gamma = std::isfinite(gamma) ? std::max(0.1, std::min(10., gamma)) : 1.;
}

// C1 toe/shoulder: exactly linear through the middle 96% and strictly
// increasing outside it. Rational tails retain finite outliers missed by a
// subsampled histogram, instead of creating a black/white clipping plateau.
inline double negativeLevelsSoftInput(double value, bool shadows = true, bool highlights = true)
{
    constexpr double knee = .02;
    if (value < knee) return shadows ? knee * knee / (2. * knee - value) : std::max(0., value);
    if (value > 1. - knee) return highlights ? 1. - knee * knee / (value - 1. + 2. * knee) : std::min(1., value);
    return value;
}

inline double negativeLevelsSoftInverse(double value, bool shadows = true, bool highlights = true)
{
    constexpr double knee = .02;
    if (shadows && value < knee) return 2. * knee - knee * knee / value;
    if (highlights && value > 1. - knee) return 1. - 2. * knee + knee * knee / (1. - value);
    return value;
}

// Input is already inverted and gamma-encoded. Gamma > 1 lifts midtones.
// The default branch remains the exact original clipping/rounding path.
inline double applyNegativeLevels(double positive, double black, double white, double gamma, bool shadows = false, bool highlights = false)
{
    const double input = (positive - black) / (white - black);
    const double value = (shadows || highlights) ? negativeLevelsSoftInput(input, shadows, highlights) : std::max(0., std::min(1., input));
    return std::pow(value, 1. / gamma);
}

enum class NegativeLevelPoint { BLACK, MIDTONE, WHITE };

// Neutralize the sampled positive at the levels stage. Only the selected
// group changes. Intersect the attainable ranges of all three channels so
// we never obtain neutrality by clipping the entire sample to black/white.
inline bool neutralizeNegativeLevels(const std::array<double, 3>& positive,
                                     NegativeLevelPoint point,
                                     std::array<double, 3>& black,
                                     std::array<double, 3>& white,
                                     std::array<double, 3>& gamma,
                                     const std::array<double, 3>& outputBlack = {{0., 0., 0.}},
                                     const std::array<double, 3>& outputWhite = {{1., 1., 1.}},
                                     bool shadows = false, bool highlights = false)
{
    double low = 0.0001, high = 0.9999, target = 0.;
    const double weights[] = {0.2126, 0.7152, 0.0722};
    for (int c = 0; c < 3; ++c) {
        const double p = positive[c], b = black[c], w = white[c], g = gamma[c];
        if (!std::isfinite(p) || p <= 0. || p >= 1.
            || !std::isfinite(b) || !std::isfinite(w) || !std::isfinite(g)
            || b < 0. || w > 1. || w - b < 0.00009999 || g < 0.1 || g > 10.) return false;
        if (!std::isfinite(outputBlack[c]) || !std::isfinite(outputWhite[c])
            || outputBlack[c] < 0. || outputWhite[c] > 1. || outputWhite[c] - outputBlack[c] < 0.00009999) return false;
        target += weights[c] * (outputBlack[c] + (outputWhite[c] - outputBlack[c]) * applyNegativeLevels(p, b, w, g, shadows, highlights));
        double channelLow, channelHigh;
        if (point == NegativeLevelPoint::BLACK) {
            channelLow = applyNegativeLevels(p, w - 0.0001, w, g, shadows, highlights);
            channelHigh = applyNegativeLevels(p, 0., w, g, shadows, highlights);
        } else if (point == NegativeLevelPoint::WHITE) {
            channelLow = applyNegativeLevels(p, b, 1., g, shadows, highlights);
            channelHigh = applyNegativeLevels(p, b, b + 0.0001, g, shadows, highlights);
        } else {
            channelLow = applyNegativeLevels(p, b, w, 0.1, shadows, highlights);
            channelHigh = applyNegativeLevels(p, b, w, 10., shadows, highlights);
        }
        low = std::max(low, outputBlack[c] + (outputWhite[c] - outputBlack[c]) * channelLow);
        high = std::min(high, outputBlack[c] + (outputWhite[c] - outputBlack[c]) * channelHigh);
    }
    if (low > high) return false;
    target = std::max(low, std::min(high, target));
    std::array<double, 3> adjusted;
    for (int c = 0; c < 3; ++c) {
        const double channelTarget = (target - outputBlack[c]) / (outputWhite[c] - outputBlack[c]);
        if (channelTarget <= 0. || channelTarget >= 1.) return false;
        const double q = (shadows || highlights) ? negativeLevelsSoftInverse(std::pow(channelTarget, gamma[c]), shadows, highlights)
                                 : std::pow(channelTarget, gamma[c]);
        if (point == NegativeLevelPoint::BLACK) {
            adjusted[c] = std::max(0., std::min(white[c] - 0.0001,
                (positive[c] - q * white[c]) / (1. - q)));
        } else if (point == NegativeLevelPoint::WHITE) {
            adjusted[c] = std::max(black[c] + 0.0001, std::min(1.,
                black[c] + (positive[c] - black[c]) / q));
        } else {
            adjusted[c] = std::max(0.1, std::min(10.,
                std::log((shadows || highlights) ? negativeLevelsSoftInput((positive[c] - black[c]) / (white[c] - black[c]), shadows, highlights)
                                 : (positive[c] - black[c]) / (white[c] - black[c])) / std::log(channelTarget)));
        }
        if (!std::isfinite(adjusted[c])) return false;
    }
    if (point == NegativeLevelPoint::BLACK) black = adjusted;
    else if (point == NegativeLevelPoint::WHITE) white = adjusted;
    else gamma = adjusted;
    return true;
}

// Gray-world balance of the positive using the current endpoints. Histogram
// coordinates precede inversion. Solve each channel's mean, rather than applying
// gamma to the mean (which is not equivalent for a nonlinear transform).
template<typename Histogram>
bool autoNegativeWhiteBalance(const std::array<Histogram, 3>& histograms,
                              const std::array<double, 3>& black,
                              const std::array<double, 3>& white,
                              std::array<double, 3>& gamma,
                                     const std::array<double, 3>& outputBlack = {{0., 0., 0.}},
                                     const std::array<double, 3>& outputWhite = {{1., 1., 1.}},
                                     bool shadows = false, bool highlights = false)
{
    std::array<double, 3> totals{};
    double low = 0.0001, high = 0.9999, target = 0.;
    const double weights[] = {0.2126, 0.7152, 0.0722};
    for (int c = 0; c < 3; ++c) {
        if (histograms[c].size() < 2 || !std::isfinite(black[c])
            || !std::isfinite(white[c]) || !std::isfinite(gamma[c])
            || black[c] < 0. || white[c] > 1. || white[c] - black[c] < 0.00009999
            || gamma[c] < 0.1 || gamma[c] > 10.) return false;
        if (!std::isfinite(outputBlack[c]) || !std::isfinite(outputWhite[c])
            || outputBlack[c] < 0. || outputWhite[c] > 1. || outputWhite[c] - outputBlack[c] < 0.00009999) return false;
        for (const auto count : histograms[c]) totals[c] += count;
        if (!totals[c]) return false;
    }
    const auto mean = [&](int c, double g) {
        double sum = 0.;
        const auto& h = histograms[c];
        for (unsigned i = 0; i < h.size(); ++i) {
            if (h[i]) sum += h[i] * applyNegativeLevels(
                1. - (i + 0.5) / h.size(), black[c], white[c], g, shadows, highlights);
        }
        return outputBlack[c] + (outputWhite[c] - outputBlack[c]) * sum / totals[c];
    };
    for (int c = 0; c < 3; ++c) {
        const double minimum = mean(c, 0.1), maximum = mean(c, 10.);
        if (maximum - minimum < 1e-8) return false;
        low = std::max(low, minimum);
        high = std::min(high, maximum);
        target += weights[c] * mean(c, gamma[c]);
    }
    if (low > high) return false;
    target = std::max(low, std::min(high, target));
    std::array<double, 3> result;
    for (int c = 0; c < 3; ++c) {
        double left = 0.1, right = 10.;
        // 24 bisections leave a maximum interval of about 6e-7 over the
        // [0.1, 10] gamma range, well below the UI's 0.001 adjustment step.
        // The mean evaluates the histogram each time, so further iterations
        // add work without a visible or useful precision gain.
        for (int iteration = 0; iteration < 24; ++iteration) {
            const double middle = (left + right) / 2.;
            if (mean(c, middle) < target) left = middle;
            else right = middle;
        }
        result[c] = (left + right) / 2.;
    }
    gamma = result;
    return true;
}

inline double negativeLevelsBorder(double percent)
{
    // Match the UI precision, including when reading a hand-edited profile.
    return std::isfinite(percent) ? std::round(std::max(0., std::min(49., percent)) * 10.) / 10. : 0.;
}

// Round down to whole preview pixels and always retain at least one pixel.
inline int negativeLevelsMargin(int dimension, double percent)
{
    return dimension > 0 ? std::min((dimension - 1) / 2,
        int(dimension * negativeLevelsBorder(percent) / 100.)) : 0;
}

inline std::array<double, 4> negativeLevelsArea(std::array<double, 4> area)
{
    for (auto& v : area) {
        if (!std::isfinite(v)) {
            return {{0., 0., 1., 1.}};
        }
        v = std::max(0., std::min(1., v));
    }
    if (area[0] >= area[2] || area[1] >= area[3]) {
        return {{0., 0., 1., 1.}};
    }
    return area;
}

inline std::array<int, 4> negativeLevelsSampleRect(int width, int height,
                                                  const std::array<double, 4>& selection, double border,
                                                  bool explicitArea = false)
{
    if (width <= 0 || height <= 0) return {{0, 0, 0, 0}};
    const auto area = negativeLevelsArea(selection);
    if (!explicitArea && area == std::array<double, 4>{{0., 0., 1., 1.}}) {
        const int mx = negativeLevelsMargin(width, border);
        const int my = negativeLevelsMargin(height, border);
        return {{mx, my, width - mx, height - my}};
    }
    const int left = std::min(width - 1, int(area[0] * width));
    const int top = std::min(height - 1, int(area[1] * height));
    return {{left, top, std::max(left + 1, int(std::ceil(area[2] * width))),
             std::max(top + 1, int(std::ceil(area[3] * height)))}};
}

// Bounds after inversion, in the gamma-encoded coordinates used by RGBCurve.
// Histogram may be a LUTu or any other indexed array of unsigned counts.
// Ignore 0.1% in each tail. Use bin edges to avoid clipping retained samples.
template<typename Histogram>
bool negativeLevelBounds(const Histogram& histogram, unsigned size, double& black, double& white, bool shadows = false, bool highlights = false)
{
    black = 0.;
    white = 1.;
    std::uint64_t total = 0;
    for (unsigned i = 0; i < size; ++i) {
        total += histogram[i];
    }
    if (!total || size < 2) {
        return false;
    }

    // Protection retains every occupied bin, including rare coloured extremes.
    const std::uint64_t lowTail = highlights ? 0 : total / 1000;
    const std::uint64_t highTail = shadows ? 0 : total / 1000;
    unsigned low = 0;
    unsigned high = size - 1;
    std::uint64_t count = histogram[low];
    while (low < high && count <= lowTail) {
        count += histogram[++low];
    }
    count = histogram[high];
    while (high > low && count <= highTail) {
        count += histogram[--high];
    }
    // A constant channel has no useful contrast range; keep neutral levels.
    if (low < high) {
        black = double(size - 1 - high) / size;
        white = double(size - low) / size;
    }
    return true;
}

// One affine output transform shared by RGB. It preserves ordering and existing
// colour differences, unlike independent channel clamps. Existing output sliders
// store the result, so preview, export, WB and brightness use precisely the same
// mapping without adding another image-processing stage. Repeated Auto is stable.
inline void protectNegativeOutputLevels(std::array<double, 3>& black,
                                        std::array<double, 3>& white,
                                        double safeBlack = 9. / 255., double safeWhite = 252. / 255.)
{
    if (!std::isfinite(safeBlack) || !std::isfinite(safeWhite)
        || safeBlack < 0. || safeWhite > 1. || safeWhite - safeBlack < .5) {
        safeBlack = 9. / 255.; safeWhite = 252. / 255.;
    }
    double low = 1., high = 0.;
    for (int c = 0; c < 3; ++c) {
        double unused = 1.;
        sanitizeNegativeLevels(black[c], white[c], unused);
        low = std::min(low, black[c]); high = std::max(high, white[c]);
    }
    if (low >= safeBlack && high <= safeWhite) return;
    const double targetLow = std::max(low, safeBlack), targetHigh = std::min(high, safeWhite);
    // An unusually narrow custom output interval entirely outside the safe
    // region is translated into it, rather than reversing/collapsing channels.
    const double span = std::min(high - low, safeWhite - safeBlack);
    const double outLow = targetLow < targetHigh ? targetLow
        : std::max(safeBlack, std::min(safeWhite - span, low));
    const double outHigh = targetLow < targetHigh ? targetHigh : outLow + span;
    const double gain = (outHigh - outLow) / (high - low);
    for (int c = 0; c < 3; ++c) {
        black[c] = outLow + (black[c] - low) * gain;
        white[c] = outLow + (white[c] - low) * gain;
    }
}
} // namespace rtengine
