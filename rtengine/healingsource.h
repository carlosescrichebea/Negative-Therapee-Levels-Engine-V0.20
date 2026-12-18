/*
 * This file is part of RawTherapee.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * RawTherapee is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 3 or later.
 * It is distributed WITHOUT ANY WARRANTY; see <https://www.gnu.org/licenses/>.
 */
#ifndef RTENGINE_HEALINGSOURCE_H
#define RTENGINE_HEALINGSOURCE_H
#include "heal.h"
#include <array>
#include <cstddef>
#include <limits>

namespace rtengine {
namespace healing {

inline void rasterizeSegment(std::vector<float>& mask, int width, int height,
                             float ax, float ay, float bx, float by, float radius, float outer)
{
    const int x0 = std::max(0, int(std::floor(std::min(ax,bx)-outer)));
    const int y0 = std::max(0, int(std::floor(std::min(ay,by)-outer)));
    const int x1 = std::min(width-1, int(std::ceil(std::max(ax,bx)+outer)));
    const int y1 = std::min(height-1, int(std::ceil(std::max(ay,by)+outer)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float distance = segmentDistance(x,y,ax,ay,bx,by);
            const float alpha = distance <= radius ? 1.f :
                (outer > radius ? std::max(0.f, std::min(1.f,(outer-distance)/(outer-radius))) : 0.f);
            mask[size_t(y)*width+x] = std::max(mask[size_t(y)*width+x],alpha);
        }
    }
}

struct SourceOffset {
    int x = 0, y = 0;
    bool found = false;
};

// Search on a canonical, bounded-resolution neighborhood. Compare the unpainted
// boundary context after removing a per-channel lighting offset. Exclude all
// candidates whose source footprint touches the painted destination, then favor
// matching texture/color and nearby sources. The same search is used at every
// preview scale and on export; no random state or preview pixels are involved.
inline SourceOffset chooseSource(const std::vector<float>& rgb, const std::vector<float>& mask,
                                 int width, int height, int searchRadius)
{
    SourceOffset result;
    std::vector<size_t> painted, boundary;
    int left = width, right = -1, top = height, bottom = -1;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t i = size_t(y)*width+x;
            if (mask[i] > 0.f) {
                painted.push_back(i);
                left = std::min(left,x); right = std::max(right,x);
                top = std::min(top,y); bottom = std::max(bottom,y);
            } else if ((x > 0 && mask[i-1] > 0.f) || (y > 0 && mask[i-width] > 0.f)
                       || (x+1 < width && mask[i+1] > 0.f) || (y+1 < height && mask[i+width] > 0.f)) {
                boundary.push_back(i);
            }
        }
    }
    if (painted.empty() || boundary.empty()) {
        return result;
    }
    const size_t stride = std::max(size_t(1), boundary.size()/256);
    std::vector<size_t> samples;
    for (size_t n = 0; n < boundary.size(); n += stride) {
        samples.push_back(boundary[n]);
    }
    double best = std::numeric_limits<double>::infinity();
    const int step = std::max(1,searchRadius/12);
    // Include the exact zero coordinate on both axes, even when searchRadius is
    // not divisible by step. Offset (0,0) is never a valid candidate.
    const int steps = searchRadius/step;
    for (int gy = -steps; gy <= steps; ++gy) {
        for (int gx = -steps; gx <= steps; ++gx) {
            const int dx = gx*step, dy = gy*step;
            if ((!dx && !dy) || dx*dx+dy*dy > searchRadius*searchRadius
                || left+dx < 1 || top+dy < 1 || right+dx >= width-1 || bottom+dy >= height-1) {
                continue;
            }
            const int offset = dy*width+dx;
            bool overlaps = false;
            for (size_t i : painted) {
                if (mask[size_t(ptrdiff_t(i)+offset)] > 0.f) {
                    overlaps = true;
                    break;
                }
            }
            if (overlaps) {
                continue;
            }
            std::array<double,3> mean{{0.,0.,0.}}, squared{{0.,0.,0.}};
            for (size_t i : samples) {
                const size_t j = size_t(ptrdiff_t(i)+offset);
                for (int c = 0; c < 3; ++c) {
                    const double difference = rgb[3*j+c]-rgb[3*i+c];
                    mean[c] += difference;
                    squared[c] += difference*difference;
                }
            }
            double score = 0;
            for (int c = 0; c < 3; ++c) {
                mean[c] /= samples.size();
                score += std::max(0.,squared[c]/samples.size()-mean[c]*mean[c]) + .005*mean[c]*mean[c];
            }
            // A sub-code-value tie breaker makes flat areas choose nearby sources.
            score += .01 * double(dx*dx+dy*dy) / (searchRadius*searchRadius);
            if (score < best) {
                best = score;
                result.x = dx;
                result.y = dy;
                result.found = true;
            }
        }
    }
    return result;
}

} // namespace healing
} // namespace rtengine
#endif
