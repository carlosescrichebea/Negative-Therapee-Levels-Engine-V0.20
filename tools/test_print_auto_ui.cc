/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/history.h"
#include "rtgui/toolpanelcoord.h"
#include "rtgui/rtimage.h"
#include "rtgui/widgets/basic/tonepad.h"
#include "rtengine/negativeautobrightness.h"

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
using namespace rtengine::procparams;
void drain(int ms = 100)
{
    for (int i = 0; i < ms; ++i) {
        while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
        g_usleep(1000);
    }
}
template<class T> T* find(Gtk::Container& parent, const Glib::ustring& name = "")
{
    for (auto child : parent.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) if (name.empty() || child->get_name() == name) return result;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*group, name)) return result;
    }
    return nullptr;
}
Gtk::Button* labeledButton(Gtk::Container& parent, const Glib::ustring& label)
{
    for (auto child : parent.get_children()) {
        if (auto result = dynamic_cast<Gtk::Button*>(child))
            if (!dynamic_cast<Gtk::ToggleButton*>(result) && result->get_label() == label) return result;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = labeledButton(*group, label)) return result;
    }
    return nullptr;
}
struct Coordinator : ToolPanelCoordinator { using ToolPanelCoordinator::getFoldableToolPanel; };
struct TestHistory : History {
    TestHistory() : History(false) {}
    size_t rows() const { return historyModel->children().size(); }
};
struct Timeline : ToolPanelListener, ProfileChangeListener {
    ::ToneCurve& tone;
    NegativeLevels& negative;
    PrintTone& toneView;
    PrintColor& colorView;
    ProcParams current;
    TestHistory history;
    int events = 0;
    Timeline(::ToneCurve& tone, NegativeLevels& negative, PrintTone& tv, PrintColor& cv) :
        tone(tone), negative(negative), toneView(tv), colorView(cv)
    {
        tone.setListener(this); negative.setListener(this); history.setProfileChangeListener(this);
    }
    ~Timeline() override { tone.setListener(nullptr); negative.setListener(nullptr); }
    void read() { negative.read(&current); tone.read(&current); toneView.read(&current); colorView.read(&current); }
    void load(const ProcParams& pp) {
        current = pp; read();
        history.procParamsChanged(&current, rtengine::EvPhotoLoaded, "test photo");
    }
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
    void setDefaults(const ProcParams*) override {}
    void panelChanged(const rtengine::ProcEvent& event, const Glib::ustring& text) override {
        ++events;
        negative.write(&current); tone.write(&current); toneView.write(&current); colorView.write(&current);
        history.procParamsChanged(&current, event, text);
    }
    void profileChange(const PartialProfile* profile, const rtengine::ProcEvent&, const Glib::ustring&, const ParamsEdited*, bool) override {
        current = *profile->pparams; read();
    }
};
void key(TonePad& pad, guint keyval)
{
    GdkEvent event{}; event.type = GDK_KEY_PRESS; event.key.keyval = keyval;
    event.key.window = pad.get_window()->gobj(); gboolean handled;
    { const HistoryGesture::Scope scope(HistoryGesture::forEvent(event));
      g_signal_emit_by_name(pad.gobj(), "key-press-event", &event.key, &handled); }
    event.type = GDK_KEY_RELEASE; HistoryGesture::forEvent(event); drain();
}
void pointer(TonePad& pad, GdkEventType type, double x, double y)
{
    GdkEvent event{}; event.type = type;
    if (type == GDK_MOTION_NOTIFY) {
        event.motion.window = pad.get_window()->gobj(); event.motion.x = x; event.motion.y = y;
        event.motion.state = GDK_BUTTON1_MASK;
    } else {
        event.button.window = pad.get_window()->gobj(); event.button.button = 1;
        event.button.x = x; event.button.y = y;
    }
    const HistoryGesture::Scope scope(HistoryGesture::forEvent(event));
    gboolean handled;
    g_signal_emit_by_name(pad.gobj(), type == GDK_MOTION_NOTIFY ? "motion-notify-event"
        : type == GDK_BUTTON_RELEASE ? "button-release-event" : "button-press-event", &event, &handled);
}

