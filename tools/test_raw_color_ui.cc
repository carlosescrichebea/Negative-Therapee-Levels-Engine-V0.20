/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <iostream>
#include <stdexcept>
#include <atomic>
#include <fstream>
#include "rtengine/negativecolor.h"
#include "rtengine/negativerange.h"
#include "rtengine/improcfun.h"
#include "rtengine/color.h"
#include "rtengine/refreshmap.h"
#include "rtengine/imagesource.h"
#include "rtengine/imagefloat.h"
#include "rtengine/image8.h"
#include "rtengine/iccstore.h"
#include "rtengine/negativeconversion.h"
#include "rtgui/options.h"
#include "rtgui/paramsedited.h"
#include "rtgui/history.h"
#include "rtgui/tools/negativelevels.h"
#include "rtgui/windows/hotfolderpanel.h"
#include "rtgui/toolpanelcoord.h"
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
using namespace rtengine;
using namespace rtengine::procparams;

template<class T> T* find(Gtk::Container& p, const Glib::ustring& name)
{
    for (auto child : p.get_children()) {
        if (auto w = dynamic_cast<T*>(child)) if (w->get_name() == name) return w;
        if (auto box = dynamic_cast<Gtk::Container*>(child)) if (auto w = find<T>(*box, name)) return w;
    }
    return nullptr;
}
Gtk::CheckButton* check(Gtk::Container& p)
{
    for (auto child : p.get_children()) {
        if (auto w = dynamic_cast<Gtk::CheckButton*>(child)) if (w->get_label() == M("TP_RAW_COLOR_ENABLE")) return w;
        if (auto box = dynamic_cast<Gtk::Container*>(child)) if (auto w = check(*box)) return w;
    }
    return nullptr;
}
void math()
{
    RAWParams::ColorNeutralization s; s.enabled = true; s.neutralization = 100.; s.compression = 0.;
    const std::array<float, 3> weights{{.2126f, .7152f, .0722f}};
    const auto sample = [](int x, int) { const float v = .15f + .6f * x / 127.f; return std::array<float, 3>{{v + .03f, v, v - .01f}}; };
    auto model = estimateNegativeColor(128, 96, {{0, 0, 128, 96}}, s, weights, sample); CHECK(model.valid);
    auto p = sample(60, 30); const auto original = p;
    const auto luma = [&](const std::array<float, 3>& a) { return a[0]*weights[0]+a[1]*weights[1]+a[2]*weights[2]; };
    model.apply(p[0],p[1],p[2]);
    CHECK((std::max(p[0],std::max(p[1],p[2]))-std::min(p[0],std::min(p[1],p[2]))) < .04f);
    CHECK(std::abs(luma(p)-luma(original)) < 1e-6);
    s.neutralization=0.; s.compression=100.;
    model=estimateNegativeColor(128,96,{{0,0,128,96}},s,weights,sample);
    p={{.75f,.15f,.1f}}; const auto intense=p; model.apply(p[0],p[1],p[2]);
    CHECK(p[0]<intense[0] && p[1]>intense[1] && p[2]>intense[2]);
    CHECK(std::abs(luma(p)-luma(intense)) < 1e-6);
    p={{.5f,.51f,.49f}}; const auto ordinary=p; model.apply(p[0],p[1],p[2]); CHECK(p==ordinary);
    // A dark color can be strongly saturated while its absolute channel
    // spread is below .2. This was previously left completely unchanged.
    const auto normalized = [&](const std::array<float, 3>& u) {
        std::array<float, 3> values;
        for (int c=0;c<3;++c) values[c]=model.inputBlack[c]+model.inputRange[c]*u[c];
        return values;
    };
    const auto saturation = [&](const std::array<float, 3>& values) {
        std::array<float, 3> u;
        for (int c=0;c<3;++c) u[c]=(values[c]-model.inputBlack[c])/model.inputRange[c];
        return (*std::max_element(u.begin(),u.end())-*std::min_element(u.begin(),u.end())) / *std::max_element(u.begin(),u.end());
    };
    p=normalized({{.12f,.025f,.02f}});const auto dark=p;
    auto halfway=model; halfway.compression=.5f;auto half=p;halfway.apply(half[0],half[1],half[2]);
    model.apply(p[0],p[1],p[2]);
    CHECK(saturation(p)<.7f*saturation(dark));
    CHECK(saturation(p)<saturation(half)&&saturation(half)<saturation(dark));
    CHECK(std::abs(luma(p)-luma(dark))<1e-6);
    p=normalized({{.1f,.095f,.09f}});const auto weak=p;model.apply(p[0],p[1],p[2]);CHECK(p==weak);
    p=normalized({{.005f,0.f,.002f}});const auto noise=p;model.apply(p[0],p[1],p[2]);CHECK(p==noise);
    p={{0.f,0.f,0.f}}; model.apply(p[0],p[1],p[2]); CHECK(p[0]==0.f&&p[1]==0.f&&p[2]==0.f);
    s.compression=0.; CHECK(!estimateNegativeColor(128,96,{{0,0,128,96}},s,weights,sample).valid);
    s.enabled=false; s.neutralization=100.; CHECK(!estimateNegativeColor(128,96,{{0,0,128,96}},s,weights,sample).valid);
    s.enabled=true;
    CHECK(!estimateNegativeColor(128,96,{{0,0,128,96}},s,weights,[](int,int){return std::array<float,3>{{NAN,0.f,INFINITY}};}).valid);
    std::cout << "PASS: positive-domain neutralization, selective compression, weighted RGB intensity, neutral colors and invalid inputs\n";
}

