/* This file is part of RawTherapee, licensed under GPLv3 or later. */
#pragma once

#include <algorithm>
#include <cmath>
#include "color.h"
#include "iccmatrices.h"

namespace rtengine {

// HSV families are defined in encoded sRGB, rather than in the arbitrary
// linear RGB primaries of the working profile. Keep extended-range values
// reversible: this conversion must not clip wide-gamut colors or highlights.
class ColorMixerSpace
{
    float toSRGB[3][3]{};
    float fromSRGB[3][3]{};

    static float encode(float value)
    {
        const float magnitude = std::abs(value);
        const float encoded = magnitude <= 65535.f ? Color::gamma2curve[magnitude]
            : 65535.f * (1.055f * std::pow(magnitude / 65535.f, 1.f / 2.4f) - 0.055f);
        return std::copysign(encoded, value);
    }
    static float decode(float value)
    {
        const float magnitude = std::abs(value);
        const float decoded = magnitude <= 65535.f ? Color::igammatab_srgb[magnitude]
            : 65535.f * std::pow((magnitude / 65535.f + 0.055f) / 1.055f, 2.4f);
        return std::copysign(decoded, value);
    }
    static void transform(const float matrix[3][3], float& r, float& g, float& b)
    {
        const float x = matrix[0][0] * r + matrix[0][1] * g + matrix[0][2] * b;
        const float y = matrix[1][0] * r + matrix[1][1] * g + matrix[1][2] * b;
        const float z = matrix[2][0] * r + matrix[2][1] * g + matrix[2][2] * b;
        r = x; g = y; b = z;
    }
public:
    ColorMixerSpace(const double working[3][3], const double inverse[3][3])
    {
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                double forward = 0., backward = 0.;
                for (int k = 0; k < 3; ++k) {
                    forward += sRGB_xyz[i][k] * working[k][j];
                    backward += inverse[i][k] * xyz_sRGB[k][j];
                }
                toSRGB[i][j] = forward;
                fromSRGB[i][j] = backward;
            }
        }
    }
    void toPerceptual(float& r, float& g, float& b) const
    {
        transform(toSRGB, r, g, b);
        r = encode(r); g = encode(g); b = encode(b);
    }
    void toWorking(float& r, float& g, float& b) const
    {
        r = decode(r); g = decode(g); b = decode(b);
        transform(fromSRGB, r, g, b);
    }
    static void applyGlobalSaturation(float& r, float& g, float& b, int saturation)
    {
        if (!saturation) return;
        float h, s, v;
        Color::rgb2hsvtc(r, g, b, h, s, v);
        const float amount = saturation / 100.f;
        if (saturation > 0) {
            const float remaining = 1.f - std::min(s, 1.f);
            const float square = remaining * remaining;
            s = std::max(0.f, amount * (1.f - square * square - s) + s);
        } else {
            s *= 1.f + amount;
        }
        Color::hsv2rgbdcp(h, s, v, r, g, b);
    }
};
} // namespace rtengine