int main(int argc, char** argv)
{
    CHECK(argc == 3); Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    if (const auto theme = g_getenv("RT_PRINT_AUTO_THEME")) {
        auto css = Gtk::CssProvider::create();
        css->load_from_path(Glib::build_filename(argv[1], "themes", std::string(theme) + ".css"));
        Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        langMgr.load("Espanol (Castellano)", {Glib::build_filename(argv[1], "languages", "Espanol (Castellano)"), Glib::build_filename(argv[1], "languages", "default")});
    }
    App::get().mut_options().favorites.clear();
    Coordinator coordinator;
    using Tool = ToolPanelCoordinator::Tool;
    auto tone = dynamic_cast<::ToneCurve*>(coordinator.getFoldableToolPanel(Tool::TONE_CURVE));
    auto negative = dynamic_cast<NegativeLevels*>(coordinator.getFoldableToolPanel(Tool::NEGATIVE_LEVELS));
    auto toneView = dynamic_cast<PrintTone*>(coordinator.getFoldableToolPanel(Tool::PRINT_TONE));
    auto colorView = dynamic_cast<PrintColor*>(coordinator.getFoldableToolPanel(Tool::PRINT_COLOR));
    CHECK(tone && negative && toneView && colorView);
    Timeline timeline(*tone, *negative, *toneView, *colorView);
    ProcParams base;
    base.negativeLevels.enabled = true;
    base.negativeLevels.area = {{.15,.1,.85,.9}};
    base.negativeLevels.hasAuto = true;
    base.negativeLevels.black = base.negativeLevels.lastAutoBlack = {{.03,.04,.02}};
    base.negativeLevels.white = base.negativeLevels.lastAutoWhite = {{.94,.96,.93}};
    base.negativeLevels.gamma = base.negativeLevels.lastAutoGamma = {{1.1,.95,1.02}};
    base.toneCurve.brightness = 77; base.toneCurve.contrast = 23; base.toneCurve.saturation = 17;
    timeline.load(base);
    Gtk::Window window; window.set_default_size(420, 920);
    window.add(*coordinator.toolPanelNotebook); window.show_all();
    negative->setExpanded(false); toneView->setExpanded(true); colorView->setExpanded(true);
    coordinator.getFoldableToolPanel(Tool::POINT_CURVES)->setExpanded(false); drain();
    auto bright = find<Gtk::Button>(*toneView, "print-tone-auto");
    auto balance = find<Gtk::Button>(*colorView, "print-color-auto");
    auto tonePad = find<TonePad>(*toneView); auto colorPad = find<TonePad>(*colorView);
    CHECK(bright && balance && tonePad && colorPad);
    CHECK(bright->get_tooltip_text() == M("TP_RGBLEVELS_AUTO_BRIGHTNESS"));
    CHECK(balance->get_tooltip_text() == M("TP_RGBLEVELS_AUTO_WB"));
    for (auto button : {bright, balance}) {
        auto icon = dynamic_cast<RTImage*>(button->get_image());
        CHECK(icon && icon->getIconName() == "negative-auto-small");
        auto row = dynamic_cast<Gtk::Box*>(button->get_parent());
        CHECK(row && row->get_children().size() == 2 && row->get_children()[0] == button);
        CHECK(!button->get_sensitive());
    }
    const int initialEvents = timeline.events;
    bright->clicked(); balance->clicked(); CHECK(timeline.events == initialEvents);

    LUTu hist[3]; std::array<std::vector<unsigned>, 3> distributions;
    for (int c = 0; c < 3; ++c) {
        hist[c](4096); hist[c].clear();
        hist[c][400] = 100; hist[c][2800+c*220] = 8000; hist[c][3600] = 100;
        distributions[c].assign(4096, 0);
        for (int i = 0; i < 4096; ++i) distributions[c][i] = hist[c][i];
    }
    auto deliver = [&]() {
        ProcParams sampling; negative->write(&sampling);
        negative->updateLevelsHistogram(hist, sampling.negativeLevels); drain();
    };
    deliver(); CHECK(bright->get_sensitive() && balance->get_sensitive());
    const auto& n = base.negativeLevels;
    int expected = 0;
    CHECK(rtengine::estimateNegativeBrightness(distributions, n.black, n.white, n.gamma, n.outputBlack, n.outputWhite, false, expected));
    CHECK(expected != base.toneCurve.brightness);
    const int beforeBrightness = timeline.events;
    bright->clicked(); drain();
    CHECK(timeline.events == beforeBrightness + 1 && timeline.history.rows() == 2);
    CHECK(timeline.current.toneCurve.brightness == expected && tone->getPrintTone()[0] == expected);
    CHECK(timeline.current.toneCurve.contrast == base.toneCurve.contrast);
    CHECK(timeline.current.toneCurve.saturation == base.toneCurve.saturation);
    CHECK(timeline.current.negativeLevels == base.negativeLevels);
    timeline.history.undo(); CHECK(timeline.current.toneCurve.brightness == 77);
    timeline.history.redo(); CHECK(timeline.current.toneCurve.brightness == expected);
    key(*tonePad, expected < 100 ? GDK_KEY_Up : GDK_KEY_Down);
    CHECK(timeline.current.toneCurve.brightness == expected + (expected < 100 ? 1 : -1));
    // Histogram notifications enabling the wand must not interrupt TonePad.
    const auto start = tone->getPrintTone();
    const double margin = RTScalable::scalePixelSize(10);
    const double width = tonePad->get_allocated_width() - 2. * margin;
    const double height = tonePad->get_allocated_height() - 2. * margin;
    auto x = [&](double contrast) { return margin + width * (contrast + 100.) / 200.; };
    auto y = [&](double brightness) { return margin + height * (100. - brightness) / 200.; };
    pointer(*tonePad, GDK_BUTTON_PRESS, x(start[1]), y(start[0]));
    for (int i = 1; i <= 8; ++i) {
        pointer(*tonePad, GDK_MOTION_NOTIFY, x(start[1] + (35. - start[1]) * i / 8.),
            y(start[0] + (-25. - start[0]) * i / 8.));
        deliver();
        CHECK(tonePad->isDragging());
    }
    pointer(*tonePad, GDK_BUTTON_RELEASE, x(35.), y(-25.)); drain();
    CHECK((tone->getPrintTone() == std::array<int, 3>{{-25,35,17}}));

    // Compare directly with the original RGB Auto button, including rounding.
    const auto colorBase = timeline.current;
    deliver();
    auto native = labeledButton(*negative, M("TP_RGBLEVELS_AUTO_WB")); CHECK(native);
    native->clicked(); const auto nativeGamma = timeline.current.negativeLevels.gamma;
    CHECK(nativeGamma != colorBase.negativeLevels.gamma);
    timeline.load(colorBase); negative->setColorRange(0); deliver();
    const auto beforeBalance = timeline.current;
    const int beforeRGB = timeline.events;
    balance->clicked(); drain();
    CHECK(timeline.events == beforeRGB + 1 && timeline.history.rows() == 2);
    CHECK(negative->getColorRange() == 1);
    CHECK(timeline.current.negativeLevels.gamma == nativeGamma);
    CHECK(timeline.current.negativeLevels.black == beforeBalance.negativeLevels.black);
    CHECK(timeline.current.negativeLevels.white == beforeBalance.negativeLevels.white);
    CHECK(timeline.current.negativeLevels.area == beforeBalance.negativeLevels.area);
    CHECK(timeline.current.toneCurve == beforeBalance.toneCurve);
    CHECK(!timeline.current.negativeLevels.autoRGBBalance && !timeline.current.negativeLevels.autoBrightness);
    timeline.history.undo(); CHECK(timeline.current.negativeLevels.gamma == beforeBalance.negativeLevels.gamma);
    timeline.history.redo(); CHECK(timeline.current.negativeLevels.gamma == nativeGamma);
    for (int i = 0; i < 10; ++i) key(*colorPad, GDK_KEY_Left);
    CHECK(timeline.current.negativeLevels.gamma != nativeGamma);

    auto mono = base; mono.negativeLevels.monochrome = true;
    timeline.load(mono); CHECK(!bright->get_sensitive() && !balance->get_sensitive());
    deliver(); CHECK(bright->get_sensitive() && !balance->get_sensitive());
    CHECK(rtengine::estimateNegativeBrightness(distributions, n.black, n.white, n.gamma, n.outputBlack, n.outputWhite, true, expected));
    bright->clicked(); CHECK(timeline.current.toneCurve.brightness == expected);
    const auto monochrome = timeline.current; const int monoEvents = timeline.events;
    balance->clicked(); CHECK(timeline.events == monoEvents && timeline.current == monochrome);
    auto unconverted = base; unconverted.negativeLevels.enabled = false;
    timeline.load(unconverted); deliver();
    CHECK(!bright->get_sensitive() && !balance->get_sensitive());
    CHECK(tonePad->is_sensitive()); // Existing manual tone controls still work.

    timeline.load(base); deliver();
    CHECK(timeline.current.save(argv[2]) == 0);
    if (const auto screenshot = g_getenv("RT_PRINT_AUTO_SCREENSHOT")) {
        drain();
        Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height())->save(screenshot, "png");
    }
    std::cout << "PASS: shared Auto algorithms, one update/history step, linked positions, manual editing, ROI, B/W, readiness and wand layout\n";
    window.remove();
}
