/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <iostream>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/tools/pointcurves.h"
#include "rtgui/widgets/curves/pointcurveeditor.h"
#include "rtgui/paramsedited.h"
#include "rtgui/history.h"
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
struct Listener : ToolPanelListener {
    int edits = 0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&, const Glib::ustring&) override { ++edits; }
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};
struct TestHistory : History {
    TestHistory() : History(false) {}
    size_t rows() const { return historyModel->children().size(); }
    Glib::ustring lastValue() const { return historyModel->children()[rows()-1][historyColumns.value]; }
};
// Use the same history/selection path as Cmd+Z and Redo in the editor.
struct Timeline : ToolPanelListener, ProfileChangeListener {
    PointCurves& panel;
    TestHistory history;
    rtengine::procparams::ProcParams current;
    Timeline(PointCurves& p) : panel(p) {
        current.pointCurves.enabled = true;
        panel.read(&current); panel.setListener(this); history.setProfileChangeListener(this);
        history.procParamsChanged(&current, rtengine::EvPhotoLoaded, "test image");
    }
    ~Timeline() override { panel.setListener(nullptr); }
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
    void setDefaults(const rtengine::procparams::ProcParams*) override {}
    void panelChanged(const rtengine::ProcEvent& event, const Glib::ustring& text) override {
        panel.write(&current); history.procParamsChanged(&current, event, text);
    }
    void profileChange(const rtengine::procparams::PartialProfile* profile,
                       const rtengine::ProcEvent&, const Glib::ustring&,
                       const ParamsEdited*, bool) override {
        current = *profile->pparams; panel.read(&current);
    }
};
template<class T> T* find(Gtk::Container& parent, const Glib::ustring& label = "") {
    for (auto child : parent.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) {
            if (label.empty()) return result;
            if (auto button = dynamic_cast<Gtk::Button*>(result)) if (button->get_label() == label) return result;
        }
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*group, label)) return result;
    }
    return nullptr;
}
void drain() { for (int i = 0; i < 60; ++i) { while (Gtk::Main::events_pending()) Gtk::Main::iteration(false); g_usleep(1000); } }
void button(Gtk::Widget& widget, GdkEventType type, double x, double y, unsigned which = 1) {
    GdkEventButton e{}; e.type = type; e.button = which; e.x = x; e.y = y;
    e.window = widget.get_window()->gobj(); gboolean handled = false;
    g_signal_emit_by_name(widget.gobj(), type == GDK_BUTTON_RELEASE ? "button-release-event" : "button-press-event", &e, &handled);
}
int main(int argc, char** argv) {
    CHECK(argc == 3); Gtk::Main gtk(argc, argv); App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    auto css = Gtk::CssProvider::create();
    const char* theme = std::getenv("RT_TEST_THEME");
    css->load_from_path(theme ? theme : Glib::build_filename(argv[1], "themes", "RawTherapee.css"));
    Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    PointCurves panel; Listener listener; panel.setListener(&listener);
    Gtk::Window window; window.add(*panel.getExpander()); panel.setExpanded(true);
    window.set_default_size(360, 450); window.show_all(); drain();
    auto graph = find<PointCurveEditor>(panel); CHECK(graph);
    const double pad = RTScalable::scalePixelSize(18);
    const double w = graph->get_allocated_width() - pad * 2., h = graph->get_allocated_height() - pad * 2.;
    auto click = [&](double x, double y) {
        button(*graph, GDK_BUTTON_PRESS, pad + x * w, pad + (1. - y) * h);
        button(*graph, GDK_BUTTON_RELEASE, pad + x * w, pad + (1. - y) * h);
    };
    auto doubleClick = [&](double x, double y) {
        click(x, y); button(*graph, GDK_BUTTON_PRESS, pad + x * w, pad + (1. - y) * h);
        button(*graph, GDK_2BUTTON_PRESS, pad + x * w, pad + (1. - y) * h);
        button(*graph, GDK_BUTTON_RELEASE, pad + x * w, pad + (1. - y) * h);
    };
    rtengine::procparams::ProcParams pp, result; panel.read(&pp);
    CHECK(!rtengine::PointCurveLUT(pp.pointCurves).active());
    click(.5, .7); panel.write(&result);
    CHECK(result.pointCurves.enabled && result.pointCurves.curves[0].size() == 7 && listener.edits == 1);
    CHECK(std::abs(result.pointCurves.curves[0][4] - .7) < 1e-9);
    const auto master = result.pointCurves.curves[0];
    auto red = find<Gtk::ToggleButton>(panel, "R"); auto green = find<Gtk::ToggleButton>(panel, "G");
    auto rgb = find<Gtk::ToggleButton>(panel, "RGB"); CHECK(red && green && rgb);
    red->clicked(); click(.25, .1); panel.write(&result);
    CHECK(result.pointCurves.curves[0] == master && result.pointCurves.curves[1].size() == 7);
    CHECK(result.pointCurves.curves[2] == pp.pointCurves.curves[2]);
    rtengine::PointCurveLUT lut(result.pointCurves);
    CHECK(lut.active() && lut.apply(0, 16000.f) < lut.apply(1, 16000.f));
    CHECK(lut.apply(1, 16000.f) > 16000.f);
    CHECK(lut.apply(0, -100.f) == -100.f && lut.apply(0, 70000.f) == 70000.f);
    doubleClick(.25, .1); panel.write(&result);
    CHECK(std::abs(result.pointCurves.curves[1][4] - .25) < 1e-9);
    CHECK(result.pointCurves.curves[0] == master);
    CHECK(result.save(argv[2]) == 0);
    rtengine::procparams::ProcParams reopened; CHECK(reopened.load(argv[2]) == 0);
    CHECK(result.pointCurves == reopened.pointCurves);
    ParamsEdited partial(false); partial.pointCurves = true;
    partial.combine(pp, result, true); CHECK(pp.pointCurves == result.pointCurves);
    panel.read(&reopened); red->clicked();
    button(*graph, GDK_BUTTON_PRESS, pad + .25 * w, pad + .75 * h, 3);
    panel.write(&result); CHECK(result.pointCurves.curves[1].size() == 5);
    rgb->clicked();
    // Real drag clamps points between neighbours and updates the pixel mapping.
    button(*graph, GDK_BUTTON_PRESS, pad + .5 * w, pad + .3 * h);
    GdkEventMotion motion{}; motion.type = GDK_MOTION_NOTIFY; motion.x = pad + w * 2.; motion.y = pad + h * 2.;
    motion.window = graph->get_window()->gobj(); gboolean handled;
    g_signal_emit_by_name(graph->gobj(), "motion-notify-event", &motion, &handled);
    button(*graph, GDK_BUTTON_RELEASE, motion.x, motion.y); panel.write(&result);
    CHECK(result.pointCurves.curves[0][3] < 1. && result.pointCurves.curves[0][4] == 0.);
    auto resetAll = find<Gtk::Button>(panel, M("TP_POINTCURVES_RESET_ALL")); CHECK(resetAll); resetAll->clicked();
    panel.write(&result); CHECK(result.pointCurves.curves == rtengine::procparams::PointCurvesParams().curves);
    CHECK(!rtengine::PointCurveLUT(result.pointCurves).active());
    CHECK(rtengine::safePointCurve({1., 0., 0., .2, .3, .2, .5, 1., 1.}) == result.pointCurves.curves[0]);
    CHECK(rtengine::safePointCurve({1., 0., 0., 1., NAN}) == result.pointCurves.curves[0]);
    CHECK(rtengine::safePointCurve({}) == result.pointCurves.curves[0]);
    {
        TestHistory escaped;
        escaped.procParamsChanged(&result, rtengine::EvPhotoLoaded, "Foto <1> & luz");
        CHECK(escaped.lastValue() == "Foto &lt;1&gt; &amp; luz");
        GdkEvent gesture{}; gesture.type = GDK_BUTTON_PRESS; gesture.button.button = 1;
        const auto id = HistoryGesture::forEvent(gesture);
        const HistoryGesture::Scope scope(id);
        result.toneCurve.brightness = 1;
        escaped.procParamsChanged(&result, rtengine::EvBrightness, "Más <brillo> & color");
        CHECK(escaped.lastValue() == "Más &lt;brillo&gt; &amp; color");
        result.toneCurve.brightness = 2;
        escaped.procParamsChanged(&result, rtengine::EvBrightness, "Menos <brillo> & color");
        CHECK(escaped.rows() == 2 && escaped.lastValue() == "Menos &lt;brillo&gt; &amp; color");
        gesture.type = GDK_BUTTON_RELEASE; HistoryGesture::forEvent(gesture);
    }
    {
        Timeline timeline(panel);
        const auto initial = timeline.current.pointCurves;
        click(.25, .2); const auto first = timeline.current.pointCurves;
        click(.7, .8); const auto second = timeline.current.pointCurves;
        CHECK(timeline.history.rows() == 3);
        timeline.history.undo(); CHECK(timeline.current.pointCurves == first);
        timeline.history.undo(); CHECK(timeline.current.pointCurves == initial);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == first);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == second);
        // Many preview deliveries during one drag still create just one step.
        button(*graph, GDK_BUTTON_PRESS, pad + .7 * w, pad + .2 * h);
        for (double y : {.75, .7, .65}) {
            motion.x = pad + .7 * w; motion.y = pad + (1. - y) * h;
            g_signal_emit_by_name(graph->gobj(), "motion-notify-event", &motion, &handled);
            drain();
        }
        CHECK(timeline.history.rows() == 3);
        button(*graph, GDK_BUTTON_RELEASE, motion.x, motion.y);
        const auto dragged = timeline.current.pointCurves;
        CHECK(timeline.history.rows() == 4 && dragged != second);
        timeline.history.undo(); CHECK(timeline.current.pointCurves == second);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == dragged);
        // A new edit after Undo preserves the previous step and removes Redo.
        timeline.history.undo(); click(.5, .6);
        const auto branch = timeline.current.pointCurves;
        CHECK(timeline.history.rows() == 4);
        timeline.history.undo(); CHECK(timeline.current.pointCurves == second);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == branch);
        red->clicked(); click(.4, .6);
        const auto redEdit = timeline.current.pointCurves;
        timeline.history.undo(); CHECK(timeline.current.pointCurves == branch);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == redEdit);
        const auto redRows = timeline.history.rows();
        click(.4, .6); CHECK(timeline.history.rows() == redRows);
        // Escape restores the preview and creates no phantom undo step.
        button(*graph, GDK_BUTTON_PRESS, pad + .4 * w, pad + .4 * h);
        motion.x = pad + .4 * w; motion.y = pad + .3 * h;
        g_signal_emit_by_name(graph->gobj(), "motion-notify-event", &motion, &handled); drain();
        GdkEventKey key{}; key.type = GDK_KEY_PRESS; key.keyval = GDK_KEY_Escape;
        g_signal_emit_by_name(graph->gobj(), "key-press-event", &key, &handled);
        CHECK(timeline.history.rows() == redRows && timeline.current.pointCurves == redEdit);
        click(.4, .6); key.keyval = GDK_KEY_Up;
        g_signal_emit_by_name(graph->gobj(), "key-press-event", &key, &handled);
        const auto firstKey = timeline.current.pointCurves;
        g_signal_emit_by_name(graph->gobj(), "key-press-event", &key, &handled);
        const auto secondKey = timeline.current.pointCurves;
        CHECK(secondKey != firstKey && timeline.history.rows() == redRows + 2);
        timeline.history.undo(); CHECK(timeline.current.pointCurves == firstKey);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == secondKey);
        doubleClick(.4, .6 + 2. / 255.);
        const auto resetPoint = timeline.current.pointCurves;
        timeline.history.undo(); CHECK(timeline.current.pointCurves == secondKey);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == resetPoint);
        button(*graph, GDK_BUTTON_PRESS, pad + .4 * w, pad + .6 * h, 3);
        const auto deleted = timeline.current.pointCurves;
        timeline.history.undo(); CHECK(timeline.current.pointCurves == resetPoint);
        timeline.history.redo(); CHECK(timeline.current.pointCurves == deleted);
        resetAll->clicked();
        timeline.history.undo(); CHECK(timeline.current.pointCurves == deleted);
        timeline.history.redo(); CHECK(timeline.current.pointCurves.curves == initial.curves);
    }
    panel.setListener(&listener);
    if (std::getenv("RT_TEST_SCREENSHOT")) {
        panel.read(&reopened); rgb->clicked(); drain();
        auto image = Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height());
        image->save(std::string(argv[2]) + ".png", "png");
    }
    std::cout << "PASS: point editing, channels, double-click reset, limits, LUTs, PP3, real History undo/redo per gesture, branching, cancellation, keyboard, deletion and reset\n";
}
