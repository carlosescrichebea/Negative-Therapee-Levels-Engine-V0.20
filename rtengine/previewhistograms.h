/* This file is part of RawTherapee, licensed under GPLv3 or later. */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "LUT.h"
#include "image8.h"
#include "labimage.h"

#ifdef _OPENMP
#include <omp.h>
#endif

namespace rtengine {

// Build the five 256-bin display histograms together. Private bins avoid
// contention in the pixel loop and let large previews use more than three cores.
inline void computePreviewHistograms(const LabImage& lab, const Image8& rgb,
                                     int x1, int y1, int x2, int y2,
                                     const std::array<LUTu*, 5>& histograms)
{
    for (auto histogram : histograms) histogram->clear();
#ifdef _OPENMP
    const auto pixels = static_cast<std::int64_t>(x2 - x1) * (y2 - y1);
    const int threads = static_cast<int>(std::min<std::int64_t>(
        std::min(omp_get_max_threads(), std::max(1, y2 - y1)), std::max<std::int64_t>(1, pixels / 16384)));
    #pragma omp parallel num_threads(threads) if(threads > 1)
#endif
    {
        alignas(64) std::array<std::array<std::uint32_t, 256>, 5> bins{};
#ifdef _OPENMP
        #pragma omp for schedule(static)
#endif
        for (int y = y1; y < y2; ++y) {
            const auto row = rgb.data + (static_cast<std::size_t>(y) * rgb.getWidth() + x1) * 3;
            for (int x = x1, offset = 0; x < x2; ++x, offset += 3) {
                const float a = lab.a[y][x], b = lab.b[y][x];
                ++bins[0][std::max(0, std::min(255, int(std::sqrt(a * a + b * b) / 188.f)))];
                ++bins[1][std::max(0, std::min(255, int(lab.L[y][x] / 128.f)))];
                ++bins[2][row[offset]];
                ++bins[3][row[offset + 1]];
                ++bins[4][row[offset + 2]];
            }
        }
#ifdef _OPENMP
        #pragma omp critical(preview_histogram_merge)
#endif
        {
            for (int c = 0; c < 5; ++c) {
                for (int i = 0; i < 256; ++i) (*histograms[c])[i] += bins[c][i];
            }
        }
    }
}

} // namespace rtengine