void skinMath()
{
    NegativeColorModel model; model.valid=true; model.skin=1.f;
    const auto toRGB=[&](float light,float chroma,float hue) {
        float x,y,z;std::array<float,3> rgb;
        Color::Lab2XYZ(light*327.68f,chroma*327.68f*std::cos(hue),chroma*327.68f*std::sin(hue),x,y,z);
        Color::xyz2rgb(x,y,z,rgb[0],rgb[1],rgb[2],model.skinFromXYZ);
        for(auto&v:rgb){CHECK(v>0.f&&v<65535.f);v=Color::gamma2curve[v]/65535.f;}
        return rgb;
    };
    const auto toLCh=[&](const std::array<float,3>&rgb) {
        std::array<float,3> linear;for(int c=0;c<3;++c)linear[c]=Color::igammatab_srgb[rgb[c]*65535.f];
        float x,y,z,l,a,b;Color::rgbxyz(linear[0],linear[1],linear[2],x,y,z,model.skinToXYZ);
        Color::XYZ2Lab(x,y,z,l,a,b);
        return std::array<float,3>{{l/327.68f,std::sqrt(a*a+b*b)/327.68f,std::atan2(b,a)}};
    };
    for(float light:{20.f,45.f,75.f}) for(float hue:{.35f,1.5f}) {
        const auto before=toRGB(light,20.f,hue);auto corrected=before,half=before;
        model.apply(corrected[0],corrected[1],corrected[2]);
        auto halfway=model;halfway.skin=.5f;halfway.apply(half[0],half[1],half[2]);
        const auto result=toLCh(corrected),mid=toLCh(half);const float target=std::max(.65f,std::min(1.25f,hue));
        CHECK(std::abs(result[2]-target)<std::abs(mid[2]-target));
        CHECK(std::abs(mid[2]-target)<std::abs(hue-target));
        CHECK(std::abs(result[0]-light)<.05f);
        CHECK(std::abs(result[1]-20.f)<.05f);
        for(auto v:corrected)CHECK(std::isfinite(v)&&v>=0.f&&v<=1.f);
    }
    auto extended=model;extended.skin=1.5f;
    for(float light:{20.f,45.f,75.f})for(float hue:{.35f,1.5f,-.2f,1.82f}){
        const auto before=toRGB(light,20.f,hue);auto current=before,wide=before;
        model.apply(current[0],current[1],current[2]);extended.apply(wide[0],wide[1],wide[2]);
        const auto oldLCh=toLCh(current),newLCh=toLCh(wide);
        if(hue<.65f)CHECK(newLCh[2]>oldLCh[2]);else CHECK(newLCh[2]<oldLCh[2]);
        CHECK(std::abs(newLCh[0]-light)<.05f&&std::abs(newLCh[1]-20.f)<.05f);
        if(hue<-.15f||hue>1.75f)CHECK(current==before); // Additional hues start only above 100.
        auto close=model;close.skin=1.0001f;auto near=before;close.apply(near[0],near[1],near[2]);
        for(int c=0;c<3;++c)CHECK(std::abs(near[c]-current[c])<.0001f);
    }
    auto rich=toRGB(50.f,60.f,.35f),richOld=rich;model.apply(richOld[0],richOld[1],richOld[2]);extended.apply(rich[0],rich[1],rich[2]);
    CHECK(toLCh(rich)[1]<toLCh(richOld)[1]);
    const auto natural=toRGB(50.f,20.f,.95f);auto unchanged=natural;
    model.apply(unchanged[0],unchanged[1],unchanged[2]);CHECK(unchanged==natural);
    extended.apply(unchanged[0],unchanged[1],unchanged[2]);CHECK(unchanged==natural);
    for(const auto&original:{std::array<float,3>{{.5f,.5f,.5f}},{{.2f,.6f,.2f}},{{.2f,.3f,.7f}},{{0.f,0.f,0.f}},{{1.f,1.f,1.f}},{{1.f,0.f,0.f}}}) {
        auto p=original;model.apply(p[0],p[1],p[2]);CHECK(p==original);
        extended.apply(p[0],p[1],p[2]);CHECK(p==original);
    }
    auto physical=toRGB(45.f,20.f,.35f);model.apply(physical[0],physical[1],physical[2]);
    const auto reference=toLCh(physical);
    model.setSkinWorkingSpace(ICCStore::getInstance()->workingSpaceMatrix("Rec2020"),ICCStore::getInstance()->workingSpaceInverseMatrix("Rec2020"));
    auto wide=toRGB(45.f,20.f,.35f);model.apply(wide[0],wide[1],wide[2]);
    const auto wideResult=toLCh(wide);for(int c=0;c<3;++c)CHECK(std::abs(reference[c]-wideResult[c])<.05f);
    RAWParams::ColorNeutralization s;s.enabled=true;s.neutralization=s.compression=0.;s.skinEnabled=true;
    const auto sample=[](int x,int){const float v=.05f+.9f*x/127.f;return std::array<float,3>{{v,v,v}};};
    CHECK(estimateNegativeColor(128,96,{{0,0,128,96}},s,{{.2126f,.7152f,.0722f}},sample).valid);
    s.skinStrength=0.;CHECK(!negativeColorActive(s));s.skinStrength=100.;s.skinEnabled=false;CHECK(!negativeColorActive(s));
    CHECK(negativeSkinAmount(150.)==1.5&&negativeSkinAmount(200.)==1.5&&negativeSkinAmount(NAN)==0.&&negativeSkinAmount(INFINITY)==0.);
    std::cout<<"PASS: skin-only activation; gradual reddish/yellowish correction at light/dark tones; preserved L*, natural hues, neutrals, other colors and gamut\n";
}

struct Timeline : ToolPanelListener, ProfileChangeListener {
    NegativeLevels& panel;
    History history{false};
    ProcParams current;
    Timeline(NegativeLevels& p) : panel(p) {
        panel.read(&current); panel.setListener(this); history.setProfileChangeListener(this);
        history.procParamsChanged(&current, EvPhotoLoaded, "loaded");
    }
    ~Timeline() override { panel.setListener(nullptr); }
    void refreshPreview(const ProcEvent&) override {}
    void setTweakOperator(TweakOperator*) override {}
    void unsetTweakOperator(TweakOperator*) override {}
    void setDefaults(const ProcParams*) override {}
    void panelChanged(const ProcEvent& event, const Glib::ustring& desc) override {
        CHECK((RefreshMapper::getInstance()->getAction(event) & ALLNORAW) == ALLNORAW);
        panel.write(&current); history.procParamsChanged(&current, event, desc);
    }
    void profileChange(const PartialProfile* p, const ProcEvent&, const Glib::ustring&, const ParamsEdited*, bool) override {
        current = *p->pparams; panel.read(&current);
    }
};

