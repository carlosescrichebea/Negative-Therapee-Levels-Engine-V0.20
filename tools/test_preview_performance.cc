// Headless regression checks and microbenchmarks. Argument: resource directory.
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>
#include <giomm.h>
#include "rtgui/options.h"
#include "rtengine/color.h"
#include "rtengine/curves.h"
#include "rtengine/iccstore.h"
#include "rtengine/imagefloat.h"
#include "rtengine/improcfun.h"
#include "rtengine/negativelevels.h"
#include "rtengine/pointcurves.h"
#include "rtengine/previewhistograms.h"
#include "rtengine/procparams.h"

using namespace rtengine;
using namespace rtengine::procparams;
#include "performance_reference.h"

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
using Histograms = std::array<LUTu, 5>;
std::array<LUTu*, 5> pointers(Histograms& histograms)
{
    return {{&histograms[0], &histograms[1], &histograms[2], &histograms[3], &histograms[4]}};
}
void allocate(Histograms& histograms) { for (auto& histogram : histograms) histogram(256); }
void checkHistograms(const Histograms& a, const Histograms& b)
{
    for (int c = 0; c < 5; ++c)
        for (int i = 0; i < 256; ++i) CHECK(a[c][i] == b[c][i]);
}
void fill(Imagefloat& image)
{
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x) {
            image.r(y, x) = ((x * 371 + y * 11) % 70000) - 1000.f;
            image.g(y, x) = ((x * 139 + y * 67) % 68000) - 100.f;
            image.b(y, x) = ((x * 73 + y * 191) % 69000) - 200.f;
        }
}
void copy(const Imagefloat& source, Imagefloat& destination)
{
    for (int y = 0; y < source.getHeight(); ++y) {
        const auto bytes = sizeof(float) * source.getWidth();
        std::memcpy(&destination.r(y, 0), &source.r(y, 0), bytes);
        std::memcpy(&destination.g(y, 0), &source.g(y, 0), bytes);
        std::memcpy(&destination.b(y, 0), &source.b(y, 0), bytes);
    }
}
void checkPixels(const Imagefloat& a, const Imagefloat& b)
{
    for (int y = 0; y < a.getHeight(); ++y) {
        const auto bytes = sizeof(float) * a.getWidth();
        CHECK(std::memcmp(&a.r(y, 0), &b.r(y, 0), bytes) == 0);
        CHECK(std::memcmp(&a.g(y, 0), &b.g(y, 0), bytes) == 0);
        CHECK(std::memcmp(&a.b(y, 0), &b.b(y, 0), bytes) == 0);
    }
}
template<typename Prepare, typename Function>
double timeMedian(Prepare prepare, Function function)
{
    std::vector<double> times;
    for (int iteration = 0; iteration < 13; ++iteration) {
        prepare();
        const auto start = std::chrono::steady_clock::now();
        function();
        const auto end = std::chrono::steady_clock::now();
        if (iteration) times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
    }
    std::sort(times.begin(), times.end());
    return times[times.size() / 2];
}
void report(const char* stage, int width, int height, int threads, double before, double after)
{
    std::cout << stage << ',' << width << 'x' << height << ',' << threads << ','
              << std::fixed << std::setprecision(after < 0.001 ? 6 : 3) << before << ',' << after << ',';
    if (after > 0.) std::cout << before / after;
    else std::cout << "n/a";
    std::cout << '\n';
}
void checkPointCurves()
{
    PointCurveCache cache;
    PointCurvesParams params;
    CHECK(!cache.get(params));
    params.enabled = true;
    auto neutral = cache.get(params);
    CHECK(neutral && !neutral->active() && neutral->tableBytes() == 0);
    for (int scenario = 0; scenario < 10; ++scenario) {
        if (scenario < 4) params.curves[scenario] = {1., 0., 0., .4, .55 - scenario * .05, 1., 1.};
        if (scenario == 4) params.curves[2] = params.curves[1];
        if (scenario == 5) params.curves[3] = params.curves[1];
        if (scenario == 6) params.curves[0] = {1., 0., .05, 1., .95};
        if (scenario == 7) params.curves[1] = {1., 0., 0., 1., std::numeric_limits<double>::quiet_NaN()};
        if (scenario == 8) params.curves[2] = {};
        if (scenario == 9) params.curves[3] = {1., 0., 0., .5, .8, .4, .6, 1., 1.};
        ReferencePointCurveLUT reference(params);
        auto tables = cache.get(params); CHECK(tables);
        if (scenario < 7) CHECK(cache.get(params) == tables);
        for (int c = 0; c < 3; ++c) {
            for (int i = 0; i < 65536; ++i) CHECK(reference.apply(c, float(i)) == tables->apply(c, float(i)));
            for (float value : {-100.f, .5f, 32768.25f, 70000.f, std::numeric_limits<float>::infinity()})
                CHECK(reference.apply(c, value) == tables->apply(c, value));
            CHECK(std::isnan(tables->apply(c, std::numeric_limits<float>::quiet_NaN())));
        }
    }
    // Retained readers survive replacement and disabled tools release the cache.
    params = PointCurvesParams(); params.enabled = true;
    params.curves[0] = {1., 0., 0., .5, .7, 1., 1.};
    auto first = cache.get(params);
    CHECK(first->tableBytes() == 65536 * sizeof(float));
    const float oldValue = first->apply(0, 30000.f);
    auto modified = params; modified.curves[0][4] = .3;
    auto second = cache.get(modified);
    CHECK(first != second && first->apply(0, 30000.f) == oldValue && second->apply(0, 30000.f) != oldValue);
    first.reset(); second.reset();
    std::weak_ptr<const PointCurveLUT> retained = cache.get(modified);
    modified.enabled = false; CHECK(!cache.get(modified) && retained.expired());
    // Simultaneous callers use their own immutable snapshots, even with different keys.
    std::thread readers[2];
    for (int index = 0; index < 2; ++index) readers[index] = std::thread([&, index]() {
        auto settings = params; settings.curves[0][4] = index ? .2 : .8;
        ReferencePointCurveLUT reference(settings);
        for (int repeat = 0; repeat < 5; ++repeat) {
            auto tables = cache.get(settings);
            for (int c = 0; c < 3; ++c) for (int i = 0; i < 65536; i += 31)
                CHECK(tables->apply(c, float(i)) == reference.apply(c, float(i)));
        }
    });
    for (auto& reader : readers) reader.join();
    // Report preparation separately from the full-editor benchmark.
    volatile float sink = 0.f;
    // Batch short acquisitions so timer resolution cannot turn them into zero.
    const int batch = 256;
    const double before = timeMedian([](){}, [&] {
        for (int i = 0; i < batch; ++i) { ReferencePointCurveLUT tables(params); sink = tables.apply(0, 30000.f); }
    }) / batch;
    const double after = timeMedian([](){}, [&] {
        for (int i = 0; i < batch; ++i) { auto tables = cache.get(params); sink = tables->apply(0, 30000.f); }
    }) / batch;
    (void)sink;
    report("point_tables_repeated", 65536, 1, 1, before, after);
    std::cout << "PASS: bit-identical point curves, all channels, invalid inputs, cache reuse/replacement/release and concurrent readers; master tables 786432 -> 262144 bytes\n";
}
int main(int argc, char** argv)
{
    CHECK(argc == 2);
    Gio::init();
    App::get().setArgv0(argv[1]);
    Options::load();
    int maxThreads = 1;
    bool multiThread = false;
#ifdef _OPENMP
    multiThread = true;
    maxThreads = omp_get_max_threads();
    omp_set_dynamic(0);
#endif
    Histograms before, after;
    allocate(before); allocate(after);
    std::cout << "stage,size,threads,before_ms,after_ms,speedup\n";
    for (int threads : {1, std::min(4, maxThreads), maxThreads}) {
#ifdef _OPENMP
        omp_set_num_threads(threads);
#endif
        for (auto size : {std::array<int, 2>{{320, 240}}, {{1920, 1280}}, {{4000, 3000}}}) {
            const int width = size[0], height = size[1];
            LabImage lab(width, height, false, false);
            Image8 rgb(width, height);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    lab.L[y][x] = ((x * 139 + y * 67) % 40000) - 500.f;
                    lab.a[y][x] = ((x * 193 + y * 71) % 100000) - 50000.f;
                    lab.b[y][x] = ((x * 97 + y * 211) % 100000) - 50000.f;
                    for (int c = 0; c < 3; ++c) rgb.data[(std::size_t(y) * width + x) * 3 + c] = (x * 73 + y * 191 + c * 113) % 256;
                }
            for (auto area : {std::array<int, 4>{{0, 0, width, height}}, {{7, 5, width - 3, height - 9}}, {{3, 2, 4, 3}}, {{0, 0, 0, 0}}}) {
                referenceHistograms(lab, rgb, area[0], area[1], area[2], area[3], pointers(before));
                computePreviewHistograms(lab, rgb, area[0], area[1], area[2], area[3], pointers(after));
                checkHistograms(before, after);
                for (const auto& histogram : after) {
                    std::uint64_t total = 0;
                    for (int i = 0; i < 256; ++i) total += histogram[i];
                    CHECK(total == std::uint64_t(area[2] - area[0]) * (area[3] - area[1]));
                }
            }
            const auto oldTime = timeMedian([](){}, [&](){ referenceHistograms(lab, rgb, 0, 0, width, height, pointers(before)); });
            const auto newTime = timeMedian([](){}, [&](){ computePreviewHistograms(lab, rgb, 0, 0, width, height, pointers(after)); });
            report("histograms", width, height, threads, oldTime, newTime);
        }
    }
