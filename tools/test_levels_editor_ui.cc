/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <iostream>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtengine/negativelevels.h"
#include "rtgui/widgets/basic/thresholdadjuster.h"
#define CHECK(x) do { if (!(x)) { std::cerr << #x << " line " << __LINE__ << '\n'; std::abort(); } } while(false)
struct Listener : ToolPanelListener {
    int count = 0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&, const Glib::ustring&) override { ++count; }
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};
struct SliderListener : AdjusterListener {
    int count = 0; double value = 0.;
    void adjusterChanged(Adjuster*, double v) override { ++count; value = v; }
};
template<class T> T* find(Gtk::Container& box) {
    for (auto child : box.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) return result;
        if (auto container = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*container)) return result;
    }
    return nullptr;
}
void drain() { while (Gtk::Main::events_pending()) Gtk::Main::iteration(false); }
void button(Gtk::Widget& w, bool press, double x, double y) {
    GdkEventButton e{}; e.type = press ? GDK_BUTTON_PRESS : GDK_BUTTON_RELEASE;
    e.button = 1; e.x = x; e.y = y; e.window = w.get_window()->gobj();
    gboolean handled;
    g_signal_emit_by_name(w.gobj(), press ? "button-press-event" : "button-release-event", &e, &handled);
}
void doubleClick(Gtk::Widget& w, double x, double y, const std::function<void()>& beforeReset = {}) {
    button(w,true,x,y); button(w,false,x,y);
    button(w,true,x,y);
    GdkEventButton event{}; event.type=GDK_2BUTTON_PRESS; event.button=1;
    event.x=x; event.y=y; event.window=w.get_window()->gobj();
    gboolean handled;
    if (beforeReset) beforeReset();
    g_signal_emit_by_name(w.gobj(), "button-press-event", &event, &handled);
    button(w,false,x,y);
}
int main(int argc, char** argv) {
    CHECK(argc == 3); Gtk::Main gtk(argc,argv);
    App::get().setArgv0(argv[1]); Options::load();
    NegativeLevels panel; Listener listener; panel.setListener(&listener);
    Gtk::Window window; window.add(*panel.getExpander()); panel.setExpanded(true); window.set_default_size(420,900); window.show_all(); drain();
    rtengine::procparams::ProcParams pp, result;
    pp.negativeLevels.enabled = true; panel.read(&pp); drain();
    auto graph = find<NegativeLevelsEditor>(panel); CHECK(graph);
    const double width = graph->get_allocated_width() - 24., bottom = graph->get_allocated_height()-28.;
    button(*graph,true,12.,bottom); button(*graph,false,12.+width*0.12,bottom);
    panel.write(&result);
    for (int c=0;c<3;++c) CHECK(std::abs(result.negativeLevels.black[c]-0.12)<0.0002);
    CHECK(listener.count == 1);
    // Output black is the upper left handle. A whole-RGB move affects all outputs.
    button(*graph,true,12.,25.); button(*graph,false,12.+width*0.2,25.);
    panel.write(&result);
    for (int c=0;c<3;++c) CHECK(std::abs(result.negativeLevels.outputBlack[c]-0.2)<0.0002);
    CHECK(result.save(argv[2])==0);
    rtengine::procparams::ProcParams reopened; CHECK(reopened.load(argv[2])==0);
    CHECK(reopened.negativeLevels==result.negativeLevels);
    panel.read(&pp); panel.write(&result); CHECK(result.negativeLevels==pp.negativeLevels);
    // Changing the red channel alone must leave green/blue untouched.
    std::function<MyComboBoxText*(Gtk::Container&)> channel = [&](Gtk::Container& box)->MyComboBoxText* {
        for(auto child:box.get_children()) {
            if(auto combo=dynamic_cast<MyComboBoxText*>(child)) if(combo->get_active_text()=="RGB") return combo;
            if(auto sub=dynamic_cast<Gtk::Container*>(child)) if(auto found=channel(*sub)) return found;
        } return nullptr;
    };
    auto select=channel(panel); CHECK(select); select->set_active(1);
    button(*graph,true,12.,bottom); button(*graph,false,12.+width*0.15,bottom);
    panel.write(&result); CHECK(result.negativeLevels.black[0]>0.14);
    CHECK(result.negativeLevels.black[1]==0. && result.negativeLevels.black[2]==0.);
    // The upper midtone handle edits the existing gamma, including output range.
    auto linked=pp;
    linked.negativeLevels.black={{0.1,0.1,0.1}};
    linked.negativeLevels.white={{0.9,0.9,0.9}};
    linked.negativeLevels.outputBlack={{0.2,0.2,0.2}};
    linked.negativeLevels.outputWhite={{0.8,0.8,0.8}};
    linked.negativeLevels.gamma={{1.,1.2,1.4}};
    panel.read(&linked);select->set_active(0);
    const int beforeUpper=listener.count;
    button(*graph,true,12.+width*0.5,25.);
    button(*graph,false,12.+width*(0.2+0.6*std::sqrt(0.5)),25.);
    panel.write(&result);CHECK(listener.count==beforeUpper+1);
    for(int c=0;c<3;++c)CHECK(std::abs(result.negativeLevels.gamma[c]-(2.+0.2*c))<1e-9);
    CHECK(result.negativeLevels.black==linked.negativeLevels.black && result.negativeLevels.white==linked.negativeLevels.white);
    CHECK(result.negativeLevels.outputBlack==linked.negativeLevels.outputBlack && result.negativeLevels.outputWhite==linked.negativeLevels.outputWhite);
    const auto upperResult=result;
    panel.read(&linked);select->set_active(0);
    button(*graph,true,12.+width*0.5,bottom);button(*graph,false,12.+width*0.3,bottom);
    panel.write(&result);CHECK(result.negativeLevels==upperResult.negativeLevels);
    CHECK(result.save(argv[2])==0);CHECK(reopened.load(argv[2])==0);CHECK(reopened.negativeLevels==result.negativeLevels);
    // Both positions follow the current gamma when alternating top/bottom drags.
    panel.read(&linked);select->set_active(1);
    button(*graph,true,12.+width*0.5,25.);button(*graph,false,12.+width*(0.2+0.6*std::sqrt(0.5)),25.);
    panel.write(&result);CHECK(result.negativeLevels.gamma[0]==2.);
    CHECK(result.negativeLevels.gamma[1]==1.2 && result.negativeLevels.gamma[2]==1.4);
    button(*graph,true,12.+width*0.3,bottom);
    button(*graph,false,12.+width*(0.1+0.8*std::sqrt(0.5)),bottom);
    panel.write(&result);CHECK(result.negativeLevels.gamma[0]==0.5);
    button(*graph,true,12.+width*0.35,25.);button(*graph,false,12.+width*0.5,25.);
    panel.write(&result);CHECK(result.negativeLevels.gamma[0]==1.);
    for(double target : {0.,1.}) {
        panel.read(&linked);select->set_active(1);
        button(*graph,true,12.+width*0.5,25.);button(*graph,false,12.+width*target,25.);
        panel.write(&result);CHECK(result.negativeLevels.gamma[0]==(target==0.?0.1:10.));
        CHECK(result.negativeLevels.outputBlack==linked.negativeLevels.outputBlack && result.negativeLevels.outputWhite==linked.negativeLevels.outputWhite);
    }
    linked.negativeLevels.monochrome=true;panel.read(&linked);
    button(*graph,true,12.+width*0.5,25.);button(*graph,false,12.+width*(0.2+0.6*std::sqrt(0.5)),25.);
    panel.write(&result);CHECK(result.negativeLevels.gamma[0]==2.);
    CHECK(result.negativeLevels.gamma[1]==1.2 && result.negativeLevels.gamma[2]==1.4);
    // Double-click either midtone restores the same Auto gamma (or neutral 1).
    linked.negativeLevels.monochrome=false;linked.negativeLevels.hasAuto=true;
    linked.negativeLevels.lastAutoGamma={{1.3,1.5,1.7}};
    panel.read(&linked);select->set_active(0);doubleClick(*graph,12.+width*0.5,25.);
    panel.write(&result);CHECK(result.negativeLevels.gamma==linked.negativeLevels.lastAutoGamma);
    CHECK(result.negativeLevels.outputBlack==linked.negativeLevels.outputBlack && result.negativeLevels.outputWhite==linked.negativeLevels.outputWhite);
    const int upperResetEvents=listener.count;g_usleep(250000);drain();CHECK(listener.count==upperResetEvents);
    linked.negativeLevels.hasAuto=false;linked.negativeLevels.gamma={{2.,2.,2.}};
    panel.read(&linked);doubleClick(*graph,12.+width*(0.2+0.6*std::sqrt(0.5)),25.);
    panel.write(&result);for(auto gamma:result.negativeLevels.gamma)CHECK(gamma==1.);
    // Double click restores each channel's own last Auto, not a common delta.
    pp.negativeLevels.hasAuto=true;
    pp.negativeLevels.lastAutoBlack={{0.11,0.17,0.23}};
    pp.negativeLevels.lastAutoWhite={{0.71,0.83,0.94}};
    pp.negativeLevels.lastAutoGamma={{1.2,1.4,1.6}};
    pp.negativeLevels.black={{0.2,0.3,0.4}};
    pp.negativeLevels.white={{0.65,0.72,0.85}};
    pp.negativeLevels.gamma={{0.8,0.9,1.1}};
    panel.read(&pp); select->set_active(0);
    doubleClick(*graph,12.+width*0.2,bottom);
    panel.write(&result);
    CHECK(result.negativeLevels.black==pp.negativeLevels.lastAutoBlack);
    CHECK(result.negativeLevels.white==pp.negativeLevels.white);
    CHECK(result.negativeLevels.gamma==pp.negativeLevels.gamma);
    const int resetEvents=listener.count;
    g_usleep(250000); drain(); CHECK(listener.count==resetEvents);
    // Resetting white may need to move black to retain a valid interval.
    pp.negativeLevels.black={{0.8,0.3,0.4}}; pp.negativeLevels.white[0]=0.95; panel.read(&pp); select->set_active(1);
    doubleClick(*graph,12.+width*0.95,bottom);
    panel.write(&result);
    CHECK(std::abs(result.negativeLevels.white[0]-0.71)<1e-9);
    CHECK(result.negativeLevels.black[0]<result.negativeLevels.white[0]);
    CHECK(result.negativeLevels.black[1]==pp.negativeLevels.black[1]);
    // Midtones restore their Auto snapshot. Output endpoints restore neutral values.
    pp.negativeLevels.black={{0.1,0.1,0.1}};
    pp.negativeLevels.white={{0.9,0.9,0.9}};
    pp.negativeLevels.gamma={{0.5,0.5,0.5}};
    pp.negativeLevels.outputBlack={{0.2,0.2,0.2}};
    pp.negativeLevels.outputWhite={{0.8,0.8,0.8}};
    panel.read(&pp); select->set_active(0);
    doubleClick(*graph,12.+width*(0.1+0.8*std::pow(0.5,0.5)),bottom);
    panel.write(&result); CHECK(result.negativeLevels.gamma==pp.negativeLevels.lastAutoGamma);
    doubleClick(*graph,12.+width*0.2,25.);
    doubleClick(*graph,12.+width*0.8,25.);
    panel.write(&result);
    for(int c=0;c<3;++c) CHECK(result.negativeLevels.outputBlack[c]==0. && result.negativeLevels.outputWhite[c]==1.);
    pp.negativeLevels.hasAuto=false; panel.read(&pp);
    doubleClick(*graph,12.+width*0.1,bottom); panel.write(&result);
    for(int c=0;c<3;++c) CHECK(result.negativeLevels.black[c]==0.);
    // Output-aware pipettes must neutralize the final RGB, not just its input range.
    std::array<double,3> p{{0.4,0.5,0.6}}, b{{0.,0.,0.}}, w{{1.,1.,1.}}, g{{1.,1.,1.}};
    std::array<double,3> ob{{0.1,0.05,0.}}, ow{{0.9,0.95,1.}};
    CHECK(rtengine::neutralizeNegativeLevels(p,rtengine::NegativeLevelPoint::MIDTONE,b,w,g,ob,ow));
    double rgb[3];for(int c=0;c<3;++c) rgb[c]=ob[c]+(ow[c]-ob[c])*rtengine::applyNegativeLevels(p[c],b[c],w[c],g[c]);
    CHECK(std::abs(rgb[0]-rgb[1])<1e-9 && std::abs(rgb[1]-rgb[2])<1e-9);
    window.remove();
    Adjuster slider("Test",0.,1.,0.001,0.); SliderListener sl; slider.setAdjusterListener(&sl);
    window.add(slider); window.show_all(); drain(); auto scale=find<MyHScale>(slider); CHECK(scale);
    button(*scale,true,10.,10.);
    for(int i=0;i<1000;++i) scale->set_value(i/1000.);
    CHECK(sl.count==0); // No synchronous processing in pointer-motion callbacks.
    g_usleep(45000); drain(); CHECK(sl.count==1);
    button(*scale,false,20.,10.); CHECK(sl.count==2 && std::abs(sl.value-0.999)<0.00001);
    g_usleep(250000); drain(); CHECK(sl.count==2); // No trailing stale notification.
    slider.throwOnButtonRelease(true); sl.count=0;
    button(*scale,true,10.,10.); scale->set_value(0.35); g_usleep(45000); drain(); CHECK(sl.count==0);
    button(*scale,false,20.,10.); CHECK(sl.count==1 && std::abs(sl.value-0.35)<1e-9);
    // Both ordinary and release-only sliders reset once and keep the reset
    // after all delayed deliveries. Honor dynamic defaults, additive and log modes.
    sl.count=0; doubleClick(*scale,20.,10., [&]() { sl.count=0; }); CHECK(slider.getValue()==0.);
    CHECK(sl.count==1); g_usleep(250000); drain(); CHECK(sl.count==1);
    slider.throwOnButtonRelease(false); slider.setResetDefault(0.42); slider.setValue(0.8);
    doubleClick(*scale,20.,10.); CHECK(std::abs(slider.getValue()-0.42)<1e-9);
    slider.setLogScale(10.,0.); slider.setValue(0.8);
    doubleClick(*scale,20.,10.); CHECK(std::abs(slider.getValue()-0.42)<1e-9);
    slider.setDelay(0);
    slider.setValue(0.7);
    doubleClick(*scale,20.,10., [&]() { sl.count=0; });
    CHECK(std::abs(slider.getValue()-0.42)<1e-9 && sl.count==1);
    slider.setAddMode(true); slider.setValue(0.2);
    doubleClick(*scale,20.,10.); CHECK(slider.getValue()==0.);
    window.remove();
    ThresholdAdjuster threshold("Threshold",0.,1.,0.2,0.8,3,false);
    window.add(threshold); window.show_all(); drain();
    threshold.setValue(0.4,0.6);
    auto selector=find<ThresholdSelector>(threshold); CHECK(selector);
    doubleClick(*selector,20.,10.);
    double lower,upper; threshold.getValue(lower,upper);
    CHECK(lower==0.2 && upper==0.8);
    window.remove();
    std::cout << "PASS: integrated handles, linked upper/lower gamma, RGB/channel/mono, output ranges, gamma limits, PP3, undo/read, pipette, drag coalescing, release and Auto/neutral resets\n";
}