void ui(const std::string& path)
{
    NegativeLevels panel; Timeline timeline(panel);
    auto enable = check(panel); auto neutral = find<Adjuster>(panel, "raw-color-neutralization");
    auto compress = find<Adjuster>(panel, "raw-color-compression"); CHECK(enable && neutral && compress);
    CHECK(!enable->get_active() && !neutral->get_sensitive());
    enable->set_active(true); CHECK(timeline.current.raw.colorNeutralization.enabled && !timeline.current.negativeLevels.enabled);
    neutral->setValue(65.); neutral->notifyListener();
    compress->setValue(80.); compress->notifyListener();
    CHECK(timeline.current.raw.colorNeutralization.neutralization == 65. && timeline.current.raw.colorNeutralization.compression == 80.);
    timeline.history.undo(); CHECK(timeline.current.raw.colorNeutralization.neutralization == 65. && timeline.current.raw.colorNeutralization.compression == 15.);
    timeline.history.undo(); CHECK(timeline.current.raw.colorNeutralization.neutralization == 50.);
    timeline.history.undo(); CHECK(!timeline.current.raw.colorNeutralization.enabled);
    timeline.history.redo(); timeline.history.redo(); timeline.history.redo();
    CHECK(timeline.current.raw.colorNeutralization.compression == 80.);
    auto skin=find<Gtk::CheckButton>(panel,"positive-color-skin-enabled");
    auto skinStrength=find<Adjuster>(panel,"positive-color-skin-strength");CHECK(skin&&skinStrength);
    CHECK(!skin->get_active()&&!skinStrength->get_sensitive());
    skin->set_active(true);CHECK(skinStrength->get_sensitive()&&timeline.current.raw.colorNeutralization.skinEnabled);
    skinStrength->setValue(80.);skinStrength->notifyListener();CHECK(timeline.current.raw.colorNeutralization.skinStrength==80.);
    timeline.history.undo();CHECK(timeline.current.raw.colorNeutralization.skinStrength==50.);
    timeline.history.undo();CHECK(!timeline.current.raw.colorNeutralization.skinEnabled&&!skinStrength->get_sensitive());
    timeline.history.redo();timeline.history.redo();CHECK(timeline.current.raw.colorNeutralization.skinStrength==80.);
    skinStrength->setValue(150.);skinStrength->notifyListener();CHECK(timeline.current.raw.colorNeutralization.skinStrength==150.);
    timeline.history.undo();CHECK(timeline.current.raw.colorNeutralization.skinStrength==80.);
    timeline.history.redo();CHECK(skinStrength->getValue()==150.&&timeline.current.raw.colorNeutralization.skinStrength==150.);
    CHECK(!find<Gtk::CheckButton>(panel,"positive-color-adaptive"));
    CHECK(timeline.current.save(path) == 0); ProcParams reopened; CHECK(reopened.load(path) == 0);
    CHECK(reopened.raw.colorNeutralization == timeline.current.raw.colorNeutralization);
    ParamsEdited selected(false); selected.raw.colorNeutralization = true;
    CHECK(reopened.save(path + ".partial", "", true, &selected) == 0);
    ProcParams partial; ParamsEdited loaded(false); CHECK(partial.load(path + ".partial", &loaded) == 0);
    CHECK(loaded.raw.colorNeutralization && partial.raw.colorNeutralization == reopened.raw.colorNeutralization);
    ProcParams pasted; selected.combine(pasted, reopened, true); CHECK(pasted.raw.colorNeutralization == reopened.raw.colorNeutralization);
    auto expected=reopened;prepareNegativeColorConversion(expected);
    CHECK(!expected.raw.colorNeutralization.enabled&&!expected.raw.colorNeutralization.skinEnabled);
    CHECK(expected.raw.colorNeutralization.neutralization==65.&&expected.raw.colorNeutralization.compression==80.);
    CHECK(prepareNegativeConversion(reopened, false).raw.colorNeutralization == expected.raw.colorNeutralization);
    CHECK(prepareNegativeConversion(reopened, true).raw.colorNeutralization == expected.raw.colorNeutralization);
    auto selectedAuto=reopened;selectedAuto.negativeLevels.autoPositiveColor=true;
    auto automatic=prepareNegativeConversion(selectedAuto,false);
    CHECK(automatic.raw.colorNeutralization.enabled&&!automatic.raw.colorNeutralization.skinEnabled);
    CHECK(automatic.raw.colorNeutralization.neutralization==50.&&automatic.raw.colorNeutralization.compression==15.);
    {std::ofstream legacy(path+".legacy");legacy<<"[RAW Color Neutralization]\nEnabled=true\nNeutralization=65\nCompression=80\n";}
    ProcParams legacy;CHECK(legacy.load(path+".legacy")==0&&legacy.raw.colorNeutralization.enabled);
    CHECK(!legacy.raw.colorNeutralization.skinEnabled&&legacy.raw.colorNeutralization.skinStrength==50.);
    CHECK(!legacy.negativeLevels.autoPositiveColor);
    auto mono=reopened;mono.negativeLevels.monochrome=true;panel.read(&mono);CHECK(!enable->is_sensitive());
    panel.read(&reopened);CHECK(enable->is_sensitive());
    std::cout << "PASS: positive color controls, deep refresh, Undo/Redo, compatible PP3, partial copy and monochrome protection\n";
}

void removedAdaptiveProfile(const std::string& path)
{
    const std::string base="[Negative Levels]\nEnabled=true\n[RAW Color Neutralization]\nEnabled=true\nNeutralization=50\nCompression=50\nSkinEnabled=false\n";
    {std::ofstream profile(path);profile<<base<<"Adaptive=true\n";}
    {std::ofstream profile(path+".reference");profile<<base;}
    ProcParams loaded,reference;CHECK(loaded.load(path)==0&&reference.load(path+".reference")==0);
    CHECK(loaded==reference);
    CHECK(loaded.save(path+".saved")==0);Glib::KeyFile saved;saved.load_from_file(path+".saved");
    CHECK(!saved.has_key("RAW Color Neutralization","Adaptive"));
    const auto sample=[](int x,int y){const float v=.05f+.9f*x/127.f;return y<64?std::array<float,3>{{v,v,v}}:std::array<float,3>{{.8f,.2f,.1f}};};
    auto model=estimateNegativeColor(128,96,{{0,0,128,96}},loaded.raw.colorNeutralization,{{.2126f,.7152f,.0722f}},sample);
    CHECK(model.valid&&model.compression==.5f&&model.neutralization==.5f);
    model.neutralization=0.f;
    std::array<float,3> before{{.8f,.2f,.1f}},after=before;model.apply(after[0],after[1],after[2]);
    const auto spread=[&](const std::array<float,3>&p){std::array<float,3>u;for(int c=0;c<3;++c)u[c]=(p[c]-model.inputBlack[c])/model.inputRange[c];return *std::max_element(u.begin(),u.end())-*std::min_element(u.begin(),u.end());};
    CHECK(spread(after)<.75f*spread(before)); // The former 25% cap must be gone.
    std::cout<<"PASS: obsolete Adaptive=true ignored and omitted on save; full correction restored for existing profiles\n";
}

