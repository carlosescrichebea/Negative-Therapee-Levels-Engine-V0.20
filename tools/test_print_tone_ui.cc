/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/history.h"
#include "rtgui/paramsedited.h"
#include "rtgui/toolpanelcoord.h"
#include "rtgui/widgets/basic/tonepad.h"

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
using namespace rtengine;
using namespace rtengine::procparams;

void drain(int ms = 100)
{
    for (int i = 0; i < ms; ++i) {
        while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
        g_usleep(1000);
    }
}

template<class T> T* find(Gtk::Container& parent)
{
    for (auto child : parent.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) return result;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*group)) return result;
    }
    return nullptr;
}

bool containsLabel(Gtk::Container& parent, const Glib::ustring& text)
{
    for (auto child : parent.get_children()) {
        if (auto label = dynamic_cast<Gtk::Label*>(child)) if (label->get_text() == text) return true;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (containsLabel(*group, text)) return true;
    }
    return false;
}

Adjuster* adjuster(Gtk::Container& parent, const Glib::ustring& label)
{
    for (auto child : parent.get_children()) {
        if (auto control = dynamic_cast<Adjuster*>(child)) if (containsLabel(*control, label)) return control;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = adjuster(*group, label)) return result;
    }
    return nullptr;
}

Gtk::ToggleButton* toggle(Gtk::Container& parent, const Glib::ustring& label)
{
    for (auto child : parent.get_children()) {
        if (auto result = dynamic_cast<Gtk::ToggleButton*>(child)) if (result->get_label() == label) return result;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = toggle(*group, label)) return result;
    }
    return nullptr;
}

struct Coordinator : ToolPanelCoordinator {
    using ToolPanelCoordinator::getFoldableToolPanel;
};
struct TestHistory : History {
    TestHistory() : History(false) {}
    size_t rows() const { return historyModel->children().size(); }
};
struct Timeline : ToolPanelListener, ProfileChangeListener {
    ::ToneCurve& source;
    PrintTone& panel;
    ProcParams current;
    TestHistory history;
    int previews = 0, commits = 0;
    Timeline(::ToneCurve& source, PrintTone& panel) : source(source), panel(panel) {
        source.read(&current); panel.read(&current);
        source.setListener(this); history.setProfileChangeListener(this);
        history.procParamsChanged(&current, EvPhotoLoaded, "test image");
    }
    ~Timeline() override { source.setListener(nullptr); }
    void refreshPreview(const ProcEvent&) override {}
    void setTweakOperator(TweakOperator*) override {}
    void unsetTweakOperator(TweakOperator*) override {}
    void setDefaults(const ProcParams*) override {}
    void panelChanged(const ProcEvent& event, const Glib::ustring& text) override {
        source.write(&current); panel.write(&current);
        if (text.empty()) ++previews; else ++commits;
        history.procParamsChanged(&current, event, text);
    }
    void profileChange(const PartialProfile* profile, const ProcEvent&, const Glib::ustring&,
                       const ParamsEdited*, bool) override {
        current = *profile->pparams;
        // Deliberately load the view first; it must not overwrite the authority.
        panel.read(&current); source.read(&current);
    }
};

void pointer(TonePad& pad, GdkEventType type, double x, double y, guint modifiers = 0)
{
    GdkEvent event{}; event.type = type;
    if (type == GDK_MOTION_NOTIFY) {
        event.motion.window = pad.get_window()->gobj();
        event.motion.x = x; event.motion.y = y; event.motion.state = GDK_BUTTON1_MASK | modifiers;
    } else {
        event.button.window = pad.get_window()->gobj();
        event.button.button = 1; event.button.x = x; event.button.y = y; event.button.state = modifiers;
    }
    const HistoryGesture::Scope scope(HistoryGesture::forEvent(event));
    gboolean handled = false;
    const char* signal = type == GDK_MOTION_NOTIFY ? "motion-notify-event"
        : type == GDK_BUTTON_RELEASE ? "button-release-event" : "button-press-event";
    g_signal_emit_by_name(pad.gobj(), signal, &event, &handled);
}

void key(TonePad& pad, guint keyval, guint modifiers = 0)
{
    GdkEvent event{}; event.type = GDK_KEY_PRESS;
    event.key.window = pad.get_window()->gobj(); event.key.keyval = keyval; event.key.state = modifiers;
    gboolean handled;
    { const HistoryGesture::Scope scope(HistoryGesture::forEvent(event));
      g_signal_emit_by_name(pad.gobj(), "key-press-event", &event.key, &handled); }
    event.type = GDK_KEY_RELEASE;
    HistoryGesture::forEvent(event);
    drain();
}

