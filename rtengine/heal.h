/*
 * This file is part of RawTherapee.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * RawTherapee is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * RawTherapee is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with RawTherapee. If not, see <https://www.gnu.org/licenses/>.
 *
 * Algorithm adapted from darktable src/common/heal.c:
 * Copyright (C) 2017-2024 darktable developers.
 * Based on GIMP's Healing Tool by Jean-Yves Couleaud, and
 * T. Georgiev, "Photoshop Healing Brush: a Tool for Seamless Cloning".
 * https://github.com/darktable-org/darktable/blob/master/src/common/heal.c
 *
 * This implementation uses planar RGB and a coarse-to-fine initialization.
 * Solve Laplace(destination - source) = 0 within the mask, retaining
 * destination - source outside it as Dirichlet boundary conditions.
 */
#ifndef RTENGINE_HEAL_H
#define RTENGINE_HEAL_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace rtengine {
namespace healing {

// Values use RawTherapee's floating RGB scale (nominal white = 65535).
// The mask is coverage; feathering is applied by the caller after the solve.
inline void solve(std::vector<float>& difference, const std::vector<float>& mask, int width, int height)
{
    if (width < 1 || height < 1) {
        return;
    }
    // Initialize large patches on a pyramid rather than propagating the border
    // across hundreds of full-resolution iterations. Coarse boundary cells stay
    // fixed whenever their footprint includes an unmasked pixel.
    if (width > 32 && height > 32) {
        const int cw = (width + 1) / 2;
        const int ch = (height + 1) / 2;
        std::vector<float> coarse(size_t(cw) * ch * 3, 0.f);
        std::vector<float> coverage(size_t(cw) * ch, 1.f);
        for (int y = 0; y < ch; ++y) {
            for (int x = 0; x < cw; ++x) {
                const size_t k = size_t(y) * cw + x;
                int count = 0;
                for (int yy = 2*y; yy < std::min(2*y+2, height); ++yy) {
                    for (int xx = 2*x; xx < std::min(2*x+2, width); ++xx) {
                        const size_t i = size_t(yy) * width + xx;
                        coverage[k] = std::min(coverage[k], mask[i]);
                        for (int c = 0; c < 3; ++c) {
                            coarse[3*k+c] += difference[3*i+c];
                        }
                        ++count;
                    }
                }
                for (int c = 0; c < 3; ++c) {
                    coarse[3*k+c] /= count;
                }
            }
        }
        solve(coarse, coverage, cw, ch);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t i = size_t(y) * width + x;
                if (mask[i] <= 0.f) {
                    continue;
                }
                const int x0 = x/2, y0 = y/2;
                const int x1 = std::min(x0+1, cw-1), y1 = std::min(y0+1, ch-1);
                const float fx = (x & 1) * .5f, fy = (y & 1) * .5f;
                for (int c = 0; c < 3; ++c) {
                    difference[3*i+c] =
                        (1-fy) * ((1-fx)*coarse[3*(size_t(y0)*cw+x0)+c] + fx*coarse[3*(size_t(y0)*cw+x1)+c]) +
                        fy * ((1-fx)*coarse[3*(size_t(y1)*cw+x0)+c] + fx*coarse[3*(size_t(y1)*cw+x1)+c]);
                }
            }
        }
    }
    std::vector<size_t> cells[2], edges[2];
    int left = width, right = -1, top = height, bottom = -1;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (mask[size_t(y)*width+x] > 0.f) {
                left = std::min(left, x); right = std::max(right, x);
                top = std::min(top, y); bottom = std::max(bottom, y);
                auto& list = x > 0 && y > 0 && x < width-1 && y < height-1 ? cells[(x+y)&1] : edges[(x+y)&1];
                list.push_back(size_t(y)*width+x);
            }
        }
    }
    const size_t count = cells[0].size() + cells[1].size() + edges[0].size() + edges[1].size();
    if (!count) {
        return;
    }
    // darktable's empirical factor is calibrated for round brushes. Limit its
    // effective diameter for long thin strokes, whose area otherwise drives
    // omega too close to 2 and slows convergence across the narrow dimension.
    const int narrow = std::min(right-left+1, bottom-top+1);
    const int wide = std::max(right-left+1, bottom-top+1);
    const float extent = wide > 2*narrow ? std::min(std::sqrt(float(count)), .886f*narrow) : std::sqrt(float(count));
    const float omega = 2.f - 1.f / (.1575f * extent + .8f);
    const float tolerance = 65535.f * (.1f / 255.f) * omega * .25f;
    for (int iteration = 0; iteration < 500; ++iteration) {
        double error = 0;
        for (int parity = 0; parity < 2; ++parity) {
#ifdef _OPENMP
#pragma omp parallel for reduction(+:error) if(count > 16384)
#endif
            for (size_t n = 0; n < cells[parity].size(); ++n) {
                const size_t i = cells[parity][n];
                for (int c = 0; c < 3; ++c) {
                    const float average = .25f * (difference[3*(i-1)+c] + difference[3*(i+1)+c]
                        + difference[3*(i-width)+c] + difference[3*(i+width)+c]);
                    const float delta = omega * (average - difference[3*i+c]);
                    difference[3*i+c] += delta;
                    error += double(delta) * delta;
                }
            }
            // At a clipped image edge, use the existing neighbors only, as in
            // darktable. The unmasked halo remains fixed everywhere else.
            for (size_t i : edges[parity]) {
                const int x = i % width, y = i / width;
                const int neighbors = (x > 0) + (y > 0) + (x+1 < width) + (y+1 < height);
                if (!neighbors) {
                    continue;
                }
                for (int c = 0; c < 3; ++c) {
                    float sum = 0;
                    if (x > 0) sum += difference[3*(i-1)+c];
                    if (y > 0) sum += difference[3*(i-width)+c];
                    if (x+1 < width) sum += difference[3*(i+1)+c];
                    if (y+1 < height) sum += difference[3*(i+width)+c];
                    const float delta = omega * (sum/neighbors - difference[3*i+c]);
                    difference[3*i+c] += delta;
                    error += double(delta)*delta;
                }
            }
        }
        if (error < double(tolerance)*tolerance) {
            break;
        }
    }
}

inline float segmentDistance(float x, float y, float ax, float ay, float bx, float by)
{
    const float dx = bx-ax, dy = by-ay;
    const float length = dx*dx + dy*dy;
    const float t = length > 0.f ? std::max(0.f, std::min(1.f, ((x-ax)*dx+(y-ay)*dy)/length)) : 0.f;
    return std::hypot(x-ax-t*dx, y-ay-t*dy);
}

} // namespace healing
} // namespace rtengine
#endif
