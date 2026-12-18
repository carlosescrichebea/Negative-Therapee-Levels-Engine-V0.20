/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include "color.h"
#include "negativelevels.h"

namespace rtengine {
inline float negativeRangeFloat(double value)
{
    if (std::isnan(value)) return std::numeric_limits<float>::quiet_NaN();
    const double limit = std::numeric_limits<float>::max();
    return std::max(-limit, std::min(limit, value));
}

// Signed extension of the existing transfer function, as in extended sRGB.
// Keep the original interpolated LUTs inside their nominal domain.
inline float negativeRangeEncode(float linear)
{
    if (!std::isfinite(linear)) return linear;
    if (linear >= 0.f && linear <= 65535.f) return Color::gamma2curve[linear] / 65535.f;
    return negativeRangeFloat(std::copysign(Color::gamma2(std::abs(double(linear) / 65535.)), linear));
}

inline float negativeRangeDecode(float encoded)
{
    if (!std::isfinite(encoded)) return encoded;
    if (encoded >= 0.f && encoded <= 1.f) return Color::igammatab_srgb[encoded * 65535.f];
    return negativeRangeFloat(std::copysign(Color::igamma2(std::abs(double(encoded))) * 65535., encoded));
}

inline float negativeRangeInvert(float linear, const LUTf& inverse, bool extended)
{
    if (!std::isfinite(linear)) return linear;
    if (extended && (linear < 0.f || linear > 65535.f)) return 1.f - negativeRangeEncode(linear);
    const float bounded = std::max(0.f, std::min(65535.f, linear));
    return Color::gamma2curve[inverse[bounded]] / 65535.f;
}

inline float negativeRangeLevels(float positive, double black, double white, double gamma,
                                 double outputBlack, double outputWhite, bool shadows = false, bool highlights = false)
{
    double mapped;
    // Explicit input black/white clipping remains intentional. With the
    // endpoints open, continue the gamma curve outside the nominal range.
    if (!shadows && positive < 0.f && black == 0.) mapped = -std::pow(-double(positive) / white, 1. / gamma);
    else if (!highlights && positive > 1.f && white == 1.) mapped = std::pow((double(positive) - black) / (white - black), 1. / gamma);
    else mapped = applyNegativeLevels(positive, black, white, gamma, shadows, highlights);
    const float encoded = negativeRangeFloat(outputBlack + (outputWhite - outputBlack) * mapped);
    return negativeRangeDecode(encoded);
}
} // namespace rtengine
