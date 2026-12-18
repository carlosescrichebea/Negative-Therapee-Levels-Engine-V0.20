/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include "rtgui/options.h"
#include "rtgui/history.h"
#include "rtgui/toolpanelcoord.h"
#include "rtgui/widgets/basic/tonepad.h"
#include "rtengine/improcfun.h"
#include "rtengine/imagefloat.h"

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
using namespace rtengine::procparams;
using Channels = NegativeColorBalance::Channels;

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
bool label(Gtk::Container& parent, const Glib::ustring& text)
{
    for (auto child : parent.get_children()) {
        if (auto value = dynamic_cast<Gtk::Label*>(child)) if (value->get_text() == text) return true;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (label(*group, text)) return true;
    }
    return false;
}
Adjuster* channel(Gtk::Container& parent, const Glib::ustring& text)
{
    for (auto child : parent.get_children()) {
        if (auto value = dynamic_cast<Adjuster*>(child))
            if (value->get_visible() && value->get_style_context()->has_class("negative-levels-channel") && label(*value, text)) return value;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto value = channel(*group, text)) return value;
    }
    return nullptr;
}
Gtk::Button* resetButton(Gtk::Container& parent)
{
    for (auto child : parent.get_children()) {
        if (auto button = dynamic_cast<Gtk::Button*>(child))
            if (button->get_label() == M("TP_PRINTCOLOR_RESET")) return button;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = resetButton(*group)) return result;
    }
    return nullptr;
}
struct Coordinator : ToolPanelCoordinator { using ToolPanelCoordinator::getFoldableToolPanel; };
struct TestHistory : History {
    TestHistory() : History(false) {}
    size_t rows() const { return historyModel->children().size(); }
};
struct Timeline : ToolPanelListener, ProfileChangeListener {
    NegativeLevels& source;
    PrintColor& panel;
    ProcParams current;
    TestHistory history;
    int previews = 0, commits = 0;
    Timeline(NegativeLevels& source, PrintColor& panel) : source(source), panel(panel) {
        current.negativeLevels.enabled = true;
        current.icm.workingProfile = "sRGB";
        source.read(&current); panel.read(&current); source.setListener(this);
        history.setProfileChangeListener(this);
        history.procParamsChanged(&current, rtengine::EvPhotoLoaded, "test image");
    }
    ~Timeline() override { source.setListener(nullptr); }
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
    void setDefaults(const ProcParams*) override {}
    void panelChanged(const rtengine::ProcEvent& event, const Glib::ustring& text) override {
        source.write(&current); panel.write(&current);
        if (text.empty()) ++previews; else ++commits;
        history.procParamsChanged(&current, event, text);
    }
    void profileChange(const PartialProfile* profile, const rtengine::ProcEvent&, const Glib::ustring&,
                       const ParamsEdited*, bool) override {
        current = *profile->pparams; panel.read(&current); source.read(&current);
    }
};
void pointer(TonePad& pad, GdkEventType type, double x, double y)
{
    GdkEvent event{}; event.type = type;
    if (type == GDK_MOTION_NOTIFY) {
        event.motion.window = pad.get_window()->gobj(); event.motion.x = x; event.motion.y = y; event.motion.state = GDK_BUTTON1_MASK;
    } else {
        event.button.window = pad.get_window()->gobj(); event.button.button = 1; event.button.x = x; event.button.y = y;
    }
    const HistoryGesture::Scope scope(HistoryGesture::forEvent(event));
    gboolean handled;
    g_signal_emit_by_name(pad.gobj(), type == GDK_MOTION_NOTIFY ? "motion-notify-event"
        : type == GDK_BUTTON_RELEASE ? "button-release-event" : "button-press-event", &event, &handled);
}
void drag(TonePad& pad, int v, int h)
{
    const double m = RTScalable::scalePixelSize(10);
    const double x = m + (pad.get_allocated_width() - 2. * m) * (h + 100.) / 200.;
    const double y = m + (pad.get_allocated_height() - 2. * m) * (100. - v) / 200.;
    pointer(pad, GDK_BUTTON_PRESS, x, y); drain(70);
    pointer(pad, GDK_MOTION_NOTIFY, x, y); drain(70);
    pointer(pad, GDK_BUTTON_RELEASE, x, y); drain();
}

