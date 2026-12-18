/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "procparams.h"
#include "color.h"
#include "iccmatrices.h"

namespace rtengine {
inline double negativeColorAmount(double value)
{
    return std::isfinite(value) ? std::max(0., std::min(100., value)) * .01 : 0.;
}

inline double negativeSkinAmount(double value)
{
    return std::isfinite(value) ? std::max(0., std::min(150., value)) * .01 : 0.;
}

inline bool negativeColorActive(const procparams::RAWParams::ColorNeutralization& s)
{
    return s.enabled && (negativeColorAmount(s.neutralization) || negativeColorAmount(s.compression)
        || (s.skinEnabled && negativeSkinAmount(s.skinStrength)));
}

inline float negativeColorSmooth(float low, float high, float value)
{
    const float t = std::max(0.f, std::min(1.f, (value - low) / (high - low)));
    return t * t * (3.f - 2.f * t);
}

// Operates in the positive, encoded working-RGB coordinates used by levels.
// Settings retain their original PP3 location for compatibility with the first
// experiment; this treatment no longer runs in RawImageSource.
struct NegativeColorModel {
    procparams::RAWParams::ColorNeutralization settings;
    std::array<float, 3> weights{{.2126f, .7152f, .0722f}};
    std::array<float, 3> cast{{0.f, 0.f, 0.f}};
    std::array<float, 3> inputBlack{{0.f, 0.f, 0.f}};
    std::array<float, 3> inputRange{{1.f, 1.f, 1.f}};
    float black = 0.f, range = 1.f;
    float neutralization = 0.f, compression = 0.f;
    float skin = 0.f;
    float skinToXYZ[3][3], skinFromXYZ[3][3];
    bool valid = false;
    bool preserveRange = false;

    NegativeColorModel() { setSkinWorkingSpace(xyz_sRGB, sRGB_xyz); }

    void setSkinWorkingSpace(const double toXYZ[3][3], const double fromXYZ[3][3])
    {
        for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) {
            skinToXYZ[c][k] = toXYZ[c][k];
            skinFromXYZ[c][k] = fromXYZ[c][k];
        }
    }

    void applySkin(float& r, float& g, float& b) const
    {
        // Analyze a scene-normalized positive in profile-aware CIELAB. This
        // is a soft color likelihood, not face or semantic segmentation.
        const float values[] = {r, g, b};
        float linear[3];
        for (int c = 0; c < 3; ++c) {
            const float u = (values[c] - inputBlack[c]) / inputRange[c];
            if (u <= 0.f || u >= 1.f) return;
            linear[c] = Color::igammatab_srgb[u * 65535.f];
        }
        float x, y, z, l, a, labB;
        Color::rgbxyz(linear[0], linear[1], linear[2], x, y, z, skinToXYZ);
        // Some very wide working spaces include imaginary primaries. Skip
        // their non-physical XYZ values instead of treating them as skin.
        if (!(x > 0.f && y > 0.f && z > 0.f)) return;
        Color::XYZ2Lab(x, y, z, l, a, labB);
        if (!std::isfinite(l) || !std::isfinite(a) || !std::isfinite(labB)) return;
        const float light = l / 327.68f;
        const float chroma = std::sqrt(a * a + labB * labB) / 327.68f;
        const float hue = std::atan2(labB, a);
        float confidence = negativeColorSmooth(-.15f, .25f, hue)
            * (1.f - negativeColorSmooth(1.40f, 1.75f, hue))
            * negativeColorSmooth(3.f, 10.f, chroma)
            * (1.f - negativeColorSmooth(48.f, 70.f, chroma))
            * negativeColorSmooth(3.f, 12.f, light)
            * (1.f - negativeColorSmooth(92.f, 100.f, light));
        if (skin > 1.f) {
            // Extend only the new 100..150 range. Existing strengths retain
            // their exact mask and correction, including the default 50.
            const float expanded = negativeColorSmooth(-.30f, .20f, hue)
                * (1.f - negativeColorSmooth(1.50f, 1.90f, hue))
                * negativeColorSmooth(2.5f, 9.f, chroma)
                * (1.f - negativeColorSmooth(52.f, 78.f, chroma))
                * negativeColorSmooth(2.f, 10.f, light)
                * (1.f - negativeColorSmooth(94.f, 100.f, light));
            confidence += negativeColorSmooth(1.f, 1.5f, skin) * (expanded - confidence);
        }
        if (confidence <= 0.f) return;
        // Retain a range of hues rather than making all skin the same color.
        const float targetHue = std::max(.65f, std::min(1.25f, hue));
        const float targetChroma = chroma - .4f * std::max(0.f, chroma - 38.f);
        if (targetHue == hue && targetChroma == chroma) return;
        const float amount = .8f * skin * confidence;
        const float correctedHue = hue + amount * (targetHue - hue);
        const float correctedChroma = chroma + amount * (targetChroma - chroma);
        Color::Lab2XYZ(l, 327.68f * correctedChroma * std::cos(correctedHue),
                      327.68f * correctedChroma * std::sin(correctedHue), x, y, z);
        float corrected[3];
        Color::xyz2rgb(x, y, z, corrected[0], corrected[1], corrected[2], skinFromXYZ);
        float blend = 1.f;
        for (int c = 0; c < 3; ++c) {
            const float delta = corrected[c] - linear[c];
            if (delta > 0.f) blend = std::min(blend, (65535.f - linear[c]) / delta);
            else if (delta < 0.f) blend = std::min(blend, -linear[c] / delta);
        }
        // A common linear-RGB blend keeps normalized L* and avoids clipping
        // individual channels at the working-space gamut boundary.
        float positive[3];
        float bounded = 1.f;
        for (int c = 0; c < 3; ++c) {
            const float value = std::max(0.f, std::min(65535.f, linear[c] + blend * (corrected[c] - linear[c])));
            positive[c] = inputBlack[c] + inputRange[c] * Color::gamma2curve[value] / 65535.f;
            const float delta = positive[c] - values[c];
            const float low = preserveRange ? std::min(0.f, values[c]) : 0.f;
            const float high = preserveRange ? std::max(1.f, values[c]) : 1.f;
            if (delta > 0.f) bounded = std::min(bounded, std::max(0.f, high - values[c]) / delta);
            else if (delta < 0.f) bounded = std::min(bounded, std::max(0.f, values[c] - low) / -delta);
        }
        r += bounded * (positive[0] - r);
        g += bounded * (positive[1] - g);
        b += bounded * (positive[2] - b);
    }

