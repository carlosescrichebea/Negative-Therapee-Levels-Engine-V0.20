/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <array>
#include <algorithm>
#include <cmath>

inline std::array<double, 4> moveNegativeArea(const std::array<double, 4>& original,
                                             double dx, double dy, double width, double height)
{
    dx = std::max(-original[0], std::min(width - original[2], dx));
    dy = std::max(-original[1], std::min(height - original[3], dy));
    return {{original[0] + dx, original[1] + dy, original[2] + dx, original[3] + dy}};
}

// Scale a photo-local border rectangle about its center. Always use the
// rectangle at the last direct edit as the anchor, so slider drags are reversible.
inline std::array<double, 4> scaleNegativeArea(const std::array<double, 4>& original,
                                              double previousPercent, double percent)
{
    const double scale = (100. - 2. * percent) / (100. - 2. * previousPercent);
    auto result = original;
    for (int axis = 0; axis < 2; ++axis) {
        const double center = (original[axis] + original[axis + 2]) / 2.;
        const double radius = std::min(std::min(center, 1. - center),
                                      (original[axis + 2] - original[axis]) * scale / 2.);
        result[axis] = center - radius;
        result[axis + 2] = center + radius;
    }
    return result;
}

// Clockwise handles: top-left, top, top-right, right, bottom-right,
// bottom, bottom-left, left. Coordinates are displayed-image pixels.
inline std::array<double, 4> resizeNegativeArea(const std::array<double, 4>& original,
                                               int handle, double dx, double dy,
                                               double width, double height, bool centered)
{
    auto result = original;
    const bool left = handle == 0 || handle == 6 || handle == 7;
    const bool right = handle == 2 || handle == 3 || handle == 4;
    const bool top = handle == 0 || handle == 1 || handle == 2;
    const bool bottom = handle == 4 || handle == 5 || handle == 6;
    const auto axis = [&](int low, int high, bool moveLow, bool moveHigh, double delta, double limit) {
        if (!moveLow && !moveHigh) return;
        if (centered) {
            const double center = (original[low] + original[high]) / 2.;
            double radius = (original[high] - original[low]) / 2. + (moveHigh ? delta : -delta);
            radius = std::max(0.5, std::min(std::min(center, limit - center), radius));
            result[low] = center - radius; result[high] = center + radius;
        } else if (moveLow) {
            result[low] = std::max(0., std::min(original[high] - 1., original[low] + delta));
        } else {
            result[high] = std::max(original[low] + 1., std::min(limit, original[high] + delta));
        }
    };
    axis(0, 2, left, right, dx, width);
    axis(1, 3, top, bottom, dy, height);
    return result;
}
