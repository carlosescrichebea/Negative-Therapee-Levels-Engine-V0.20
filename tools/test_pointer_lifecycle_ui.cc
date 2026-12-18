/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/pointerinteraction.h"
#include "rtgui/historygesture.h"
#include "rtgui/history.h"
#include "rtgui/widgets/basic/tonepad.h"
#include "rtgui/widgets/basic/adjuster.h"
#include "rtgui/widgets/basic/negativelevelseditor.h"
#include "rtgui/widgets/basic/gradingwheel.h"
#include "rtgui/widgets/basic/lwbutton.h"
#include "rtgui/widgets/curves/pointcurveeditor.h"
#include "rtgui/widgets/curves/mydiagonalcurve.h"
#include "rtgui/tools/rgbcurves.h"

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)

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

void input(Gtk::Widget& widget, GdkEventType type, double x, double y, guint state, bool global = false)
{
    auto event = gdk_event_new(type);
    auto window = widget.get_window()->gobj();
    event->any.window = GDK_WINDOW(g_object_ref(window));
    event->any.send_event = TRUE;
    auto device = gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default()));
    gdk_event_set_device(event, device);
    if (type == GDK_MOTION_NOTIFY) {
        event->motion.x = x; event->motion.y = y; event->motion.state = state;
        event->motion.time = GDK_CURRENT_TIME;
    } else {
        event->button.button = 1; event->button.x = x; event->button.y = y;
        event->button.state = state; event->button.time = GDK_CURRENT_TIME;
    }
    if (global) PointerInteraction::dispatch(event);
    else {
        const HistoryGesture::Scope scope(HistoryGesture::forEvent(*event));
        gtk_widget_event(widget.gobj(), event);
    }
    gdk_event_free(event);
}
void focusOut(Gtk::Window& window)
{
    auto event = gdk_event_new(GDK_FOCUS_CHANGE);
    event->focus_change.window = GDK_WINDOW(g_object_ref(window.get_window()->gobj()));
    event->focus_change.in = FALSE;
    gdk_event_set_device(event, gdk_seat_get_keyboard(gdk_display_get_default_seat(gdk_display_get_default())));
    PointerInteraction::dispatch(event);
    gdk_event_free(event);
}
void grabLost(Gtk::Widget& widget)
{
    auto event = gdk_event_new(GDK_GRAB_BROKEN);
    event->grab_broken.window = GDK_WINDOW(g_object_ref(widget.get_window()->gobj()));
    event->grab_broken.implicit = TRUE;
    gdk_event_set_device(event, gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default())));
    PointerInteraction::dispatch(event);
    gdk_event_free(event);
}

struct SliderListener : AdjusterListener {
    int calls = 0;
    void adjusterChanged(Adjuster*, double) override { ++calls; }
};
struct TestHistory : History {
    TestHistory() : History(false) {}
    size_t rows() const { return historyModel->children().size(); }
};
struct CanvasButton : Gtk::DrawingArea, LWButtonListener {
    LWButton button{nullptr, 1, nullptr};
    int actions = 0;
    CanvasButton() {
        button.setPosition(20, 20); button.setButtonListener(this);
        add_events(Gdk::BUTTON_PRESS_MASK | Gdk::BUTTON_RELEASE_MASK);
        set_size_request(100, 100);
    }
    bool on_button_press_event(GdkEventButton* e) override { return button.pressNotify(e->x, e->y); }
    bool on_button_release_event(GdkEventButton* e) override { return button.releaseNotify(e->x, e->y); }
    void buttonPressed(LWButton*, int, void*) override { ++actions; }
    void redrawNeeded(LWButton*) override {}
};

