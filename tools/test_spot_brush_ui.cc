/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <iostream>
#include <limits>
#include "rtgui/options.h"
#include "rtgui/tools/spot.h"
#include "rtgui/paramsedited.h"

#define CHECK(x) do { if (!(x)) { std::cerr << #x << " line " << __LINE__ << '\n'; std::abort(); } } while (false)

struct Listener : ToolPanelListener {
    int edits = 0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&, const Glib::ustring&) override { ++edits; }
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};

struct Provider : EditDataProvider {
    void getImageSize(int& w, int& h) override { w = 1000; h = 800; }
    void getPreviewSize(int& w, int& h) override { getImageSize(w, h); }
    void getPreviewCenterPos(int& x, int& y) override { x = 500; y = 400; }
};

struct Brush : Spot {
    using Spot::edit;
    using Spot::spotSize;
    using Spot::brushControls;
    using Spot::reset;
    using Spot::editedCheckBox;
};

Adjuster* featherControl(Gtk::Container& parent)
{
    for (auto child : parent.get_children()) {
        if (auto slider = dynamic_cast<Adjuster*>(child)) {
            if (slider->get_tooltip_text() == M("TP_SPOT_FEATHER_HINT")) return slider;
        }
        if (auto group = dynamic_cast<Gtk::Container*>(child)) {
            if (auto found = featherControl(*group)) return found;
        }
    }
    return nullptr;
}

void drain()
{
    for (int i = 0; i < 80; ++i) {
        while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
        g_usleep(1000);
    }
}

int main(int argc, char** argv)
{
    CHECK(argc == 3);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    Provider provider; Listener listener; Brush panel;
    panel.setListener(&listener); panel.setEditProvider(&provider);
    rtengine::procparams::ProcParams pp, result;
    pp.spot.enabled = true; panel.read(&pp);
    Gtk::Window window; Gtk::Box layout(Gtk::ORIENTATION_VERTICAL);
    layout.pack_start(*panel.getExpander(), Gtk::PACK_SHRINK); window.add(layout); panel.setExpanded(true);
    window.set_default_size(340, 1); window.show_all(); drain();
    auto feather = featherControl(panel); CHECK(feather);
#ifdef __APPLE__
    const int command = GDK_META_MASK;
#else
    const int command = GDK_CONTROL_MASK;
#endif
    const int soft = command | GDK_SHIFT_MASK;
    CHECK(!panel.scroll(soft, 1.)); // Editing must be active.
    panel.edit->set_active(true);
    provider.setObject(-1); provider.posImage = rtengine::Coord(200, 200); panel.mouseOver(0);
    CHECK(!panel.scroll(0, 1.));
    CHECK(!panel.scroll(GDK_SHIFT_MASK, 1.));
    CHECK(!panel.scroll(soft | GDK_MOD1_MASK, 1.));
    CHECK(panel.scroll(soft, 1.));
    CHECK(std::abs(feather->getValue() - .95) < 1e-6);
    CHECK(panel.spotSize->getIntValue() == 25);
    CHECK(panel.scroll(soft, -1.)); CHECK(feather->getValue() == 1.);
    CHECK(panel.scroll(soft, -100.)); CHECK(feather->getValue() == 1.);
    CHECK(panel.scroll(soft, 100.)); CHECK(feather->getValue() == 0.);
    // Trackpads accumulate fractional motion independently for each control.
    feather->setValue(.5);
    CHECK(panel.scroll(soft, .4)); CHECK(panel.scroll(soft, .4));
    CHECK(feather->getValue() == .5);
    CHECK(panel.scroll(soft, .4)); CHECK(std::abs(feather->getValue() - .45) < 1e-6);
    CHECK(panel.scroll(command, .8)); CHECK(panel.spotSize->getIntValue() == 25);
    CHECK(panel.scroll(command, .3)); CHECK(panel.spotSize->getIntValue() == 23);
    CHECK(panel.scroll(soft, .8)); CHECK(std::abs(feather->getValue() - .45) < 1e-6);
    CHECK(panel.scroll(soft, std::numeric_limits<double>::quiet_NaN()));
    CHECK(panel.scroll(soft, .3)); CHECK(std::abs(feather->getValue() - .45) < 1e-6);
    panel.scroll(0, 0.); // Clear the fractional remainder.
#ifdef __APPLE__
    CHECK(panel.scroll(GDK_MOD2_MASK | GDK_SHIFT_MASK, -1.));
    CHECK(std::abs(feather->getValue() - .5) < 1e-6);
#endif
    CHECK(panel.getCursor(-1, 200, 200) == CSEmpty);
    drain(); CHECK(listener.edits == 0); // Preparing a brush adds no history entries.
    const int radius = panel.spotSize->getIntValue();
    const double softness = feather->getValue();
    CHECK(panel.button1Pressed(0));
    CHECK(panel.scroll(soft, 1.)); CHECK(panel.scroll(command, 1.));
    CHECK(panel.spotSize->getIntValue() == radius && feather->getValue() == softness);
    panel.button1Released(); drain(); panel.write(&result);
    CHECK(listener.edits == 1 && result.spot.entries.size() == 1);
    CHECK(result.spot.entries[0].radius == radius);
    CHECK(std::abs(result.spot.entries[0].feather - softness) < 1e-6);
    const auto first = result.spot.entries;
    // Hovering a repair must not make wheel shortcuts modify an existing stroke.
    provider.setObject(panel.getMouseOverGeometry().size() - 1); panel.mouseOver(soft);
    CHECK(panel.scroll(soft, 1.)); CHECK(panel.scroll(command, -1.));
    drain(); panel.write(&result);
    CHECK(result.spot.entries == first && listener.edits == 1);
    provider.setObject(-1); provider.posImage = rtengine::Coord(600, 300); panel.mouseOver(0);
    const int nextRadius = panel.spotSize->getIntValue();
    const double nextFeather = feather->getValue();
    CHECK(panel.button1Pressed(0)); panel.button1Released(); panel.write(&result);
    CHECK(listener.edits == 2 && result.spot.entries.size() == 2);
    CHECK(result.spot.entries[0] == first[0]);
    CHECK(result.spot.entries[1].radius == nextRadius);
    CHECK(std::abs(result.spot.entries[1].feather - nextFeather) < 1e-6);
    CHECK(result.save(argv[2]) == 0);
    rtengine::procparams::ProcParams reopened; CHECK(reopened.load(argv[2]) == 0);
    CHECK(reopened.spot == result.spot);
    panel.edit->set_active(false); CHECK(!panel.scroll(soft, 1.));
    if (g_getenv("RT_TEST_SCREENSHOT")) {
        for (const auto theme : {"RawTherapee", "TooWaGrey"}) {
            auto css = Gtk::CssProvider::create();
            css->load_from_path(Glib::build_filename(argv[1], "themes", std::string(theme) + ".css"));
            Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
            drain();
            const auto screenshot = std::string(argv[2]) + "-" + theme + ".png";
            Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height())->save(screenshot, "png");
            Gtk::StyleContext::remove_provider_for_screen(Gdk::Screen::get_default(), css);
        }
    }
    // The footer still supports batch editing and clearing stored repairs.
    panel.setBatchMode(true); window.show_all(); drain();
    CHECK(!panel.brushControls->get_visible() && panel.editedCheckBox->get_visible());
    panel.reset->clicked(); panel.write(&result);
    CHECK(result.spot.entries.empty());
    CHECK(!panel.scroll(soft, 1.));
    std::cout << "PASS: brush wheel modifiers, feathering, stroke/history isolation, profile and batch UI\n";
}