void dragWithHistogramUpdates(NegativeLevels& source, TonePad& pad, int v, int h)
{
    const double m = RTScalable::scalePixelSize(10);
    const double w = pad.get_allocated_width() - 2. * m;
    const double height = pad.get_allocated_height() - 2. * m;
    const auto start = source.getColorPosition();
    const double cx = m + w * (start[1] + 100.) / 200.;
    const double cy = m + height * (100. - start[0]) / 200.;
    pointer(pad, GDK_BUTTON_PRESS, cx, cy);
    LUTu histogram[3];
    for (auto& channel : histogram) {
        channel(4096); channel.clear(); channel[400] = 100; channel[2000] = 8000; channel[3500] = 100;
    }
    double x = cx, y = cy;
    for (int i = 1; i <= 12; ++i) {
        x = cx + w * (h - start[1]) / 200. * i / 12.;
        y = cy - height * (v - start[0]) / 200. * i / 12.;
        pointer(pad, GDK_MOTION_NOTIFY, x, y);
        // The editor completes older previews while the next mouse position is
        // waiting for its 16-ms update. Deliver the actual histogram callback.
        ProcParams sampling; source.write(&sampling);
        source.updateLevelsHistogram(histogram, sampling.negativeLevels);
        drain(60);
    }
    pointer(pad, GDK_BUTTON_RELEASE, x, y); drain();
}

void math()
{
    std::mt19937 random(17);
    std::uniform_real_distribution<double> unit(0., 1.);
    for (int i = 0; i < 300; ++i) {
        Channels b, g, w;
        for (int c = 0; c < 3; ++c) {
            b[c] = .8 * unit(random); w[c] = b[c] + .0001 + (1. - b[c] - .0001) * unit(random);
            g[c] = std::exp2((unit(random) * 2. - 1.) * std::log2(10.));
        }
        for (int range = 0; range < 3; ++range) {
            const auto f = NegativeColorBalance::frame(range, b, g, w, 0.);
            CHECK(std::abs(f.horizontal) <= 1.000001 && std::abs(f.vertical) <= 1.000001);
            const auto same = NegativeColorBalance::apply(f, f.horizontal, f.vertical);
            for (int c = 0; c < 3; ++c) CHECK(std::abs(same[c] - f.values[c]) < 1e-9);
            for (int x : {-1, 0, 1}) for (int y : {-1, 0, 1}) {
                const auto moved = NegativeColorBalance::apply(f, x, y);
                for (int c = 0; c < 3; ++c) {
                    CHECK(std::isfinite(moved[c]));
                    CHECK(moved[c] >= f.low[c] - 1e-12 && moved[c] <= f.high[c] + 1e-12);
                }
            }
        }
    }
    const Channels b{{.2,.2,.2}}, g{{1.,1.,1.}}, w{{.8,.8,.8}};
    for (int range = 0; range < 3; ++range) {
        const auto f = NegativeColorBalance::frame(range, b, g, w, 0.);
        const auto yellow = NegativeColorBalance::apply(f, -1., 1.);
        const auto blue = NegativeColorBalance::apply(f, 1., -1.);
        const auto green = NegativeColorBalance::apply(f, 1., 1.);
        const auto magenta = NegativeColorBalance::apply(f, -1., -1.);
        CHECK(yellow[0] > yellow[2] && yellow[1] > yellow[2]);
        CHECK(blue[2] > blue[0] && blue[2] > blue[1]);
        CHECK(green[1] > green[0] && green[1] > green[2]);
        CHECK(magenta[0] > magenta[1] && magenta[2] > magenta[1]);
        for (const auto& values : {yellow, blue, green, magenta}) {
            const double common = .2126 * values[0] + .7152 * values[1] + .0722 * values[2];
            CHECK(std::abs(common - f.common) < 1e-10);
        }
    }
}

std::vector<float> pixels(ProcParams p)
{
    rtengine::Imagefloat image(96, 32);
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 96; ++x) {
        image.r(y,x) = 4000.f + x * 550.f;
        image.g(y,x) = 5000.f + x * 510.f;
        image.b(y,x) = 6000.f + x * 470.f;
    }
    rtengine::ImProcFunctions processing(&p, false);
    processing.negativeLevelsProcess(&image);
    std::vector<float> result;
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 96; ++x) {
        result.push_back(image.r(y,x)); result.push_back(image.g(y,x)); result.push_back(image.b(y,x));
    }
    return result;
}

