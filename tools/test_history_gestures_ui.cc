/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/history.h"
#include "rtgui/eventmapper.h"
#include "rtgui/tools/hsvequalizer.h"
#include "rtgui/tools/chmixer.h"
#include "rtgui/tools/rgbcurves.h"
#include "rtgui/tools/sharpening.h"
#include "rtgui/widgets/basic/thresholdadjuster.h"
#include "rtgui/widgets/curves/mydiagonalcurve.h"
#include "rtengine/color.h"
#include "rtengine/colormixerspace.h"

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

struct TestHistory : History {
    TestHistory() : History(false) {}
    size_t rows() const { return historyModel->children().size(); }
};

template<class T> struct Timeline : ToolPanelListener, ProfileChangeListener {
    T& panel;
    ProcParams current;
    TestHistory history;
    Timeline(T& p, ProcParams initial) : panel(p), current(initial) {
        panel.read(&current); panel.write(&current); panel.setListener(this);
        history.setProfileChangeListener(this);
        history.procParamsChanged(&current, EvPhotoLoaded, "test image");
    }
    ~Timeline() override { panel.setListener(nullptr); }
    void refreshPreview(const ProcEvent&) override {}
    void setTweakOperator(TweakOperator*) override {}
    void unsetTweakOperator(TweakOperator*) override {}
    void setDefaults(const ProcParams*) override {}
    void panelChanged(const ProcEvent& event, const Glib::ustring& text) override {
        panel.write(&current); history.procParamsChanged(&current, event, text);
    }
    void profileChange(const PartialProfile* profile, const ProcEvent&, const Glib::ustring&,
                       const ParamsEdited*, bool) override {
        current = *profile->pparams; panel.read(&current);
    }
};

template<class T> T* find(Gtk::Container& parent)
{
    for (auto child : parent.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) return result;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*group)) return result;
    }
    return nullptr;
}

void sliders(Gtk::Container& parent, std::vector<Adjuster*>& result)
{
    for (auto child : parent.get_children()) {
        if (auto slider = dynamic_cast<Adjuster*>(child)) result.push_back(slider);
        else if (auto group = dynamic_cast<Gtk::Container*>(child)) sliders(*group, result);
    }
}

// Reproduce GTK input dispatch around actual widget signals, including the
// interaction identity installed by History in the running application.
void input(GdkEventType type, const std::function<void()>& action)
{
    GdkEvent event{}; event.type = type; event.button.button = 1;
    const HistoryGesture::Scope scope(HistoryGesture::forEvent(event)); action();
}

void button(Gtk::Widget& widget, bool press)
{
    GdkEvent event{}; event.type = press ? GDK_BUTTON_PRESS : GDK_BUTTON_RELEASE;
    event.button.button = 1; event.button.window = widget.get_window()->gobj();
    int start = 0, end = 0;
    if (auto range = dynamic_cast<Gtk::Range*>(&widget)) gtk_range_get_slider_range(range->gobj(), &start, &end);
    event.button.x = (start + end) / 2.; event.button.y = widget.get_allocated_height() / 2.;
    const HistoryGesture::Scope scope(HistoryGesture::forEvent(event)); gboolean handled;
    g_signal_emit_by_name(widget.gobj(), press ? "button-press-event" : "button-release-event", &event.button, &handled);
}

void drag(Adjuster& control, double from, double to, bool logarithmic = false)
{
    auto scale = find<Gtk::Scale>(control); CHECK(scale);
    CHECK(std::abs(control.getValue() - from) < 1e-6);
    button(*scale, true);
    for (int i = 1; i <= 5; ++i) {
        input(GDK_MOTION_NOTIFY, [&]() {
            const double value = from + (to - from) * i / 5.;
            if (logarithmic) {
                control.setValue(value); // Convert the target to this control's logarithmic position.
                g_signal_emit_by_name(scale->gobj(), "value-changed");
            } else scale->set_value(value);
        });
        drain(70);
    }
    button(*scale, false); drain();
    CHECK(std::abs(control.getValue() - to) < 1e-6);
}