void drag(TonePad& pad, int brightness, int contrast)
{
    const double m = RTScalable::scalePixelSize(10);
    const double w = pad.get_allocated_width() - 2. * m, h = pad.get_allocated_height() - 2. * m;
    const double x = m + (contrast + 100.) / 200. * w;
    const double y = m + (100. - brightness) / 200. * h;
    pointer(pad, GDK_BUTTON_PRESS, x, y);
    drain(80);
    pointer(pad, GDK_MOTION_NOTIFY, x, y);
    drain(80);
    pointer(pad, GDK_BUTTON_RELEASE, x, y);
    drain();
}

int main(int argc, char** argv)
{
    CHECK(argc == 3);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    if (const auto theme = g_getenv("RT_PRINT_TONE_THEME")) {
        auto css = Gtk::CssProvider::create();
        css->load_from_path(Glib::build_filename(argv[1], "themes", std::string(theme) + ".css"));
        Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        langMgr.load("Espanol (Castellano)", {Glib::build_filename(argv[1], "languages", "Espanol (Castellano)"),
            Glib::build_filename(argv[1], "languages", "default")});
    }
    auto& options = App::get().mut_options();
    options.favorites.clear(); options.cloneFavoriteTools = false;
    Coordinator coordinator;
    using Tool = ToolPanelCoordinator::Tool;
    using Panel = ToolPanelCoordinator::Panel;
    const auto& layout = coordinator.getDefaultToolLayout();
    CHECK(layout.at(Panel::NEGATIVE).size() == 4);
    CHECK(layout.at(Panel::NEGATIVE)[0].id == Tool::NEGATIVE_LEVELS);
    CHECK(layout.at(Panel::NEGATIVE)[1].id == Tool::PRINT_TONE);
    CHECK(layout.at(Panel::NEGATIVE)[2].id == Tool::PRINT_COLOR);
    CHECK(layout.at(Panel::NEGATIVE)[3].id == Tool::POINT_CURVES);
    for (const auto& tool : layout.at(Panel::EXPOSURE)) CHECK(tool.id != Tool::NEGATIVE_LEVELS && tool.id != Tool::POINT_CURVES);
    auto source = dynamic_cast<::ToneCurve*>(coordinator.getFoldableToolPanel(Tool::TONE_CURVE));
    auto panel = dynamic_cast<PrintTone*>(coordinator.getFoldableToolPanel(Tool::PRINT_TONE));
    CHECK(source && panel && coordinator.getToolFromName("printtone") == Tool::PRINT_TONE);
    Timeline timeline(*source, *panel);
    Gtk::Window window;
    window.set_default_size(420, 920);
    window.add(*coordinator.toolPanelNotebook);
    window.show_all();
    coordinator.getFoldableToolPanel(Tool::NEGATIVE_LEVELS)->setExpanded(false);
    panel->setExpanded(true);
    coordinator.getFoldableToolPanel(Tool::POINT_CURVES)->setExpanded(true);
    drain();
    auto pad = find<TonePad>(*panel); CHECK(pad && pad->get_mapped());
    CHECK(Gtk::IconTheme::get_default()->has_icon("negative-workflow"));
    drag(*pad, 25, -40);
    CHECK((source->getPrintTone() == std::array<int, 3>{{25, -40, 0}}));
    CHECK(timeline.previews > 0 && timeline.commits == 1 && timeline.history.rows() == 2);
    const auto first = timeline.current;
    drag(*pad, -35, 60);
    CHECK(timeline.history.rows() == 3);
    CHECK(timeline.current.toneCurve.brightness == -35 && timeline.current.toneCurve.contrast == 60);
    timeline.history.undo();
    CHECK(timeline.current == first);
    timeline.history.redo();
    CHECK(timeline.current.toneCurve.brightness == -35);
    key(*pad, GDK_KEY_Up);
    CHECK(timeline.current.toneCurve.brightness == -34 && timeline.current.toneCurve.contrast == 60);
    timeline.history.undo();
    CHECK(timeline.current.toneCurve.brightness == -35);

    // The existing numeric sliders update the pad; a key step starts from them.
    auto bright = adjuster(*source, M("TP_EXPOSURE_BRIGHTNESS"));
    auto contr = adjuster(*source, M("TP_EXPOSURE_CONTRAST"));
    auto sat = adjuster(*source, M("TP_EXPOSURE_SATURATION"));
    auto mirrorSat = find<Adjuster>(*panel);
    CHECK(bright && contr && sat && mirrorSat);
    find<Gtk::SpinButton>(*bright)->set_value(47); drain();
    find<Gtk::SpinButton>(*contr)->set_value(-23); drain();
    key(*pad, GDK_KEY_Right);
    CHECK(timeline.current.toneCurve.brightness == 47 && timeline.current.toneCurve.contrast == -22);
    find<Gtk::SpinButton>(*sat)->set_value(33); drain(); CHECK(mirrorSat->getIntValue() == 33);
    find<Gtk::SpinButton>(*mirrorSat)->set_value(-18); drain(); CHECK(sat->getIntValue() == -18);
    timeline.history.undo(); CHECK(sat->getIntValue() == 33 && mirrorSat->getIntValue() == 33);
    source->setNegativeAutoBrightness(19);
    key(*pad, GDK_KEY_Up);
    CHECK(timeline.current.toneCurve.brightness == 20 && timeline.current.toneCurve.contrast == -22);
    key(*pad, GDK_KEY_Home);
    CHECK(timeline.current.toneCurve.brightness == 0 && timeline.current.toneCurve.contrast == 0);
    CHECK(timeline.current.toneCurve.saturation == 33);
    const auto rows = timeline.history.rows();
    key(*pad, GDK_KEY_Home); CHECK(timeline.history.rows() == rows);
    drag(*pad, 100, -100);
    CHECK(timeline.current.toneCurve.brightness == 100 && timeline.current.toneCurve.contrast == -100);
    const auto atEdge = timeline.history.rows();
    key(*pad, GDK_KEY_Up); CHECK(timeline.history.rows() == atEdge);
    pointer(*pad, GDK_2BUTTON_PRESS, 10, 10);
    CHECK(timeline.current.toneCurve.brightness == 0 && timeline.current.toneCurve.contrast == 0);

    // Leaving the point in place must not create edits or round off-center hits.
    const double cx = pad->get_allocated_width() / 2., cy = pad->get_allocated_height() / 2.;
    const auto beforeClick = timeline.history.rows();
    pointer(*pad, GDK_BUTTON_PRESS, cx + 3, cy + 2);
    pointer(*pad, GDK_BUTTON_RELEASE, cx + 3, cy + 2);
    drain(); CHECK(timeline.history.rows() == beforeClick);

    // Shift stays on the first axis even when a later movement is more diagonal.
    pointer(*pad, GDK_BUTTON_PRESS, cx, cy, GDK_SHIFT_MASK);
    pointer(*pad, GDK_MOTION_NOTIFY, cx + 30, cy + 10, GDK_SHIFT_MASK);
    pointer(*pad, GDK_MOTION_NOTIFY, cx + 45, cy - 55, GDK_SHIFT_MASK);
    pointer(*pad, GDK_BUTTON_RELEASE, cx + 45, cy - 55, GDK_SHIFT_MASK);
    drain();
    CHECK(timeline.current.toneCurve.brightness == 0 && timeline.current.toneCurve.contrast > 0);
    key(*pad, GDK_KEY_Home);

    // Pick up Shift mid-drag without changing the horizontal value.
    pointer(*pad, GDK_BUTTON_PRESS, cx, cy);
    pointer(*pad, GDK_MOTION_NOTIFY, cx + 25, cy - 10);
    drain(80);
    const int freeContrast = timeline.current.toneCurve.contrast;
    const int freeBrightness = timeline.current.toneCurve.brightness;
    pointer(*pad, GDK_MOTION_NOTIFY, cx + 28, cy - 40, GDK_SHIFT_MASK);
    drain(80);
    CHECK(timeline.current.toneCurve.contrast == freeContrast);
    CHECK(timeline.current.toneCurve.brightness > freeBrightness);
    pointer(*pad, GDK_BUTTON_RELEASE, cx + 28, cy - 40);
    drain();
    CHECK(timeline.current.toneCurve.contrast == freeContrast);
    CHECK(!pad->isDragging());
    key(*pad, GDK_KEY_Home);

    // A profile/photo change cancels pending GUI notifications from the old drag.
    pointer(*pad, GDK_BUTTON_PRESS, 30, 30);
    ProcParams loaded;
    loaded.toneCurve.brightness = -17; loaded.toneCurve.contrast = 28; loaded.toneCurve.saturation = 41;
    source->read(&loaded); panel->read(&loaded);
    const int commits = timeline.commits, previews = timeline.previews;
    drain(); CHECK(timeline.commits == commits && timeline.previews == previews);
    CHECK((source->getPrintTone() == std::array<int, 3>{{-17, 28, 41}}));
    CHECK(mirrorSat->getIntValue() == 41);
    ProcParams saved;
    panel->write(&saved); source->write(&saved);
    CHECK(saved.toneCurve.brightness == -17 && saved.toneCurve.contrast == 28);
    CHECK(saved.save(argv[2]) == 0);
    ProcParams restored; CHECK(restored.load(argv[2]) == 0);
    CHECK(restored.toneCurve.brightness == -17 && restored.toneCurve.contrast == 28 && restored.toneCurve.saturation == 41);
    source->write(&saved); panel->write(&saved);
    CHECK(saved.toneCurve.brightness == -17 && saved.toneCurve.contrast == 28);

    // Native auto exposure also moves the point, including its async callback.
    auto automatic = toggle(*source, M("TP_EXPOSURE_AUTOLEVELS")); CHECK(automatic);
    automatic->set_active(true); CHECK(!pad->is_sensitive());
    source->autoExpChanged(.5, 14, -12, 0, 0, 0, false); drain();
    CHECK((source->getPrintTone() == std::array<int, 3>{{14, -12, 41}}));
    CHECK(pad->is_sensitive());
    key(*pad, GDK_KEY_Right);
    CHECK(timeline.current.toneCurve.brightness == 14 && timeline.current.toneCurve.contrast == -11);
    CHECK(!timeline.current.toneCurve.autoexp);
    source->neutral_pressed();
    key(*pad, GDK_KEY_Up);
    CHECK(timeline.current.toneCurve.brightness == 1 && timeline.current.toneCurve.contrast == 0);

    // The view introduces no separate PP3 block or batch edited flags.
    {
        ::ToneCurve batchSource;
        PrintTone batchView(batchSource);
        batchSource.setBatchMode(true);
        ParamsEdited edited(false);
        ProcParams params;
        batchSource.read(&params, &edited);
        batchSource.setPrintTone(22, -9, true);
        batchSource.setPrintSaturation(13);
        batchView.write(&params, &edited);
        batchSource.write(&params, &edited);
        CHECK(params.toneCurve.brightness == 22 && params.toneCurve.contrast == -9 && params.toneCurve.saturation == 13);
        CHECK(edited.toneCurve.brightness && edited.toneCurve.contrast && edited.toneCurve.saturation);
    }

    // Disabling histogram matching while a result is queued must not replace
    // the linear first curve, the second curve, or the remaining manual edits.
    {
        ::ToneCurve callbackSource;
        ProcParams matching;
        matching.toneCurve.histmatching = true;
        callbackSource.read(&matching);
        const std::vector<double> matched{DCT_Spline, 0., 0., .4, .6, 1., 1.};
        callbackSource.autoMatchedToneCurveChanged(ToneCurveMode::FILMLIKE, matched);
        auto cancelled = matching;
        cancelled.toneCurve.histmatching = false;
        cancelled.toneCurve.fromHistMatching = false;
        cancelled.toneCurve.curve = {DCT_Linear};
        cancelled.toneCurve.curve2 = {DCT_Spline, 0., 0., .5, .4, 1., 1.};
        cancelled.toneCurve.brightness = 17;
        cancelled.toneCurve.contrast = 23;
        callbackSource.read(&cancelled); drain();
        ProcParams applied; callbackSource.write(&applied);
        CHECK(applied.toneCurve.curve == cancelled.toneCurve.curve);
        CHECK(applied.toneCurve.curve2 == cancelled.toneCurve.curve2);
        CHECK(!applied.toneCurve.fromHistMatching);
        CHECK(applied.toneCurve.brightness == 17 && applied.toneCurve.contrast == 23);
        callbackSource.read(&matching);
        callbackSource.autoMatchedToneCurveChanged(ToneCurveMode::FILMLIKE, matched);
        drain(); callbackSource.write(&applied);
        CHECK(applied.toneCurve.curve == matched && applied.toneCurve.fromHistMatching);
    }

    // Reparenting through Favorites keeps the same controls and bindings.
    const auto parent = panel->getExpander()->get_parent();
    coordinator.updateToolLocations({"printtone"}, false);
    coordinator.toolPanelNotebook->set_current_page(0); drain();
    CHECK(panel->getExpander()->get_parent() != parent);
    coordinator.updateToolLocations({}, false);
    GdkEventKey shortcut{}; shortcut.state = GDK_MOD1_MASK; shortcut.keyval = GDK_KEY_n;
    CHECK(coordinator.handleShortcutKey(&shortcut)); drain();
    CHECK(panel->getExpander()->get_parent() == parent && pad->get_mapped());
    if (const auto screenshot = g_getenv("RT_PRINT_TONE_SCREENSHOT")) {
        source->read(&loaded); panel->read(&loaded); drain();
        Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height())->save(screenshot, "png");
    }
    std::cout << "PASS: bidirectional tone controls, drag history, profiles, auto brightness, tab and favorites\n";
    window.remove();
}