void extendedRange(const std::string& path)
{
    LUTf inverse;CurveFactory::RGBCurve({DCT_Spline,0.,1.,1.,0.},inverse,1);
    const float top=65535.f;
    CHECK(negativeRangeInvert(1.1f*top,inverse,false)==negativeRangeInvert(1.3f*top,inverse,false));
    CHECK(negativeRangeInvert(1.1f*top,inverse,true)>negativeRangeInvert(1.3f*top,inverse,true));
    CHECK(negativeRangeInvert(-.01f*top,inverse,true)>1.f);
    for(float value:{-1.f,0.f,1.f,10000.f,65534.f,65535.f,65536.f}){
        const float expected=1.f-negativeRangeEncode(value);
        CHECK(std::abs(negativeRangeInvert(value,inverse,true)-expected)<.00001f);
    }
    for(float value:{-1000000.f,-1000.f,-1.f,0.f,1.f,10000.f,65535.f,100000.f,1000000.f}){
        const auto roundtrip=negativeRangeDecode(negativeRangeEncode(value));
        CHECK(std::abs(roundtrip-value)<std::max(.03f,std::abs(value)*.00001f));
    }
    constexpr int w=128,h=96;Imagefloat input(w,h),old(w,h),wide(w,h),corrected(w,h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const float v=(.05f+.9f*x/(w-1))*top;input.r(y,x)=input.g(y,x)=input.b(y,x)=v;
        if(x==100||x==101){input.r(y,x)=(x==100?1.1f:1.3f)*top;input.g(y,x)=.2f*top;input.b(y,x)=.1f*top;}
        if(x==102||x==103)input.r(y,x)=(x==102?-.01f:-.02f)*top;
    }
    const auto copy=[&](Imagefloat&out){for(int y=0;y<h;++y)for(int x=0;x<w;++x){out.r(y,x)=input.r(y,x);out.g(y,x)=input.g(y,x);out.b(y,x)=input.b(y,x);}};
    CHECK(input.saveAsTIFF(path+".tif",32,true,true)==0);
    ProcParams p;p.negativeLevels.enabled=true;p.icm.workingProfile="sRGB";ImProcFunctions ipf(&p,true);
    copy(old);ipf.negativeLevelsProcess(&old);
    p.negativeLevels.preserveRange=true;copy(wide);ipf.negativeLevelsProcess(&wide);
    CHECK(old.r(30,100)==old.r(30,101)&&old.r(30,102)==old.r(30,103));
    CHECK(wide.r(30,100)<0.f&&wide.r(30,100)>wide.r(30,101));
    CHECK(wide.r(30,102)>top&&wide.r(30,103)>wide.r(30,102));
    for(int y=0;y<h;++y)for(int x=0;x<100;++x)CHECK(old.r(y,x)==wide.r(y,x)&&old.g(y,x)==wide.g(y,x)&&old.b(y,x)==wide.b(y,x));
    // Output endpoints can bring retained values back into the visible range.
    p.negativeLevels.outputBlack.fill(.2);p.negativeLevels.outputWhite.fill(.8);
    copy(wide);ipf.negativeLevelsProcess(&wide);
    CHECK(wide.r(30,100)>0.f&&wide.r(30,101)>0.f&&wide.r(30,100)>wide.r(30,101));
    CHECK(wide.r(30,102)<top&&wide.r(30,103)<top&&wide.r(30,103)>wide.r(30,102));
    p.negativeLevels.outputBlack.fill(0.);p.negativeLevels.outputWhite.fill(1.);
    p.raw.colorNeutralization.enabled=true;p.raw.colorNeutralization.neutralization=0.;p.raw.colorNeutralization.compression=100.;
    LUTu hist[3];copy(corrected);ipf.prepareNegativeColorModel(&input);ipf.negativeLevelsProcess(&corrected,hist);
    CHECK(corrected.r(30,100)!=corrected.r(30,101));
    CHECK(corrected.r(30,100)>0.f&&corrected.r(30,101)>0.f);
    for(int c=0;c<3;++c){unsigned count=0;for(int i=0;i<4096;++i)count+=hist[c][i];CHECK(count==w*h);}
    // Skin and Frontier must keep all intermediate outputs finite too.
    p.raw.colorNeutralization.skinEnabled=true;p.negativeLevels.frontierEnabled=true;p.negativeLevels.frontierStrength=100.;
    copy(corrected);ipf.prepareNegativeColorModel(&input);ipf.negativeLevelsProcess(&corrected);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)CHECK(std::isfinite(corrected.r(y,x))&&std::isfinite(corrected.g(y,x))&&std::isfinite(corrected.b(y,x)));
    p.raw.colorNeutralization.enabled=false;p.negativeLevels.frontierEnabled=false;
    p.negativeLevels.black.fill(.1);p.negativeLevels.white.fill(.9);
    copy(corrected);ipf.negativeLevelsProcess(&corrected);CHECK(corrected.r(30,100)==0.f&&corrected.r(30,101)==0.f&&corrected.r(30,102)==top);
    // B/W mixes the extended linear positives before applying common levels.
    p.negativeLevels.black.fill(0.);p.negativeLevels.white.fill(1.);p.negativeLevels.monochrome=true;
    for(int y=0;y<h;++y)for(int x:{100,101})input.g(y,x)=input.b(y,x)=input.r(y,x);
    copy(wide);ipf.negativeLevelsProcess(&wide);
    CHECK(wide.r(30,100)<0.f&&wide.r(30,100)>wide.r(30,101));
    CHECK(wide.r(30,100)==wide.g(30,100)&&wide.g(30,100)==wide.b(30,100));
    for(float extreme:{-std::numeric_limits<float>::max(),std::numeric_limits<float>::max()}){
        const float v=negativeRangeLevels(negativeRangeInvert(extreme,inverse,true),0.,1.,.1,0.,1.);CHECK(std::isfinite(v));
    }
    CHECK(p.save(path)==0);ProcParams loaded;CHECK(loaded.load(path)==0&&loaded.negativeLevels.preserveRange);
    ParamsEdited selected(false);selected.negativeLevels=true;CHECK(p.save(path+".partial","",true,&selected)==0);
    ProcParams partial;ParamsEdited mask(false);CHECK(partial.load(path+".partial",&mask)==0&&mask.negativeLevels&&partial.negativeLevels.preserveRange);
    auto converted=prepareNegativeConversion(loaded,false);CHECK(converted.negativeLevels.preserveRange);
    {std::ofstream legacy(path+".legacy");legacy<<"[Negative Levels]\nEnabled=true\n";}
    ProcParams legacy;CHECK(legacy.load(path+".legacy")==0&&!legacy.negativeLevels.preserveRange);
    NegativeLevels panel;Timeline timeline(panel);auto control=find<Gtk::CheckButton>(panel,"negative-preserve-range");CHECK(control&&!control->get_active());
    control->set_active(true);CHECK(timeline.current.negativeLevels.preserveRange);timeline.history.undo();CHECK(!control->get_active());timeline.history.redo();CHECK(control->get_active());
    std::cout<<"PASS: extended inversion/levels, recoverable tails, full-color correction, nominal pixel identity, deliberate clipping, B/W, finite extremes, PP3/legacy/Undo/Redo\n";
}

