/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <fstream>
#include <iostream>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#define CHECK(x) do {if(!(x)){std::cerr<<#x<<" line "<<__LINE__<<'\n';std::abort();}}while(false)
struct Listener : ToolPanelListener {
 int count=0;
 void refreshPreview(const rtengine::ProcEvent&) override {}
 void panelChanged(const rtengine::ProcEvent&,const Glib::ustring&) override {++count;}
 void setTweakOperator(rtengine::TweakOperator*) override {}
 void unsetTweakOperator(rtengine::TweakOperator*) override {}
};
template<class T> T* find(Gtk::Container& box,const Glib::ustring& name){
 for(auto child:box.get_children()){
  if(auto w=dynamic_cast<T*>(child))if(w->get_label()==name||w->get_name()==name)return w;
  if(auto sub=dynamic_cast<Gtk::Container*>(child))if(auto w=find<T>(*sub,name))return w;
 }return nullptr;
}
void drain(){while(Gtk::Main::events_pending())Gtk::Main::iteration(false);}
int main(int argc,char**argv){
 CHECK(argc==3);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();
 auto& options=App::get().mut_options();options.negativeLevelsKeepAutoSettings=false;options.negativeLevelsRememberedFrontier=false;
 NegativeLevels panel;Listener listener;panel.setListener(&listener);
 auto automatic=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_AUTO_FRONTIER"));
 auto manual=find<Gtk::CheckButton>(panel,"negative-scanner-look-enabled");
 auto keep=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_KEEP_AUTO"));
 auto autoLevels=find<Gtk::Button>(panel,M("TP_NEG_UI_AUTO_LEVELS"));
 CHECK(automatic&&manual&&keep&&autoLevels);
 Adjuster* strength=nullptr;MyComboBoxText* look=nullptr;MyComboBoxText* levels=nullptr;
 std::function<void(Gtk::Container&)> scan=[&](Gtk::Container& c){for(auto child:c.get_children()){
  if(auto a=dynamic_cast<Adjuster*>(child))if(a->get_name()=="frontier-strength")strength=a;
  if(auto c=dynamic_cast<MyComboBoxText*>(child)){
   if(c->get_name()=="negative-scanner-look")look=c;
   if(c->get_active_text()==M("TP_RGBLEVELS_GAMMA"))levels=c;
  }
  if(auto sub=dynamic_cast<Gtk::Container*>(child))scan(*sub);
 }};scan(panel);CHECK(strength&&look&&levels);
 CHECK(look->get_active_id()=="frontier"&&look->get_active_text()==M("TP_RGBLEVELS_FRONTIER"));
 CHECK(levels->get_active_row_number()==1);
 rtengine::procparams::ProcParams fresh,current,converted,result;
 panel.read(&fresh);automatic->set_active(true);panel.write(&current);
 CHECK(current.negativeLevels.autoFrontier&&!current.negativeLevels.frontierEnabled&&!manual->get_active());
 converted=current;converted.negativeLevels.enabled=true;
 panel.prepareFrontierForConversion(converted,current);CHECK(converted.negativeLevels.frontierAutoPending);
 panel.read(&converted);
 LUTu hist[3];for(auto&h:hist){h(4096);h.clear();h[400]=100;h[2000]=100;h[3500]=100;}
 auto deliver=[&](){rtengine::procparams::ProcParams p;panel.write(&p);panel.updateLevelsHistogram(hist,p.negativeLevels);drain();};
 int before=listener.count;panel.requestAuto();deliver();panel.write(&result);
 CHECK(listener.count==before+1&&result.negativeLevels.frontierEnabled&&result.negativeLevels.frontierStrength==25.);
 CHECK(manual->get_active()&&strength->getValue()==25.&&!result.negativeLevels.frontierAutoPending);
 CHECK(result.save(argv[2])==0);rtengine::procparams::ProcParams saved;CHECK(saved.load(argv[2])==0);
 CHECK(saved.negativeLevels.autoFrontier&&saved.negativeLevels.frontierEnabled&&!saved.negativeLevels.frontierAutoPending);
 CHECK(saved.negativeLevels.scannerLook==look->get_active_id().raw());
 {std::ofstream out(std::string(argv[2])+".unknown");out<<"[Version]\nVersion=352\n[Negative Levels]\nScannerLook=unknown-scanner\n";}
 rtengine::procparams::ProcParams unsupported;CHECK(unsupported.load(std::string(argv[2])+".unknown")==0);
 CHECK(unsupported.negativeLevels.scannerLook=="frontier");
 // The original tool remains live and adjustable. A second Auto never resets it.
 strength->setValue(67.);panel.adjusterChanged(strength,67.);deliver();autoLevels->clicked();panel.write(&result);
 CHECK(result.negativeLevels.frontierStrength==67.);
 manual->set_active(false);deliver();autoLevels->clicked();panel.write(&result);CHECK(!result.negativeLevels.frontierEnabled);
 // Already converted images, including re-autoconversion, do not gain a look.
 for(int kind=0;kind<4;++kind){
  current=fresh;current.negativeLevels.autoFrontier=true;
  if(kind==0)current.negativeLevels.enabled=true;
  if(kind==1)current.negativeLevels.hasAuto=true;
  if(kind==2)current.negativeLevels.hasRawWBReference=true;
  if(kind==3)current.filmNegative.enabled=true;
  converted=current;converted.negativeLevels.enabled=true;converted.negativeLevels.hasAuto=false;
  panel.prepareFrontierForConversion(converted,current);CHECK(!converted.negativeLevels.frontierAutoPending);
  panel.read(&converted);panel.requestAuto();deliver();panel.write(&result);CHECK(!result.negativeLevels.frontierEnabled);
 }
 // Manual inversion followed by first Auto also applies the preset.
 current=fresh;current.negativeLevels.autoFrontier=true;panel.read(&current);panel.setEnabled(true);panel.enabledChanged();
 deliver();autoLevels->clicked();panel.write(&result);CHECK(result.negativeLevels.frontierEnabled);
 // If the first Auto ran with the option off, switching it on later is inert.
 current=fresh;converted=current;converted.negativeLevels.enabled=true;panel.prepareFrontierForConversion(converted,current);
 panel.read(&converted);deliver();autoLevels->clicked();automatic->set_active(true);deliver();autoLevels->clicked();panel.write(&result);
 CHECK(!result.negativeLevels.frontierEnabled);
 // B&W is protected even for a new image.
 current=fresh;current.negativeLevels.autoFrontier=true;converted=current;
 converted.negativeLevels.enabled=true;converted.negativeLevels.monochrome=true;
 panel.prepareFrontierForConversion(converted,current);panel.read(&converted);CHECK(!automatic->get_sensitive());
 panel.requestAuto();deliver();panel.write(&result);CHECK(!result.negativeLevels.frontierEnabled&&!result.negativeLevels.frontierAutoPending);
 // Existing profiles keep their manual appearance and intensity.
 {std::ofstream out(std::string(argv[2])+".legacy");out<<"[Version]\nVersion=352\n[Negative Levels]\nEnabled=true\nFrontierEnabled=true\nFrontierStrength=68\n";}
 rtengine::procparams::ProcParams legacy;CHECK(legacy.load(std::string(argv[2])+".legacy")==0);
 CHECK(!legacy.negativeLevels.autoFrontier&&legacy.negativeLevels.frontierEnabled);
 CHECK(legacy.negativeLevels.scannerLook=="frontier");
 panel.read(&legacy);deliver();autoLevels->clicked();panel.write(&result);CHECK(result.negativeLevels.frontierStrength==68.);
 // Keep remembers the automatic choice only, without applying it to a new file.
 panel.read(&fresh);automatic->set_active(true);before=listener.count;keep->set_active(true);
 CHECK(listener.count==before&&options.negativeLevelsRememberedFrontier);
 rtengine::procparams::ProcParams next;panel.applyRememberedAutoSettings(next);
 CHECK(next.negativeLevels.autoFrontier&&!next.negativeLevels.frontierEnabled);
 rtengine::procparams::ProcParams existing;existing.negativeLevels.enabled=true;panel.applyRememberedAutoSettings(existing);
 CHECK(!existing.negativeLevels.autoFrontier);
 options.saveToFile(std::string(argv[2])+".options");options.negativeLevelsRememberedFrontier=false;
 options.readFromFile(std::string(argv[2])+".options");CHECK(options.negativeLevelsRememberedFrontier);
 std::cout<<"PASS: shared scanner selection, default midtones group, first conversion/Auto, default strength, one event, existing-photo protection, manual edits, mono, legacy/PP3/fallback and Keep persistence\n";
}
