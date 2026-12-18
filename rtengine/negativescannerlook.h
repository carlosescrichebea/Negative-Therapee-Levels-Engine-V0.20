/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <array>
#include <string>

namespace rtengine {
struct NegativeScannerLook {
    const char* id;
    const char* labelKey;
    double defaultStrength;
};

inline const std::array<NegativeScannerLook, 1>& negativeScannerLooks()
{
    static const std::array<NegativeScannerLook, 1> looks{{{"frontier", "TP_RGBLEVELS_FRONTIER", 25.}}};
    return looks;
}

inline const NegativeScannerLook& negativeScannerLook(const std::string& id)
{
    for (const auto& look : negativeScannerLooks()) if (id == look.id) return look;
    return negativeScannerLooks().front();
}
} // namespace rtengine