struct Provider : EditDataProvider {
    void getImageSize(int& w, int& h) override { w = 192; h = 96; }
    void getPreviewSize(int& w, int& h) override { getImageSize(w, h); }
    void getPreviewCenterPos(int& x, int& y) override { x = 96; y = 48; }
};

Gtk::ToggleButton* pipette(Gtk::Container& parent)
{
    for (auto child : parent.get_children()) {
        if (auto button = dynamic_cast<Gtk::ToggleButton*>(child)) {
            if (button->get_tooltip_text() == M("TP_COLORMIXER_PICK_HUE")) return button;
        }
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = pipette(*group)) return result;
    }
    return nullptr;
}

void mixer()
{
    HSVEqualizer panel; ProcParams initial; initial.hsvequalizer.enabled = true;
    Provider provider; panel.setEditProvider(&provider);
    Timeline<HSVEqualizer> timeline(panel, initial);
    Gtk::Window window; window.add(*panel.getExpander()); panel.setExpanded(true); window.show_all(); drain();
    std::vector<Adjuster*> controls; sliders(panel, controls); CHECK(controls.size() >= 3);
    auto select = find<MyComboBoxText>(panel); CHECK(select);
    const auto original = timeline.current.hsvequalizer;
    drag(*controls[0], 0., 10.); const auto first = timeline.current.hsvequalizer;
    CHECK(timeline.history.rows() == 2 && first != original);
    drag(*controls[0], 10., 25.); const auto second = timeline.current.hsvequalizer;
    CHECK(timeline.history.rows() == 3 && second != first);
    timeline.history.undo(); CHECK(timeline.current.hsvequalizer == first);
    timeline.history.redo(); CHECK(timeline.current.hsvequalizer == second);
    drag(*controls[1], 0., 30.); const auto saturation = timeline.current.hsvequalizer;
    timeline.history.undo(); CHECK(timeline.current.hsvequalizer == second);
    timeline.history.redo(); CHECK(timeline.current.hsvequalizer == saturation);
    select->set_active(5); drain(); // Blue, followed by its luminance slider.
    drag(*controls[2], 0., -20.); const auto blue = timeline.current.hsvequalizer;
    timeline.history.undo(); CHECK(timeline.current.hsvequalizer == saturation);
    timeline.history.redo(); CHECK(timeline.current.hsvequalizer == blue);
    timeline.history.undo(); select->set_active(5); drain();
    drag(*controls[2], 0., -10.); const auto branch = timeline.current.hsvequalizer;
    timeline.history.redo(); CHECK(timeline.current.hsvequalizer == branch);
    timeline.history.undo(); CHECK(timeline.current.hsvequalizer == saturation);
    timeline.history.redo(); CHECK(timeline.current.hsvequalizer == branch);

    float r, g, b; Color::hsv2rgb(0.35f, .8f, .6f, r, g, b);
    ColorMixerSpace(xyz_sRGB, sRGB_xyz).toWorking(r, g, b);
    auto pick = pipette(panel); CHECK(pick);
    const auto targeted = [&](int distance) {
        pick->set_active(true); provider.setObject(1);
        provider.setPipetteVal1(r); provider.setPipetteVal2(g); provider.setPipetteVal3(b);
        provider.deltaScreen.set(0, 0);
        input(GDK_BUTTON_PRESS, [&]() { CHECK(panel.button1Pressed(0)); });
        for (int i = 1; i <= 5; ++i) {
            input(GDK_MOTION_NOTIFY, [&]() { provider.deltaScreen.y = distance * i / 5; panel.drag1(0); });
            drain(70);
        }
        input(GDK_BUTTON_RELEASE, [&]() { panel.button1Released(); }); drain();
    };
    const auto rows = timeline.history.rows();
    targeted(-20); const auto pick1 = timeline.current.hsvequalizer;
    CHECK(timeline.history.rows() == rows + 1 && pick1 != branch);
    targeted(-30); const auto pick2 = timeline.current.hsvequalizer;
    CHECK(timeline.history.rows() == rows + 2 && pick2 != pick1);
    timeline.history.undo(); CHECK(timeline.current.hsvequalizer == pick1);
    timeline.history.undo(); CHECK(timeline.current.hsvequalizer == branch);
    timeline.history.redo(); CHECK(timeline.current.hsvequalizer == pick1);
    timeline.history.redo(); CHECK(timeline.current.hsvequalizer == pick2);
    std::cout << "PASS: Color Mixer hue/saturation/luminance, repeated drags, photo pipettes and branching\n";
}

