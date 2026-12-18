/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <iostream>
#include <cmath>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtgui/tools/tonecurve.h"
#include "rtengine/negativeautobrightness.h"
#define CHECK(x) do {if(!(x)){std::cerr<<#x<<" line "<<__LINE__<<'\n';std::abort();}}while(false)
template<class T> T* find(Gtk::Container& box,const Glib::ustring& label) {
    for(auto child:box.get_children()) {
        if(auto w=dynamic_cast<T*>(child)) if(w->get_label()==label)return w;
        if(auto sub=dynamic_cast<Gtk::Container*>(child))if(auto w=find<T>(*sub,label))return w;
    }return nullptr;
}
struct Listener : ToolPanelListener {
    int count=0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&,const Glib::ustring&) override {++count;}
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};
void drain(){while(Gtk::Main::events_pending())Gtk::Main::iteration(false);}
void sceneChecks() {
    using Histogram = std::array<std::vector<unsigned>,3>;
    const std::array<double,3> black{{0.,0.,0.}}, white{{1.,1.,1.}}, gamma{{1.,1.,1.}};
    auto histogram = [](std::initializer_list<std::pair<double,unsigned>> points, unsigned bins=4096) {
        Histogram result;
        for(auto& channel:result) {
            channel.assign(bins,0);
            for(auto point:points) channel[std::min(bins-1,unsigned((1.-point.first)*bins))]+=point.second;
        }
        return result;
    };
    auto solve = [&](const Histogram& h, bool monochrome=false) {
        int value=999;
        CHECK(rtengine::estimateNegativeBrightness(h,black,white,gamma,black,white,monochrome,value));
        CHECK(value>=-100&&value<=100);
        return value;
    };
    auto night=histogram({{.04,300},{.09,300},{.16,250},{.4,100},{.9,50}});
    const int nightValue=solve(night);
    CHECK(nightValue<=0&&nightValue>=-20);
    rtengine::DiagonalCurve nightCurve(rtengine::CurveFactory::brightnessCurvePoints(nightValue));
    CHECK(nightCurve.getVal(.09)<=.09+.0001);
    CHECK(solve(night,true)==nightValue);
    auto scaled=night;
    for(auto& channel:scaled)for(auto& count:channel)count*=7;
    CHECK(solve(scaled)==nightValue);
    // A small lamp cannot turn a dark room into an ordinary middle-gray scene.
    auto lamps=histogram({{.04,300},{.09,300},{.16,250},{.4,100},{.99,50}});
    CHECK(solve(lamps)<=0&&std::abs(solve(lamps)-nightValue)<=5);
    auto ordinary=histogram({{.15,100},{.25,250},{.35,300},{.45,250},{.6,100}});
    CHECK(solve(ordinary)>0&&solve(ordinary)<50);
    auto balanced=histogram({{.1,100},{.3,200},{.5,400},{.7,200},{.9,100}});
    CHECK(std::abs(solve(balanced))<=1);
    auto highKey=histogram({{.5,50},{.75,100},{.85,600},{.92,200},{.98,50}});
    CHECK(solve(highKey)>=-10&&solve(highKey)<=0);
    // Account for all channels before classifying a saturated color as darkness.
    auto color=histogram({{.2,1000}});
    color[0]=histogram({{.9,1000}})[0];color[2]=histogram({{.1,1000}})[2];
    CHECK(solve(color)>0);
    // Useful highlights and lower-quartile tones bound positive correction.
    auto backlit=histogram({{.06,250},{.14,150},{.3,200},{.45,150},{.65,150},{.9,100}});
    const int backlitValue=solve(backlit);
    if(backlitValue>0) {
        rtengine::DiagonalCurve curve(rtengine::CurveFactory::brightnessCurvePoints(backlitValue));
        CHECK(curve.getVal(.9)<=.932);
        CHECK(curve.getVal(.06)<=.06*1.62);
    }
    for(unsigned bins:{256u,1024u}) {
        auto coarse=histogram({{.04,300},{.09,300},{.16,250},{.4,100},{.9,50}},bins);
        CHECK(std::abs(solve(coarse)-nightValue)<=2);
    }
    // Manual output endpoints and per-channel gamma remain inputs, not edits.
    auto b=black,w=white,g=gamma,ob=black,ow=white;
    g={{.8,1.2,1.4}};ob={{.02,.03,.04}};ow={{.9,.95,.98}};
    int value=999;
    CHECK(rtengine::estimateNegativeBrightness(night,b,w,g,ob,ow,false,value));
    const auto before=value;
    CHECK(rtengine::estimateNegativeBrightness(night,b,w,g,ob,ow,false,value)&&value==before);
    g[0]=NAN;CHECK(!rtengine::estimateNegativeBrightness(night,b,w,g,ob,ow,false,value)&&value==before);
    std::cout<<"Scene metering: night="<<nightValue<<", ordinary="<<solve(ordinary)
             <<", balanced="<<solve(balanced)<<", high-key="<<solve(highKey)<<'\n';
}
int main(int argc,char**argv) {
    CHECK(argc==3);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();
    NegativeLevels panel;ToneCurve exposure;Listener listener;
    panel.setListener(&listener);exposure.setListener(&listener);
    auto check=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_AUTO_BRIGHTNESS"));
    auto autoLevels=find<Gtk::Button>(panel,M("TP_NEG_UI_AUTO_LEVELS"));CHECK(check&&autoLevels);
    rtengine::procparams::ProcParams pp,result;
    pp.negativeLevels.enabled=true;pp.toneCurve.brightness=17;
    panel.read(&pp);exposure.read(&pp);CHECK(!check->get_active());
    int requests=0,value=0;
    panel.brightnessRequested=[&](int v){++requests;value=v;exposure.setNegativeAutoBrightness(v);};
    LUTu hist[3];
    // Realistic dark positive: occupied endpoints with most pixels in shadows.
    auto fill=[&](unsigned center) {
        for(auto& h:hist){h(4096);h.clear();h[400]=100;h[center]=8000;h[3600]=100;}
    };
    auto deliver=[&](){panel.write(&pp);panel.updateLevelsHistogram(hist,pp.negativeLevels);drain();};
    fill(3000);deliver();autoLevels->clicked();CHECK(requests==0);
    exposure.write(&result);CHECK(result.toneCurve.brightness==17);
    check->set_active(true);CHECK(requests==0);
    exposure.write(&result);CHECK(result.toneCurve.brightness==17);
    deliver();int before=listener.count;autoLevels->clicked();
    CHECK(requests==1&&listener.count==before+1&&value<=0);
    panel.write(&result);exposure.write(&result);
    CHECK(result.toneCurve.brightness==value&&result.negativeLevels.autoBrightness);
    CHECK(result.negativeLevels.gamma==pp.negativeLevels.gamma);
    CHECK(result.save(argv[2])==0);
    rtengine::procparams::ProcParams reopened;CHECK(reopened.load(argv[2])==0);
    CHECK(reopened.negativeLevels.autoBrightness&&reopened.toneCurve.brightness==value);
    const int first=value;deliver();autoLevels->clicked();CHECK(value==first);
    // Changing only the delivered sampling histogram changes the estimate.
    fill(1000);deliver();autoLevels->clicked();CHECK(value<=0&&value!=first);
    // A moderately dark scene with useful midtones can still be brightened.
    fill(2600);deliver();autoLevels->clicked();CHECK(value>0&&value<50);
    // Monochrome must ignore hidden green/blue levels, exactly as rendering does.
    pp.negativeLevels.monochrome=true;pp.negativeLevels.gamma={{1.,0.1,10.}};
    pp.negativeLevels.autoBrightness=true;panel.read(&pp);fill(3000);deliver();
    before=requests;panel.requestAuto();deliver();CHECK(requests==before+1&&value==first);
    // Empty delivery cannot change the exposure control or emit a request.
    for(auto& h:hist)h.clear();before=requests;deliver();autoLevels->clicked();CHECK(requests==before);
    // Disabling the experiment leaves the existing manual brightness alone.
    check->set_active(false);fill(3000);deliver();autoLevels->clicked();CHECK(requests==before);
    // Previously queued auto-exposure callbacks must not overwrite this action.
    pp.toneCurve.autoexp=true;exposure.read(&pp);
    exposure.autoExpChanged(2.,99,20,30,0,0,false);
    before=listener.count;exposure.setNegativeAutoBrightness(12);drain();
    exposure.write(&result);CHECK(result.toneCurve.brightness==12&&!result.toneCurve.autoexp);
    CHECK(listener.count==before);
    // Direct solver rejects fully clipped positives and stays within native limits.
    std::array<std::vector<unsigned>,3> h;
    for(auto& c:h){c.assign(4096,0);c[4095]=100;}
    std::array<double,3>b{{0.1,0.1,0.1}},w{{0.9,0.9,0.9}},g{{1.,1.,1.}},ob{{0.,0.,0.}},ow{{1.,1.,1.}};
    int unchanged=37;CHECK(!rtengine::estimateNegativeBrightness(h,b,w,g,ob,ow,false,unchanged));CHECK(unchanged==37);
    sceneChecks();
    std::cout<<"PASS: scene-adaptive brightness, shadow/highlight protection, native control, one history event, area, repeatability, mono, pending conversion, PP3, invalid data and stale callbacks\n";
}