int main(int argc, char** argv)
{
    CHECK(argc == 3); Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    if (const auto theme = g_getenv("RT_PRINT_COLOR_THEME")) {
        auto css = Gtk::CssProvider::create();
        css->load_from_path(Glib::build_filename(argv[1], "themes", std::string(theme) + ".css"));
        Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        langMgr.load("Espanol (Castellano)", {Glib::build_filename(argv[1], "languages", "Espanol (Castellano)"), Glib::build_filename(argv[1], "languages", "default")});
    }
    math();
    auto& options = App::get().mut_options(); options.favorites.clear(); options.cloneFavoriteTools = false;
    Coordinator coordinator;
    using Tool = ToolPanelCoordinator::Tool;
    auto source = dynamic_cast<NegativeLevels*>(coordinator.getFoldableToolPanel(Tool::NEGATIVE_LEVELS));
    auto panel = dynamic_cast<PrintColor*>(coordinator.getFoldableToolPanel(Tool::PRINT_COLOR));
    CHECK(source && panel && coordinator.getToolFromName("printcolor") == Tool::PRINT_COLOR);
    Timeline timeline(*source, *panel);
    Gtk::Window window; window.set_default_size(420, 920); window.add(*coordinator.toolPanelNotebook); window.show_all();
    source->setExpanded(false); panel->setExpanded(true);
    coordinator.getFoldableToolPanel(Tool::PRINT_TONE)->setExpanded(true);
    coordinator.getFoldableToolPanel(Tool::POINT_CURVES)->setExpanded(false);
    drain();
    auto pad = find<TonePad>(*panel); auto range = find<MyComboBoxText>(*panel);
    CHECK(pad && range && pad->get_mapped() && range->get_active_row_number() == 1);
    const ProcParams neutral = timeline.current;
    dragWithHistogramUpdates(*source, *pad, 40, -40);
    CHECK(timeline.previews > 0 && timeline.commits == 1 && timeline.history.rows() == 2);
    CHECK(timeline.current.negativeLevels.black == neutral.negativeLevels.black);
    CHECK(timeline.current.negativeLevels.white == neutral.negativeLevels.white);
    CHECK(timeline.current.negativeLevels.gamma != neutral.negativeLevels.gamma);
    const auto draggedPoint = source->getColorPosition();
    CHECK(std::abs(draggedPoint[0] - 40) <= 5 && std::abs(draggedPoint[1] + 40) <= 5);
    CHECK(timeline.current.toneCurve == neutral.toneCurve);
    const auto first = timeline.current;
    dragWithHistogramUpdates(*source, *pad, -35, 40); CHECK(timeline.history.rows() == 3);
    const auto secondPoint = source->getColorPosition();
    CHECK(std::abs(secondPoint[0] + 35) <= 5 && std::abs(secondPoint[1] - 40) <= 5);
    timeline.history.undo(); CHECK(timeline.current == first);
    timeline.history.redo(); CHECK(timeline.current != first);
    const auto mid = timeline.current.negativeLevels.gamma;
    const auto midPoint = source->getColorPosition();
    range->set_active(0); CHECK(source->getColorRange() == 0);
    drag(*pad, 45, -45);
    CHECK(timeline.current.negativeLevels.gamma == mid);
    CHECK(timeline.current.negativeLevels.white == neutral.negativeLevels.white);
    const auto shadows = timeline.current.negativeLevels.black;
    source->setColorRange(2); CHECK(range->get_active_row_number() == 2);
    drag(*pad, -45, 45);
    CHECK(timeline.current.negativeLevels.black == shadows && timeline.current.negativeLevels.gamma == mid);
    const auto highlights = timeline.current.negativeLevels.white;
    source->setColorRange(1);
    CHECK(source->getColorPosition() == midPoint && timeline.current.negativeLevels.white == highlights);

    auto red = channel(*source, M("TP_RGBCURVES_RED")); CHECK(red);
    const auto beforeManual = source->getColorPosition();
    find<Gtk::SpinButton>(*red)->set_value(1.7); drain();
    CHECK(source->getColorPosition() != beforeManual);
    CHECK(timeline.current.negativeLevels.gamma[0] == 1.7);
    // At neutral, the three RGB levels are equal, keeping other ranges intact.
    pointer(*pad, GDK_2BUTTON_PRESS, 100, 100); drain();
    CHECK(timeline.current.negativeLevels.gamma[0] == timeline.current.negativeLevels.gamma[1]);
    CHECK(timeline.current.negativeLevels.gamma[1] == timeline.current.negativeLevels.gamma[2]);
    CHECK(timeline.current.negativeLevels.black == shadows && timeline.current.negativeLevels.white == highlights);
    CHECK((source->getColorPosition() == std::array<int, 2>{{0,0}}));

    // The GUI is a view: the same native RGB parameters produce identical pixels.
    auto corrected = timeline.current;
    CHECK(pixels(corrected) != pixels(neutral));
    auto native = neutral;
    native.negativeLevels.black = corrected.negativeLevels.black;
    native.negativeLevels.gamma = corrected.negativeLevels.gamma;
    native.negativeLevels.white = corrected.negativeLevels.white;
    CHECK(pixels(native) == pixels(corrected));
    panel->write(&native); CHECK(pixels(native) == pixels(corrected));
    CHECK(corrected.negativeLevels.outputBlack == neutral.negativeLevels.outputBlack);
    CHECK(corrected.negativeLevels.outputWhite == neutral.negativeLevels.outputWhite);
    CHECK(corrected.toneCurve.brightness == neutral.toneCurve.brightness);
    CHECK(corrected.toneCurve.contrast == neutral.toneCurve.contrast);
    CHECK(corrected.toneCurve.saturation == neutral.toneCurve.saturation);
    CHECK(corrected.save(argv[2]) == 0);
    ProcParams restored; CHECK(restored.load(argv[2]) == 0);
    CHECK(restored.negativeLevels == corrected.negativeLevels);

    // Endpoint reset restores the actual automatic RGB balance, not equal
    // channels/the center. It is one undo step and leaves other groups intact.
    ProcParams automatic = neutral;
    automatic.negativeLevels.hasAuto = true;
    automatic.negativeLevels.black = automatic.negativeLevels.lastAutoBlack = {{.10, .07, .15}};
    automatic.negativeLevels.white = automatic.negativeLevels.lastAutoWhite = {{.85, .95, .80}};
    source->read(&automatic); panel->read(&automatic); source->write(&automatic);
    timeline.current = automatic;
    timeline.history.procParamsChanged(&automatic, rtengine::EvPhotoLoaded, "auto-level image");
    for (int selected : {0, 2}) {
        source->setColorRange(selected);
        const auto automaticPoint = source->getColorPosition();
        CHECK((automaticPoint != std::array<int, 2>{{0,0}}));
        source->setColorPosition(-50, 45, true);
        const auto edited = timeline.current;
        const auto rows = timeline.history.rows();
        pointer(*pad, GDK_2BUTTON_PRESS, 100, 100); drain();
        CHECK(timeline.history.rows() == rows + 1);
        CHECK(timeline.current.negativeLevels.black == automatic.negativeLevels.black);
        CHECK(timeline.current.negativeLevels.white == automatic.negativeLevels.white);
        CHECK(timeline.current.negativeLevels.gamma == automatic.negativeLevels.gamma);
        CHECK(source->getColorPosition() == automaticPoint);
        timeline.history.undo(); CHECK(timeline.current == edited);
        timeline.history.redo();
        CHECK(timeline.current.negativeLevels.black == automatic.negativeLevels.black);
        CHECK(timeline.current.negativeLevels.white == automatic.negativeLevels.white);
    }
    auto reset = resetButton(*panel); CHECK(reset);
    source->setColorPosition(30, -40, true);
    reset->clicked(); drain();
    CHECK(timeline.current.negativeLevels.white == automatic.negativeLevels.white);

    source->setColorRange(0);
    source->setColorPosition(-40, 35, true);
    GdkEvent home{}; home.type = GDK_KEY_PRESS; home.key.keyval = GDK_KEY_Home;
    home.key.window = pad->get_window()->gobj();
    gboolean handled;
    { const HistoryGesture::Scope scope(HistoryGesture::forEvent(home));
      g_signal_emit_by_name(pad->gobj(), "key-press-event", &home.key, &handled); }
    home.type = GDK_KEY_RELEASE; HistoryGesture::forEvent(home);
    CHECK(timeline.current.negativeLevels.black == automatic.negativeLevels.black);

    // Auto reset is meaningful even if the current point happens to be centered.
    auto centered = automatic; centered.negativeLevels.black = {{.2,.2,.2}};
    source->read(&centered); panel->read(&centered);
    CHECK((source->getColorPosition() == std::array<int, 2>{{0,0}}));
    pointer(*pad, GDK_2BUTTON_PRESS, 100, 100);
    CHECK(timeline.current.negativeLevels.black == automatic.negativeLevels.black);

    auto noAuto = automatic; noAuto.negativeLevels.hasAuto = false;
    source->read(&noAuto); panel->read(&noAuto);
    reset->clicked();
    CHECK((timeline.current.negativeLevels.black == Channels{{0.,0.,0.}}));
    CHECK(timeline.current.negativeLevels.white == automatic.negativeLevels.white);
    source->setColorRange(2); reset->clicked();
    CHECK((timeline.current.negativeLevels.white == Channels{{1.,1.,1.}}));
    // An edited opposite endpoint must stay valid and untouched on reset.
    auto narrow = automatic; narrow.negativeLevels.white[0] = .08;
    narrow.negativeLevels.black[0] = .02;
    source->read(&narrow); panel->read(&narrow); source->setColorRange(0);
    reset->clicked();
    CHECK(timeline.current.negativeLevels.white[0] == .08);
    CHECK(std::abs(timeline.current.negativeLevels.black[0] - .0799) < 1e-10);
    CHECK(timeline.current.negativeLevels.gamma == narrow.negativeLevels.gamma);
    source->setColorRange(1);

    // Old pending notifications cannot affect a newly loaded photo.
    pointer(*pad, GDK_BUTTON_PRESS, 50, 25);
    const auto commits = timeline.commits, previews = timeline.previews;
    source->read(&neutral); panel->read(&neutral); drain();
    CHECK(timeline.commits == commits && timeline.previews == previews);
    CHECK((source->getColorPosition() == std::array<int, 2>{{0,0}}));
    auto mono = neutral; mono.negativeLevels.monochrome = true;
    source->read(&mono); CHECK(!pad->is_sensitive());
    const auto previous = mono.negativeLevels;
    source->setColorPosition(80, 80, true); source->write(&mono); CHECK(mono.negativeLevels == previous);
    source->read(&neutral); CHECK(pad->is_sensitive());
    auto off = neutral; off.negativeLevels.enabled = false; source->read(&off); CHECK(!pad->is_sensitive());
    source->read(&neutral);

    // Fine key requests accumulate until representable by native gamma steps.
    for (int i = 0; i < 12; ++i) {
        GdkEvent event{}; event.type = GDK_KEY_PRESS; event.key.keyval = GDK_KEY_Left;
        event.key.window = pad->get_window()->gobj();
        gboolean handled;
        { const HistoryGesture::Scope scope(HistoryGesture::forEvent(event));
          g_signal_emit_by_name(pad->gobj(), "key-press-event", &event.key, &handled); }
        event.type = GDK_KEY_RELEASE; HistoryGesture::forEvent(event);
    }
    ProcParams keyboard; source->write(&keyboard);
    CHECK(keyboard.negativeLevels.gamma != neutral.negativeLevels.gamma);
    CHECK(keyboard.negativeLevels.black == neutral.negativeLevels.black);
    CHECK(keyboard.negativeLevels.white == neutral.negativeLevels.white);
    source->read(&neutral);

    const auto parent = panel->getExpander()->get_parent();
    coordinator.updateToolLocations({"printcolor"}, false); coordinator.toolPanelNotebook->set_current_page(0); drain();
    CHECK(panel->getExpander()->get_parent() != parent);
    coordinator.updateToolLocations({}, false);
    GdkEventKey shortcut{}; shortcut.state = GDK_MOD1_MASK; shortcut.keyval = GDK_KEY_n;
    CHECK(coordinator.handleShortcutKey(&shortcut)); drain();
    CHECK(panel->getExpander()->get_parent() == parent && pad->get_mapped());
    if (const auto screenshot = g_getenv("RT_PRINT_COLOR_SCREENSHOT")) {
        Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height())->save(screenshot, "png");
    }
    std::cout << "PASS: color coordinates, tonal ranges, RGB sync, history, native pixels, PP3 and Favorites\n";
    window.remove();
}
