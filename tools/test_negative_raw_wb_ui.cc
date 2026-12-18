// Link with GUI objects except main.cc.o. Arguments: resources, temporary profile.
#include <cmath>
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <gtkmm.h>
#include "rtgui/options.h"
#include "rtgui/tools/negativelevels.h"
#include "rtengine/negativewhitebalance.h"
#include "rtgui/paramsedited.h"
#include "rtengine/rtengine.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

struct Progress : rtengine::ProgressListener {
    std::atomic<bool> done{false}, failed{false};
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring&) override {}
    void setProgressState(bool running) override { if (!running) done = true; }
    void error(const Glib::ustring& text) override { std::cerr << text << '\n'; failed = true; done = true; }
};

template<class T> T* find(Gtk::Container& parent, const Glib::ustring& tooltip, const Glib::ustring& label = "")
{
    for (auto child : parent.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) {
            if (!tooltip.empty() && result->get_tooltip_text() == tooltip) return result;
            if (auto button = dynamic_cast<Gtk::Button*>(child)) if (!label.empty() && button->get_label() == label) return result;
        }
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*group, tooltip, label)) return result;
    }
    return nullptr;
}

void collectSteps(Gtk::Container& parent, std::vector<Gtk::Entry*>& steps)
{
    for (auto child : parent.get_children()) {
        if (auto spin = dynamic_cast<Gtk::Entry*>(child)) {
            if (spin->get_tooltip_text() == M("TP_RGBLEVELS_RAW_WB_STEPS_TOOLTIP")) steps.push_back(spin);
        }
        if (auto group = dynamic_cast<Gtk::Container*>(child)) collectSteps(*group, steps);
    }
}

void typeSteps(Gtk::Entry* entry, const char* text)
{
    entry->set_text(text);
    g_signal_emit_by_name(entry->gobj(), "activate");
}

