/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtengine/negativeconversion.h"
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__)); } while(false)
template<class T> T* find(Gtk::Container& p, const Glib::ustring& label, bool name=false) {
 for(auto c:p.get_children()) { if(auto w=dynamic_cast<T*>(c)) if(name?w->get_name()==label:w->get_label()==label) return w;
  if(auto box=dynamic_cast<Gtk::Container*>(c)) if(auto w=find<T>(*box,label,name))return w; }return nullptr;
}
void drain(){while(Gtk::Main::events_pending())Gtk::Main::iteration(false);}
int main(int argc,char**argv){
 CHECK(argc==3);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();
 using namespace rtengine;using namespace procparams;
 NegativeLevels panel;ProcParams pp;pp.negativeLevels.enabled=true;
 auto protect=find<Gtk::CheckButton>(panel,"negative-protect-auto-levels",true);
 auto action=find<Gtk::Button>(panel,M("TP_NEG_UI_AUTO_LEVELS"));CHECK(protect&&action);
 LUTu hist[3];std::array<std::vector<unsigned>,3> bins;
 for(int c=0;c<3;++c){hist[c](4096);hist[c].clear();hist[c][0]=hist[c][4095]=1;
 hist[c][800+c*200]=hist[c][3200+c*100]=100000;bins[c].resize(4096);
 for(int i=0;i<4096;++i)bins[c][i]=hist[c][i];}
 auto deliver=[&](){panel.write(&pp);panel.updateLevelsHistogram(hist,pp.negativeLevels);drain();};
 panel.read(&pp);CHECK(!protect->get_active());deliver();action->clicked();panel.write(&pp);
 for(int c=0;c<3;++c){double b,w;CHECK(negativeLevelBounds(bins[c],4096,b,w));
 CHECK(pp.negativeLevels.black[c]==std::round(b*10000.)/10000.);
 CHECK(pp.negativeLevels.white[c]==std::round(w*10000.)/10000.);
 CHECK(pp.negativeLevels.outputBlack[c]==0.&&pp.negativeLevels.outputWhite[c]==1.);}
 protect->set_active(true);deliver();action->clicked();panel.write(&pp);
 CHECK(pp.negativeLevels.protectHighlights&&pp.negativeLevels.protectShadows);
 const double lo=(App::get().options().shadowThreshold+1.)/255.,hi=(App::get().options().highlightThreshold-1.)/255.;
 for(int c=0;c<3;++c){CHECK(pp.negativeLevels.black[c]==0.&&pp.negativeLevels.white[c]==1.);
 CHECK(std::abs(pp.negativeLevels.outputBlack[c]-lo)<1e-12);CHECK(std::abs(pp.negativeLevels.outputWhite[c]-hi)<1e-12);}
 const auto protectedValues=pp.negativeLevels;deliver();action->clicked();panel.write(&pp);CHECK(pp.negativeLevels==protectedValues);
 CHECK(pp.save(argv[2])==0);ProcParams reopened;CHECK(reopened.load(argv[2])==0);
 CHECK(reopened.negativeLevels==pp.negativeLevels);panel.read(&reopened);CHECK(protect->get_active());
 for(bool mono:{false,true}){auto converted=prepareNegativeConversion(pp,mono);CHECK(converted.negativeLevels.protectHighlights&&converted.negativeLevels.protectShadows);
 converted.negativeLevels.autoRGBBalance=true;converted.negativeLevels.autoBrightness=true;
 const auto result=resolveNegativeAuto(converted,bins);CHECK(result.valid&&!result.rgbFailed);CHECK(converted.negativeLevels.outputBlack[0]>0.);}
 auto invalid=pp;bins[1].assign(4096,0);CHECK(!resolveNegativeAuto(invalid,bins).valid);CHECK(invalid==pp);
 protect->set_active(false);panel.write(&pp);CHECK(!pp.negativeLevels.protectHighlights&&!pp.negativeLevels.protectShadows);
 auto lights=find<Gtk::CheckButton>(panel,"negative-auto-protect-highlights",true);
 auto shadows=find<Gtk::CheckButton>(panel,"negative-auto-protect-shadows",true);CHECK(lights&&shadows);
 for(int mask=0;mask<4;++mask){
  pp=ProcParams();pp.negativeLevels.enabled=true;panel.read(&pp);
  lights->set_active(mask&1);shadows->set_active(mask&2);
  for(int c=0;c<3;++c){hist[c].clear();hist[c][0]=hist[c][4095]=1;hist[c][800]=hist[c][3200]=100000;}
  deliver();action->clicked();panel.write(&pp);
  CHECK(pp.negativeLevels.protectHighlights==bool(mask&1));CHECK(pp.negativeLevels.protectShadows==bool(mask&2));
  CHECK((pp.negativeLevels.outputBlack[0]>0.)==bool(mask&2));CHECK((pp.negativeLevels.outputWhite[0]<1.)==bool(mask&1));
  CHECK((pp.negativeLevels.black[0]==0.)==bool(mask&2));CHECK((pp.negativeLevels.white[0]==1.)==bool(mask&1));
  CHECK(pp.save(argv[2])==0);ProcParams loaded;CHECK(loaded.load(argv[2])==0);CHECK(loaded.negativeLevels==pp.negativeLevels);
 }
 auto keep=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_KEEP_AUTO"));CHECK(keep);keep->set_active(true);lights->set_active(false);shadows->set_active(true);
 ProcParams next;panel.applyRememberedAutoSettings(next);CHECK(!next.negativeLevels.protectHighlights&&next.negativeLevels.protectShadows);
 next.negativeLevels.enabled=true;next.negativeLevels.protectShadows=false;panel.applyRememberedAutoSettings(next);CHECK(!next.negativeLevels.protectShadows);
 auto all=find<Gtk::CheckButton>(panel,M("TP_RGBLEVELS_AUTO_SELECT_ALL"));CHECK(all);all->set_active(true);panel.write(&pp);CHECK(pp.negativeLevels.protectHighlights&&pp.negativeLevels.protectShadows);
 all->set_active(false);panel.write(&pp);CHECK(!pp.negativeLevels.protectHighlights&&!pp.negativeLevels.protectShadows);
 Glib::file_set_contents(std::string(argv[2])+"-legacy","[Version]\nVersion=352\n[Negative Levels]\nProtectAutoLevels=true\n");
 ProcParams legacy;CHECK(legacy.load(std::string(argv[2])+"-legacy")==0);CHECK(legacy.negativeLevels.protectHighlights&&legacy.negativeLevels.protectShadows);
 std::cout<<"PASS: four independent protection combinations, alias synchronization, remember, select all and legacy PP3\n";
 std::cout<<"PASS: conventional endpoints unchanged; protected tails, common margins, repeatability, PP3 round-trip, colour/B&W conversion, empty histogram and UI toggle\n";
}