void source(const std::string& path)
{
    int error = 0; auto initial = InitialImage::load(path, true, &error, nullptr); CHECK(initial && error == 0);
    auto src = initial->getImageSource(); ProcParams p;
    p.raw.bayersensor.ccSteps = 0; p.raw.xtranssensor.ccSteps = 0;
    float r = 0.f, g = 0.f, b = 0.f; src->preprocess(p.raw, p.lensProf, p.coarse, r, g, b, false);
    double threshold = 0.; src->demosaic(p.raw, false, threshold);
    int w, h; src->getFullSize(w, h); CHECK(w > 64 && h > 64);
    Imagefloat before(w, h), after(w, h), restored(w, h);
    const auto wb = src->getWB(); const PreviewProps full(0, 0, w, h, 1);
    src->getImage(wb, TR_NONE, &before, full, p.toneCurve, p.raw);
    p.raw.colorNeutralization.enabled = true; p.raw.colorNeutralization.neutralization = 100.;
    p.raw.colorNeutralization.compression = 0.;
    src->getImage(wb, TR_NONE, &after, full, p.toneCurve, p.raw);
    bool changed = false;
    for (int y = 16; y < h - 16; ++y) for (int x = 16; x < w - 16; ++x) {
        CHECK(std::isfinite(after.r(y,x)) && std::isfinite(after.g(y,x)) && std::isfinite(after.b(y,x)));
        changed |= before.r(y,x) != after.r(y,x) || before.g(y,x) != after.g(y,x) || before.b(y,x) != after.b(y,x);
    }
    CHECK(!changed); // The experiment has moved out of sensor RGB extraction.
    const PreviewProps half(0, 0, w, h, 2); int sw, sh; src->getSize(half, sw, sh); Imagefloat small(sw, sh);
    src->getImage(wb, TR_NONE, &small, half, p.toneCurve, p.raw);
    for (int y = 4; y < sh - 4; ++y) for (int x = 4; x < sw / 2; ++x) {
        const float er = (after.r(y*2,x*2) + after.r(y*2+1,x*2) + after.r(y*2,x*2+1) + after.r(y*2+1,x*2+1)) / 4.f;
        const float eg = (after.g(y*2,x*2) + after.g(y*2+1,x*2) + after.g(y*2,x*2+1) + after.g(y*2+1,x*2+1)) / 4.f;
        const float eb = (after.b(y*2,x*2) + after.b(y*2+1,x*2) + after.b(y*2,x*2+1) + after.b(y*2+1,x*2+1)) / 4.f;
        CHECK(std::abs(small.r(y,x) - er) < .04 && std::abs(small.g(y,x) - eg) < .04 && std::abs(small.b(y,x) - eb) < .04);
    }
    Imagefloat crop(w - 32, h - 32); const PreviewProps region(16, 16, w - 32, h - 32, 1);
    src->getImage(wb, TR_NONE, &crop, region, p.toneCurve, p.raw);
    for (int y = 4; y < h - 36; ++y) for (int x = 4; x < w - 36; ++x) {
        CHECK(std::abs(crop.r(y,x) - after.r(y+16,x+16)) < .02);
        CHECK(std::abs(crop.g(y,x) - after.g(y+16,x+16)) < .02);
        CHECK(std::abs(crop.b(y,x) - after.b(y+16,x+16)) < .02);
    }
    p.raw.colorNeutralization.enabled = false;
    src->getImage(wb, TR_NONE, &restored, full, p.toneCurve, p.raw);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        CHECK(restored.r(y,x) == before.r(y,x) && restored.g(y,x) == before.g(y,x) && restored.b(y,x) == before.b(y,x));
    }
    p.raw.colorNeutralization.enabled = true; p.raw.colorNeutralization.neutralization = 0.; p.raw.colorNeutralization.compression = 0.;
    src->getImage(wb, TR_NONE, &restored, full, p.toneCurve, p.raw);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        CHECK(restored.r(y,x) == before.r(y,x) && restored.g(y,x) == before.g(y,x) && restored.b(y,x) == before.b(y,x));
    }
    // A fixed whole-image reference must give the same treatment in a detail crop.
    p.negativeLevels.enabled=true;p.raw.colorNeutralization.neutralization=100.;p.raw.colorNeutralization.compression=100.;
    p.negativeLevels.preserveRange=true;
    p.raw.colorNeutralization.skinEnabled=true;p.raw.colorNeutralization.skinStrength=100.;
    src->getImage(wb,TR_NONE,&after,full,p.toneCurve,p.raw);src->convertColorSpace(&after,p.icm,wb);
    src->getImage(wb,TR_NONE,&crop,region,p.toneCurve,p.raw);src->convertColorSpace(&crop,p.icm,wb);
    ImProcFunctions ipf(&p,true);ipf.prepareNegativeColorModel(src,wb,TR_NONE);ipf.negativeLevelsProcess(&after);
    ipf.prepareNegativeColorModel(src,wb,TR_NONE);ipf.negativeLevelsProcess(&crop);
    for(int y=4;y<h-36;++y)for(int x=4;x<w-36;++x){
        CHECK(std::abs(crop.r(y,x)-after.r(y+16,x+16))<.05);
        CHECK(std::abs(crop.g(y,x)-after.g(y+16,x+16))<.05);
        CHECK(std::abs(crop.b(y,x)-after.b(y+16,x+16))<.05);
    }
    initial->decreaseRef();
    std::cout << "PASS: unchanged sensor extraction and identical positive-color reference for full image and detail crop\n";
}
void histogramVersion()
{
    NegativeLevels panel; ProcParams p, fresh; p.negativeLevels.enabled = true; panel.read(&p);
    std::function<Gtk::Button*(Gtk::Container&)> findAuto = [&](Gtk::Container& box) -> Gtk::Button* {
        for (auto child : box.get_children()) {
            if (auto b = dynamic_cast<Gtk::Button*>(child)) if (b->get_label() == M("TP_NEG_UI_AUTO_LEVELS")) return b;
            if (auto c = dynamic_cast<Gtk::Container*>(child)) if (auto b = findAuto(*c)) return b;
        }
        return nullptr;
    };
    auto automatic = findAuto(panel); CHECK(automatic);
    LUTu histogram[3]; for (auto& h : histogram) { h(4096); h.clear(); h[400] = h[3500] = 100; }
    const auto drain = []() { while (Gtk::Main::events_pending()) Gtk::Main::iteration(false); };
    panel.updateLevelsHistogram(histogram, p.negativeLevels); drain(); CHECK(automatic->get_sensitive());
    check(panel)->set_active(true); CHECK(!automatic->get_sensitive());
    // An old render may finish *after* the new RAW setting was selected.
    panel.updateLevelsHistogram(histogram, p.negativeLevels); drain(); CHECK(!automatic->get_sensitive());
    panel.write(&fresh); CHECK(fresh.negativeLevels.autoRequest != p.negativeLevels.autoRequest);
    panel.updateLevelsHistogram(histogram, fresh.negativeLevels); drain(); CHECK(automatic->get_sensitive());
    for (auto& h : histogram) h.clear();
    panel.updateLevelsHistogram(histogram, p.negativeLevels); drain(); CHECK(automatic->get_sensitive());
    std::cout << "PASS: stale auto-level histograms rejected after RAW input changes\n";
}
void positiveStage()
{
    constexpr int w=128,h=96;Imagefloat input(w,h),plain(w,h),corrected(w,h),other(w,h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const float v=.15f+.7f*y/(h-1);std::array<float,3> p{{v,v,v}};
        if(x>=64) p=(x<86)?std::array<float,3>{{.8f,.15f,.1f}}:(x<107)?std::array<float,3>{{.1f,.2f,.8f}}:std::array<float,3>{{.15f,.75f,.2f}};
        if(x>=112)p={{.65f,.35f,.4f}};
        input.r(y,x)=Color::igammatab_srgb[(1.f-p[0])*65535.f];
        input.g(y,x)=Color::igammatab_srgb[(1.f-p[1])*65535.f];
        input.b(y,x)=Color::igammatab_srgb[(1.f-p[2])*65535.f];
    }
    const auto copy=[&](Imagefloat& out){for(int y=0;y<h;++y)for(int x=0;x<w;++x){out.r(y,x)=input.r(y,x);out.g(y,x)=input.g(y,x);out.b(y,x)=input.b(y,x);}};
    ProcParams p;p.negativeLevels.enabled=true;p.icm.workingProfile="sRGB";
    ImProcFunctions ipf(&p,true);LUTu before[3],after[3],changedLevels[3];
    copy(plain);ipf.negativeLevelsProcess(&plain,before);
    p.raw.colorNeutralization.enabled=true;p.raw.colorNeutralization.neutralization=0.;p.raw.colorNeutralization.compression=100.;
    ipf.prepareNegativeColorModel(&input);copy(corrected);ipf.negativeLevelsProcess(&corrected,after);
    CHECK(corrected.r(48,75)<plain.r(48,75)&&corrected.g(48,75)>plain.g(48,75));
    bool different=false;for(int c=0;c<3;++c)for(int i=0;i<4096;++i)different|=before[c][i]!=after[c][i];CHECK(different);
    auto oldAuto=p,newAuto=p;oldAuto.negativeLevels.autoRGBBalance=newAuto.negativeLevels.autoRGBBalance=true;
    oldAuto.negativeLevels.autoBrightness=newAuto.negativeLevels.autoBrightness=true;
    std::array<std::vector<unsigned>,3> oldHist,newHist;
    for(int c=0;c<3;++c){oldHist[c].resize(4096);newHist[c].resize(4096);for(int i=0;i<4096;++i){oldHist[c][i]=before[c][i];newHist[c][i]=after[c][i];}}
    CHECK(resolveNegativeAuto(oldAuto,oldHist).valid&&resolveNegativeAuto(newAuto,newHist).valid);
    CHECK(oldAuto.negativeLevels.black!=newAuto.negativeLevels.black||oldAuto.negativeLevels.white!=newAuto.negativeLevels.white||oldAuto.negativeLevels.gamma!=newAuto.negativeLevels.gamma);
    p.negativeLevels.black={{.1,.2,.15}};p.negativeLevels.white={{.9,.8,.85}};p.negativeLevels.gamma={{1.5,1.3,1.7}};
    p.negativeLevels.frontierEnabled=true;p.negativeLevels.frontierStrength=70.;p.toneCurve.brightness=40;
    copy(other);ipf.prepareNegativeColorModel(&input);ipf.negativeLevelsProcess(&other,changedLevels);
    for(int c=0;c<3;++c)for(int i=0;i<4096;++i)CHECK(after[c][i]==changedLevels[c][i]);
    // Skin alone must enter the same early metering path, independently of
    // neutralization/compression and the current levels/scanner appearance.
    p=ProcParams();p.icm.workingProfile="sRGB";p.negativeLevels.enabled=true;
    p.raw.colorNeutralization.enabled=true;p.raw.colorNeutralization.neutralization=p.raw.colorNeutralization.compression=0.;
    p.raw.colorNeutralization.skinEnabled=true;p.raw.colorNeutralization.skinStrength=100.;
    copy(corrected);ipf.prepareNegativeColorModel(&input);ipf.negativeLevelsProcess(&corrected,after);
    CHECK(corrected.r(48,120)!=plain.r(48,120)||corrected.g(48,120)!=plain.g(48,120));
    different=false;for(int c=0;c<3;++c)for(int i=0;i<4096;++i)different|=before[c][i]!=after[c][i];CHECK(different);
    p.negativeLevels.black={{.1,.2,.15}};p.negativeLevels.white={{.9,.8,.85}};p.negativeLevels.frontierEnabled=true;p.negativeLevels.frontierStrength=70.;
    copy(other);ipf.prepareNegativeColorModel(&input);ipf.negativeLevelsProcess(&other,changedLevels);
    for(int c=0;c<3;++c)for(int i=0;i<4096;++i)CHECK(after[c][i]==changedLevels[c][i]);
    // At zero, the original combined inversion/levels tables remain exact.
    p=ProcParams();p.negativeLevels.enabled=true;p.raw.colorNeutralization.enabled=true;
    p.raw.colorNeutralization.neutralization=p.raw.colorNeutralization.compression=0.;
    p.raw.colorNeutralization.skinEnabled=true;p.raw.colorNeutralization.skinStrength=0.;
    copy(other);ipf.prepareNegativeColorModel(&input);ipf.negativeLevelsProcess(&other);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)CHECK(other.r(y,x)==plain.r(y,x)&&other.g(y,x)==plain.g(y,x)&&other.b(y,x)==plain.b(y,x));
    p.negativeLevels.monochrome=true;p.raw.colorNeutralization.enabled=false;copy(plain);ipf.negativeLevelsProcess(&plain);
    p.raw.colorNeutralization.enabled=true;p.raw.colorNeutralization.neutralization=p.raw.colorNeutralization.compression=100.;
    p.raw.colorNeutralization.skinStrength=100.;
    copy(other);ipf.prepareNegativeColorModel(&input);ipf.negativeLevelsProcess(&other);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)CHECK(other.r(y,x)==plain.r(y,x)&&other.g(y,x)==plain.g(y,x)&&other.b(y,x)==plain.b(y,x));
    std::cout<<"PASS: compression alone changes positive colors and metering; histogram precedes levels/scanner/brightness; exact zero and monochrome paths\n";
}
struct PreviewProbe : ProgressListener, PreviewImageListener {
    std::atomic<bool> done{false}, failed{false};
    std::vector<unsigned char> pixels;
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring&) override {}
    void setProgressState(bool active) override { if (!active) done = true; }
    void error(const Glib::ustring& text) override { std::cerr << text << '\n'; failed = true; done = true; }
    void setImage(IImage8*, double, const CropParams&, const CropGuideParams&) override {}
    void delImage(IImage8* p) override { delete p; }
    void imageReady(const CropParams&, const CropGuideParams&) override {}
    void thumbnailReady(IImage8* p, double, const ProcParams&) override {
        pixels.assign(p->getData(), p->getData() + p->getWidth() * p->getHeight() * 3);
    }
};
struct Coordinator : ToolPanelCoordinator { using ToolPanelCoordinator::negativeLevels; };
struct ConversionHistogram : HistogramListener {
    NegativeLevels* panel=nullptr;
    void negativeLevelsHistogramChanged(const LUTu* h,const NegativeLevelsParams& s) override {panel->updateLevelsHistogram(h,s);}
    void histogramChanged(const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &,
        const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &, const LUTu &,
        int, const array2D<int> &, const array2D<int> &, int, const array2D<int> &, const array2D<int> &,
        const array2D<int> &, const array2D<int> &) override {}
    void setObservable(HistogramObservable*) override {}
    bool updateHistogram() const override{return false;}
    bool updateHistogramRaw() const override{return false;}
    bool updateVectorscopeHC() const override{return false;}
    bool updateVectorscopeHS() const override{return false;}
    bool updateWaveform() const override{return false;}
};
void conversionDefaults(const std::string& path)
{
    int error=0;auto initial=InitialImage::load(path,true,&error);CHECK(initial&&!error);
    auto processor=StagedImageProcessor::create(initial);processor->setPreviewScale(2);processor->setPreviewThreadCount(2);
    PreviewProbe probe;processor->setProgressListener(&probe);processor->setPreviewImageListener(&probe);
    Coordinator coordinator;coordinator.initImage(processor,true);
    ConversionHistogram histogram;histogram.panel=coordinator.negativeLevels;processor->setHistogramListener(&histogram);
    const auto wait=[&](bool automatic){
        bool ready=false;
        for(int i=0;i<30000;++i){
            while(Gtk::Main::events_pending())Gtk::Main::iteration(false);
            ProcParams current;processor->getParams(&current);
            if(probe.done&&(!automatic||current.negativeLevels.hasAuto)){ready=true;break;}
            if(probe.failed)break;
            g_usleep(1000);
        }
        CHECK(ready&&!probe.failed);processor->stopProcessing();
        while(Gtk::Main::events_pending())Gtk::Main::iteration(false);
        probe.done=false;
    };
    std::function<Gtk::Button*(Gtk::Container&,const Glib::ustring&)> button;
    button=[&](Gtk::Container& box,const Glib::ustring& label)->Gtk::Button*{
        for(auto child:box.get_children()){
            if(auto b=dynamic_cast<Gtk::Button*>(child))if(b->get_label()==label&&!dynamic_cast<Gtk::ToggleButton*>(b))return b;
            if(auto c=dynamic_cast<Gtk::Container*>(child))if(auto b=button(*c,label))return b;
        }return nullptr;
    };
    for(bool wantColor:{false,true})for(bool automatic:{false,true})for(bool mono:{false,true}){
        ProcParams seed;seed.raw.colorNeutralization.skinEnabled=true;
        seed.negativeLevels.preserveRange=true;
        seed.raw.colorNeutralization.enabled=true;
        seed.negativeLevels.autoPositiveColor=!wantColor;
        seed.raw.colorNeutralization.neutralization=seed.raw.colorNeutralization.compression=100.;
        seed.toneCurve.curve = {DCT_Spline, 0., 0., .5, .7, 1., 1.};
        seed.toneCurve.curve2 = {DCT_Spline, 0., 0., .5, .4, 1., 1.};
        seed.toneCurve.brightness = 11; seed.toneCurve.contrast = 8; seed.toneCurve.saturation = 12;
        seed.pointCurves.enabled = true;
        seed.pointCurves.curves[0] = {DCT_Spline, 0., 0., .5, .6, 1., 1.};
        seed.negativeLevels.black = {{.01, .02, .03}};
        seed.negativeLevels.white = {{.93, .94, .95}};
        seed.negativeLevels.gamma = {{1.1, .95, 1.08}};
        ParamsEdited all(true);PartialProfile profile(&seed,&all);
        coordinator.profileChange(&profile,EvProfileChanged,"unconverted photo");wait(false);
        auto selection=find<Gtk::CheckButton>(*coordinator.negativeLevels,"negative-auto-positive-color");CHECK(selection);
        selection->set_active(wantColor);wait(false);
        ProcParams before;processor->getParams(&before);
        CHECK(before.raw.colorNeutralization.enabled&&before.negativeLevels.autoPositiveColor==wantColor);
        auto convert=button(*coordinator.negativeLevels,M(automatic?(mono?"TP_NEG_UI_BW":"TP_NEG_UI_COLOR"):(mono?"TP_RGBLEVELS_INVERT_BW":"TP_RGBLEVELS_INVERT")));
        CHECK(convert);convert->clicked();wait(automatic);
        ProcParams result;processor->getParams(&result);
        CHECK(result.negativeLevels.enabled&&result.negativeLevels.monochrome==mono);
        CHECK(result.negativeLevels.preserveRange);
        const auto&c=result.raw.colorNeutralization;
        CHECK(c.enabled==wantColor&&!c.skinEnabled);
        CHECK(c.neutralization==(wantColor?50.:100.)&&c.compression==(wantColor?15.:100.));
        CHECK(result.negativeLevels.autoPositiveColor==wantColor);
        CHECK(result.toneCurve.curve == std::vector<double>{DCT_Linear});
        CHECK(!result.toneCurve.histmatching && !result.toneCurve.fromHistMatching);
        if (!automatic) {
            CHECK(result.toneCurve.curve2 == before.toneCurve.curve2);
            CHECK(result.pointCurves == before.pointCurves);
            CHECK(result.toneCurve.brightness == before.toneCurve.brightness);
            CHECK(result.toneCurve.contrast == before.toneCurve.contrast);
            CHECK(result.toneCurve.saturation == before.toneCurve.saturation);
            CHECK(result.negativeLevels.black == before.negativeLevels.black);
            CHECK(result.negativeLevels.white == before.negativeLevels.white);
            CHECK(result.negativeLevels.gamma == before.negativeLevels.gamma);
        }
    }
    // Loading an existing disabled edit must not run conversion defaults.
    ProcParams saved;saved.negativeLevels.enabled=true;saved.raw.colorNeutralization.enabled=false;
    saved.toneCurve.curve = {DCT_Spline, 0., 0., .5, .7, 1., 1.};
    saved.negativeLevels.autoPositiveColor=true;
    saved.raw.colorNeutralization.neutralization=17.;saved.raw.colorNeutralization.compression=23.;saved.raw.colorNeutralization.skinEnabled=true;
    ParamsEdited all(true);PartialProfile profile(&saved,&all);
    coordinator.profileChange(&profile,EvProfileChanged,"existing edit");wait(false);
    ProcParams loaded;processor->getParams(&loaded);CHECK(loaded.raw.colorNeutralization==saved.raw.colorNeutralization);
    CHECK(loaded.toneCurve.curve == saved.toneCurve.curve);
    coordinator.closeImage();StagedImageProcessor::destroy(processor);
    std::cout<<"PASS: optional correction on/off through actual manual/automatic color/BW buttons; skin off; selection does not alter current correction; existing edits preserved\n";
}