int main(int argc, char** argv)
{
    CHECK(argc == 3);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    rtengine::procparams::ProcParams current;
    current.negativeLevels.enabled = true;
    current.negativeLevels.black = {{0.1, 0.2, 0.3}};
    current.negativeLevels.gamma = {{0.9, 1.2, 1.4}};
    current.coarse.rotate = 90;
    current.wb.method = "Camera";
    current.wb.temperature = 5100;
    current.wb.green = 1.123;
    current.wb.equal = 1.1;
    current.wb.tempBias = 0.15;
    rtengine::captureNegativeWB(current.negativeLevels, current.wb);
    const auto manualReference = current.wb;
    const auto levels = current.negativeLevels;
    NegativeLevels panel;
    panel.read(&current);
    int edits = 0;
    panel.rawWBOffsetsRequested = [&](std::array<int, 3> offsets, bool) {
        panel.write(&current);
        if (!current.negativeLevels.hasRawWBReference) rtengine::captureNegativeWB(current.negativeLevels, current.wb);
        current.wb = rtengine::negativeWBFromOffsets(current.negativeLevels, offsets);
        ++edits;
        panel.read(&current);
    };
    auto blue = find<Gtk::Button>(panel, M("TP_RGBLEVELS_RAW_WB_BLUE_TOOLTIP"));
    auto yellow = find<Gtk::Button>(panel, M("TP_RGBLEVELS_RAW_WB_YELLOW_TOOLTIP"));
    auto reset = find<Gtk::Button>(panel, "", M("TP_RGBLEVELS_RAW_WB_RESET"));
    std::vector<Gtk::Entry*> steps;
    collectSteps(panel, steps);
    std::sort(steps.begin(), steps.end(), [](Gtk::Entry* a, Gtk::Entry* b) {
        int rowA = 0, rowB = 0;
        gtk_container_child_get(GTK_CONTAINER(a->get_parent()->gobj()), GTK_WIDGET(a->gobj()), "top-attach", &rowA, nullptr);
        gtk_container_child_get(GTK_CONTAINER(b->get_parent()->gobj()), GTK_WIDGET(b->gobj()), "top-attach", &rowB, nullptr);
        return rowA < rowB;
    });
    CHECK(blue && yellow && reset && steps.size() == 3);
    // Plain entries have no native increment/decrement buttons in any GTK theme.
    for (auto entry : steps) CHECK(!GTK_IS_SPIN_BUTTON(entry->gobj()));
    blue->clicked(); blue->clicked(); blue->clicked();
    CHECK(std::stoi(steps[0]->get_text().raw()) == 3 && current.wb.temperature == 5250);
    yellow->clicked();
    CHECK(std::stoi(steps[0]->get_text().raw()) == 2 && current.wb.temperature == 5200);
    const int beforeTyped = edits;
    typeSteps(steps[0], "-4");
    CHECK(current.wb.temperature == 4900 && edits == beforeTyped + 1);
    const int afterTyped = edits;
    for (const auto invalid : {"", "-", "abc", "3.5", "4x", "9999999999999999999999999"}) {
        typeSteps(steps[0], invalid);
        CHECK(current.wb.temperature == 4900 && edits == afterTyped);
        CHECK(steps[0]->get_text() == "-4");
    }
    // Leaving a field commits its complete signed value as well as Enter.
    steps[0]->set_text(" +2 ");
    GdkEventFocus focus{};
    focus.type = GDK_FOCUS_CHANGE;
    focus.in = false;
    gboolean handled = false;
    g_signal_emit_by_name(steps[0]->gobj(), "focus-out-event", &focus, &handled);
    CHECK(current.wb.temperature == 5200 && steps[0]->get_text() == "2");
    typeSteps(steps[0], "-4");
    typeSteps(steps[1], "7");
    CHECK(std::abs(current.wb.green - (manualReference.green + 0.14)) < 1e-10);
    typeSteps(steps[2], "-3");
    CHECK(std::abs(current.wb.equal - (manualReference.equal - 0.06)) < 1e-10);
    CHECK(current.negativeLevels.black == levels.black && current.negativeLevels.gamma == levels.gamma);
    CHECK(current.coarse.rotate == 90);
    // Each row resets only its own displacement, retaining the immutable baseline.
    auto grid = dynamic_cast<Gtk::Grid*>(steps[0]->get_parent());
    CHECK(grid);
    for (int axis = 0; axis < 3; ++axis) {
        auto pairReset = dynamic_cast<Gtk::Button*>(grid->get_child_at(3, axis));
        CHECK(pairReset && pairReset->get_sensitive());
        const auto before = current.negativeLevels.rawWBOffsets;
        pairReset->clicked();
        CHECK(current.negativeLevels.rawWBOffsets[axis] == 0);
        for (int other = 0; other < 3; ++other) {
            if (other != axis) CHECK(current.negativeLevels.rawWBOffsets[other] == before[other]);
        }
        CHECK(current.negativeLevels.rawWBReference == manualReference);
        CHECK(!pairReset->get_sensitive());
    }
    CHECK(current.wb == manualReference);
    typeSteps(steps[0], "-4"); typeSteps(steps[1], "7"); typeSteps(steps[2], "-3");
    CHECK(current.save(argv[2]) == 0);
    rtengine::procparams::ProcParams loaded;
    CHECK(loaded.load(argv[2]) == 0);
    CHECK(loaded.negativeLevels.rawWBReference == manualReference);
    CHECK(loaded.negativeLevels.rawWBOffsets == current.negativeLevels.rawWBOffsets);
    current = loaded;
    panel.read(&current);
    reset->clicked();
    CHECK(current.wb == manualReference);
    for (auto spin : steps) CHECK(std::stoi(spin->get_text().raw()) == 0);
    // Autoconversion must wait for its actual computed WB, not capture defaults.
    current.wb.method = "autold";
    current.negativeLevels.rawWBReferencePending = true;
    current.negativeLevels.hasRawWBReference = false;
    panel.read(&current);
    CHECK(!steps[0]->get_sensitive() && !reset->get_sensitive());
    auto resolved = current.wb;
    resolved.temperature = 4150;
    resolved.green = 0.982;
    resolved.equal = 1.;
    auto sampling = current.negativeLevels;
    rtengine::captureNegativeWB(sampling, resolved);
    LUTu histogram[3];
    for (auto& h : histogram) { h(256); h.clear(); h[20] = 100; h[230] = 100; }
    panel.updateLevelsHistogram(histogram, sampling);
    while (Gtk::Main::events_pending()) Gtk::Main::iteration();
    panel.write(&current);
    CHECK(current.negativeLevels.hasRawWBReference && !current.negativeLevels.rawWBReferencePending);
    CHECK(steps[0]->get_sensitive() && reset->get_sensitive());
    blue->clicked();
    CHECK(current.wb.temperature == resolved.temperature + 50);
    reset->clicked();
    CHECK(current.wb == resolved);
    // Large typed values stop at actual WB limits, and opposite edits are reversible.
    typeSteps(steps[2], "5000");
    CHECK(current.wb.equal <= 2. && std::stoi(steps[2]->get_text().raw()) <= 50);
    reset->clicked(); CHECK(current.wb == resolved);
    auto changed = current;
    rtengine::negativeWBFromOffsets(changed.negativeLevels, {{3, 4, 5}});
    ParamsEdited partial(false);
    partial.negativeLevels = true;
    partial.combine(current, changed, true);
    CHECK(current.negativeLevels == changed.negativeLevels);
    CHECK(current.wb == resolved); // Copying levels alone does not rewrite the live WB.
    panel.setBatchMode(true); CHECK(!panel.get_sensitive());
    // Run the actual asynchronous WB calculation too: capture must happen after
    // it resolves, not when conversion initially submits provisional parameters.
    const std::string imagePath = std::string(argv[2]) + ".png";
    auto pixels = Gdk::Pixbuf::create(Gdk::COLORSPACE_RGB, false, 8, 256, 128);
    pixels->fill(0x7896b4ff);
    pixels->save(imagePath, "png");
    int error = 0;
    auto initial = rtengine::InitialImage::load(imagePath, false, &error);
    CHECK(initial && error == 0);
    auto processor = rtengine::StagedImageProcessor::create(initial);
    Progress progress;
    processor->setProgressListener(&progress);
    processor->setPreviewScale(2);
    const auto render = [&](const rtengine::procparams::ProcParams& params) {
        progress.done = false;
        *processor->beginUpdateParams() = params;
        processor->endUpdateParams(rtengine::EvPhotoLoaded);
        for (int i = 0; i < 30000 && !progress.done; ++i) g_usleep(1000);
        CHECK(progress.done && !progress.failed);
        processor->stopProcessing();
    };
    rtengine::procparams::ProcParams automatic;
    automatic.negativeLevels.enabled = true;
    automatic.negativeLevels.rawWBReferencePending = true;
    automatic.wb.enabled = true;
    automatic.wb.method = "autold";
    automatic.wb.temperature = 2100;
    render(automatic);
    processor->getParams(&automatic);
    CHECK(automatic.negativeLevels.hasRawWBReference && !automatic.negativeLevels.rawWBReferencePending);
    CHECK(automatic.negativeLevels.rawWBReference == automatic.wb);
    const auto computed = automatic.negativeLevels.rawWBReference;
    automatic.wb = rtengine::negativeWBFromOffsets(automatic.negativeLevels, {{2, 1, 0}});
    render(automatic);
    processor->getParams(&automatic);
    CHECK(automatic.negativeLevels.rawWBReference == computed);
    CHECK(automatic.wb.temperature == computed.temperature + 100);
    automatic.wb = rtengine::negativeWBFromOffsets(automatic.negativeLevels, {{0, 0, 0}});
    render(automatic);
    processor->getParams(&automatic);
    CHECK(automatic.wb == computed);
    rtengine::StagedImageProcessor::destroy(processor);
    std::cout << "RAW WB: manual/auto reference, editable steps, reset, PP3, limits, partial profiles and unchanged levels/orientation passed\n";
}
