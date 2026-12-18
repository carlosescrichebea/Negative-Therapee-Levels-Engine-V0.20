/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <iostream>
#include "rtgui/options.h"
#include "rtgui/paramsedited.h"
#include "rtgui/tools/negativelevels.h"
#define CHECK(x) do {if(!(x)){std::cerr<<#x<<" line "<<__LINE__<<'\n';std::abort();}}while(false)
struct Listener : ToolPanelListener {
 int count=0;
 void refreshPreview(const rtengine::ProcEvent&) override {}
 void panelChanged(const rtengine::ProcEvent&,const Glib::ustring&) override {++count;}
 void setTweakOperator(rtengine::TweakOperator*) override {}
 void unsetTweakOperator(rtengine::TweakOperator*) override {}
};
template<class T> T* find(Gtk::Container& box,const Glib::ustring& name={}){
 for(auto child:box.get_children()){
  if(auto w=dynamic_cast<T*>(child)){
   if(name.empty()||w->get_name()==name)return w;
  }
  if(auto sub=dynamic_cast<Gtk::Container*>(child))if(auto w=find<T>(*sub,name))return w;
 }return nullptr;
}
int main(int argc,char**argv){
 CHECK(argc==3);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();
 NegativeLevels panel;Listener listener;panel.setListener(&listener);
 Gtk::CheckButton* enabled=nullptr;Adjuster* strength=nullptr;
 std::function<void(Gtk::Container&)> scan=[&](Gtk::Container& c){
  for(auto child:c.get_children()){
   if(auto w=dynamic_cast<Gtk::CheckButton*>(child))if(w->get_name()=="negative-scanner-look-enabled")enabled=w;
   // Assign a stable widget name below, without relying on translated labels.
   if(auto w=dynamic_cast<Adjuster*>(child))if(w->get_name()=="frontier-strength")strength=w;
   if(auto sub=dynamic_cast<Gtk::Container*>(child))scan(*sub);
  }
 };scan(panel);CHECK(enabled&&strength);
 rtengine::procparams::ProcParams pp,result;pp.negativeLevels.enabled=true;panel.read(&pp);
 CHECK(!enabled->get_active()&&!strength->get_sensitive()&&strength->getValue()==25.);
 enabled->set_active(true);CHECK(listener.count==1&&strength->get_sensitive());
 strength->setValue(60.);panel.adjusterChanged(strength,60.);CHECK(listener.count==2);
 panel.write(&result);CHECK(result.negativeLevels.frontierEnabled&&result.negativeLevels.frontierStrength==60.);
 CHECK(result.negativeLevels.black==pp.negativeLevels.black&&result.negativeLevels.gamma==pp.negativeLevels.gamma);
 CHECK(result.wb==pp.wb);
 CHECK(result.save(argv[2])==0);rtengine::procparams::ProcParams reopened;CHECK(reopened.load(argv[2])==0);
 CHECK(reopened.negativeLevels==result.negativeLevels);
 ParamsEdited edits(false);edits.negativeLevels=true;
 CHECK(result.save(std::string(argv[2])+".partial","",true,&edits)==0);
 rtengine::procparams::ProcParams partial;CHECK(partial.load(std::string(argv[2])+".partial")==0);
 CHECK(partial.negativeLevels.frontierEnabled&&partial.negativeLevels.frontierStrength==60.);
 panel.read(&pp);panel.write(&result);CHECK(result.negativeLevels==pp.negativeLevels);
 pp.negativeLevels.monochrome=true;pp.negativeLevels.frontierEnabled=true;panel.read(&pp);
 CHECK(!enabled->get_sensitive()&&!strength->get_sensitive());
 panel.setBatchMode(true);CHECK(!panel.get_sensitive());
 std::cout<<"PASS: optional Frontier controls, strength, unchanged levels/WB, PP3/partial profiles, restore and monochrome/batch gating\n";
}
