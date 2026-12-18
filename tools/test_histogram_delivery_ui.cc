/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <array>
#include <iostream>
#include <memory>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/histogrampanel.h"
#define CHECK(x) do { if(!(x))throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__)); } while(false)
void drain(){while(Gtk::Main::events_pending())Gtk::Main::iteration(false);}
struct Samples {
 std::array<LUTu,8> hist;
 array2D<int> vector{128,128},wave{64,256};
 explicit Samples(int peak){for(auto&h:hist)h(256);fill(peak);}
 void fill(int peak){for(auto&h:hist){h.clear();h[peak]=300;h[(peak+40)%256]=100;}
  for(int y=0;y<128;++y)for(int x=0;x<128;++x)vector[y][x]=(x==peak/2||y==peak/2)?100:0;
  for(int y=0;y<256;++y)for(int x=0;x<64;++x)wave[y][x]=y==peak?100:0;}
 void send(HistogramArea& area){area.update(hist[0],hist[1],hist[2],hist[3],hist[4],hist[5],hist[6],hist[7],100,vector,vector,100,wave,wave,wave,wave);}
};
Glib::ustring hash(Gtk::Widget& widget){
 auto surface=Cairo::ImageSurface::create(Cairo::FORMAT_ARGB32,widget.get_width(),widget.get_height());
 auto cr=Cairo::Context::create(surface);cr->set_source_rgb(0,0,0);cr->paint();gtk_widget_draw(widget.gobj(),cr->cobj());surface->flush();
 Glib::Checksum sum(Glib::Checksum::CHECKSUM_SHA256);sum.update(surface->get_data(),surface->get_stride()*surface->get_height());return sum.get_string();
}
int main(int argc,char**argv){
 CHECK(argc==2);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();
 auto& options=App::get().mut_options();options.histogramBar=false;
 for(auto scope:{Options::ScopeType::HISTOGRAM,Options::ScopeType::HISTOGRAM_RAW,Options::ScopeType::WAVEFORM,Options::ScopeType::PARADE,Options::ScopeType::VECTORSCOPE_HS,Options::ScopeType::VECTORSCOPE_HC}){
  options.histogramScopeType=scope;Gtk::Window window;HistogramArea area;window.add(area);window.set_default_size(420,250);window.show_all();drain();
  Samples stable(80);stable.send(area);drain();auto first=hash(area);stable.fill(170);stable.send(area);drain();auto second=hash(area);CHECK(first!=second);
  {Samples temporary(80);temporary.send(area);temporary.fill(170);} // Data are changed and freed before the idle runs.
  drain();CHECK(hash(area)==first);
  for(int i=0;i<64;++i){Samples latest(i%2?170:80);latest.send(area);} // Only the final completed frame should remain queued.
  drain();CHECK(hash(area)==second);
  {auto closing=std::unique_ptr<HistogramArea>(new HistogramArea);Samples transient(80);transient.send(*closing);}
  drain();window.remove();
 }
 std::cout<<"PASS: owned histogram/waveform/vectorscope samples, temporary buffers, latest-frame coalescing and close with pending idle\n";
}
