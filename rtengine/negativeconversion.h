/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <atomic>
#include "procparams.h"
#include "negativeautobrightness.h"
#include "negativescannerlook.h"

namespace rtengine
{
inline unsigned nextNegativeInputRequest()
{
    static std::atomic<unsigned> sequence{0};
    return sequence.fetch_add(1, std::memory_order_relaxed) + 1;
}

inline bool negativeAlreadyConverted(const procparams::ProcParams &p)
{
    const auto &n = p.negativeLevels;
    return n.enabled || n.hasAuto || n.hasRawWBReference || p.filmNegative.enabled;
}

inline void prepareNegativeDetailTools(procparams::ProcParams &out, const procparams::ProcParams &source)
{
    if (source.negativeLevels.autoSharpening) {
        out.sharpening = source.sharpening;
        out.sharpening.enabled = true;
    }
    if (source.negativeLevels.autoMicrocontrast) {
        out.sharpenMicro = source.sharpenMicro;
        out.sharpenMicro.enabled = true;
    }
    if (source.negativeLevels.autoImpulseDenoise) {
        out.impulseDenoise = source.impulseDenoise;
        out.impulseDenoise.enabled = true;
    }
    if (source.negativeLevels.autoDenoise) {
        out.dirpyrDenoise = source.dirpyrDenoise;
        out.dirpyrDenoise.enabled = true;
    }
}

inline void prepareNegativeColorConversion(procparams::ProcParams& out)
{
    auto& color = out.raw.colorNeutralization;
    color.enabled = out.negativeLevels.autoPositiveColor;
    if (color.enabled) {
        color.neutralization = 50.;
        color.compression = 15.;
    }
    // Skin remains an explicit choice after starting a new conversion.
    color.skinEnabled = false;
}

inline procparams::ProcParams prepareNegativeConversion(const procparams::ProcParams &source, bool monochrome)
{
    procparams::ProcParams out;
    out.coarse = source.coarse;
    out.rotate = source.rotate;
    out.raw.colorNeutralization = source.raw.colorNeutralization;
    out.negativeLevels.autoPositiveColor = source.negativeLevels.autoPositiveColor;
    prepareNegativeColorConversion(out);
    auto &n = out.negativeLevels;
    const auto &s = source.negativeLevels;
    n.area = s.area;
    n.areaFollowsBorder = s.areaFollowsBorder;
    n.border = s.border;
    n.autoBrightness = s.autoBrightness;
    n.autoRGBBalance = s.autoRGBBalance;
    n.protectHighlights = s.protectHighlights;
    n.protectShadows = s.protectShadows;
    n.preserveRange = s.preserveRange;
    n.autoMicrocontrast = s.autoMicrocontrast;
    n.autoImpulseDenoise = s.autoImpulseDenoise;
    n.autoDenoise = s.autoDenoise;
    n.autoSharpening = s.autoSharpening;
    n.frontierEnabled = s.frontierEnabled;
    n.frontierStrength = s.frontierStrength;
    n.scannerLook = s.scannerLook;
    n.autoFrontier = s.autoFrontier;
    n.frontierAutoPending = !negativeAlreadyConverted(source) || s.frontierAutoPending;
    n.enabled = true;
    n.monochrome = monochrome;
    n.rawWBReferencePending = true;
    out.blackwhite.enabled = monochrome;
    out.wb.enabled = true;
    out.wb.method = "autold";
    prepareNegativeDetailTools(out, source);
    return out;
}

struct NegativeAutoResult {
    bool valid = false, rgbFailed = false, brightnessAdjusted = false;
};

template <class Histogram>
NegativeAutoResult resolveNegativeAuto(procparams::ProcParams &out, const std::array<Histogram, 3> &hist,
                                       double safeBlack = 9. / 255., double safeWhite = 252. / 255.)
{
    NegativeAutoResult result;
    auto &n = out.negativeLevels;
    std::array<double, 3> b, w;
    for (int c = 0; c < 3; ++c) {
        if (!negativeLevelBounds(hist[c], hist[c].size(), b[c], w[c], n.protectShadows, n.protectHighlights)) return result;
        // Outward quantisation retains complete histogram bins. The conventional
        // branch intentionally keeps its original nearest rounding unchanged.
        b[c] = (n.protectShadows ? std::floor(b[c] * 10000.) : std::round(b[c] * 10000.)) / 10000.;
        w[c] = (n.protectHighlights ? std::ceil(w[c] * 10000.) : std::round(w[c] * 10000.)) / 10000.;
        double unused = 1.;
        sanitizeNegativeLevels(b[c], w[c], unused);
    }
    n.black = b;
    n.white = w;
    if (n.protectShadows || n.protectHighlights) protectNegativeOutputLevels(n.outputBlack, n.outputWhite,
        n.protectShadows ? safeBlack : 0., n.protectHighlights ? safeWhite : 1.);
    if (n.autoRGBBalance && !n.monochrome) {
        result.rgbFailed = !autoNegativeWhiteBalance(hist, n.black, n.white, n.gamma, n.outputBlack, n.outputWhite, n.protectShadows, n.protectHighlights);
        for (auto &gamma : n.gamma)
            gamma = std::round(gamma * 100.) / 100.;
    }
    int brightness = 0;
    result.brightnessAdjusted = n.autoBrightness && estimateNegativeBrightness(hist, n.black, n.white,
                                                        n.gamma, n.outputBlack, n.outputWhite, n.monochrome, brightness, n.protectShadows, n.protectHighlights);
    if (result.brightnessAdjusted) {
        out.toneCurve.brightness = brightness;
        out.toneCurve.autoexp = false;
        out.toneCurve.histmatching = false;
        out.toneCurve.fromHistMatching = false;
    }
    n.lastAutoBlack = n.black;
    n.lastAutoWhite = n.white;
    n.lastAutoGamma = n.gamma;
    if (n.frontierAutoPending && n.autoFrontier && !n.monochrome) {
        n.frontierEnabled = true;
        n.frontierStrength = negativeScannerLook(n.scannerLook).defaultStrength;
    }
    n.frontierAutoPending = false;
    n.hasAuto = true;
    prepareNegativeDetailTools(out, out);
    result.valid = true;
    return result;
}
} // namespace rtengine
