/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <type_traits>
#include <iostream>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtengine/negativeautobrightness.h"
#define CHECK(x) do {if(!(x)){std::cerr<<#x<<" line "<<__LINE__<<'\n';std::abort();}}while(false)
struct Listener : ToolPanelListener {
 int count=0;
 void refreshPreview(const rtengine::ProcEvent&) override {}
 void panelChanged(const rtengine::ProcEvent&,const Glib::ustring&) override {++count;}
 void setTweakOperator(rtengine::TweakOperator*) override {}
 void unsetTweakOperator(rtengine::TweakOperator*) override {}
};
template<class T> T* find(Gtk::Container& box,const Glib::ustring& label){
 for(auto child:box.get_children()){
  if(auto w=dynamic_cast<T*>(child))if(w->get_label()==label){
   if(!(std::is_same<T,Gtk::Button>::value && dynamic_cast<Gtk::ToggleButton*>(w)))return w;
  }
  if(auto sub=dynamic_cast<Gtk::Container*>(child))if(auto w=find<T>(*sub,label))return w;
 }return nullptr;
}
void drain(){while(Gtk::Main::events_pending())Gtk::Main::iteration(false);}
int main(int argc,char**argv){
 CHECK(argc==3);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();
 auto& options=App::get().mut_options();options.negativeLevelsKeepAutoSettings=false;
 options.negativeLevelsRememberedBrightness=false;options.negativeLevelsRememberedRGBBalance=false;
 NegativeLevels panel;Listener listener;panel.setListener(&listener);
 auto brightness=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_AUTO_BRIGHTNESS"));
 auto rgb=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_AUTO_WB"));
 auto keep=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_KEEP_AUTO"));
 auto autoLevels=find<Gtk::Button>(panel,M("TP_NEG_UI_AUTO_LEVELS"));
 auto balance=find<Gtk::Button>(panel,M("TP_RGBLEVELS_AUTO_WB"));
 CHECK(brightness&&rgb&&keep&&autoLevels&&balance);
 rtengine::procparams::ProcParams pp,result;
 pp.negativeLevels.enabled=true;pp.negativeLevels.area={{0.2,0.1,0.9,0.8}};
 panel.read(&pp);CHECK(!rgb->get_active());
 LUTu hist[3];std::array<std::vector<unsigned>,3> source;
 for(int c=0;c<3;++c){hist[c](4096);hist[c].clear();hist[c][400]=100;hist[c][3000+c*120]=8000;hist[c][3600]=100;source[c].assign(4096,0);for(int i=0;i<4096;++i)source[c][i]=hist[c][i];}
 auto deliver=[&](){rtengine::procparams::ProcParams sampling;panel.write(&sampling);panel.updateLevelsHistogram(hist,sampling.negativeLevels);drain();};
 // Reference: the existing two buttons, in their normal order.
 deliver();autoLevels->clicked();balance->clicked();panel.write(&result);
 const auto reference=result.negativeLevels.gamma;CHECK(reference[0]!=reference[2]);
 panel.read(&pp);rgb->set_active(true);CHECK(listener.count>0);
 deliver();const int before=listener.count;autoLevels->clicked();panel.write(&result);
 CHECK(listener.count==before+1 && result.negativeLevels.gamma==reference);
 CHECK(result.negativeLevels.lastAutoGamma==reference);
 CHECK(result.negativeLevels.area==pp.negativeLevels.area);
 CHECK(result.negativeLevels.outputBlack==pp.negativeLevels.outputBlack);
 // Brightness must be solved after RGB balance, using the resulting gammas.
 int requests=0,value=0;panel.brightnessRequested=[&](int v){++requests;value=v;};
 brightness->set_active(true);deliver();autoLevels->clicked();panel.write(&result);
 CHECK(requests==1);int expected=0;
 CHECK(rtengine::estimateNegativeBrightness(source,result.negativeLevels.black,result.negativeLevels.white,result.negativeLevels.gamma,result.negativeLevels.outputBlack,result.negativeLevels.outputWhite,false,expected));
 CHECK(value==expected);
 CHECK(result.save(argv[2])==0);rtengine::procparams::ProcParams saved;CHECK(saved.load(argv[2])==0);
 CHECK(saved.negativeLevels.autoRGBBalance&&saved.negativeLevels.autoBrightness);
 // Pending autoconversion uses the same transaction.
 const int beforePending=listener.count;panel.requestAuto();deliver();CHECK(requests==2&&listener.count==beforePending+1);
 panel.write(&result);for(int c=0;c<3;++c)CHECK(std::abs(result.negativeLevels.gamma[c]-reference[c])<0.011);
 // Gray mode ignores the retained RGB option, and still permits brightness.
 pp.negativeLevels.monochrome=true;pp.negativeLevels.autoRGBBalance=true;pp.negativeLevels.autoBrightness=true;
 panel.read(&pp);CHECK(!rgb->get_sensitive());deliver();autoLevels->clicked();panel.write(&result);
 CHECK(result.negativeLevels.gamma==pp.negativeLevels.gamma&&requests==3);
 // Keep is an application preference, not a photo edit.
 pp.negativeLevels.monochrome=false;pp.negativeLevels.autoRGBBalance=true;pp.negativeLevels.autoBrightness=true;
 panel.read(&pp);const int beforeKeep=listener.count;keep->set_active(true);
 CHECK(listener.count==beforeKeep&&options.negativeLevelsKeepAutoSettings);
 CHECK(options.negativeLevelsRememberedBrightness&&options.negativeLevelsRememberedRGBBalance);
 rtengine::procparams::ProcParams fresh;fresh.negativeLevels.border=12.;
 panel.applyRememberedAutoSettings(fresh);
 CHECK(fresh.negativeLevels.autoBrightness&&fresh.negativeLevels.autoRGBBalance&&!fresh.negativeLevels.enabled);
 CHECK(fresh.negativeLevels.border==12.);
 // All recognizable converted states retain their own settings.
 for(int kind=0;kind<4;++kind){
  rtengine::procparams::ProcParams converted;
  if(kind==0)converted.negativeLevels.enabled=true;
  if(kind==1)converted.negativeLevels.hasAuto=true;
  if(kind==2)converted.negativeLevels.hasRawWBReference=true;
  if(kind==3)converted.filmNegative.enabled=true;
  panel.applyRememberedAutoSettings(converted);
  CHECK(!converted.negativeLevels.autoBrightness&&!converted.negativeLevels.autoRGBBalance);
  panel.read(&converted);CHECK(!brightness->get_active()&&!rgb->get_active());
  CHECK(options.negativeLevelsRememberedBrightness&&options.negativeLevelsRememberedRGBBalance);
 }
 // History/profile reads do not impose remembered options. Explicit toggles do.
 rtengine::procparams::ProcParams history;panel.read(&history);panel.write(&result);
 CHECK(!result.negativeLevels.autoBrightness&&!result.negativeLevels.autoRGBBalance);
 rgb->set_active(true);CHECK(options.negativeLevelsRememberedRGBBalance&&!options.negativeLevelsRememberedBrightness);
 rtengine::procparams::ProcParams next;panel.applyRememberedAutoSettings(next);
 CHECK(next.negativeLevels.autoRGBBalance&&!next.negativeLevels.autoBrightness);
 options.saveToFile(std::string(argv[2])+".options");options.negativeLevelsKeepAutoSettings=false;options.negativeLevelsRememberedRGBBalance=false;
 options.readFromFile(std::string(argv[2])+".options");CHECK(options.negativeLevelsKeepAutoSettings&&options.negativeLevelsRememberedRGBBalance);
 keep->set_active(false);rtengine::procparams::ProcParams off;panel.applyRememberedAutoSettings(off);
 CHECK(!off.negativeLevels.autoBrightness&&!off.negativeLevels.autoRGBBalance);
 std::cout<<"PASS: same manual/automatic RGB balance, brightness ordering, one event, Auto snapshots, pending conversion, mono, PP3, keep/load protection, history reads, explicit preference changes and preference persistence\n";
}