void autoColorSelection(const std::string& path)
{
    auto& options=App::get().mut_options();options.negativeLevelsKeepAutoSettings=false;options.negativeLevelsRememberedPositiveColor=false;
    NegativeLevels panel;Timeline timeline(panel);
    auto selection=find<Gtk::CheckButton>(panel,"negative-auto-positive-color");CHECK(selection&&!selection->get_active());
    std::function<Gtk::CheckButton*(Gtk::Container&,const Glib::ustring&)> byLabel;
    byLabel=[&](Gtk::Container& p,const Glib::ustring& label)->Gtk::CheckButton*{
        for(auto c:p.get_children()){
            if(auto w=dynamic_cast<Gtk::CheckButton*>(c))if(w->get_label()==label)return w;
            if(auto box=dynamic_cast<Gtk::Container*>(c))if(auto w=byLabel(*box,label))return w;
        }return nullptr;
    };
    auto all=byLabel(panel,M("TP_RGBLEVELS_AUTO_SELECT_ALL")),keep=byLabel(panel,M("TP_RGBLEVELS_KEEP_AUTO"));CHECK(all&&keep);
    all->set_active(true);CHECK(selection->get_active()&&timeline.current.negativeLevels.autoPositiveColor);
    all->set_active(false);CHECK(!selection->get_active());
    selection->set_active(true);CHECK(all->get_inconsistent());timeline.history.undo();CHECK(!selection->get_active());timeline.history.redo();CHECK(selection->get_active());
    keep->set_active(true);ProcParams fresh;panel.applyRememberedAutoSettings(fresh);CHECK(fresh.negativeLevels.autoPositiveColor&&!fresh.raw.colorNeutralization.enabled);
    ProcParams edited;edited.negativeLevels.enabled=true;panel.applyRememberedAutoSettings(edited);CHECK(!edited.negativeLevels.autoPositiveColor);
    CHECK(timeline.current.save(path)==0);ProcParams loaded;CHECK(loaded.load(path)==0&&loaded.negativeLevels.autoPositiveColor);
    options.saveToFile(path+".options");options.negativeLevelsRememberedPositiveColor=false;
    options.readFromFile(path+".options");CHECK(options.negativeLevelsRememberedPositiveColor);
    const auto folder=path+".hotfolder";
    {
        HotfolderPanel hot(folder);auto setting=byLabel(hot,M("TP_RGBLEVELS_AUTO_POSITIVE_COLOR"));CHECK(setting&&setting->get_active());
        setting->set_active(false);ProcParams stored;CHECK(stored.load(Glib::build_filename(folder,"settings.pp3"))==0&&!stored.negativeLevels.autoPositiveColor);
        hot.getCurrent=[&](ProcParams& p){p=loaded;return true;};
        std::function<Gtk::Button*(Gtk::Container&)> copy=[&](Gtk::Container& p)->Gtk::Button*{
            for(auto c:p.get_children()){
                if(auto b=dynamic_cast<Gtk::Button*>(c))if(b->get_label()==M("HOTFOLDER_COPY"))return b;
                if(auto box=dynamic_cast<Gtk::Container*>(c))if(auto b=copy(*box))return b;
            }return nullptr;
        };
        auto button=copy(hot);CHECK(button);button->clicked();CHECK(setting->get_active());
    }
    {HotfolderPanel hot(folder);auto setting=byLabel(hot,M("TP_RGBLEVELS_AUTO_POSITIVE_COLOR"));CHECK(setting&&setting->get_active());}
    keep->set_active(false);options.negativeLevelsRememberedPositiveColor=false;
    std::cout<<"PASS: auto-color checkbox default/Undo/Redo/Select all/Keep/PP3/options persistence and Hotfolder copy/reload\n";
}
void livePreview(const std::string& path, bool skinOnly=false, bool rangeMode=false)
{
    const bool raw=!skinOnly&&!rangeMode;
    int error = 0; auto initial = InitialImage::load(path, raw, &error); CHECK(initial && !error);
    auto processor = StagedImageProcessor::create(initial); processor->setPreviewScale(2); processor->setPreviewThreadCount(2);
    PreviewProbe probe; processor->setProgressListener(&probe); processor->setPreviewImageListener(&probe);
    const auto wait = [&]() {
        for (int i = 0; i < 30000 && !probe.done; ++i) {
            while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
            g_usleep(1000);
        }
        CHECK(probe.done && !probe.failed); processor->stopProcessing();
        while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
        probe.done = false;
    };
    Coordinator coordinator; coordinator.initImage(processor, raw);
    ProcParams params; params.negativeLevels.enabled = true;
    params.wb.enabled = true; params.wb.method = "Custom"; params.wb.temperature = 6500;
    params.raw.colorNeutralization.neutralization = 0.; params.raw.colorNeutralization.compression = 100.;
    if(skinOnly){
        params.wb.enabled=false;params.icm.workingProfile="sRGB";params.icm.inputProfile="(none)";
        params.raw.colorNeutralization.enabled=true;params.raw.colorNeutralization.compression=0.;
        params.raw.colorNeutralization.skinStrength=100.;
    }
    if(rangeMode){
        params.wb.enabled=false;params.icm.workingProfile="sRGB";params.icm.inputProfile="(none)";
        params.raw.colorNeutralization.enabled=false;params.raw.colorNeutralization.compression=0.;
        params.negativeLevels.outputBlack.fill(.2);params.negativeLevels.outputWhite.fill(.8);
    }
    ParamsEdited all(true); PartialProfile profile(&params, &all);
    coordinator.profileChange(&profile, EvProfileChanged, "already inverted RAW"); wait();
    const auto before = probe.pixels; CHECK(!before.empty());
    auto enable = rangeMode ? find<Gtk::CheckButton>(*coordinator.negativeLevels,"negative-preserve-range")
        : skinOnly ? find<Gtk::CheckButton>(*coordinator.negativeLevels,"positive-color-skin-enabled") : check(*coordinator.negativeLevels);
    CHECK(enable && !enable->get_active());
    enable->set_active(true); wait();
    CHECK(probe.pixels != before); // Actual displayed pixels must change without another edit/zoom/reconversion.
    const auto active = probe.pixels;
    if(rangeMode){
        enable->set_active(false);wait();CHECK(probe.pixels==before);
        enable->set_active(true);wait();CHECK(probe.pixels==active);
        enable->set_active(false);wait();CHECK(probe.pixels==before);
        coordinator.closeImage();StagedImageProcessor::destroy(processor);
        std::cout<<"PASS: floating-point TIFF outliers survive loading; range checkbox updates real editor pixels and restores previous rendering\n";
        return;
    }
    auto neutral = find<Adjuster>(*coordinator.negativeLevels, "raw-color-neutralization");
    auto compression = find<Adjuster>(*coordinator.negativeLevels, "raw-color-compression"); CHECK(neutral && compression);
    auto control=skinOnly?find<Adjuster>(*coordinator.negativeLevels,"positive-color-skin-strength"):compression;CHECK(control);
    control->setValue(0.); control->notifyListener(); wait();
    CHECK(probe.pixels == before && probe.pixels != active);
    control->setValue(100.); control->notifyListener(); wait();
    CHECK(probe.pixels == active);
    if(skinOnly){
        control->setValue(150.);control->notifyListener();wait();CHECK(probe.pixels!=active);
        control->setValue(100.);control->notifyListener();wait();CHECK(probe.pixels==active);
    }
    enable->set_active(false); wait(); CHECK(probe.pixels == before);
    coordinator.closeImage(); StagedImageProcessor::destroy(processor);
    std::cout << "PASS: " << (skinOnly?"skin":"compression") << " slider alone updates an already inverted preview immediately and restores pixels exactly\n";
}

