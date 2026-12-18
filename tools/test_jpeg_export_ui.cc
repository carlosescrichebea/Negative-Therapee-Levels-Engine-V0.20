/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <glib/gstdio.h>
#include <chrono>
#include <iostream>
#include <fstream>
#include <memory>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/multilangmgr.h"
#include "rtgui/jpegexport.h"
#include "rtgui/saveformatpanel.h"
#include "rtgui/cachemanager.h"
#include "rtgui/thumbnail.h"
#include "rtgui/batchqueue.h"
#include "rtgui/batchqueueentry.h"
#include "rtgui/batchqueuepanel.h"
#include "rtgui/windows/saveasdlg.h"
#include "rtgui/windows/rtwindow.h"
#include "rtgui/editorpanel.h"
#include "rtgui/pointerinteraction.h"
#include "rtengine/imagefloat.h"
#include "rtengine/negativerange.h"
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__));}while(false)
using rtengine::procparams::ProcParams;
void drain(){while(Gtk::Main::events_pending())Gtk::Main::iteration(false);}
template<class F> void wait(F f){auto end=std::chrono::steady_clock::now()+std::chrono::seconds(90);while(!f()&&std::chrono::steady_clock::now()<end){drain();g_usleep(5000);}CHECK(f());drain();}
struct FormatPanel:SaveFormatPanel{
 void quality(int value){jpegQual->setValue(value);adjusterChanged(jpegQual,value);}
 void edge(int value){jpegLongEdge->set_value(value);}
 Glib::ustring label(){return jpegEstimate->get_text();}
};
template<class Widget>
Widget* findNamed(Gtk::Container& root, const char* name)
{
    for (auto child : root.get_children()) {
        if (!name || child->get_name() == name) {
            if (auto match = dynamic_cast<Widget*>(child)) return match;
        }
        if (auto container = dynamic_cast<Gtk::Container*>(child)) {
            if (auto match = findNamed<Widget>(*container, name)) return match;
        }
    }
    return nullptr;
}

void waitForEstimate(Gtk::Label& label)
{
    wait([&] { return label.get_text() != M("SAVEDLG_JPEG_ESTIMATING"); });
    CHECK(label.get_text() != M("SAVEDLG_JPEG_ESTIMATE_UNAVAILABLE"));
}
Glib::RefPtr<Gdk::Pixbuf> pattern(int w,int h){
 auto p=Gdk::Pixbuf::create(Gdk::COLORSPACE_RGB,false,8,w,h);unsigned state=12345;
 for(int y=0;y<h;++y)for(int x=0;x<w;++x){state=state*1664525u+1013904223u;auto q=p->get_pixels()+y*p->get_rowstride()+3*x;
 q[0]=(x*255/w+(state>>24))/2;q[1]=y*255/h;q[2]=(x+y)%256;}
 return p;
}
Gtk::Button* findButton(Gtk::Container& root, const Glib::ustring& tooltip)
{
    for (auto child : root.get_children()) {
        if (auto button = dynamic_cast<Gtk::Button*>(child)) {
            if (button->get_tooltip_markup() == tooltip) return button;
        }
        if (auto container = dynamic_cast<Gtk::Container*>(child)) {
            if (auto button = findButton(*container, tooltip)) return button;
        }
    }
    return nullptr;
}