#ifdef _OPENMP
    omp_set_num_threads(std::min(4, maxThreads));
#endif
    ProcParams params;
    params.negativeLevels.enabled = true;
    params.negativeLevels.black = {{0.02, 0.04, 0.01}};
    params.negativeLevels.white = {{0.94, 0.97, 0.92}};
    params.negativeLevels.gamma = {{1.13, 1.32, 0.91}};
    ImProcFunctions processor(&params, multiThread);
    Imagefloat input(65, 37), expected(65, 37), actual(65, 37);
    fill(input);
    input.r(4, 3) = std::numeric_limits<float>::quiet_NaN();
    input.g(5, 3) = std::numeric_limits<float>::infinity();
    input.b(6, 3) = -std::numeric_limits<float>::infinity();
    for (int scenario = 0; scenario < 20; ++scenario) {
        if (scenario < 9) {
            const int c = scenario / 3;
            if (scenario % 3 == 0) params.negativeLevels.black[c] += 0.01;
            if (scenario % 3 == 1) params.negativeLevels.white[c] -= 0.02;
            if (scenario % 3 == 2) params.negativeLevels.gamma[c] += 0.17;
        }
        if (scenario == 9) params.negativeLevels.monochrome = true;
        if (scenario == 10) params.negativeLevels.gamma[1] = 4.;
        if (scenario == 11) params.negativeLevels.border = 15.;
        if (scenario == 12) params.negativeLevels.area = {{0.2, 0.1, 0.7, 0.9}};
        if (scenario == 13) params.icm.workingProfile = "sRGB";
        if (scenario == 14) params.negativeLevels.enabled = false;
        if (scenario == 15) params.negativeLevels.enabled = true;
        if (scenario == 16) params.negativeLevels.monochrome = false;
        if (scenario == 17) params.negativeLevels.black[0] = std::numeric_limits<double>::quiet_NaN();
        if (scenario == 18) params.negativeLevels.gamma[2] = -3.;
        if (scenario == 19) params.negativeLevels.white[1] = 0.;
        for (bool collect : {false, true}) {
            copy(input, expected); copy(input, actual);
            LUTu oldHist[3], newHist[3];
            referenceNegative(&expected, collect ? oldHist : nullptr, &params, multiThread);
            processor.negativeLevelsProcess(&actual, collect ? newHist : nullptr);
            checkPixels(expected, actual);
            if (collect) for (int c = 0; c < 3; ++c) for (int i = 0; i < 4096; ++i) CHECK(oldHist[c][i] == newHist[c][i]);
        }
    }
    // Concurrent detail and preview requests can safely retain the same tables.
    params.negativeLevels = NegativeLevelsParams();
    params.negativeLevels.enabled = true;
    copy(input, expected); copy(input, actual);
    std::thread a([&](){ processor.negativeLevelsProcess(&expected); });
    std::thread b([&](){ processor.negativeLevelsProcess(&actual); });
    a.join(); b.join(); checkPixels(expected, actual);
    params.negativeLevels.gamma = {{1.13, 1.32, 0.91}};
    for (auto size : {std::array<int, 2>{{320, 240}}, {{1600, 1000}}, {{4000, 3000}}}) {
        Imagefloat source(size[0], size[1]), destination(size[0], size[1]);
        fill(source);
        const auto oldTime = timeMedian([&](){ copy(source, destination); }, [&](){ referenceNegative(&destination, nullptr, &params, multiThread); });
        const auto newTime = timeMedian([&](){ copy(source, destination); }, [&](){ processor.negativeLevelsProcess(&destination); });
        const auto coldTime = timeMedian([&](){ copy(source, destination); }, [&](){ ImProcFunctions cold(&params, multiThread); cold.negativeLevelsProcess(&destination); });
        report("negative_repeated", size[0], size[1], std::min(4, maxThreads), oldTime, newTime);
        report("negative_first", size[0], size[1], std::min(4, maxThreads), oldTime, coldTime);
    }
    // Identical channels share a table, including monochrome inversion.
    for (bool monochrome : {false, true}) {
        params.negativeLevels.monochrome = monochrome;
        params.negativeLevels.gamma = {{1.3, 1.3, 1.3}};
        Imagefloat source(1600, 1000), destination(1600, 1000);
        fill(source);
        const auto oldTime = timeMedian([&](){ copy(source, destination); }, [&](){ referenceNegative(&destination, nullptr, &params, multiThread); });
        const auto coldTime = timeMedian([&](){ copy(source, destination); }, [&](){ ImProcFunctions cold(&params, multiThread); cold.negativeLevelsProcess(&destination); });
        report(monochrome ? "negative_first_mono" : "negative_first_equal_channels", 1600, 1000, std::min(4, maxThreads), oldTime, coldTime);
    }
    checkPointCurves();
    std::cout << "PASS: exact histograms/crops/counts; bit-identical negative pixels, cache invalidation, modes, profiles, nonfinite samples and concurrent readers\n";
}
