// Link with the GUI target objects except main.cc.o, as for the other UI checks.
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <gtkmm.h>
#include "rtgui/options.h"
#include "rtgui/multilangmgr.h"
#include "rtgui/tools/hsvequalizer.h"
#include "rtengine/curves.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

struct MixerListener : ToolPanelListener {
    int edits = 0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&, const Glib::ustring&) override { ++edits; }
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};

int main(int argc, char** argv)
{
    CHECK(argc == 3 || argc == 4); // Resource executable, temporary .pp3, optional preview PNG.
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    if (argc == 4) {
        langMgr.load("Espanol (Castellano)", {"rtdata/languages/Espanol (Castellano)", "rtdata/languages/default"});
    }
    MixerListener listener;
    HSVEqualizer panel;
    panel.setListener(&listener);
    MyComboBoxText* color = nullptr;
    Gtk::Button* reset = nullptr;
    std::vector<Adjuster*> controls;
    for (auto child : panel.get_children()) {
        if (auto combo = dynamic_cast<MyComboBoxText*>(child)) color = combo;
        if (auto adjuster = dynamic_cast<Adjuster*>(child)) controls.push_back(adjuster);
        if (auto button = dynamic_cast<Gtk::Button*>(child)) reset = button;
    }
    CHECK(color && reset && controls.size() == 3);
    rtengine::procparams::ProcParams neutral, result, restored;
    neutral.hsvequalizer.enabled = true;
    panel.read(&neutral);
    if (argc == 4) {
        auto css = Gtk::CssProvider::create();
        css->load_from_path("rtdata/themes/TooWaGrey - Dark.css");
        Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css,
                                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        Gtk::OffscreenWindow preview;
        preview.set_default_size(320, -1);
        preview.add(*panel.getExpander());
        panel.setExpanded(true);
        preview.show_all();
        const auto renderFrame = [] {
            for (int i = 0; i < 10; ++i) {
                while (Gtk::Main::events_pending()) Gtk::Main::iteration();
                g_usleep(10000);
            }
        };
        renderFrame();
        CHECK(preview.get_pixbuf());
        preview.get_pixbuf()->save(argv[3], "png");
        color->set_active(5);
        renderFrame();
        preview.get_pixbuf()->save(std::string(argv[3]) + "-blue.png", "png");
        color->set_active(0);
        preview.remove();
    }
    const auto edit = [&](int channel, double value) {
        controls[channel]->setValue(value);
        panel.adjusterChanged(controls[channel], value);
    };
    edit(0, 100.);
    panel.write(&result);
    CHECK(listener.edits == 1);
    CHECK(result.hsvequalizer.scurve == neutral.hsvequalizer.scurve);
    CHECK(result.hsvequalizer.vcurve == neutral.hsvequalizer.vcurve);
    rtengine::FlatCurve hue(result.hsvequalizer.hcurve);
    CHECK(std::abs((hue.getVal(0.) - 0.5) * 720. - 30.) < 0.01);
    CHECK(std::abs(hue.getVal(1.) - hue.getVal(0.)) < 0.001);
    CHECK(std::abs(hue.getVal(0.5) - 0.5) < 0.001);
    color->set_active(5);
    CHECK(controls[0]->getValue() == 0.);
    edit(1, -100.);
    edit(2, 50.);
    color->set_active(0);
    CHECK(controls[0]->getValue() == 100.);
    CHECK(controls[1]->getValue() == 0.);
    panel.write(&result);
    rtengine::FlatCurve saturation(result.hsvequalizer.scurve);
    CHECK(std::abs(saturation.getVal(2./3.)) < 0.001);
    CHECK(std::abs(saturation.getVal(0.) - 0.5) < 0.001);
    CHECK(result.save(argv[2]) == 0);
    CHECK(restored.load(argv[2]) == 0);
    panel.read(&restored);
    color->set_active(5);
    CHECK(controls[1]->getValue() == -100.);
    CHECK(controls[2]->getValue() == 50.);
    rtengine::procparams::ProcParams roundtrip;
    panel.write(&roundtrip);
    CHECK(roundtrip.hsvequalizer == restored.hsvequalizer);
    // Undo/read must restore every family, including the neutral state.
    panel.read(&neutral);
    for (auto control : controls) CHECK(control->getValue() == 0.);
    panel.read(&restored);
    CHECK(controls[1]->getValue() == -100.);
    // Arbitrary old curves remain byte-for-byte unchanged by read/write.
    auto custom = neutral;
    custom.hsvequalizer.hcurve = {FCT_MinMaxCPoints, 0., 0.6, 0.2, 0.4,
                                0.5, 0.4, 0.3, 0.3};
    panel.read(&custom);
    CHECK(!controls[0]->get_sensitive());
    CHECK(controls[1]->get_sensitive());
    edit(0, 20.); // Disabled custom channel also rejects programmatic callbacks.
    panel.write(&result);
    CHECK(result.hsvequalizer == custom.hsvequalizer);
    reset->clicked();
    panel.write(&result);
    CHECK(result.hsvequalizer == neutral.hsvequalizer);
    CHECK(controls[0]->get_sensitive());
    panel.setBatchMode(true);
    for (auto control : controls) CHECK(!control->get_sensitive());
    edit(0, 90.);
    panel.write(&result);
    CHECK(result.hsvequalizer == neutral.hsvequalizer);
    std::cout << "Color mixer: periodicity, locality, profile round trip, undo, custom curves, reset and batch checks passed\n";
}
