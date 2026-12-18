/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <array>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "guiutils.h"
#include "rtengine/color.h"

namespace slidercolors {

inline std::vector<std::array<double, 3>> iconColors(std::string name)
{
    const std::string prefix = "circle-", suffix = "-small";
    if (name.compare(0, prefix.size(), prefix) != 0 || name.size() < prefix.size() + suffix.size()
        || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) return {};
    name = name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
    if (name.compare(0, 6, "empty-") == 0) name.erase(0, 6);
    static const std::map<std::string, std::array<double, 3>> colors = {
        {"red", {{0.95, 0.05, 0.05}}}, {"green", {{0.05, 0.85, 0.05}}},
        {"blue", {{0.05, 0.15, 0.95}}}, {"cyan", {{0., 0.9, 0.9}}},
        {"yellow", {{0.95, 0.9, 0.05}}}, {"magenta", {{0.9, 0.05, 0.9}}},
        {"orange", {{1., 0.5, 0.05}}}, {"purple", {{0.65, 0.1, 0.9}}},
        {"black", {{0.05, 0.05, 0.05}}}, {"white", {{0.95, 0.95, 0.95}}},
        {"grey", {{0.5, 0.5, 0.5}}}, {"gray", {{0.5, 0.5, 0.5}}}
    };
    std::istringstream parts(name);
    std::vector<std::array<double, 3>> result;
    for (std::string part; std::getline(parts, part, '-');) {
        const auto found = colors.find(part);
        if (found == colors.end()) return {};
        result.push_back(found->second);
    }
    return result;
}

inline std::vector<GradientMilestone> forEndpoints(const std::string& left, const std::string& right)
{
    const auto a = iconColors(left), b = iconColors(right);
    if (a.empty() || b.empty()) return {}; // A lone icon identifies a channel, not an axis.
    if (a.size() == 2 && b.size() == 2 && a[0] == b[1] && a[1] == b[0]) {
        // Mirrored split circles in chromatic-aberration tools encode a single
        // complementary pair, not four different colors along the slider.
        return {{0., a[1][0], a[1][1], a[1][2]}, {1., b[1][0], b[1][1], b[1][2]}};
    }
    std::vector<GradientMilestone> stops;
    for (size_t i = 0; i < a.size(); ++i) {
        stops.emplace_back(a.size() == 1 ? 0. : 0.2 * i / (a.size() - 1), a[i][0], a[i][1], a[i][2]);
    }
    if (a.size() > 1 || b.size() > 1) stops.emplace_back(0.5, 0.55, 0.55, 0.55);
    for (size_t i = 0; i < b.size(); ++i) {
        stops.emplace_back(b.size() == 1 ? 1. : 0.8 + 0.2 * i / (b.size() - 1), b[i][0], b[i][1], b[i][2]);
    }
    return stops;
}

inline std::vector<GradientMilestone> luminance(bool reversed = false)
{
    return reversed ? std::vector<GradientMilestone>{{0., 0.95, 0.95, 0.95}, {1., 0.05, 0.05, 0.05}}
                    : std::vector<GradientMilestone>{{0., 0.05, 0.05, 0.05}, {1., 0.95, 0.95, 0.95}};
}

inline std::vector<GradientMilestone> channel(const std::string& name)
{
    const auto c = iconColors("circle-" + name + "-small").at(0);
    return {{0., 1. - c[0], 1. - c[1], 1. - c[2]}, {0.5, 0.55, 0.55, 0.55}, {1., c[0], c[1], c[2]}};
}

inline std::vector<GradientMilestone> colorLuminance(const std::string& name)
{
    const auto c = iconColors("circle-" + name + "-small").at(0);
    return {{0., 0.05, 0.05, 0.05}, {0.5, c[0], c[1], c[2]}, {1., 0.95, 0.95, 0.95}};
}

inline std::vector<GradientMilestone> saturation(const std::string& name)
{
    const auto c = iconColors("circle-" + name + "-small").at(0);
    return {{0., 0.6, 0.6, 0.6}, {1., c[0], c[1], c[2]}};
}

inline std::vector<GradientMilestone> hue(double center, double degrees)
{
    std::vector<GradientMilestone> stops;
    for (int i = 0; i <= 8; ++i) {
        const double position = i / 8.;
        double h = center + (position - 0.5) * 2. * degrees / 360.;
        h -= std::floor(h);
        float r, g, b;
        rtengine::Color::hsv2rgb01(h, 0.8f, 0.9f, r, g, b);
        stops.emplace_back(position, r, g, b);
    }
    return stops;
}

} // namespace slidercolors
