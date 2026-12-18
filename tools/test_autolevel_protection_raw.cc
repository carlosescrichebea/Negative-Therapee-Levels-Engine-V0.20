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
#include "rtengine/negativeconversion.h"
#include <fstream>
#include <array>
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
struct Probe : rtengine::ProgressListener, rtengine::PreviewImageListener, rtengine::HistogramListener {

    std::array<std::vector<unsigned>,3> hist;
    void negativeLevelsHistogramChanged(const LUTu* h,const rtengine::procparams::NegativeLevelsParams&) override {
        for(int c=0;c<3;++c){hist[c].resize(h[c].getSize());for(unsigned i=0;i<h[c].getSize();++i)hist[c][i]=h[c][i];}
    }
    void setObservable(rtengine::HistogramObservable*) override {}
    bool updateHistogram() const override { return false; }
    bool updateHistogramRaw() const override { return false; }
    bool updateVectorscopeHC() const override { return false; }
    bool updateVectorscopeHS() const override { return false; }
    bool updateWaveform() const override { return false; }
    void histogramChanged(
        const LUTu& histRed,
        const LUTu& histGreen,
        const LUTu& histBlue,
        const LUTu& histLuma,
        const LUTu& histToneCurve,
        const LUTu& histLCurve,
        const LUTu& histCCurve,
        const LUTu& histLCAM,
        const LUTu& histCCAM,
        const LUTu& histRedRaw,
        const LUTu& histGreenRaw,
        const LUTu& histBlueRaw,
        const LUTu& histChroma,
        const LUTu& histLRETI,
        int vectorscopeScale,
        const array2D<int>& vectorscopeHC,
        const array2D<int>& vectorscopeHS,
        int waveformScale,
        const array2D<int>& waveformRed,
        const array2D<int>& waveformGreen,
        const array2D<int>& waveformBlue,
        const array2D<int>& waveformLuma
    ) override {}
    std::mutex mutex;
    std::condition_variable changed;
    bool done = false, failed = false;
    std::vector<unsigned char> pixels;
    std::string destination;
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
        if(!destination.empty())CHECK(image->saveAsPNG(destination,8)==0);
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

int main(int argc,char**argv){
 CHECK(argc==4);Gio::init();App::get().setArgv0(argv[1]);Options::load();
 int error=0;auto image=rtengine::InitialImage::load(argv[2],true,&error,nullptr);CHECK(image&&!error);
 auto processor=rtengine::StagedImageProcessor::create(image);Probe probe;
 processor->setProgressListener(&probe);processor->setPreviewImageListener(&probe);processor->setHistogramListener(&probe);
 processor->setPreviewScale(6);processor->setMonitorProfile("",rtengine::RI_RELATIVE);
 rtengine::procparams::ProcParams params;
 params.negativeLevels.enabled=true;params.negativeLevels.border=6.;
 probe.render(processor,params,rtengine::EvPhotoLoaded);
 const auto hist=probe.hist;CHECK(!hist[0].empty());
 std::ofstream metrics(std::string(argv[3])+"-metrics.csv");metrics<<"mode,channel,black,white,outputBlack,outputWhite,clippedSamples,totalSamples\n";
 for(bool protect:{false,true}){
  auto selected=params;selected.negativeLevels.protectHighlights=selected.negativeLevels.protectShadows=protect;CHECK(rtengine::resolveNegativeAuto(selected,hist).valid);
  const auto& n=selected.negativeLevels;
  for(int c=0;c<3;++c){unsigned long long clipped=0,total=0;for(unsigned i=0;i<hist[c].size();++i){
   const double p=1.-(i+.5)/hist[c].size();total+=hist[c][i];if(p<=n.black[c]||p>=n.white[c])clipped+=hist[c][i];}
   if(protect)CHECK(clipped==0);
   metrics<<(protect?"protected":"standard")<<','<<c<<','<<n.black[c]<<','<<n.white[c]<<','<<n.outputBlack[c]<<','<<n.outputWhite[c]<<','<<clipped<<','<<total<<'\n';}
  std::string name=std::string(argv[3])+(protect?"-protected":"-standard");probe.destination=name+"-preview.png";
  probe.render(processor,selected,rtengine::EvProfileChanged);CHECK(selected.save(name+".pp3")==0);
 }
 processor->setHistogramListener(nullptr);processor->setPreviewImageListener(nullptr);rtengine::StagedImageProcessor::destroy(processor);
 std::cout<<"PASS: real RAW selected-area protected histograms retain every occupied bin\n";
}
