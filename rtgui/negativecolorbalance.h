/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Coordinate conversion for the existing three RGB levels. No additional
// color transform is applied to pixels, and no new processing parameters exist.
namespace NegativeColorBalance {
using Channels = std::array<double, 3>;
struct Frame {
    Channels values, low, high;
    double common = 0., scale = 1.;
    double horizontal = 0., vertical = 0.;
};
inline double nominalScale(int range) { return range == 1 ? .25 : .025; }
inline Frame frame(int range, const Channels& black, const Channels& gamma,
                   const Channels& white, double scale)
{
    Frame f;
    const double weights[] = {.2126, .7152, .0722};
    for (int c = 0; c < 3; ++c) {
        f.values[c] = range == 1 ? std::log2(gamma[c]) : range == 0 ? -black[c] : -white[c];
        f.low[c] = range == 1 ? -std::log2(10.) : range == 0 ? -white[c] + .0001 : -1.;
        f.high[c] = range == 1 ? std::log2(10.) : range == 0 ? 0. : -black[c] - .0001;
        f.common += weights[c] * f.values[c];
    }
    const double temperature = (f.values[0] - f.values[2]) / 3.;
    const double tint = (f.values[0] - f.values[1]) / 3.;
    const double x = -temperature - tint, y = temperature - tint;
    f.scale = std::max({nominalScale(range), scale, std::abs(x), std::abs(y)});
    f.horizontal = x / f.scale;
    f.vertical = y / f.scale;
    return f;
}

inline Channels apply(const Frame& f, double horizontal, double vertical)
{
    const double t = (vertical - horizontal) * f.scale / 2.;
    const double m = -(horizontal + vertical) * f.scale / 2.;
    Channels delta{{t + m, t - 2. * m, -2. * t + m}};
    const double mean = .2126 * delta[0] + .7152 * delta[1] + .0722 * delta[2];
    for (auto& d : delta) d -= mean;
    // Keep the shared tonal component whenever attainable. At an endpoint,
    // move it only as far as required to keep every existing RGB level legal.
    auto commonRange = [&](double amount) {
        std::array<double, 2> bounds{{-100., 100.}};
        for (int c = 0; c < 3; ++c) {
            bounds[0] = std::max(bounds[0], f.low[c] - amount * delta[c]);
            bounds[1] = std::min(bounds[1], f.high[c] - amount * delta[c]);
        }
        return bounds;
    };
    double amount = 1.;
    if (commonRange(amount)[0] > commonRange(amount)[1]) {
        double low = 0., high = 1.;
        for (int i = 0; i < 40; ++i) {
            const double mid = (low + high) / 2.;
            const auto bounds = commonRange(mid);
            if (bounds[0] <= bounds[1]) low = mid; else high = mid;
        }
        amount = low;
    }
    const auto bounds = commonRange(amount);
    const double common = std::max(bounds[0], std::min(bounds[1], f.common));
    Channels result;
    for (int c = 0; c < 3; ++c) result[c] = std::max(f.low[c], std::min(f.high[c], common + amount * delta[c]));
    return result;
}
} // namespace NegativeColorBalance