void channelMixer()
{
    ChMixer panel; ProcParams initial; initial.chmixer.enabled = true;
    Timeline<ChMixer> timeline(panel, initial);
    Gtk::Window window; window.add(*panel.getExpander()); panel.setExpanded(true); window.show_all(); drain();
    std::vector<Adjuster*> controls; sliders(panel, controls); CHECK(controls.size() == 9);
    const auto original = timeline.current.chmixer;
    const auto initialValue = controls[0]->getValue();
    drag(*controls[0], initialValue, initialValue + 10., true); const auto first = timeline.current.chmixer;
    drag(*controls[1], controls[1]->getValue(), controls[1]->getValue() + 20., true); const auto second = timeline.current.chmixer;
    CHECK(timeline.history.rows() == 3 && first != original && second != first);
    timeline.history.undo(); CHECK(timeline.current.chmixer == first);
    auto scale = find<Gtk::Scale>(*controls[0]); CHECK(scale);
    button(*scale, true); button(*scale, false); drain();
    CHECK(timeline.history.rows() == 3); // Clicking an unchanged control must preserve Redo.
    timeline.history.redo(); CHECK(timeline.current.chmixer == second);
    timeline.history.undo(); CHECK(timeline.current.chmixer == first);
    timeline.history.undo(); CHECK(timeline.current.chmixer == original);
    timeline.history.redo(); CHECK(timeline.current.chmixer == first);
    timeline.history.redo(); CHECK(timeline.current.chmixer == second);
    std::cout << "PASS: native Channel Mixer shared-event controls\n";
}

void nativeCurves()
{
    RGBCurves panel; ProcParams initial; initial.rgbCurves.enabled = true;
    initial.rgbCurves.rcurve = {DCT_Spline, 0., 0., .5, .55, 1., 1.};
    Timeline<RGBCurves> timeline(panel, initial);
    Gtk::Window window; window.add(*panel.getExpander()); panel.setExpanded(true);
    panel.autoOpenCurve(); window.show_all(); drain();
    auto graph = find<MyDiagonalCurve>(panel); CHECK(graph && graph->get_visible());
    const double x0 = RADIUS + CBAR_WIDTH + 2. + CBAR_MARGIN;
    const double w = graph->get_allocated_width() - x0 - RADIUS;
    const auto event = [&](GdkEventType type, double y) {
        GdkEvent e{}; e.type = type; e.button.button = 1;
        e.button.window = graph->get_window()->gobj(); e.button.x = x0 + .5 * w;
        e.button.y = RADIUS + (1. - y) * w;
        if (type == GDK_MOTION_NOTIFY) { e.motion.is_hint = 0; e.motion.state = GDK_BUTTON1_MASK; }
        const HistoryGesture::Scope scope(HistoryGesture::forEvent(e));
        gboolean handled; g_signal_emit_by_name(graph->gobj(), "event", &e, &handled);
    };
    const auto move = [&](double from, double to) {
        event(GDK_BUTTON_PRESS, from);
        for (int i = 1; i <= 5; ++i) { event(GDK_MOTION_NOTIFY, from + (to - from) * i / 5.); drain(30); }
        event(GDK_BUTTON_RELEASE, to); drain();
    };
    const auto original = timeline.current.rgbCurves;
    move(.55, .65); const auto first = timeline.current.rgbCurves;
    CHECK(timeline.history.rows() == 2 && first != original);
    move(.65, .75); const auto second = timeline.current.rgbCurves;
    CHECK(timeline.history.rows() == 3 && second != first);
    timeline.history.undo(); CHECK(timeline.current.rgbCurves == first);
    timeline.history.undo(); CHECK(timeline.current.rgbCurves == original);
    timeline.history.redo(); CHECK(timeline.current.rgbCurves == first);
    timeline.history.redo(); CHECK(timeline.current.rgbCurves == second);
    std::cout << "PASS: native RGB curve consecutive point drags\n";
}

