/* This file is part of RawTherapee, licensed under GPLv3 or later. */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace rtengine {

// Exposure changes over smoothly overlapping tonal ranges. Determine the range
// from the input, before color grading, and scale all output channels equally.
class GradingLuminance
{
public:
    GradingLuminance(const std::array<double, 3>& values, double strength,
                     const std::array<double, 3>& weights = {{0.2126, 0.7152, 0.0722}})
        : luminanceWeights(weights)
    {
        for (int i = 0; i < 3; ++i) {
            exposure[i] = std::max(-100., std::min(100., values[i])) * 0.02
                          * std::max(0., std::min(100., strength)) / 100.;
            active = active || exposure[i] != 0.;
        }
    }

    bool isActive() const { return active; }

    void apply(float r, float g, float b, float& outR, float& outG, float& outB) const
    {
        if (!active) {
            return; // Preserve old profiles and zero-strength output exactly.
        }
        const double luminance = (luminanceWeights[0] * r + luminanceWeights[1] * g
                                  + luminanceWeights[2] * b) / 65535.;
        const double shadows = 1. - smoothstep(0.1, 0.5, luminance);
        const double highlights = smoothstep(0.5, 0.9, luminance);
        const double midtones = 1. - shadows - highlights;
        const float gain = std::exp2(exposure[0] * shadows + exposure[1] * midtones
                                    + exposure[2] * highlights);
        outR *= gain;
        outG *= gain;
        outB *= gain;
    }

private:
    static double smoothstep(double lo, double hi, double value)
    {
        const double t = std::max(0., std::min(1., (value - lo) / (hi - lo)));
        return t * t * (3. - 2. * t);
    }
    std::array<double, 3> exposure{};
    std::array<double, 3> luminanceWeights;
    bool active = false;
};

} // namespace rtengine
