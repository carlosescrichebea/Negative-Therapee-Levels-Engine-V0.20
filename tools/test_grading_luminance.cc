// c++ -std=c++11 -I. tools/test_grading_luminance.cc -o /tmp/test_grading_luminance
#include "rtengine/gradingluminance.h"
#include <cassert>
#include <iostream>

int main()
{
    const auto output = [](const std::array<double, 3>& values, double level, double strength = 100.) {
        const float input = level * 65535.;
        float r = input, g = input, b = input;
        rtengine::GradingLuminance(values, strength).apply(input, input, input, r, g, b);
        assert(r == g && g == b);
        return r;
    };
    for (double level : {0., 0.05, 0.2, 0.5, 0.8, 1., 2.}) {
        assert(output({{0., 0., 0.}}, level) == float(level * 65535.));
        assert(output({{100., 100., 100.}}, level, 0.) == float(level * 65535.));
        assert(std::abs(output({{50., 50., 50.}}, level) - float(level * 65535. * 2.)) < 0.02);
    }
    assert(output({{100., 0., 0.}}, 0.05) > output({{0., 0., 0.}}, 0.05));
    assert(output({{-100., 0., 0.}}, 0.05) < output({{0., 0., 0.}}, 0.05));
    assert(output({{100., 0., 0.}}, 0.8) == output({{0., 0., 0.}}, 0.8));
    assert(output({{0., 100., 0.}}, 0.5) > output({{0., 0., 0.}}, 0.5));
    assert(output({{0., 100., 0.}}, 0.05) == output({{0., 0., 0.}}, 0.05));
    assert(output({{0., 100., 0.}}, 0.95) == output({{0., 0., 0.}}, 0.95));
    assert(output({{0., 0., 100.}}, 0.95) > output({{0., 0., 0.}}, 0.95));
    assert(output({{0., 0., -100.}}, 0.95) < output({{0., 0., 0.}}, 0.95));
    assert(output({{0., 0., 100.}}, 0.05) == output({{0., 0., 0.}}, 0.05));
    assert(output({{100., 0., 0.}}, 0.05, 50.) < output({{100., 0., 0.}}, 0.05));
    // The color produced by the wheel must retain its channel ratios.
    float r = 4000.f, g = 2000.f, b = 1000.f;
    rtengine::GradingLuminance({{50., 0., 0.}}, 100.).apply(3000.f, 3000.f, 3000.f, r, g, b);
    assert(r / g == 2.f && g / b == 2.f);
    assert(r > 4000.f);
    // Zero luminance adjustments leave pre-existing color grading untouched.
    r = -12.f; g = 75432.f; b = 123.45f;
    rtengine::GradingLuminance({{0., 0., 0.}}, 100.).apply(3000.f, 3000.f, 3000.f, r, g, b);
    assert(r == -12.f && g == 75432.f && b == 123.45f);
    std::cout << "Tonal luminance: neutral output, range isolation, direction, strength and color preservation passed\n";
}