void checkEditorSave(const Glib::ustring& work, const Glib::ustring& filename)
{
    auto& options = App::get().mut_options();
    options.lastSaveAsPath = work;
    options.startupDir = STARTUPDIR_CUSTOM;
    options.startupPath = work;
    options.tabbedUI = false;
    options.multiDisplayMode = 0;
    options.saveMethodNum = 0;
    options.autoSuffix = false;
    options.saveFormat.format = "jpg";
    options.saveFormat.jpegLongEdge = 0;

    RTWindow app;
    app.show();
    app.present();
    auto thumb = std::shared_ptr<Thumbnail>(cacheMgr->getEntry(filename),
        [](Thumbnail* value) { if (value) value->decreaseRef(); });
    CHECK(thumb);
    ProcParams params;
    params.negativeLevels.enabled = true;
    params.coarse.rotate = 90;
    thumb->setProcParams(params);
    int error = 0;
    auto image = rtengine::InitialImage::load(filename, true, &error);
    CHECK(image && !error && app.epanel);
    app.SetEditorCurrent();
    thumb->increaseRef(); // The editor takes its own reference.
    app.epanel->open(thumb.get(), image);
    wait([&] { return !app.epanel->getIsProcessing(); });
    auto saveButton = findButton(*app.epanel, M("MAIN_BUTTON_SAVE_TOOLTIP"));
    CHECK(saveButton && saveButton->get_sensitive());
    ProcParams before;
    CHECK(app.epanel->getHotfolderParams(before));

    for (const int edge : {2100, 3400}) {
        const auto name = "toolbar-" + std::to_string(edge) + ".jpg";
        const auto path = Glib::build_filename(work, name);
        bool dialogOpened = false;
        auto fillDialog = Glib::signal_timeout().connect([&]() -> bool {
            for (const auto top : Gtk::Window::list_toplevels()) {
                auto dialog = dynamic_cast<SaveAsDialog*>(top);
                if (!dialog || !dialog->is_visible()) continue;
                auto chooser = findNamed<Gtk::FileChooserWidget>(*dialog, nullptr);
                CHECK(chooser);
                if (chooser->get_current_folder() != work) {
                    chooser->set_current_folder(work);
                    return true;
                }
                auto spin = findNamed<Gtk::SpinButton>(*dialog, "jpeg-long-edge");
                CHECK(spin);
                dialogOpened = true;
                dialog->setInitialFileName(name);
                CHECK(chooser->get_current_name() == name);
                spin->set_text(std::to_string(edge));
                dialog->okPressed();
                return false;
            }
            return true;
        }, 40);
        g_signal_emit_by_name(saveButton->gobj(), "pressed");
        fillDialog.disconnect();
        CHECK(dialogOpened);
        wait([&] { return !app.epanel->getIsProcessing() && Glib::file_test(path, Glib::FILE_TEST_IS_REGULAR); });
        rtengine::Image8 output;
        CHECK(output.loadJPEG(path) == 0);
        CHECK(std::max(output.getWidth(), output.getHeight()) == edge);
        std::cout << "Toolbar JPG: " << output.getWidth() << "x" << output.getHeight() << std::endl;
        ProcParams after;
        CHECK(app.epanel->getHotfolderParams(after) && after == before);
    }
    app.hide();
    std::cout << "PASS: toolbar Save As on a positive camera RAW; typed 2100 and 3400 px; unchanged editor settings\n";
}