void thresholds()
{
    Sharpening panel; ProcParams initial; initial.sharpening.enabled = true;
    Timeline<Sharpening> timeline(panel, initial);
    Gtk::Window window; window.add(*panel.getExpander()); panel.setExpanded(true); window.show_all(); drain();
    auto control = find<ThresholdAdjuster>(panel); CHECK(control);
    const auto move = [&](int offset) {
        input(GDK_BUTTON_PRESS, []() {});
        for (int i = 1; i <= 4; ++i) {
            input(GDK_MOTION_NOTIFY, [&]() { control->setValue(20 + offset * i, 80 + offset * i, 2000, 1200); control->selectorChanged(); });
            drain(120);
        }
        input(GDK_BUTTON_RELEASE, []() {}); drain(1200);
    };
    move(10); const auto first = timeline.current.sharpening;
    CHECK(timeline.history.rows() == 2);
    move(20); const auto second = timeline.current.sharpening;
    CHECK(timeline.history.rows() == 3 && second != first);
    timeline.history.undo(); CHECK(timeline.current.sharpening == first);
    timeline.history.redo(); CHECK(timeline.current.sharpening == second);
    std::cout << "PASS: sharpening threshold delayed notifications\n";
}

void identities()
{
    TestHistory history; ProcParams pp;
    history.procParamsChanged(&pp, EvPhotoLoaded, "loaded");
    const auto change = [&](int value) { pp.toneCurve.brightness = value; history.procParamsChanged(&pp, EvBrightness, "brightness"); };
    input(GDK_BUTTON_PRESS, [&]() { change(1); });
    input(GDK_MOTION_NOTIFY, [&]() { change(2); });
    input(GDK_BUTTON_RELEASE, [&]() { change(3); });
    CHECK(history.rows() == 2);
    input(GDK_BUTTON_PRESS, [&]() { change(4); }); input(GDK_BUTTON_RELEASE, []() {});
    CHECK(history.rows() == 3);
    change(4); CHECK(history.rows() == 3); // An unchanged release adds nothing.
    GdkEvent wheel{}; wheel.type = GDK_SCROLL; wheel.scroll.direction = GDK_SCROLL_SMOOTH;
    for (int i = 0; i < 10; ++i) {
        const HistoryGesture::Scope scope(HistoryGesture::forEvent(wheel)); change(5 + i);
    }
    CHECK(history.rows() == 4);
    wheel.scroll.is_stop = true; HistoryGesture::forEvent(wheel); wheel.scroll.is_stop = false;
    { const HistoryGesture::Scope scope(HistoryGesture::forEvent(wheel)); change(20); }
    CHECK(history.rows() == 5);
    GdkEvent key{}; key.type = GDK_KEY_PRESS; key.key.keyval = GDK_KEY_Up;
    { const HistoryGesture::Scope scope(HistoryGesture::forEvent(key)); change(21); }
    { const HistoryGesture::Scope scope(HistoryGesture::forEvent(key)); change(22); }
    CHECK(history.rows() == 6); // One held key, including auto-repeat.
    key.type = GDK_KEY_RELEASE; HistoryGesture::forEvent(key);
    key.type = GDK_KEY_PRESS;
    { const HistoryGesture::Scope scope(HistoryGesture::forEvent(key)); change(23); }
    key.type = GDK_KEY_RELEASE; HistoryGesture::forEvent(key);
    CHECK(history.rows() == 7);
    // Both delayed helpers and idle callbacks retain the scheduling identity,
    // including after release and an unrelated click in the interface.
    HistoryGesture::Id expected = 0, delayedId = 0, idleId = 0, connectionId = 0;
    DelayedCall<> delayed([&]() { delayedId = HistoryGesture::current(); }, 20);
    Glib::RefPtr<Gtk::Adjustment> adjustment = Gtk::Adjustment::create(0., 0., 10.);
    DelayedConnection<> connection(20);
    connection.connect(adjustment->signal_value_changed(), [&]() { connectionId = HistoryGesture::current(); });
    IdleRegister idle;
    input(GDK_BUTTON_PRESS, [&]() {
        expected = HistoryGesture::current(); delayed(); adjustment->set_value(1.);
        idle.add([&]() { idleId = HistoryGesture::current(); return false; });
    });
    input(GDK_BUTTON_RELEASE, []() {});
    input(GDK_BUTTON_PRESS, []() {}); input(GDK_BUTTON_RELEASE, []() {}); drain();
    CHECK(expected && expected == delayedId && expected == idleId && expected == connectionId);
    CHECK(!HistoryGesture::current());
    // Auto-conversion completion still replaces its pending first row.
    TestHistory conversion;
    const auto event = ProcEventMapper::getInstance()->newEvent(ALL, "HISTORY_MSG_NEGATIVE_CONVERSION");
    conversion.procParamsChanged(&pp, EvPhotoLoaded, "loaded");
    pp.negativeLevels.hasAuto = false;
    conversion.procParamsChanged(&pp, event, "convert");
    pp.negativeLevels.hasAuto = true;
    conversion.procParamsChanged(&pp, event, "complete"); CHECK(conversion.rows() == 2);
    pp.negativeLevels.hasAuto = false;
    conversion.procParamsChanged(&pp, event, "convert again"); CHECK(conversion.rows() == 3);
    std::cout << "PASS: pointer/scroll boundaries, delayed identity, no-op changes and asynchronous conversion\n";
}

