// Headless checks. Arguments: resources, temporary PP3 prefix. Link with GUI objects except main.cc.o.
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <giomm.h>
#include "rtgui/options.h"
#include "rtgui/paramsedited.h"
#include "rtengine/colormixerspace.h"
#include "rtengine/iccstore.h"
#include "rtengine/procparams.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " line " + std::to_string(__LINE__)); } while(false)
using namespace rtengine;
using namespace rtengine::procparams;
int main(int argc, char** argv)
{
    CHECK(argc == 3); Gio::init(); App::get().setArgv0(argv[1]); Options::load();
    auto store = ICCStore::getInstance();
    for (const char* profile : {"sRGB", "ProPhoto", "Adobe RGB", "Rec2020"}) {
        ColorMixerSpace space(store->workingSpaceMatrix(profile), store->workingSpaceInverseMatrix(profile));
        // This visible foliage green was classified as yellow in linear ProPhoto.
        float r = 100.f * 257.f, g = 125.f * 257.f, b = 80.f * 257.f;
        space.toWorking(r, g, b);
        float h, s, v; Color::rgb2hsvtc(r, g, b, h, s, v);
        if (std::string(profile) == "ProPhoto") CHECK(h * 60.f < 90.f);
        space.toPerceptual(r, g, b); Color::rgb2hsvtc(r, g, b, h, s, v);
        CHECK(h * 60.f > 90.f && std::abs(h * 60.f - 93.33333f) < 0.002f);
        // Every named family retains its hue across the working-space boundary.
        for (float hue : {0.f, 1.f/12.f, 1.f/6.f, 1.f/3.f, 0.5f, 2.f/3.f, 0.75f, 11.f/12.f}) {
            Color::hsv2rgb(hue, 0.7f, 0.6f, r, g, b);
            space.toWorking(r, g, b); space.toPerceptual(r, g, b);
            Color::rgb2hsvtc(r, g, b, h, s, v);
            float distance = std::abs(h / 6.f - hue); distance = std::min(distance, 1.f - distance);
            CHECK(distance < 1.e-5f);
        }
        // No clipping of signed or above-white working RGB during conversion.
        for (int i = 0; i < 256; ++i) {
            r = (i * 331 % 95000) - 10000.f;
            g = (i * 193 % 90000) - 5000.f;
            b = (i * 971 % 100000) - 12000.f;
            const float rr = r, gg = g, bb = b;
            space.toPerceptual(r, g, b); space.toWorking(r, g, b);
            CHECK(std::isfinite(r) && std::abs(r - rr) < 1.f);
            CHECK(std::isfinite(g) && std::abs(g - gg) < 1.f);
            CHECK(std::isfinite(b) && std::abs(b - bb) < 1.f);
        }
        std::cout << "PASS: hue and extended RGB round trip in " << profile << '\n';
    }
    const std::string prefix = argv[2];
    const std::string legacy = prefix + "-legacy.pp3";
    std::ofstream(legacy) << "[Version]\nVersion=352\n[HSV Equalizer]\nEnabled=true\nHCurve=0;\nSCurve=0;\nVCurve=0;\n";
    ProcParams old, modern, reloaded;
    ParamsEdited edited(false);
    CHECK(old.load(legacy, &edited) == 0);
    CHECK(!old.hsvequalizer.colorManaged && edited.hsvequalizer.colorManaged);
    CHECK(modern.hsvequalizer.colorManaged);
    modern.hsvequalizer.enabled = true;
    auto changedModel = old;
    changedModel.hsvequalizer.colorManaged = true;
    CHECK(changedModel.hsvequalizer != old.hsvequalizer);
    ParamsEdited common(true);
    common.initFrom({old, changedModel});
    CHECK(!common.hsvequalizer.colorManaged && common.hsvequalizer.hcurve);
    CHECK(old.save(prefix + "-old-saved.pp3") == 0);
    CHECK(reloaded.load(prefix + "-old-saved.pp3") == 0 && reloaded.hsvequalizer == old.hsvequalizer);
    CHECK(modern.save(prefix + "-new-saved.pp3") == 0);
    CHECK(reloaded.load(prefix + "-new-saved.pp3") == 0 && reloaded.hsvequalizer == modern.hsvequalizer);
    CHECK(old.hsvequalizer != modern.hsvequalizer);
    ParamsEdited partial(false); partial.hsvequalizer.colorManaged = true;
    partial.combine(old, modern, true); CHECK(old.hsvequalizer.colorManaged);
    std::cout << "PASS: legacy/new model persistence, equality and partial profiles\n";
}