void rangeCheck(){
 ProcParams p;p.negativeLevels.enabled=true;
 rtengine::Imagefloat normal(256,1),extended(256,1);
 for(int x=0;x<256;++x){float v=x*65535.f/255.f;normal.r(0,x)=normal.g(0,x)=normal.b(0,x)=v;extended.r(0,x)=extended.g(0,x)=extended.b(0,x)=v;}
 rtengine::ImProcFunctions f(&p,false);f.negativeLevelsProcess(&normal,nullptr);p.negativeLevels.preserveRange=true;f.negativeLevelsProcess(&extended,nullptr);
 for(int x=0;x<256;++x)CHECK(normal.r(0,x)==extended.r(0,x));
 rtengine::Imagefloat low(2,1),wide(2,1);
 low.r(0,0)=low.g(0,0)=low.b(0,0)=-2000.f;low.r(0,1)=low.g(0,1)=low.b(0,1)=70000.f;
 wide.r(0,0)=wide.g(0,0)=wide.b(0,0)=-2000.f;wide.r(0,1)=wide.g(0,1)=wide.b(0,1)=70000.f;
 p.negativeLevels.preserveRange=false;f.negativeLevelsProcess(&low,nullptr);p.negativeLevels.preserveRange=true;f.negativeLevelsProcess(&wide,nullptr);
 CHECK(wide.r(0,0)>low.r(0,0)&&wide.r(0,1)<low.r(0,1));
 std::cout<<"PASS: preserve RAW range is identical in nominal range, retains distinct extended values\n";
}
int main(int argc,char**argv){
 CHECK(argc==4);Gtk::Main gtk(argc,argv);App::get().setArgv0(argv[1]);Options::load();cacheMgr->init();PointerInteraction::install();
 Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
 Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
 const Glib::ustring work=argv[2];g_mkdir_with_parents(work.c_str(),0700);
 rangeCheck();SaveFormat sf;sf.format="jpg";sf.jpegQuality=92;sf.jpegLongEdge=3000;
 ProcParams neutral;
 for(const auto dims:{std::array<int,2>{{600,400}},std::array<int,2>{{400,600}},std::array<int,2>{{400,400}}}){
  const auto name=std::to_string(dims[0])+"x"+std::to_string(dims[1]);auto pixels=pattern(dims[0],dims[1]);
  const auto source=Glib::build_filename(work,name+".png");pixels->save(source,"png");
  for(int mode=0;mode<3;++mode){
   ProcParams p; if(mode==1){p.coarse.rotate=90;p.crop.enabled=true;p.crop.x=10;p.crop.y=10;p.crop.w=200;p.crop.h=300;}
   if(mode==2){p.resize.enabled=true;p.resize.allowUpscaling=true;p.framing.enabled=true;p.framing.framingMethod=rtengine::procparams::FramingParams::FramingMethod::FIXED_SIZE;p.framing.framedWidth=800;p.framing.framedHeight=600;}
   int fw=dims[0],fh=dims[1];if(p.coarse.rotate==90)std::swap(fw,fh);
   const auto expected=JpegExport::dimensions(p,sf,fw,fh);JpegExport::configure(p,sf);
   int err=0;std::unique_ptr<rtengine::IImagefloat> image(rtengine::processImage(rtengine::ProcessingJob::create(source,false,p),err,nullptr));CHECK(image&&!err);
   CHECK(image->getWidth()==expected[0]&&image->getHeight()==expected[1]);CHECK(std::max(image->getWidth(),image->getHeight())==3000);
   if (mode == 2) CHECK(image->getWidth() == 3000 && image->getHeight() == 2250);
   const auto out=Glib::build_filename(work,name+"-"+std::to_string(mode)+".jpg");CHECK(image->saveAsJPEG(out,92,3)==0);
   rtengine::Image8 jpg;CHECK(jpg.loadJPEG(out)==0);CHECK(jpg.getWidth()==image->getWidth()&&jpg.getHeight()==image->getHeight());
   int len=0;unsigned char* profile=nullptr;jpg.getEmbeddedProfileData(len,profile);CHECK(len>0);
  }
 }
 for(const auto format:{"jpg","png","tif"}){auto keep=neutral;sf.format=format;sf.jpegLongEdge=std::string(format)=="jpg"?0:3000;JpegExport::configure(keep,sf);CHECK(keep==neutral);}
 auto sample=pattern(800,600);sf.format="jpg";sf.jpegLongEdge=1200;
 const auto samplePath=Glib::build_filename(work,"estimate-sample.png");sample->save(samplePath,"png");
 rtengine::Image8 known;known.setSampleFormat(rtengine::IIOSF_UNSIGNED_CHAR);CHECK(known.loadPNG(samplePath)==0);
 const auto knownPath=Glib::build_filename(work,"estimate-known.jpg");CHECK(known.saveAsJPEG(knownPath,92,3)==0);
 GStatBuf knownInfo;CHECK(g_stat(knownPath.c_str(),&knownInfo)==0);
 CHECK(JpegExport::sampleBytes(sample,92,3)==std::size_t(knownInfo.st_size));
 CHECK(JpegExport::sampleBytes(sample,92,3)==JpegExport::sampleBytes(sample,92,3));
 const auto small=JpegExport::estimate(sample,{{1200,900}},40,3),large=JpegExport::estimate(sample,{{1200,900}},92,3);
 CHECK(large.bytes>small.bytes&&small.bytes>0.);
 const auto bigger=JpegExport::estimate(sample,{{3000,2250}},92,3);CHECK(bigger.bytes>large.bytes);
 const auto tinySource = Glib::build_filename(work, "600x400.png");
 for (int edge : {9, 65500}) {
     ProcParams profile;
     if (edge < 100) {
         profile.crop.enabled = true;
         profile.crop.x = 5;
         profile.crop.y = 5;
         profile.crop.w = 580;
         profile.crop.h = 16;
     }
     sf.jpegLongEdge = edge;
     JpegExport::configure(profile, sf);
     int error = 0;
     std::unique_ptr<rtengine::IImagefloat> image(rtengine::processImage(
         rtengine::ProcessingJob::create(tinySource, false, profile), error, nullptr));
     if (edge < 100) {
         CHECK(image && !error && image->getWidth() == 9 && image->getHeight() == 1);
         CHECK(image->saveAsJPEG(Glib::build_filename(work, "thin-crop.jpg"), 90, 3) == 0);
     } else {
         CHECK(!image && error == rtengine::EXPORT_SIZE_ERROR);
     }
 }
 sf.jpegLongEdge = 1200;
 const auto source = Glib::build_filename(work, "600x400.png");
 auto release = [](Thumbnail* thumbnail) { if (thumbnail) thumbnail->decreaseRef(); };
 auto thumb = std::shared_ptr<Thumbnail>(cacheMgr->getEntry(source), release);
 CHECK(thumb);
 thumb->setProcParams(neutral);
 thumb->setEditorPreview(Gdk::Pixbuf::create_from_file(source), neutral, 1.);
 thumb->saveEditorPreview();
 double scale = 0.;
 // Drawing a tile releases the in-memory copy of a persisted preview.
 std::unique_ptr<rtengine::IImage8> tile(thumb->processThumbImage(neutral, 100, scale));
 CHECK(tile);
 auto cached = thumb->jpegEstimatePreview(neutral, scale);
 CHECK(cached && cached->get_width() == 600 && cached->get_height() == 400 && scale == 1.);

 Gtk::Window window;
 FormatPanel panel;
 panel.init(sf);
 panel.setJpegSource(thumb.get(), neutral, 600, 400);
 window.add(panel);
 window.show_all();
 waitForEstimate(*findNamed<Gtk::Label>(panel, "jpeg-size-estimate"));
 auto first = panel.label();
 panel.quality(40);
 waitForEstimate(*findNamed<Gtk::Label>(panel, "jpeg-size-estimate"));
 CHECK(panel.label() != first);
 first = panel.label();
 panel.edge(3000);
 waitForEstimate(*findNamed<Gtk::Label>(panel, "jpeg-size-estimate"));
 CHECK(panel.label() != first && panel.getFormat().jpegLongEdge == 3000);
 window.remove();

 // Normal Save As entry point, with no editor or disk preview for the RAW.
 const auto raw = Glib::build_filename(work, "cold-" + Glib::path_get_basename(argv[3]));
 Glib::file_set_contents(raw, Glib::file_get_contents(argv[3]));
 auto cold = std::shared_ptr<Thumbnail>(cacheMgr->getEntry(raw), release);
 CHECK(cold && cold->getType() == FT_Raw);
 CHECK(!cold->jpegEstimatePreview(neutral, scale));
 auto& options = App::get().mut_options();
 options.saveFormat = sf;
 options.saveMethodNum = 0;
 {
     SaveAsDialog dialog(work, &window);
     dialog.setJpegSource(cold.get(), neutral, 0, 0);
     dialog.show();
     auto label = findNamed<Gtk::Label>(dialog, "jpeg-size-estimate");
     CHECK(label);
     waitForEstimate(*label);
     first = label->get_text();
     auto edge = findNamed<Gtk::SpinButton>(dialog, "jpeg-long-edge");
     CHECK(edge);
     // Remove the test copy after sample preparation. An option change must
     // still work using the exact same sample.
     CHECK(g_unlink(raw.c_str()) == 0);
     edge->set_value(2000);
     waitForEstimate(*label);
     CHECK(label->get_text() != first);
 }

 options.saveFormat.jpegLongEdge = 3000;
 options.saveFormatBatch = sf;
 options.saveFormatBatch.jpegLongEdge = 720;
 options.procQueueEnabled = false;
 Options::save();
 Glib::KeyFile prefs;
 prefs.load_from_file(Glib::build_filename(options.rtdir, "options"));
 CHECK(prefs.get_integer("Output", "JpegLongEdge") == 3000);

 Gtk::Notebook notebook;
 BatchQueuePanel queue(nullptr);
 notebook.append_page(queue);
 window.add(notebook);
 queue.init(nullptr);
 window.show_all();
 auto startStop = findNamed<Gtk::Switch>(queue, nullptr);
 CHECK(startStop && startStop->get_parent()->get_name() == "BatchQueueButtons");
 CHECK(startStop->get_tooltip_markup() == M("QUEUE_STARTSTOP_TOOLTIP"));
 auto job = rtengine::ProcessingJob::create(source, false, neutral);
 auto entry = new BatchQueueEntry(job, neutral, source, 150, 100, thumb.get(), true);
 entry->saveFormat = options.saveFormatBatch;
 entry->forceFormatOpts = true;
 const auto entryPath = Glib::build_filename(work, "queued.jpg");
 const auto invalidFolder = Glib::build_filename(work, "not-a-directory");
 Glib::file_set_contents(invalidFolder, "file");
 entry->outFileName = Glib::build_filename(invalidFolder, "queued.jpg");
 queue.addBatchQueueJobs({entry});
 auto queueEstimate = findNamed<Gtk::Label>(queue, "jpeg-size-estimate");
 CHECK(queueEstimate);
 waitForEstimate(*queueEstimate);
 CHECK(startStop->get_sensitive());
 bool reportedFailure = false;
 auto respond = Glib::signal_timeout().connect([&]() -> bool {
     for (const auto top : Gtk::Window::list_toplevels()) {
         if (auto message = dynamic_cast<Gtk::MessageDialog*>(top)) {
             reportedFailure = true;
             message->response(Gtk::RESPONSE_OK);
             return false;
         }
     }
     return true;
 }, 30);
 startStop->set_active(true);
 wait([&] { return reportedFailure && startStop->get_sensitive() && !startStop->get_active(); });
 respond.disconnect();
 CHECK(!Glib::file_test(entryPath, Glib::FILE_TEST_EXISTS));
 entry->outFileName = entryPath;
 startStop->set_active(true);
 wait([&] { return Glib::file_test(entryPath, Glib::FILE_TEST_IS_REGULAR) && !startStop->get_sensitive() && !startStop->get_active(); });
 rtengine::Image8 queued;
 CHECK(queued.loadJPEG(entryPath) == 0);
 CHECK(queued.getWidth() == 720 && queued.getHeight() == 480);
 CHECK(queueEstimate->get_text() == M("SAVEDLG_JPEG_ESTIMATE_UNAVAILABLE"));
 window.remove();
 window.hide();
 const auto rawForEditor = Glib::build_filename(work, "editor-" + Glib::path_get_basename(argv[3]));
 Glib::file_set_contents(rawForEditor, Glib::file_get_contents(argv[3]));
 checkEditorSave(work, rawForEditor);
 SaveFormatPanel::shutdownJpegEstimates();
 std::cout << "PASS: persisted preview, cold RAW estimate, native queue switch, queue failure/retry, native frame, thin crop and size guard\n";
}
