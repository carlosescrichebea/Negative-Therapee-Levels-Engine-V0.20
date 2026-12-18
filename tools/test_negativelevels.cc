// Standalone algorithm checks: c++ -std=c++11 -I. tools/test_negativelevels.cc -o /tmp/test_negativelevels
#include "rtengine/negativelevels.h"

#include <array>
#include <cassert>
#include <cmath>
#include <limits>

int main()
{
    // A single rare sample in either tail must survive protected metering.
    std::array<unsigned, 4096> tails{};
    tails[0] = tails[4095] = 1; tails[800] = tails[3200] = 100000;
    double legacyB, legacyW, protectedB, protectedW;
    assert(rtengine::negativeLevelBounds(tails, tails.size(), legacyB, legacyW));
    assert(rtengine::negativeLevelBounds(tails, tails.size(), protectedB, protectedW, true, true));
    assert(legacyB > 0. && legacyW < 1.);
    assert(protectedB == 0. && protectedW == 1.);
    for (unsigned i = 0; i < tails.size(); ++i) if (tails[i]) {
        const double positive = 1. - (i + .5) / tails.size();
        const double value = rtengine::applyNegativeLevels(positive, protectedB, protectedW, 1.);
        assert(value > 0. && value < 1.);
    }
    for (int attempt = 0; attempt < 1000; ++attempt) {
        std::array<double, 3> ob{{0., .01, .02}}, ow{{1., .97, .94}};
        if (attempt == 1) { ob = {{0., 0., 0.}}; ow = {{.001, .002, .003}}; }
        if (attempt == 2) { ob = {{.999, .998, .997}}; ow = {{1., 1., 1.}}; }
        const double lo = .01 + (attempt % 10) * .004, hi = .99 - (attempt % 7) * .003;
        rtengine::protectNegativeOutputLevels(ob, ow, lo, hi);
        for (int c = 0; c < 3; ++c) assert(ob[c] >= lo - 1e-14 && ow[c] <= hi + 1e-14 && ow[c] > ob[c]);
        const auto oldB = ob, oldW = ow;
        rtengine::protectNegativeOutputLevels(ob, ow, lo, hi);
        for (int c = 0; c < 3; ++c) { assert(std::abs(ob[c]-oldB[c]) < 1e-14); assert(std::abs(ow[c]-oldW[c]) < 1e-14); }
    }

    // Smooth tails retain fine ordering beyond endpoints missed by a preview.
    double previous = 0.;
    for (int i = -50000; i <= 60000; ++i) {
        const double x = i / 10000., y = rtengine::negativeLevelsSoftInput(x);
        assert(y > previous && y > 0. && y < 1.); previous = y;
        assert(std::abs(rtengine::negativeLevelsSoftInverse(y)-x) < 1e-8);
        assert(std::abs(y + rtengine::negativeLevelsSoftInput(1.-x)-1.) < 1e-12);
        if(x >= .02 && x <= .98) assert(x == y);
    }
    for(double knee:{.02,.98}) {
        const double derivative = (rtengine::negativeLevelsSoftInput(knee+1e-7)-rtengine::negativeLevelsSoftInput(knee-1e-7))/2e-7;
        assert(std::abs(derivative-1.)<1e-4);
    }
    assert(rtengine::applyNegativeLevels(.1,.2,.8,1.,true,true) < rtengine::applyNegativeLevels(.11,.2,.8,1.,true,true));
    assert(rtengine::applyNegativeLevels(.9,.2,.8,1.,true,true) < rtengine::applyNegativeLevels(.91,.2,.8,1.,true,true));
    for(auto point:{rtengine::NegativeLevelPoint::BLACK,rtengine::NegativeLevelPoint::MIDTONE,rtengine::NegativeLevelPoint::WHITE}) {
        std::array<double,3> b{{.03,.04,.02}},w{{.98,.99,.97}},g{{.9,1.2,1.1}};
        const std::array<double,3> sample=point==rtengine::NegativeLevelPoint::WHITE
            ? std::array<double,3>{{.979,.989,.969}}:point==rtengine::NegativeLevelPoint::BLACK
            ? std::array<double,3>{{.031,.041,.021}}:std::array<double,3>{{.42,.54,.47}};
        const std::array<double,3> ob{{.035,.035,.035}},ow{{.988,.988,.988}};
        assert(rtengine::neutralizeNegativeLevels(sample,point,b,w,g,ob,ow,true,true));
        const double gray=rtengine::applyNegativeLevels(sample[0],b[0],w[0],g[0],true,true);
        for(int c=1;c<3;++c) assert(std::abs(rtengine::applyNegativeLevels(sample[c],b[c],w[c],g[c],true,true)-gray)<1e-8);
    }

    // Automatic balance equalizes rendered means and is repeatable.
    std::array<std::array<unsigned, 256>, 3> wbHist{};
    wbHist[0][70] = 100; wbHist[0][130] = 100;
    wbHist[1][100] = 100; wbHist[1][160] = 100;
    wbHist[2][130] = 100; wbHist[2][190] = 100;
    const std::array<double, 3> wbBlack{{0., 0., 0.}}, wbWhite{{1., 1., 1.}};
    std::array<double, 3> wbGamma{{1., 1., 1.}};
    assert(rtengine::autoNegativeWhiteBalance(wbHist, wbBlack, wbWhite, wbGamma));
    double means[3]{};
    for (int c = 0; c < 3; ++c) for (unsigned i = 0; i < 256; ++i)
        means[c] += wbHist[c][i] * rtengine::applyNegativeLevels(
            1. - (i + 0.5) / 256., wbBlack[c], wbWhite[c], wbGamma[c]) / 200.;
    // The solver uses 24 bisections (gamma resolution about 6e-7).
    assert(std::abs(means[0] - means[1]) < 1e-6);
    assert(std::abs(means[1] - means[2]) < 1e-6);
    const auto balanced = wbGamma;
    assert(rtengine::autoNegativeWhiteBalance(wbHist, wbBlack, wbWhite, wbGamma));
    for (int c = 0; c < 3; ++c) assert(std::abs(balanced[c] - wbGamma[c]) < 1e-6);
    const auto beforeInvalid = wbGamma;
    wbHist[1].fill(0);
    assert(!rtengine::autoNegativeWhiteBalance(wbHist, wbBlack, wbWhite, wbGamma));
    assert(wbGamma == beforeInvalid);
    // All samples clipped by endpoints must fail without mutating controls.
    for (auto& channel : wbHist) { channel.fill(0); channel[255] = 100; }
    const std::array<double, 3> clippedBlack{{0.1, 0.1, 0.1}};
    assert(!rtengine::autoNegativeWhiteBalance(wbHist, clippedBlack, wbWhite, wbGamma));
    assert(wbGamma == beforeInvalid);

    for (const double gamma : {0.1, 0.5, 1., 2., 10.}) {
        assert(rtengine::applyNegativeLevels(0.2, 0.2, 0.8, gamma) == 0.);
        assert(rtengine::applyNegativeLevels(0.8, 0.2, 0.8, gamma) == 1.);
        double last = -1.;
        for (int i = 0; i <= 1000; ++i) {
            const double v = rtengine::applyNegativeLevels(i / 1000., 0.2, 0.8, gamma);
            assert(v >= last && v >= 0. && v <= 1.);
            last = v;
        }
    }
    assert(std::abs(rtengine::applyNegativeLevels(0.5, 0.2, 0.8, 1.) - 0.5) < 1e-12);
    assert(rtengine::applyNegativeLevels(0.5, 0., 1., 2.) > 0.5);
    assert(rtengine::applyNegativeLevels(0.5, 0., 1., 0.5) < 0.5);
    double badBlack = 1., badWhite = 0., badGamma = 0.;
    rtengine::sanitizeNegativeLevels(badBlack, badWhite, badGamma);
    assert(badWhite > badBlack && badGamma > 0.);
    assert(std::isfinite(rtengine::applyNegativeLevels(0.5, badBlack, badWhite, badGamma)));

    assert(rtengine::negativeLevelsMargin(1000, 0.) == 0);
    assert(rtengine::negativeLevelsMargin(1000, 5.) == 50);
    assert(rtengine::negativeLevelsMargin(600, 5.) == 30);
    assert(rtengine::negativeLevelsMargin(101, 5.) == 5);
    assert(rtengine::negativeLevelsMargin(1, 49.) == 0);
    assert(rtengine::negativeLevelsMargin(2, 49.) == 0);
    assert(rtengine::negativeLevelsMargin(100, 100.) == 49);
    assert(rtengine::negativeLevelsMargin(100, -1.) == 0);
    assert(rtengine::negativeLevelsMargin(100, std::numeric_limits<double>::quiet_NaN()) == 0);

    const std::array<double, 4> full{{0., 0., 1., 1.}};
    const std::array<double, 4> selection{{0.1, 0.2, 0.8, 0.9}};
    assert(rtengine::negativeLevelsArea(selection) == selection);
    assert(rtengine::negativeLevelsArea({{0.8, 0., 0.1, 1.}}) == full);
    assert(rtengine::negativeLevelsArea({{0., 0., std::numeric_limits<double>::quiet_NaN(), 1.}}) == full);
    assert((rtengine::negativeLevelsSampleRect(100, 100, selection, 49.) == std::array<int, 4>{{10, 20, 80, 90}}));
    assert((rtengine::negativeLevelsSampleRect(100, 60, full, 10.) == std::array<int, 4>{{10, 6, 90, 54}}));
    assert((rtengine::negativeLevelsSampleRect(1, 1, selection, 49.) == std::array<int, 4>{{0, 0, 1, 1}}));
    assert((rtengine::negativeLevelsSampleRect(0, 0, selection, 0.) == std::array<int, 4>{{0, 0, 0, 0}}));

    // A bright frame must stop affecting Auto when excluded from sampling.
    for (const double border : {0., 10.}) {
        std::array<unsigned, 4096> framed{};
        const int mx = rtengine::negativeLevelsMargin(100, border);
        const int my = rtengine::negativeLevelsMargin(60, border);
        for (int y = my; y < 60 - my; ++y) {
            for (int x = mx; x < 100 - mx; ++x) {
                const bool frame = x < 10 || x >= 90 || y < 6 || y >= 54;
                ++framed[frame ? 4095 : (x < 50 ? 1000 : 3000)];
            }
        }
        double b, w;
        assert(rtengine::negativeLevelBounds(framed, framed.size(), b, w));
        assert(b == (border == 0. ? 0. : 1095. / 4096.));
        assert(w == 3096. / 4096.);
    }

    // Each pipette removes a cast while changing only its selected group.
    using rtengine::NegativeLevelPoint;
    for (auto point : {NegativeLevelPoint::BLACK, NegativeLevelPoint::MIDTONE, NegativeLevelPoint::WHITE}) {
        const std::array<double, 3> sample = point == NegativeLevelPoint::BLACK
            ? std::array<double, 3>{{0.12, 0.16, 0.14}}
            : point == NegativeLevelPoint::WHITE ? std::array<double, 3>{{0.83, 0.91, 0.88}}
            : std::array<double, 3>{{0.42, 0.54, 0.47}};
        std::array<double, 3> b{{0.03, 0.04, 0.02}}, w{{0.98, 0.99, 0.97}}, g{{0.9, 1.2, 1.1}};
        const auto oldB = b, oldW = w, oldG = g;
        assert(rtengine::neutralizeNegativeLevels(sample, point, b, w, g));
        const double gray = rtengine::applyNegativeLevels(sample[0], b[0], w[0], g[0]);
        assert(gray > 0. && gray < 1.);
        for (int c = 0; c < 3; ++c) {
            assert(std::abs(rtengine::applyNegativeLevels(sample[c], b[c], w[c], g[c]) - gray) < 1e-9);
        }
        if (point != NegativeLevelPoint::BLACK) assert(b == oldB);
        if (point != NegativeLevelPoint::WHITE) assert(w == oldW);
        if (point != NegativeLevelPoint::MIDTONE) assert(g == oldG);
        const auto settledB = b, settledW = w, settledG = g;
        assert(rtengine::neutralizeNegativeLevels(sample, point, b, w, g));
        for (int c = 0; c < 3; ++c) {
            assert(std::abs(b[c] - settledB[c]) < 1e-9);
            assert(std::abs(w[c] - settledW[c]) < 1e-9);
            assert(std::abs(g[c] - settledG[c]) < 1e-9);
        }
    }
    // Saturated, invalid and unattainable samples are rejected atomically.
    for (auto point : {NegativeLevelPoint::BLACK, NegativeLevelPoint::MIDTONE, NegativeLevelPoint::WHITE}) {
        std::array<double, 3> b{{0.1, 0.1, 0.1}}, w{{0.9, 0.9, 0.9}}, g{{1., 1., 1.}};
        const auto oldB = b, oldW = w, oldG = g;
        for (double invalid : {0., 1., std::numeric_limits<double>::quiet_NaN()}) {
            assert(!rtengine::neutralizeNegativeLevels({{invalid, 0.4, 0.5}}, point, b, w, g));
            assert(b == oldB && w == oldW && g == oldG);
        }
        assert(!rtengine::neutralizeNegativeLevels({{0.05, 0.5, 0.95}}, point, b, w, g));
        assert(b == oldB && w == oldW && g == oldG);
    }

    std::array<unsigned, 4096> hist{};
    double black, white;
    assert(!rtengine::negativeLevelBounds(hist, hist.size(), black, white));
    assert(black == 0. && white == 1.);

    hist[1200] = 100;
    assert(rtengine::negativeLevelBounds(hist, hist.size(), black, white));
    assert(black == 0. && white == 1.); // Constant channel: no artificial contrast.

    hist.fill(0);
    hist[0] = 1;
    hist[1000] = 5000;
    hist[3000] = 5000;
    hist[4095] = 1;
    assert(rtengine::negativeLevelBounds(hist, hist.size(), black, white));
    assert(black == 1095. / 4096. && white == 3096. / 4096.);

    // Independent channels with different occupied intervals.
    for (unsigned c = 0; c < 3; ++c) {
        hist.fill(0);
        hist[100 + c * 100] = 100;
        hist[2000 + c * 100] = 100;
        assert(rtengine::negativeLevelBounds(hist, hist.size(), black, white));
        assert(black == double(2095 - c * 100) / 4096.);
        assert(white == double(3996 - c * 100) / 4096.);
    }

    hist.fill(0);
    hist[0] = std::numeric_limits<unsigned>::max();
    hist[4095] = std::numeric_limits<unsigned>::max();
    assert(rtengine::negativeLevelBounds(hist, hist.size(), black, white));
    assert(black == 0. && white == 1.); // Sum must not overflow 32 bits.
}
