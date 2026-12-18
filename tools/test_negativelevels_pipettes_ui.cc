// GUI and engine regression checks; link with the GUI target objects except main.cc.o.
#include <atomic>
#include <cmath>
#include <iostream>
#include <vector>
#include <gtkmm.h>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtengine/negativelevels.h"
#include "rtengine/rtengine.h"
#include "rtengine/procparams.h"
#include "rtengine/procevents.h"
// Keep NDEBUG consistent with the linked target: it changes MyMutex's layout.
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed: " << #condition << " line " << __LINE__ << '\n'; std::abort(); } } while (false)
struct Provider : EditDataProvider {
    void getImageSize(int& w, int& h) override { w = 256; h = 128; }
    void getPreviewSize(int& w, int& h) override { getImageSize(w,h); }
    void getPreviewCenterPos(int& x, int& y) override { x = 128; y = 64; }
};
struct Listener : ToolPanelListener {
    int edits = 0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&, const Glib::ustring&) override { ++edits; }
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};
Gtk::ToggleButton* findButton(Gtk::Container& container, const Glib::ustring& label) {
    for (auto child : container.get_children()) {
        if (auto b = dynamic_cast<Gtk::ToggleButton*>(child)) if (b->get_label() == label) return b;
        if (auto c = dynamic_cast<Gtk::Container*>(child)) if (auto b = findButton(*c,label)) return b;
    }
    return nullptr;
}
struct Progress : rtengine::ProgressListener {
    std::atomic<bool> done{false}, failed{false};
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring&) override {}
    void setProgressState(bool running) override { if (!running) done = true; }
    void error(const Glib::ustring& text) override { std::cerr << text << '\n'; failed = true; done = true; }
};
int main(int argc, char** argv) {
    CHECK(argc >= 2);
    Gtk::Main gtk(argc,argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    Provider provider;
    Listener listener;
    NegativeLevels panel;
    panel.setEditProvider(&provider);
    panel.setListener(&listener);
    MyComboBoxText* selector = nullptr;
    for (auto child : panel.get_children()) if (auto combo = dynamic_cast<MyComboBoxText*>(child)) selector = combo;
    CHECK(selector);
    const char* order[] = {"TP_RGBLEVELS_SELECT_BLACKS", "TP_RGBLEVELS_GAMMA", "TP_RGBLEVELS_SELECT_WHITES"};
    for (int i=0; i<3; ++i) { selector->set_active(i); CHECK(selector->get_active_text()==M(order[i])); }
    // Global controls must translate unequal RGB values together, stop at the
    // tightest limit, and leave other tonal groups and saved Auto values intact.
    std::vector<Adjuster*> controls;
    for (auto child : panel.get_children()) {
        if (auto control = dynamic_cast<Adjuster*>(child)) controls.push_back(control);
    }
    CHECK(controls.size() == 13); // Border, nine channel controls, three globals.
    rtengine::procparams::ProcParams globalOriginal, globalResult;
    globalOriginal.negativeLevels.enabled = true;
    globalOriginal.negativeLevels.black = {{0.1, 0.2, 0.3}};
    globalOriginal.negativeLevels.gamma = {{0.8, 1.2, 1.6}};
    globalOriginal.negativeLevels.white = {{0.7, 0.8, 0.9}};
    for (int kind = 0; kind < 3; ++kind) {
        panel.read(&globalOriginal);
        selector->set_active(kind);
        auto master = controls[10 + kind];
        CHECK(master->get_visible());
        for (int other = 0; other < 3; ++other) CHECK(controls[10 + other]->get_visible() == (kind == other));
        const int editsBefore = listener.edits;
        master->setValue(0.05);
        panel.adjusterChanged(master, master->getValue());
        CHECK(listener.edits == editsBefore + 1);
        panel.write(&globalResult);
        const auto& before = globalOriginal.negativeLevels;
        const auto& after = globalResult.negativeLevels;
        const auto& values = kind == 0 ? after.black : kind == 1 ? after.gamma : after.white;
        const auto& originals = kind == 0 ? before.black : kind == 1 ? before.gamma : before.white;
        for (int c = 0; c < 3; ++c) CHECK(std::abs(values[c] - originals[c] - 0.05) < 1e-8);
        if (kind != 0) CHECK(after.black == before.black);
        if (kind != 1) CHECK(after.gamma == before.gamma);
        if (kind != 2) CHECK(after.white == before.white);
        CHECK(after.lastAutoBlack == before.lastAutoBlack);
        master->setValue(-0.05);
        panel.adjusterChanged(master, master->getValue());
        panel.write(&globalResult);
        const auto& reversed = kind == 0 ? globalResult.negativeLevels.black : kind == 1 ? globalResult.negativeLevels.gamma : globalResult.negativeLevels.white;
        for (int c = 0; c < 3; ++c) CHECK(std::abs(reversed[c] - originals[c] + 0.05) < 1e-8);
        // Returning the global offset to zero restores its starting RGB values.
        master->setValue(0.);
        panel.adjusterChanged(master, master->getValue());
        panel.write(&globalResult);
        CHECK(globalResult.negativeLevels == globalOriginal.negativeLevels);
    }
    panel.read(&globalOriginal);
    auto master = controls[12];
    master->setValue(0.5); panel.adjusterChanged(master, master->getValue());
    panel.write(&globalResult);
    CHECK(std::abs(globalResult.negativeLevels.white[0] - 0.8) < 1e-8);
    CHECK(std::abs(globalResult.negativeLevels.white[1] - 0.9) < 1e-8);
    CHECK(std::abs(globalResult.negativeLevels.white[2] - 1.) < 1e-8);
    CHECK(globalResult.negativeLevels.black == globalOriginal.negativeLevels.black);
    CHECK(std::abs(master->getValue() - 0.1) < 1e-8);
    const int limitEdits = listener.edits;
    master->setValue(0.5); panel.adjusterChanged(master, master->getValue());
    CHECK(listener.edits == limitEdits); // Pushing against a limit adds no history.
    master->setValue(0.09); panel.adjusterChanged(master, master->getValue());
    panel.write(&globalResult);
    CHECK(std::abs(globalResult.negativeLevels.white[2] - 0.99) < 1e-8);
    // A manual RGB edit rebases the globals to the new current channel values.
    controls[3]->setValue(0.75); panel.adjusterChanged(controls[3], controls[3]->getValue());
    CHECK(master->getValue() == 0.);
    panel.read(&globalOriginal);
    for (int kind = 0; kind < 3; ++kind) CHECK(controls[10 + kind]->getValue() == 0.);
    globalOriginal.negativeLevels.monochrome = true;
    panel.read(&globalOriginal);
    for (int kind = 0; kind < 3; ++kind) CHECK(!controls[10 + kind]->get_visible());
    provider.posImage = rtengine::Coord(32,32);
    rtengine::procparams::ProcParams original;
    original.negativeLevels.enabled = true;
    original.negativeLevels.area = {{0.1,0.1,0.9,0.9}};
    original.negativeLevels.hasAuto = true;
    const char* keys[] = {"TP_RGBLEVELS_PICK_BLACK","TP_RGBLEVELS_PICK_MID","TP_RGBLEVELS_PICK_WHITE"};
    for (int kind=0; kind<3; ++kind) {
        panel.read(&original);
        const std::array<double,3> sample = kind==0 ? std::array<double,3>{{0.1,0.15,0.13}}
            : kind==1 ? std::array<double,3>{{0.4,0.5,0.6}} : std::array<double,3>{{0.8,0.9,0.85}};
        panel.sampleRequested = [&](rtengine::Coord pos, std::array<double,3>& out) { CHECK(pos.x==32 && pos.y==32); out=sample; return true; };
        auto button = findButton(panel,M(keys[kind])); CHECK(button);
        const int edits = listener.edits;
        button->set_active(true); CHECK(panel.isCurrentSubscriber());
        CHECK(panel.getCursor(0,32,32)==CSSpotWB);
        panel.button1Pressed(0); panel.button1Released();
        CHECK(!button->get_active() && !panel.isCurrentSubscriber());
        CHECK(listener.edits==edits+1);
        rtengine::procparams::ProcParams result;
        panel.write(&result);
        CHECK(result.negativeLevels.area==original.negativeLevels.area);
        CHECK(result.negativeLevels.hasAuto && result.negativeLevels.lastAutoBlack==original.negativeLevels.lastAutoBlack);
        if (kind!=0) CHECK(result.negativeLevels.black==original.negativeLevels.black);
        if (kind!=1) CHECK(result.negativeLevels.gamma==original.negativeLevels.gamma);
        if (kind!=2) CHECK(result.negativeLevels.white==original.negativeLevels.white);
        double rgb[3];
        for (int c=0;c<3;++c) rgb[c]=rtengine::applyNegativeLevels(sample[c],result.negativeLevels.black[c],result.negativeLevels.white[c],result.negativeLevels.gamma[c]);
        CHECK(std::abs(rgb[0]-rgb[1])<0.003 && std::abs(rgb[1]-rgb[2])<0.003);
        CHECK(result.save("pipette-profile.pp3") == 0);
        rtengine::procparams::ProcParams reopened;
        CHECK(reopened.load("pipette-profile.pp3") == 0);
        CHECK(reopened.negativeLevels==result.negativeLevels);
        panel.read(&original); // Undo/profile load restores the prior values.
        panel.write(&result); CHECK(result.negativeLevels==original.negativeLevels);
    }
    auto black=findButton(panel,M(keys[0])); auto mid=findButton(panel,M(keys[1]));
    auto area=findButton(panel,M("TP_RGBLEVELS_AREA")); CHECK(area);
    area->set_active(true); black->set_active(true);
    CHECK(!area->get_active() && black->get_active() && panel.isCurrentSubscriber());
    mid->set_active(true); CHECK(!black->get_active() && mid->get_active() && panel.isCurrentSubscriber());
    panel.button3Pressed(0); CHECK(!mid->get_active() && !panel.isCurrentSubscriber());
    panel.sampleRequested=[](rtengine::Coord,std::array<double,3>& out) { out={{0.,0.4,1.}}; return true; };
    const int edits=listener.edits;
    black->set_active(true); panel.button1Pressed(0); CHECK(listener.edits==edits && black->get_active());
    panel.read(&original); CHECK(!black->get_active());
    original.negativeLevels.monochrome=true; panel.read(&original); CHECK(!black->get_sensitive());
    original.negativeLevels.monochrome=false;
    original.negativeLevels.enabled=false; panel.read(&original); CHECK(!black->get_sensitive());

    auto pixels=Gdk::Pixbuf::create(Gdk::COLORSPACE_RGB,false,8,256,128);
    pixels->fill(0x7896b4ff);
    auto right=Gdk::Pixbuf::create_subpixbuf(pixels,128,0,128,128); right->fill(0xb48c64ff);
    pixels->save("pipette-input.png","png");
    int error=0;
    auto input=rtengine::InitialImage::load(Glib::get_current_dir()+"/pipette-input.png",false,&error);
    CHECK(input && error==0);
    auto processor=rtengine::StagedImageProcessor::create(input);
    Progress progress; processor->setProgressListener(&progress); processor->setPreviewScale(2);
    auto render=[&](const rtengine::procparams::ProcParams& pp) {
        progress.done=false;
        *processor->beginUpdateParams()=pp;
        processor->endUpdateParams(rtengine::EvPhotoLoaded);
        for (int i=0;i<30000 && !progress.done;++i) g_usleep(1000);
        CHECK(progress.done && !progress.failed);
        processor->stopProcessing();
    };
    rtengine::procparams::ProcParams pp;
    pp.negativeLevels.enabled=true;
    render(pp);
    std::array<double,3> sample, rotated, repeated;
    CHECK(processor->getNegativeLevelsSpot(32,32,9,sample));
    CHECK(processor->getNegativeLevelsSpot(255,127,9,repeated));
    CHECK(!processor->getNegativeLevelsSpot(-1,10,9,repeated));
    CHECK(!processor->getNegativeLevelsSpot(256,10,9,repeated));
    pp.coarse.rotate=90; render(pp);
    CHECK(processor->getNegativeLevelsSpot(96,32,9,rotated));
    for (int c=0;c<3;++c) CHECK(std::abs(rotated[c]-sample[c])<1e-5);
    CHECK(rtengine::neutralizeNegativeLevels(sample,rtengine::NegativeLevelPoint::MIDTONE,pp.negativeLevels.black,pp.negativeLevels.white,pp.negativeLevels.gamma));
    render(pp);
    CHECK(processor->getNegativeLevelsSpot(96,32,9,repeated));
    for (int c=0;c<3;++c) CHECK(std::abs(repeated[c]-sample[c])<1e-5);
    rtengine::StagedImageProcessor::destroy(processor);
    // The staged processor owns and releases the initial image.
    std::cout << "PASS: global RGB translation, reversal, limits, rebasing, visibility, pipette controls, single history event, cancellation, unchanged groups/area/Auto, rejection, engine sampling, rotated/boundary coordinates, repeatability\n";
}
