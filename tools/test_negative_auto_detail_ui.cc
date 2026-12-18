/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <iostream>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtgui/tools/sharpenmicro.h"
#include "rtgui/tools/sharpening.h"
#include "rtgui/tools/impulsedenoise.h"
#include "rtgui/tools/dirpyrdenoise.h"
#include "rtgui/windows/hotfolderpanel.h"
#define CHECK(x) do{if(!(x)){std::cerr<<#x<<" line "<<__LINE__<<'\n';std::abort();}}while(false)
struct Listener : ToolPanelListener {
 int count=0;
 void refreshPreview(const rtengine::ProcEvent&) override {}
 void panelChanged(const rtengine::ProcEvent&,const Glib::ustring&) override{++count;}
 void setTweakOperator(rtengine::TweakOperator*) override{}
 void unsetTweakOperator(rtengine::TweakOperator*) override{}
};
template<class T> T* find(Gtk::Container& c,const Glib::ustring& label){
 for(auto child:c.get_children()){
  if(auto w=dynamic_cast<T*>(child))if(w->get_label()==label)return w;
  if(auto sub=dynamic_cast<Gtk::Container*>(child))if(auto w=find<T>(*sub,label))return w;
 }return nullptr;
}
void drain(){while(Gtk::Main::events_pending())Gtk::Main::iteration(false);}
int main(int argc,char**argv){
 CHECK(argc==3);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();
 Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1],"icons"));
 Gtk::Settings::get_default()->property_gtk_icon_theme_name()="rawtherapee";
 auto& options=App::get().mut_options();options.negativeLevelsKeepAutoSettings=false;
 NegativeLevels panel;SharpenMicro micro;Sharpening sharp;ImpulseDenoise impulse;DirPyrDenoise denoise;Listener listener;
 panel.setListener(&listener);micro.setListener(&listener);sharp.setListener(&listener);impulse.setListener(&listener);denoise.setListener(&listener);
 const char* keys[]={"TP_RGBLEVELS_AUTO_MICROCONTRAST","TP_RGBLEVELS_AUTO_IMPULSE_DENOISE","TP_RGBLEVELS_AUTO_DENOISE","TP_SHARPENING_LABEL"};
 Gtk::CheckButton* checks[4];for(int i=0;i<4;++i){checks[i]=find<Gtk::CheckButton>(panel,M(keys[i]));CHECK(checks[i]);}
 auto autoLevels=find<Gtk::Button>(panel,M("TP_NEG_UI_AUTO_LEVELS"));auto keep=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_KEEP_AUTO"));CHECK(autoLevels&&keep);
 rtengine::procparams::ProcParams pp,result;
 pp.negativeLevels.enabled=true;pp.sharpenMicro.amount=37;pp.sharpenMicro.contrast=22;
 pp.impulseDenoise.thresh=24;pp.dirpyrDenoise.luma=43;pp.dirpyrDenoise.Ldetail=28;
 pp.sharpening.enabled=false;pp.sharpening.amount=147;pp.sharpening.radius=.81;
 int requests=0;panel.detailToolsRequested=[&](std::array<bool,4> selected){
  ++requests;if(selected[0])micro.setEnabled(true);if(selected[1])impulse.setEnabled(true);if(selected[2])denoise.setEnabled(true);if(selected[3])sharp.setEnabled(true);
 };
 LUTu hist[3];for(auto&h:hist){h(4096);h.clear();h[400]=100;h[2200]=100;h[3500]=100;}
 auto read=[&](){panel.read(&pp);micro.read(&pp);sharp.read(&pp);impulse.read(&pp);denoise.read(&pp);};
 auto write=[&](rtengine::procparams::ProcParams& p){panel.write(&p);micro.write(&p);sharp.write(&p);impulse.write(&p);denoise.write(&p);};
 auto deliver=[&](){rtengine::procparams::ProcParams p;panel.write(&p);panel.updateLevelsHistogram(hist,p.negativeLevels);drain();};
 for(int mask=0;mask<16;++mask){
  pp.negativeLevels.autoMicrocontrast=mask&1;pp.negativeLevels.autoImpulseDenoise=mask&2;pp.negativeLevels.autoDenoise=mask&4;
  pp.negativeLevels.autoSharpening=mask&8;
  read();rtengine::procparams::ProcParams before;write(before);deliver();const int events=listener.count,previousRequests=requests;
  autoLevels->clicked();write(result);CHECK(listener.count==events+1);CHECK(requests==previousRequests+(mask!=0));
  before.sharpenMicro.enabled=mask&1;before.impulseDenoise.enabled=mask&2;before.dirpyrDenoise.enabled=mask&4;
  before.sharpening.enabled=mask&8;
  CHECK(result.sharpening==before.sharpening&&result.sharpenMicro==before.sharpenMicro&&result.impulseDenoise==before.impulseDenoise&&result.dirpyrDenoise==before.dirpyrDenoise);
 }
 // Toggling preferences alone never enables the original tools.
 pp.negativeLevels.autoMicrocontrast=false;pp.negativeLevels.autoImpulseDenoise=false;pp.negativeLevels.autoDenoise=false;pp.negativeLevels.autoSharpening=false;read();
 for(auto check:checks)check->set_active(true);write(result);
 CHECK(!result.sharpening.enabled&&!result.sharpenMicro.enabled&&!result.impulseDenoise.enabled&&!result.dirpyrDenoise.enabled);
 CHECK(result.negativeLevels.autoSharpening&&result.negativeLevels.autoMicrocontrast&&result.negativeLevels.autoImpulseDenoise&&result.negativeLevels.autoDenoise);
 CHECK(result.save(argv[2])==0);rtengine::procparams::ProcParams saved;CHECK(saved.load(argv[2])==0);
 CHECK(saved.negativeLevels.autoSharpening&&saved.negativeLevels.autoMicrocontrast&&saved.negativeLevels.autoImpulseDenoise&&saved.negativeLevels.autoDenoise);
 // Profiles written before this option existed keep sharpening automation off.
 Glib::KeyFile legacy;legacy.load_from_file(argv[2]);legacy.remove_key("Negative Levels","AutoSharpening");
 Glib::file_set_contents(std::string(argv[2])+".legacy.pp3",legacy.to_data());
 rtengine::procparams::ProcParams older;CHECK(older.load(std::string(argv[2])+".legacy.pp3")==0);CHECK(!older.negativeLevels.autoSharpening);
 auto all=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_AUTO_SELECT_ALL"));CHECK(all&&all->get_inconsistent());
 all->set_active(true);write(result);CHECK(result.negativeLevels.autoSharpening&&all->get_active()&&!all->get_inconsistent());
 CHECK(!result.sharpening.enabled);checks[3]->set_active(false);CHECK(all->get_inconsistent());
 all->set_active(true);all->set_active(false);write(result);CHECK(!result.negativeLevels.autoSharpening&&!result.negativeLevels.autoMicrocontrast);
 for(auto check:checks)check->set_active(true);write(result);
 // Autoconversion starts these tools before measurement and preserves all values.
 rtengine::procparams::ProcParams converted;panel.prepareDetailToolsForConversion(converted,result);
 auto expected=result;expected.sharpenMicro.enabled=true;expected.impulseDenoise.enabled=true;expected.dirpyrDenoise.enabled=true;
 expected.sharpening.enabled=true;
 CHECK(converted.sharpening==expected.sharpening&&converted.sharpenMicro==expected.sharpenMicro&&converted.impulseDenoise==expected.impulseDenoise&&converted.dirpyrDenoise==expected.dirpyrDenoise);
 // Pending auto conversion in monochrome activates all requested tools too.
 pp.negativeLevels=result.negativeLevels;pp.negativeLevels.monochrome=true;read();const int pendingBefore=requests;
 panel.requestAuto();deliver();write(result);CHECK(requests==pendingBefore+1&&result.sharpening.enabled&&result.dirpyrDenoise.enabled&&result.sharpenMicro.enabled&&result.impulseDenoise.enabled);
 // Turning off an automatic choice does not disable its already active tool.
 checks[0]->set_active(false);write(result);CHECK(result.sharpenMicro.enabled&&!result.negativeLevels.autoMicrocontrast);
 checks[3]->set_active(false);write(result);CHECK(result.sharpening.enabled&&!result.negativeLevels.autoSharpening);checks[3]->set_active(true);
 // Keep covers all new flags, preserves converted files and survives options save.
 checks[0]->set_active(true);const int beforeKeep=listener.count;keep->set_active(true);CHECK(listener.count==beforeKeep);
 rtengine::procparams::ProcParams fresh;panel.applyRememberedAutoSettings(fresh);
 CHECK(fresh.negativeLevels.autoSharpening&&fresh.negativeLevels.autoMicrocontrast&&fresh.negativeLevels.autoImpulseDenoise&&fresh.negativeLevels.autoDenoise);
 CHECK(!fresh.sharpening.enabled&&!fresh.sharpenMicro.enabled&&!fresh.impulseDenoise.enabled&&!fresh.dirpyrDenoise.enabled);
 rtengine::procparams::ProcParams old;old.negativeLevels.enabled=true;panel.applyRememberedAutoSettings(old);
 CHECK(!old.negativeLevels.autoSharpening&&!old.negativeLevels.autoMicrocontrast&&!old.negativeLevels.autoImpulseDenoise&&!old.negativeLevels.autoDenoise);
 panel.read(&old);CHECK(options.negativeLevelsRememberedMicrocontrast&&options.negativeLevelsRememberedImpulseDenoise&&options.negativeLevelsRememberedDenoise);
 options.saveToFile(std::string(argv[2])+".options");options.negativeLevelsRememberedDenoise=false;options.negativeLevelsRememberedSharpening=false;
 options.readFromFile(std::string(argv[2])+".options");CHECK(options.negativeLevelsRememberedDenoise&&options.negativeLevelsRememberedSharpening);
 // Hotfolder remembers this choice, copies current native values and disables
 // conversion choices when importing without conversion.
 const auto state=std::string(argv[2])+".hotfolder";
 {
  HotfolderPanel hot(state);auto check=find<Gtk::CheckButton>(hot,M("TP_SHARPENING_LABEL"));CHECK(check&&check->get_active());
  check->set_active(false);rtengine::procparams::ProcParams stored;CHECK(stored.load(Glib::build_filename(state,"settings.pp3"))==0);CHECK(!stored.negativeLevels.autoSharpening);
  hot.getCurrent=[&](rtengine::procparams::ProcParams& p){p=saved;return true;};
  auto copy=find<Gtk::Button>(hot,M("HOTFOLDER_COPY"));CHECK(copy);copy->clicked();CHECK(check->get_active());
  CHECK(stored.load(Glib::build_filename(state,"settings.pp3"))==0);CHECK(stored.negativeLevels.autoSharpening&&stored.sharpening==saved.sharpening);
 }
 {
  HotfolderPanel hot(state);auto check=find<Gtk::CheckButton>(hot,M("TP_SHARPENING_LABEL"));CHECK(check&&check->get_active());
  std::function<Gtk::ComboBoxText*(Gtk::Container&)> mode=[&](Gtk::Container& c)->Gtk::ComboBoxText*{
   for(auto child:c.get_children()){
    if(auto w=dynamic_cast<Gtk::ComboBoxText*>(child))return w;
    if(auto sub=dynamic_cast<Gtk::Container*>(child))if(auto w=mode(*sub))return w;
   }return nullptr;
  };
  auto select=mode(hot);CHECK(select);select->set_active(2);CHECK(!check->is_sensitive());
 }
 panel.setBatchMode(true);CHECK(!panel.get_sensitive());
 std::cout<<"PASS: four independent detail choices, native sharpening values, Auto levels, conversion, Select all, Keep, PP3 compatibility and Hotfolder copy/persistence/import mode\n";
}