void dispatch()
{
    TestHistory history; // Installs tracking, as in the actual editor.
    Gtk::Window window; Gtk::DrawingArea area;
    area.add_events(Gdk::BUTTON_PRESS_MASK | Gdk::BUTTON_RELEASE_MASK | Gdk::POINTER_MOTION_MASK);
    window.add(area); window.set_default_size(120, 80); window.show_all(); drain();
    std::vector<HistoryGesture::Id> ids;
    area.signal_button_press_event().connect([&](GdkEventButton* e) {
        if (e->send_event) ids.push_back(HistoryGesture::current()); return true;
    });
    area.signal_motion_notify_event().connect([&](GdkEventMotion* e) {
        if (e->send_event) ids.push_back(HistoryGesture::current()); return true;
    });
    area.signal_button_release_event().connect([&](GdkEventButton* e) {
        if (e->send_event) ids.push_back(HistoryGesture::current()); return true;
    });
    const auto queue = [&](GdkEventType type) {
        auto e = gdk_event_new(type);
        e->any.window = GDK_WINDOW(g_object_ref(area.get_window()->gobj())); e->any.send_event = TRUE;
        if (type == GDK_MOTION_NOTIFY) {
            e->motion.x = 20.; e->motion.y = 20.; e->motion.state = GDK_BUTTON1_MASK;
        } else {
            e->button.x = 20.; e->button.y = 20.; e->button.button = 1;
        }
        gdk_event_set_device(e, gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default())));
        gdk_event_put(e); gdk_event_free(e); drain();
    };
    for (int i = 0; i < 2; ++i) {
        queue(GDK_BUTTON_PRESS); queue(GDK_MOTION_NOTIFY); queue(GDK_BUTTON_RELEASE);
    }
    CHECK(ids.size() == 6 && ids[0] && ids[3]);
    CHECK(ids[0] == ids[1] && ids[1] == ids[2]);
    CHECK(ids[3] == ids[4] && ids[4] == ids[5] && ids[0] != ids[3]);
    CHECK(!HistoryGesture::current());
    std::cout << "PASS: real GDK queue and GTK event dispatch\n";
}

int main(int argc, char** argv)
{
    CHECK(argc == 3); Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    dispatch(); identities(); mixer(); channelMixer(); nativeCurves(); thresholds();
}
