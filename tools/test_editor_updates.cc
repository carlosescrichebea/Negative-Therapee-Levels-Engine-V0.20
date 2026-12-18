/* SPDX-License-Identifier: GPL-3.0-or-later */
// Headless end-to-end preview benchmark: resources, temporary output directory.
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <iomanip>
#include <mutex>
#include <stdexcept>
#include <vector>
#include <giomm.h>
#include <glibmm/fileutils.h>
#include "rtgui/options.h"
#include "rtengine/rtengine.h"
#include "rtengine/imagesource.h"
#include "rtengine/image8.h"
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
struct Probe : rtengine::ProgressListener, rtengine::PreviewImageListener {
    std::mutex mutex;
    std::condition_variable changed;
    bool done = false, failed = false;
    std::vector<unsigned char> pixels;
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring&) override {}
    void setProgressState(bool active) override {
        if (!active) { std::lock_guard<std::mutex> lock(mutex); done = true; changed.notify_all(); }
    }
    void error(const Glib::ustring& message) override {
        std::cerr << message << '\n'; std::lock_guard<std::mutex> lock(mutex); failed = done = true; changed.notify_all();
    }
    void setImage(rtengine::IImage8*, double, const rtengine::procparams::CropParams&, const rtengine::procparams::CropGuideParams&) override {}
    void delImage(rtengine::IImage8* image) override { delete image; }
    void imageReady(const rtengine::procparams::CropParams&, const rtengine::procparams::CropGuideParams&) override {}
    void thumbnailReady(rtengine::IImage8* image, double, const rtengine::procparams::ProcParams&) override {
        CHECK(image && image->getData());
        pixels.assign(image->getData(), image->getData() + image->getWidth() * image->getHeight() * 3);
    }
    double render(rtengine::StagedImageProcessor* processor, const rtengine::procparams::ProcParams& params,
                  const rtengine::ProcEvent& event) {
        { std::lock_guard<std::mutex> lock(mutex); done = failed = false; }
        *processor->beginUpdateParams() = params;
        const auto start = std::chrono::steady_clock::now();
        processor->endUpdateParams(event);
        std::unique_lock<std::mutex> lock(mutex);
        CHECK(changed.wait_for(lock, std::chrono::seconds(60), [&] { return done; }) && !failed);
        lock.unlock(); processor->stopProcessing();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
};
int main(int argc, char** argv) {
    CHECK(argc == 3); Gio::init(); App::get().setArgv0(argv[1]); Options::load();
    CHECK(g_mkdir_with_parents(argv[2], 0700) == 0);
    const std::string source = Glib::build_filename(argv[2], "editor-ramp.png");
    const int width = 1536, height = 1024;
    rtengine::Image8 input(width, height);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        auto p = input.data + (y * width + x) * 3;
        p[0] = (x * 73 + y * 11) % 256; p[1] = (x * 19 + y * 37) % 256; p[2] = (x * 41 + y * 17) % 256;
    }
    CHECK(input.saveAsPNG(source, 8) == 0);
    std::cout << "case,size,threads,median_ms,p95_ms,sha256\n";
    for (int threads : {1, 4}) for (int mode = 0; mode < 3; ++mode) {
        int error = 0; auto image = rtengine::InitialImage::load(source, false, &error); CHECK(image && !error);
        auto processor = rtengine::StagedImageProcessor::create(image); processor->setPreviewScale(1); processor->setPreviewThreadCount(threads);
        Probe probe; processor->setProgressListener(&probe); processor->setPreviewImageListener(&probe);
        rtengine::procparams::ProcParams params;
        params.wb.enabled = false;
        params.pointCurves.enabled = mode != 0;
        params.pointCurves.curves[0] = {1., 0., 0., .25, .18, .7, .8, 1., 1.};
        if (mode == 2) {
            params.pointCurves.curves[1] = {1., 0., 0., .4, .48, 1., 1.};
            params.pointCurves.curves[2] = {1., 0., 0., .4, .35, 1., 1.};
            params.pointCurves.curves[3] = {1., 0., 0., .6, .65, 1., 1.};
        }
        probe.render(processor, params, rtengine::EvPhotoLoaded);
        std::vector<double> times;
        for (int i = 0; i < 13; ++i) {
            params.toneCurve.brightness = i % 3 * 7;
            const double elapsed = probe.render(processor, params, rtengine::EvBrightness);
            if (i) times.push_back(elapsed);
        }
        CHECK(!probe.pixels.empty());
        auto hash = g_compute_checksum_for_data(G_CHECKSUM_SHA256, probe.pixels.data(), probe.pixels.size());
        std::sort(times.begin(), times.end());
        std::cout << (mode == 0 ? "curves_off" : mode == 1 ? "master_curve" : "four_curves") << ','
                  << width << 'x' << height << ',' << threads << ',' << std::fixed << std::setprecision(3)
                  << times[times.size()/2] << ',' << times.back() << ',' << hash << std::endl;
        g_free(hash); rtengine::StagedImageProcessor::destroy(processor);
    }
}