    void apply(float& r, float& g, float& b) const
    {
        if (!valid || !std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) return;
        const float y = weights[0] * r + weights[1] * g + weights[2] * b;
        if (neutralization > 0.f) {
            const float distance = std::max(std::abs(r - y - cast[0]), std::max(std::abs(g - y - cast[1]), std::abs(b - y - cast[2]))) / range;
            const float t = std::max(0.f, std::min(1.f, (y - black) / range));
            float amount = neutralization * 4.f * t * (1.f - t) / (1.f + 16.f * distance * distance);
            const float values[] = {r, g, b};
            // Intersect valid ranges rather than obtaining neutrality by clipping.
            for (int c = 0; c < 3; ++c) {
                const float low = preserveRange ? std::min(0.f, values[c]) : 0.f;
                const float high = preserveRange ? std::max(1.f, values[c]) : 1.f;
                if (cast[c] > 0.f) amount = std::min(amount, std::max(0.f, values[c] - low) / cast[c]);
                else if (cast[c] < 0.f) amount = std::min(amount, std::max(0.f, high - values[c]) / -cast[c]);
            }
            r -= amount * cast[0]; g -= amount * cast[1]; b -= amount * cast[2];
        }
        if (compression > 0.f) {
            // Detect color in scene-normalized coordinates. Individual film
            // channels can occupy very different, narrow ranges before levels.
            // This normalization is only for the correction; map back before
            // metering, without changing the actual RGB level parameters.
            const float u[] = {(r-inputBlack[0])/inputRange[0],(g-inputBlack[1])/inputRange[1],(b-inputBlack[2])/inputRange[2]};
            const float total=weights[0]*inputRange[0]+weights[1]*inputRange[1]+weights[2]*inputRange[2];
            const float center=(weights[0]*inputRange[0]*u[0]+weights[1]*inputRange[1]*u[1]+weights[2]*inputRange[2]*u[2])/total;
            const float peak = std::max(u[0], std::max(u[1], u[2]));
            const float chroma = peak - std::min(u[0], std::min(u[1], u[2]));
            // Absolute chroma misses saturated colors in dark negatives. Use
            // their relative saturation, with a floor to avoid amplifying
            // chroma noise close to black. The first 20% remains untouched;
            // the rest maps to the full, continuous slider response.
            const float saturation = std::min(1.f, chroma / std::max(.1f, peak));
            const float excess = std::max(0.f, (saturation - .2f) / .8f);
            if (excess > 0.f) {
                const float scale = 1.f / (1.f + 4.f * compression * excess * excess);
                const float values[]={r,g,b};float delta[3];float amount=1.f;
                for(int c=0;c<3;++c){
                    delta[c]=inputBlack[c]+inputRange[c]*(center+(u[c]-center)*scale)-values[c];
                    const float low=preserveRange?std::min(0.f,values[c]):0.f;
                    const float high=preserveRange?std::max(1.f,values[c]):1.f;
                    if(delta[c]>0.f)amount=std::min(amount,std::max(0.f,high-values[c])/delta[c]);
                    else if(delta[c]<0.f)amount=std::min(amount,std::max(0.f,values[c]-low)/-delta[c]);
                }
                r+=amount*delta[0];g+=amount*delta[1];b+=amount*delta[2];
            }
        }
        if (skin > 0.f) applySkin(r, g, b);
    }
};