void skinPreview(const std::string& path)
{
    Image8 input(256,96);
    for(int y=0;y<96;++y)for(int x=0;x<256;++x){
        std::array<float,3> rgb;
        if(x<128){const float v=x/127.f;rgb={{v,v,v}};}
        else{
            const float light=20.f+55.f*y/95.f,hue=x<192?.35f:1.5f;
            float xx,yy,zz;Color::Lab2XYZ(light*327.68f,20.f*327.68f*std::cos(hue),20.f*327.68f*std::sin(hue),xx,yy,zz);
            Color::xyz2rgb(xx,yy,zz,rgb[0],rgb[1],rgb[2],sRGB_xyz);
            for(auto&v:rgb)v=Color::gamma2curve[std::max(0.f,std::min(65535.f,v))]/65535.f;
        }
        for(int c=0;c<3;++c)input.data[(y*256+x)*3+c]=std::lround(255.f*(1.f-rgb[c]));
    }
    CHECK(input.saveAsPNG(path,8)==0);livePreview(path,true);
}
int main(int argc, char** argv)
{
    CHECK(argc == 4); Gtk::Main gtk(argc, argv); App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    g_mkdir_with_parents(argv[3], 0700);
    math(); skinMath(); ui(Glib::build_filename(argv[3], "raw-color.pp3"));
    removedAdaptiveProfile(Glib::build_filename(argv[3],"obsolete-adaptive.pp3"));
    extendedRange(Glib::build_filename(argv[3],"extended-range.pp3"));
    histogramVersion(); source(argv[2]); positiveStage(); livePreview(argv[2]);
    skinPreview(Glib::build_filename(argv[3],"skin-negative.png"));
    livePreview(Glib::build_filename(argv[3],"extended-range.pp3.tif"),false,true);
    conversionDefaults(argv[2]);
    autoColorSelection(Glib::build_filename(argv[3],"auto-positive-color.pp3"));
}