int main(int argc, char** argv)
{
    CHECK(argc == 3); Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    PointerInteraction::install();
    Gtk::Window window, other;
    window.set_default_size(360, 300); other.set_default_size(120, 120);
    Gtk::Box box(Gtk::ORIENTATION_VERTICAL);
    TonePad tone, color; color.setColorMode();
    box.pack_start(tone); box.pack_start(color);
    window.add(box);
    Gtk::DrawingArea destination; other.add(destination);
    window.show_all(); other.show_all(); window.present(); drain();
    int commits = 0, previews = 0;
    TestHistory history; rtengine::procparams::ProcParams params;
    history.procParamsChanged(&params, rtengine::EvPhotoLoaded, "test image");
    std::array<int, 2> current{{0,0}};
    tone.changed = [&](int v, int h, bool commit) {
        current = {{v,h}}; if (commit) ++commits; else ++previews;
        params.toneCurve.brightness = v; params.toneCurve.contrast = h;
        history.procParamsChanged(&params, rtengine::EvBrightness, commit ? "tone" : "");
    };
    auto start = [&](TonePad& pad) {
        input(pad, GDK_BUTTON_PRESS, pad.get_allocated_width()/2., pad.get_allocated_height()/2., 0);
        input(pad, GDK_MOTION_NOTIFY, pad.get_allocated_width()*.7, pad.get_allocated_height()*.3, GDK_BUTTON1_MASK);
        drain(70); CHECK(pad.isDragging());
    };
    start(tone); CHECK(previews > 0);
    input(destination, GDK_MOTION_NOTIFY, 50, 50, GDK_BUTTON1_MASK, true);
    CHECK(tone.isDragging()); // Leaving the control with the button held is valid.
    // A release sent to another window still closes the original adjustment.
    input(destination, GDK_BUTTON_RELEASE, 30, 30, 0, true); drain();
    CHECK(!tone.isDragging() && commits == 1);
    CHECK(history.rows() == 2);
    const auto stopped = current;
    input(tone, GDK_MOTION_NOTIFY, 30, 30, 0, true); drain();
    CHECK(current == stopped && commits == 1);

    start(tone);
    const auto beforeLoss = current;
    // Missing release: recover before dispatching the first unpressed motion.
    input(tone, GDK_MOTION_NOTIFY, 2, 2, 0, true); drain();
    CHECK(!tone.isDragging() && current == beforeLoss && commits == 2);
    const auto closed = current; const int notified = previews;
    input(tone, GDK_MOTION_NOTIFY, 300, 140, 0, true); drain();
    CHECK(current == closed && previews == notified);

    // Native release is not delivered twice.
    start(tone);
    input(tone, GDK_BUTTON_RELEASE, 200, 60, GDK_BUTTON1_MASK, true); drain();
    CHECK(!tone.isDragging() && commits == 3);

    // Focus loss commits the last selected point and cancels delayed work.
    input(tone, GDK_BUTTON_PRESS, 150, 70, 0);
    input(tone, GDK_MOTION_NOTIFY, 220, 40, GDK_BUTTON1_MASK);
    focusOut(window); drain();
    CHECK(!tone.isDragging() && commits == 4);
    const auto focused = current; const int oldPreviews = previews;
    input(tone, GDK_MOTION_NOTIFY, 10, 10, 0, true); drain();
    CHECK(current == focused && previews == oldPreviews);

    color.changed = [&](int, int, bool commit) { if (commit) ++commits; };
    start(color); grabLost(color); drain();
    CHECK(!color.isDragging() && commits == 5);
    start(color); color.hide(); drain();
    CHECK(!color.isDragging() && commits == 6);
    color.show();
    start(color); window.hide(); drain();
    CHECK(!color.isDragging() && commits == 7);
    window.show_all(); window.present(); drain();
    start(color); color.set_sensitive(false);
    input(destination, GDK_BUTTON_RELEASE, 30, 30, 0, true); drain();
    CHECK(!color.isDragging() && commits == 8);
    color.set_sensitive(true);
    window.remove();

    // GTK ranges use the same release path; their queued Adjuster updates stop.
    Adjuster slider("Test slider", -100., 100., 1., 0.);
    SliderListener listener; slider.setAdjusterListener(&listener);
    window.add(slider); window.show_all(); drain();
    auto scale = find<Gtk::Scale>(slider); CHECK(scale);
    input(*scale, GDK_BUTTON_PRESS, scale->get_allocated_width()/2., scale->get_allocated_height()/2., 0);
    scale->set_value(35.); drain(70);
    focusOut(window); drain();
    const double value = slider.getValue(); const int calls = listener.calls;
    CHECK(std::abs(value) > .1 && calls > 0);
    input(*scale, GDK_MOTION_NOTIFY, 2, 2, 0, true); drain();
    CHECK(slider.getValue() == value && listener.calls == calls);
    // A fresh drag works after cancellation.
    input(*scale, GDK_BUTTON_PRESS, scale->get_allocated_width()/2., scale->get_allocated_height()/2., 0);
    scale->set_value(-25.); drain(70);
    input(destination, GDK_BUTTON_RELEASE, 20, 20, 0, true); drain();
    CHECK(std::abs(slider.getValue() + 25.) < .001);
    window.remove();

    PointCurveEditor curve;
    int curveCommits = 0;
    curve.edited = [&](PointCurveEdit edit) { if (edit == PointCurveEdit::Commit) ++curveCommits; };
    window.add(curve); window.show_all(); drain();
    input(curve, GDK_BUTTON_PRESS, curve.get_allocated_width()*.5, curve.get_allocated_height()*.5, 0);
    input(curve, GDK_MOTION_NOTIFY, curve.get_allocated_width()*.65, curve.get_allocated_height()*.3, GDK_BUTTON1_MASK);
    focusOut(window); drain();
    const auto points = curve.getCurve(); CHECK(curveCommits == 1);
    input(curve, GDK_MOTION_NOTIFY, 25, 25, 0, true); drain();
    CHECK(curve.getCurve() == points && curveCommits == 1);
    window.remove();

    // Legacy curves consume the generic "event" signal and use modal grabs.
    RGBCurves legacyPanel; rtengine::procparams::ProcParams legacyParams;
    legacyParams.rgbCurves.enabled = true;
    legacyParams.rgbCurves.rcurve = {DCT_Spline, 0., 0., .5, .55, 1., 1.};
    legacyPanel.read(&legacyParams);
    window.add(*legacyPanel.getExpander()); legacyPanel.setExpanded(true);
    legacyPanel.autoOpenCurve(); window.show_all(); drain();
    auto legacy = find<MyDiagonalCurve>(legacyPanel); CHECK(legacy);
    const double left = RADIUS + CBAR_WIDTH + 2. + CBAR_MARGIN;
    const double width = legacy->get_allocated_width() - left - RADIUS;
    input(*legacy, GDK_MOTION_NOTIFY, left + width*.5, RADIUS + width*.45, 0, true);
    input(*legacy, GDK_BUTTON_PRESS, left + width*.5, RADIUS + width*.45, 0);
    input(*legacy, GDK_MOTION_NOTIFY, left + width*.6, RADIUS + width*.3, GDK_BUTTON1_MASK);
    focusOut(window); drain();
    const auto legacyPoints = legacy->getPoints();
    input(*legacy, GDK_MOTION_NOTIFY, 30, 30, 0, true); drain();
    CHECK(legacy->getPoints() == legacyPoints);
    CHECK(gtk_grab_get_current() != GTK_WIDGET(legacy->gobj()));
    window.remove();

    NegativeLevelsEditor levels;
    int levelChanges = 0;
    levels.valueChanged = [&](int, double) { ++levelChanges; };
    levels.setValues({{0., 1., 1., 0., 1.}}, -1, false);
    window.add(levels); window.show_all(); drain();
    input(levels, GDK_BUTTON_PRESS, 12, levels.get_allocated_height()-10, 0);
    input(levels, GDK_MOTION_NOTIFY, 60, levels.get_allocated_height()-10, GDK_BUTTON1_MASK);
    input(destination, GDK_BUTTON_RELEASE, 20, 20, 0, true); drain();
    const auto changes = levelChanges; CHECK(changes > 0);
    input(levels, GDK_MOTION_NOTIFY, 130, levels.get_allocated_height()-10, 0, true); drain();
    CHECK(levelChanges == changes);
    window.remove();

    GradingWheel wheel;
    int wheelChanges = 0;
    wheel.changed.connect([&](double, double, double) { ++wheelChanges; });
    window.add(wheel); window.show_all(); drain();
    input(wheel, GDK_BUTTON_PRESS, wheel.get_allocated_width()/2., wheel.get_allocated_height()/2., 0);
    input(wheel, GDK_MOTION_NOTIFY, wheel.get_allocated_width()*.6, wheel.get_allocated_height()*.4, GDK_BUTTON1_MASK);
    focusOut(window); drain();
    const auto wheelStopped = wheelChanges; CHECK(wheelStopped > 0);
    input(wheel, GDK_MOTION_NOTIFY, 80, 80, 0, true); drain();
    CHECK(wheelChanges == wheelStopped);
    window.remove();

    // Normal action buttons must not be activated by synthetic finalization.
    Gtk::Button button("Action"); int clicked = 0;
    button.signal_clicked().connect([&]() { ++clicked; });
    window.add(button); window.show_all(); drain();
    input(button, GDK_BUTTON_PRESS, 20, 20, 0);
    focusOut(window); drain(); CHECK(clicked == 0);
    window.remove();

    CanvasButton canvasButton;
    window.add(canvasButton); window.show_all(); drain();
    input(canvasButton, GDK_BUTTON_PRESS, 21, 21, 0);
    focusOut(window); drain(); CHECK(canvasButton.actions == 0);
    input(canvasButton, GDK_BUTTON_PRESS, 21, 21, 0);
    input(canvasButton, GDK_BUTTON_RELEASE, 21, 21, GDK_BUTTON1_MASK);
    CHECK(canvasButton.actions == 1);
    window.remove();

    // Destroying a live owner leaves no dangling dispatcher callbacks.
    auto temporary = std::unique_ptr<TonePad>(new TonePad());
    window.add(*temporary); window.show_all(); drain(); start(*temporary);
    window.remove(); temporary.reset(); drain();
    focusOut(window); drain();
    std::cout << "PASS: shared releases, outside window, missing button, focus, grabs, hide/destroy, sliders, 2D controls, legacy/point curves, levels and wheel\n";
}