inline float negativeColorQuantile(std::vector<float>& values, double fraction)
{
    const auto index = std::min(values.size() - 1, size_t(fraction * (values.size() - 1)));
    std::nth_element(values.begin(), values.begin() + index, values.end());
    return values[index];
}

template<class Sampler>
NegativeColorModel estimateNegativeColor(int width, int height, const std::array<int, 4>& area,
                                        const procparams::RAWParams::ColorNeutralization& settings,
                                        std::array<float, 3> weights, Sampler sample, bool preserveRange = false)
{
    NegativeColorModel model; model.settings = settings;
    model.preserveRange = preserveRange;
    model.neutralization = negativeColorAmount(settings.neutralization);
    model.compression = negativeColorAmount(settings.compression);
    model.skin = settings.skinEnabled ? negativeSkinAmount(settings.skinStrength) : 0.f;
    if (!negativeColorActive(settings) || width < 2 || height < 2) return model;
    float sum = 0.f;
    for (auto v : weights) { if (!std::isfinite(v) || v < 0.f) { sum = 0.f; break; } sum += v; }
    if (sum > 0.f) { for (auto& v : weights) v /= sum; model.weights = weights; }
    const int left = std::max(0, area[0]), top = std::max(0, area[1]);
    const int right = std::min(width, area[2]), bottom = std::min(height, area[3]);
    if (right <= left || bottom <= top) return model;
    const int step = std::max(1, int(std::ceil(std::sqrt(double(right - left) * (bottom - top) / 16384.))));
    struct Pixel { std::array<float, 3> p; float y, chroma; };
    std::vector<Pixel> pixels; std::vector<float> luminance, chroma;
    pixels.reserve(16384); luminance.reserve(16384); chroma.reserve(16384);
    for (int y = top; y < bottom; y += step) for (int x = left; x < right; x += step) {
        const auto p = sample(x, y);
        bool good = true; for (auto v : p) good = good && std::isfinite(v) && (preserveRange || (v >= 0.f && v <= 1.f));
        if (!good) continue;
        const float light = model.weights[0] * p[0] + model.weights[1] * p[1] + model.weights[2] * p[2];
        const float spread = std::max(p[0], std::max(p[1], p[2])) - std::min(p[0], std::min(p[1], p[2]));
        pixels.push_back({p, light, spread}); luminance.push_back(light); chroma.push_back(spread);
    }
    if (pixels.size() < 32) return model;
    model.black = negativeColorQuantile(luminance, .01);
    model.range = std::max(.05f, negativeColorQuantile(luminance, .99) - model.black);
    std::vector<float> channel;channel.reserve(pixels.size());
    for(int c=0;c<3;++c){
        channel.clear();for(const auto& pixel:pixels)channel.push_back(pixel.p[c]);
        model.inputBlack[c]=negativeColorQuantile(channel,.01);
        model.inputRange[c]=std::max(.02f,negativeColorQuantile(channel,.99)-model.inputBlack[c]);
    }
    model.valid = true;
    if (!model.neutralization) return model;
    const float limit = negativeColorQuantile(chroma, .35);
    std::array<std::vector<float>, 3> neutral;
    for (const auto& pixel : pixels) {
        const float t = (pixel.y - model.black) / model.range;
        if (pixel.chroma > limit || t < .1f || t > .9f) continue;
        for (int c = 0; c < 3; ++c) neutral[c].push_back(pixel.p[c] - pixel.y);
    }
    if (neutral[0].size() < 16) return model;
    for (int c = 0; c < 3; ++c) model.cast[c] = negativeColorQuantile(neutral[c], .5);
    const float mean = model.weights[0] * model.cast[0] + model.weights[1] * model.cast[1] + model.weights[2] * model.cast[2];
    float largest = 0.f;
    for (auto& v : model.cast) { v -= mean; largest = std::max(largest, std::abs(v)); }
    const float amount = largest > 0.f ? std::min(1.f, .12f * model.range / largest) : 0.f;
    for (auto& v : model.cast) v *= amount;
    return model;
}
} // namespace rtengine
