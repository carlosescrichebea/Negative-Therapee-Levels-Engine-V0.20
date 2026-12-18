/* Reference implementation before preview optimizations; regression/benchmark only. */
#pragma once

// Point-curve builder before the processor cache and identical-channel sharing.
class ReferencePointCurveLUT {
    LUTf tables[3];
public:
    explicit ReferencePointCurveLUT(const PointCurvesParams& params) {
        if (!params.enabled) return;
        LUTf master;
        CurveFactory::RGBCurve(safePointCurve(params.curves[0]), master, 1);
        for (int c = 0; c < 3; ++c) {
            LUTf channel;
            CurveFactory::RGBCurve(safePointCurve(params.curves[c + 1]), channel, 1);
            if (!master && !channel) continue;
            tables[c](65536, 0);
            for (int i = 0; i < 65536; ++i) {
                const float value = master ? master[i] : float(i);
                tables[c][i] = channel ? channel[value] : value;
            }
        }
    }
    float apply(int channel, float value) const {
        return tables[channel] && value >= 0.f && value <= 65535.f ? tables[channel][value] : value;
    }
};

void referenceNegative(Imagefloat* image, LUTu* histogram, const ProcParams* params, bool multiThread)
{
    const auto& p = params->negativeLevels;
    if (histogram) {
        for (int c = 0; c < 3; ++c) {
            histogram[c](4096);
            histogram[c].clear();
        }
    }
    if (!p.enabled) {
        return;
    }

    LUTf inverse;
    CurveFactory::RGBCurve({DCT_Spline, 0., 1., 1., 0.}, inverse, 1);
    LUTf levels[3];
    for (int c = 0; c < 3; ++c) {
        levels[c](65536);
        const int channel = p.monochrome ? 0 : c;
        double black = p.black[channel], white = p.white[channel], gamma = p.gamma[channel];
        sanitizeNegativeLevels(black, white, gamma);
        for (int i = 0; i < 65536; ++i) {
            const double positive = Color::gamma2curve[p.monochrome ? float(i) : inverse[i]] / 65535.;
            const float value = applyNegativeLevels(positive, black, white, gamma) * 65535.;
            levels[c][i] = Color::igammatab_srgb[value];
        }
    }
    const int width = image->getWidth();
    const int height = image->getHeight();
    const auto sample = negativeLevelsSampleRect(width, height, p.area, p.border);
    const TMatrix matrix = ICCStore::getInstance()->workingSpaceMatrix(params->icm.workingProfile);
#ifdef _OPENMP
    #pragma omp parallel if (multiThread)
#endif
    {
        LUTu local[3];
        if (histogram) {
            for (auto& h : local) {
                h(4096);
                h.clear();
            }
        }
#ifdef _OPENMP
        #pragma omp for schedule(static)
#endif
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                float* channels[3] = {&image->r(y, x), &image->g(y, x), &image->b(y, x)};
                // Invert first, then form a single positive luminance channel.
                // Mixing the negative before inversion would change the result.
                float gray = 0.f;
                if (p.monochrome) {
                    for (int c = 0; c < 3; ++c) {
                        const float input = *channels[c];
                        gray += std::isfinite(input) ? matrix[1][c] * inverse[LIM(input, 0.f, 65535.f)] : input;
                    }
                }
                for (int c = 0; c < 3; ++c) {
                    const float input = p.monochrome ? gray : *channels[c];
                    if (!std::isfinite(input)) {
                        continue;
                    }
                    const float value = LIM(input, 0.f, 65535.f);
                    if (histogram && x >= sample[0] && x < sample[2] && y >= sample[1] && y < sample[3]) {
                        int bin = LIM(int(Color::gamma2curve[value] / 16.f), 0, 4095);
                        // negativeLevelBounds expects negative-oriented bins.
                        if (p.monochrome) bin = 4095 - bin;
                        ++local[c][bin];
                    }
                    *channels[c] = levels[c][value];
                }
            }
        }
        if (histogram) {
#ifdef _OPENMP
            #pragma omp critical(negative_levels_histogram)
#endif
            {
                for (int c = 0; c < 3; ++c) {
                    histogram[c] += local[c];
                }
            }
        }
    }
}

void referenceHistograms(const LabImage& lab, const Image8& rgb,
                         int x1, int y1, int x2, int y2,
                         const std::array<LUTu*, 5>& histograms)
{
#ifdef _OPENMP
    #pragma omp parallel sections
#endif
    {
#ifdef _OPENMP
        #pragma omp section
#endif
        {
            histograms[0]->clear();
            for (int y = y1; y < y2; ++y)
                for (int x = x1; x < x2; ++x)
                    ++(*histograms[0])[int(std::sqrt(lab.a[y][x] * lab.a[y][x] + lab.b[y][x] * lab.b[y][x]) / 188.f)];
        }
#ifdef _OPENMP
        #pragma omp section
#endif
        {
            histograms[1]->clear();
            for (int y = y1; y < y2; ++y)
                for (int x = x1; x < x2; ++x)
                    ++(*histograms[1])[int(lab.L[y][x] / 128.f)];
        }
#ifdef _OPENMP
        #pragma omp section
#endif
        {
            for (int c = 2; c < 5; ++c) histograms[c]->clear();
            for (int y = y1; y < y2; ++y) {
                auto row = rgb.data + (std::size_t(y) * rgb.getWidth() + x1) * 3;
                for (int x = x1; x < x2; ++x)
                    for (int c = 2; c < 5; ++c) ++(*histograms[c])[*row++];
            }
        }
    }
}
