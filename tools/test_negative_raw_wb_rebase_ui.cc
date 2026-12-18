/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <atomic>
#include <iostream>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/toolpanelcoord.h"
#include "rtengine/negativewhitebalance.h"
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
struct Coordinator : ToolPanelCoordinator {
    using ToolPanelCoordinator::whitebalance;
    using ToolPanelCoordinator::negativeLevels;
};
struct Progress : rtengine::ProgressListener {
    std::atomic<bool> done{false};
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring&) override {}
    void setProgressState(bool running) override { if (!running) done = true; }
    void error(const Glib::ustring& text) override { std::cerr << text << '\n'; done = true; }
};
Gtk::Button* find(Gtk::Container& parent, const Glib::ustring& tooltip) {
    for (auto child : parent.get_children()) {
        if (auto button = dynamic_cast<Gtk::Button*>(child)) if (button->get_tooltip_text() == tooltip) return button;
        if (auto box = dynamic_cast<Gtk::Container*>(child)) if (auto result = find(*box, tooltip)) return result;
    }
    return nullptr;
}
int main(int argc, char** argv) {
    CHECK(argc == 3); Gtk::Main gtk(argc, argv); App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    const std::string source = std::string(argv[2]) + ".png";
    auto pixels = Gdk::Pixbuf::create(Gdk::COLORSPACE_RGB, false, 8, 128, 128);
    pixels->fill(0xaabbb0ff); pixels->save(source, "png");
    int error = 0; auto initial = rtengine::InitialImage::load(source, false, &error); CHECK(initial && !error);
    auto processor = rtengine::StagedImageProcessor::create(initial); processor->setPreviewScale(2);
    Progress progress; processor->setProgressListener(&progress);
    const auto wait = [&]() {
        for (int i = 0; i < 30000 && !progress.done; ++i) g_usleep(1000);
        CHECK(progress.done); processor->stopProcessing();
        while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
        progress.done = false;
    };
    Coordinator coordinator; coordinator.initImage(processor, false);
    rtengine::procparams::ProcParams pp;
    pp.wb.enabled = true; pp.wb.method = "Custom"; pp.wb.temperature = 5700; pp.wb.green = 1.;
    pp.negativeLevels.enabled = true;
    rtengine::captureNegativeWB(pp.negativeLevels, pp.wb);
    ParamsEdited all(true); rtengine::procparams::PartialProfile profile(&pp, &all);
    coordinator.profileChange(&profile, rtengine::EvProfileChanged, "test"); wait();
    // setWB is precisely the completion path of the RAW white-balance pipette.
    coordinator.whitebalance->setWB(4200, 1.3); wait();
    processor->getParams(&pp);
    CHECK(pp.wb.temperature == 4200 && std::abs(pp.wb.green - 1.3) < .0001);
    CHECK(pp.negativeLevels.rawWBReference.temperature == pp.wb.temperature);
    CHECK(pp.negativeLevels.rawWBReference.green == pp.wb.green);
    CHECK(pp.negativeLevels.rawWBOffsets == (std::array<int, 3>{{0,0,0}}));
    // Autolevels does not replace this new baseline.
    coordinator.negativeLevels->requestAuto();
    LUTu histogram[3]; for (auto& hist : histogram) { hist(256); hist.clear(); hist[30] = 100; hist[200] = 100; }
    coordinator.negativeLevels->updateLevelsHistogram(histogram, pp.negativeLevels);
    while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
    wait(); processor->getParams(&pp);
    const auto levels = pp.negativeLevels;
    auto blue = find(*coordinator.negativeLevels, M("TP_RGBLEVELS_RAW_WB_BLUE_TOOLTIP")); CHECK(blue);
    blue->clicked(); wait(); processor->getParams(&pp);
    CHECK(pp.wb.temperature == 4250 && std::abs(pp.wb.green - 1.3) < .0001);
    CHECK(pp.negativeLevels.black == levels.black && pp.negativeLevels.white == levels.white && pp.negativeLevels.gamma == levels.gamma);
    // Another pipette after a step must start another zero-displacement baseline.
    coordinator.whitebalance->setWB(4800, .98); wait();
    blue->clicked(); wait(); processor->getParams(&pp);
    CHECK(pp.wb.temperature == 4850 && std::abs(pp.wb.green - .98) < .0001);
    CHECK(pp.negativeLevels.rawWBOffsets[0] == 1);
    // Existing PP3s can contain a pre-pipette reference. The first step after
    // reopening must repair that reference, retaining the displayed WB.
    rtengine::procparams::ProcParams old = pp;
    old.wb.temperature = 3900; old.wb.green = 1.17;
    rtengine::procparams::PartialProfile oldProfile(&old, &all);
    coordinator.profileChange(&oldProfile, rtengine::EvProfileChanged, "stale saved WB"); wait();
    blue->clicked(); wait(); processor->getParams(&pp);
    CHECK(pp.wb.temperature == 3950 && std::abs(pp.wb.green - 1.17) < .0001);
    CHECK(pp.negativeLevels.rawWBOffsets[0] == 1);
    CHECK(pp.negativeLevels.rawWBReference.temperature == 3900);
    blue->clicked(); blue->clicked(); blue->clicked(); wait(); processor->getParams(&pp);
    CHECK(pp.wb.temperature == 4100 && pp.negativeLevels.rawWBOffsets[0] == 4);
    coordinator.closeImage(); rtengine::StagedImageProcessor::destroy(processor);
    std::cout << "PASS: real coordinator pipette -> autolevels -> RAW step, no WB jump, repeated pipette, unchanged levels\n";
}
