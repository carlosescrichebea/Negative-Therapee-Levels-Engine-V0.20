// Link with GUI objects except main.cc.o; argument: application resources.
#include <cmath>
#include <atomic>
#include <limits>
#include "rtengine/filmnegativelevels.h"
#include "rtengine/improcfun.h"
#include "rtengine/imagefloat.h"
#include <iostream>
#include <stdexcept>
#include <gtkmm.h>
#include "rtgui/options.h"
#include "rtgui/tools/filmnegative.h"
#include "rtgui/paramsedited.h"

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " line " + std::to_string(__LINE__)); } while (false)

template<class T> T* findNamed(Gtk::Container& parent, const std::string& name)
{
    for (auto child : parent.get_children()) {
        if (auto widget = dynamic_cast<T*>(child)) if (widget->get_name() == name) return widget;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto found = findNamed<T>(*group, name)) return found;
    }
    return nullptr;
}

Adjuster* findBorder(Gtk::Container& parent)
{
    for (auto child : parent.get_children()) {
        if (auto adj = dynamic_cast<Adjuster*>(child)) {
            if (adj->get_tooltip_text() == M("TP_FILMNEGATIVE_BORDER_TOOLTIP")) return adj;
        }
        if (auto group = dynamic_cast<Gtk::Container*>(child)) {
            if (auto result = findBorder(*group)) return result;
        }
    }
    return nullptr;
}

struct Provider : EditDataProvider {
    void getImageSize(int& w, int& h) override { w = 200; h = 100; }
    void getPreviewSize(int& w, int& h) override { getImageSize(w, h); }
    void getPreviewCenterPos(int& x, int& y) override { x = 100; y = 50; }
};

Gtk::Button* findButton(Gtk::Container& parent, const Glib::ustring& label)
{
    for (auto child : parent.get_children()) {
        if (auto button = dynamic_cast<Gtk::Button*>(child)) if (button->get_label() == label) return button;
        if (auto group = dynamic_cast<Gtk::Container*>(child)) if (auto result = findButton(*group, label)) return result;
    }
    return nullptr;
}

struct Listener : ToolPanelListener {
    int edits = 0;
    void refreshPreview(const rtengine::ProcEvent&) override {}
    void panelChanged(const rtengine::ProcEvent&, const Glib::ustring&) override { ++edits; }
    void setTweakOperator(rtengine::TweakOperator*) override {}
    void unsetTweakOperator(rtengine::TweakOperator*) override {}
};

struct FilmProvider : FilmNegProvider {
    int calls = 0;
    bool valid = true;
    bool getFilmNegativeSpot(rtengine::Coord, int, RGB&, RGB&) override { return false; }
    bool getFilmNegativeAutoLevels(double& black, double& white, double& gamma) override {
        ++calls; black = 0.1; white = 0.6; gamma = 1.4; return valid;
    }
};

struct Progress : rtengine::ProgressListener {
    std::atomic<bool> done{false}, failed{false};
    void setProgress(double) override {}
    void setProgressStr(const Glib::ustring&) override {}
    void setProgressState(bool running) override { if (!running) done = true; }
    void error(const Glib::ustring& text) override { std::cerr << text << '\n'; failed = true; done = true; }
};

struct HistogramListener : rtengine::FilmNegListener {
    unsigned samples = 0;
    void filmRefValuesChanged(const RGB&, const RGB&) override {}
    void filmNegativeHistogramChanged(const LUTu& histogram, const rtengine::procparams::FilmNegativeParams&) override {
        samples = 0;
        for (unsigned i = 0; i < histogram.getSize(); ++i) samples += histogram[i];
    }
};

void checkEngineLevels()
{
    std::array<unsigned, 4096> histogram{};
    double black, white, gamma;
    CHECK(!rtengine::estimateFilmNegativeLevels(histogram, black, white, gamma));
    histogram[800] = 1000;
    CHECK(!rtengine::estimateFilmNegativeLevels(histogram, black, white, gamma));
    histogram[0] = 1; histogram[4095] = 1; histogram[600] = 500; histogram[1200] = 500;
    CHECK(rtengine::estimateFilmNegativeLevels(histogram, black, white, gamma));
    CHECK(black == 600. / 4096 && white == 1201. / 4096 && gamma > 1.);
    CHECK(std::abs(rtengine::applyNegativeLevels(800.5 / 4096, black, white, gamma) - 0.5) < 1e-6);
    rtengine::procparams::ProcParams params;
    params.filmNegative.enabled = true;
    rtengine::Imagefloat image(32, 1);
    auto fill = [&]() {
        for (int x = 0; x < 32; ++x) {
            image.r(0, x) = 300.f + x * 200;
            image.g(0, x) = 400.f + x * 250;
            image.b(0, x) = 500.f + x * 300;
        }
    };
    fill();
    rtengine::ImProcFunctions ipf(&params, false);
    ipf.filmNegativeLevelsProcess(&image);
    CHECK(image.r(0, 16) == 3500.f && image.g(0, 16) == 4400.f);
    params.filmNegative.levelWhite = 0.6;
    params.filmNegative.levelGamma = 1.4;
    ipf.filmNegativeLevelsProcess(&image);
    CHECK(image.g(0, 16) > 4400.f);
    for (int x = 0; x < 32; ++x) {
        CHECK(std::abs(image.r(0, x) / image.g(0, x) - (300.f + x * 200) / (400.f + x * 250)) < 1e-6);
        CHECK(std::abs(image.b(0, x) / image.g(0, x) - (500.f + x * 300) / (400.f + x * 250)) < 1e-6);
    }
    fill(); params.filmNegative.enabled = false;
    ipf.filmNegativeLevelsProcess(&image);
    CHECK(image.g(0, 16) == 4400.f);
    params.filmNegative.enabled = true;
    params.filmNegative.levelBlack = std::numeric_limits<double>::quiet_NaN();
    params.filmNegative.levelWhite = -1.; params.filmNegative.levelGamma = 0.;
    ipf.filmNegativeLevelsProcess(&image);
    CHECK(std::isfinite(image.g(0, 16)));
    // Exercise Auto through the actual staged processor, using a colored ramp
    // and a bright holder. Saved positive levels must never feed back into Auto.
    auto pixels = Gdk::Pixbuf::create(Gdk::COLORSPACE_RGB, false, 8, 200, 100);
    auto data = pixels->get_pixels();
    for (int y = 0; y < 100; ++y) for (int x = 0; x < 200; ++x) {
        const int offset = y * pixels->get_rowstride() + x * 3;
        const bool inside = x >= 40 && x < 160 && y >= 20 && y < 80;
        const int value = inside ? 80 + (x - 40) / 2 : 230;
        data[offset] = value; data[offset + 1] = value + 5; data[offset + 2] = value + 10;
    }
    const std::string path = "/tmp/rt-native-levels-ramp.png";
    pixels->save(path, "png");
    int error = 0;
    auto initial = rtengine::InitialImage::load(path, false, &error);
    CHECK(initial && error == 0);
    auto processor = rtengine::StagedImageProcessor::create(initial);
    HistogramListener histogramListener;
    processor->setFilmNegListener(&histogramListener);
    Progress progress; processor->setProgressListener(&progress); processor->setPreviewScale(1);
    auto render = [&]() {
        progress.done = false;
        *processor->beginUpdateParams() = params;
        processor->endUpdateParams(rtengine::EvPhotoLoaded);
        for (int i = 0; i < 30000 && !progress.done; ++i) g_usleep(1000);
        CHECK(progress.done && !progress.failed);
        processor->stopProcessing();
    };
    params = rtengine::procparams::ProcParams();
    params.filmNegative.enabled = true;
    params.filmNegative.refInput = {10000.f, 10000.f, 10000.f};
    params.filmNegative.refOutput = {2500.f, 2500.f, 2500.f};
    render(); CHECK(processor->getFilmNegativeAutoLevels(black, white, gamma));
    CHECK(histogramListener.samples == 120 * 60);
    const std::array<double, 3> first{{black, white, gamma}};
    params.filmNegative.levelBlack = black; params.filmNegative.levelWhite = white; params.filmNegative.levelGamma = gamma;
    render(); CHECK(processor->getFilmNegativeAutoLevels(black, white, gamma));
    CHECK(first == (std::array<double, 3>{{black, white, gamma}}));
    params.filmNegative.border = 0.; render();
    CHECK(histogramListener.samples == 200 * 100);
    CHECK(processor->getFilmNegativeAutoLevels(black, white, gamma));
    CHECK(black != first[0] || white != first[1]);
    params.filmNegative.area = {{0.2, 0.2, 0.8, 0.8}}; render();
    CHECK(histogramListener.samples == 120 * 60);
    CHECK(processor->getFilmNegativeAutoLevels(black, white, gamma));
    CHECK(first == (std::array<double, 3>{{black, white, gamma}}));
    params.coarse.rotate = 90; render();
    CHECK(processor->getFilmNegativeAutoLevels(black, white, gamma));
    CHECK(first == (std::array<double, 3>{{black, white, gamma}}));
    params.rotate.degree = 5.; render();
    CHECK(processor->getFilmNegativeAutoLevels(black, white, gamma));
    CHECK(std::isfinite(black) && white > black && gamma >= 1.);
    params.rotate.degree = 0.;
    params.filmNegative.area = {{0., 0., 0.1, 0.1}}; render();
    CHECK(!processor->getFilmNegativeAutoLevels(black, white, gamma));
    params.filmNegative.enabled = false; render();
    CHECK(!processor->getFilmNegativeAutoLevels(black, white, gamma));
    rtengine::StagedImageProcessor::destroy(processor);
    std::cout << "PASS: Auto histogram tails, median, flat rejection, neutral/disabled levels, RGB ratios, real processor Auto, repeatability, area/border/rotation\n";
}

void checkAreaAndLevelsInterface()
{
    auto& options = App::get().mut_options();
    options.filmNegativeBorderLocked = false;
    options.negativeLevelsBorderLocked = false;
    Provider provider;
    Listener listener;
    FilmProvider filmProvider;
    FilmNegative panel;
    panel.setEditProvider(&provider);
    panel.setListener(&listener);
    panel.setFilmNegProvider(&filmProvider);
    Gtk::Window window;
    window.add(*panel.getExpander());
    panel.setExpanded(true);
    window.set_default_size(420, 1000);
    window.show_all();
    while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
    rtengine::procparams::ProcParams pp, result;
    pp.filmNegative.enabled = true;
    pp.filmNegative.border = 10.;
    panel.read(&pp);
    auto edit = dynamic_cast<Gtk::ToggleButton*>(findButton(panel, M("TP_FILMNEGATIVE_AREA")));
    auto eye = findNamed<Gtk::ToggleButton>(panel, "filmnegative-preview-area");
    auto graph = findNamed<NegativeLevelsEditor>(panel, "filmnegative-levels-editor");
    auto border = findBorder(panel);
    auto keep = dynamic_cast<Gtk::CheckButton*>(findButton(panel, M("TP_RGBLEVELS_LOCK_BORDER")));
    CHECK(edit && eye && graph && border && keep);
    CHECK(eye->get_label().empty() && !dynamic_cast<Gtk::CheckButton*>(eye));
    auto outline = dynamic_cast<NegativeAreaOverlay*>(panel.getVisibleGeometry()[0]);
    CHECK(outline && panel.getMouseOverGeometry().size() == 10);
    edit->set_active(true);
    CHECK(panel.isCurrentSubscriber() && !outline->isVisible());
    for (int i = 1; i < 10; ++i) CHECK(!panel.getMouseOverGeometry()[i]->isHoverable());
    eye->set_active(true);
    CHECK(!edit->get_active() && outline->isVisible() && outline->shadeOutside);
    CHECK(outline->topLeft.x == 20 && outline->topLeft.y == 10 && outline->bottomRight.x == 180);
    CHECK(panel.getCursor(1, 0, 0) == CSHandOpen);
    auto drag = [&](int object, int dx, int dy, int modifiers = 0) {
        provider.setObject(object);
        provider.posImage = rtengine::Coord(100, 50);
        provider.deltaImage = rtengine::Coord(dx, dy);
        CHECK(panel.button1Pressed(0));
        if (object == 1) CHECK(panel.getCursor(1, 0, 0) == CSHandClosed);
        const int before = listener.edits;
        CHECK(panel.drag1(modifiers));
        CHECK(listener.edits == before);
        CHECK(panel.button1Released());
        CHECK(listener.edits == before + 1);
        panel.write(&result);
    };
    keep->set_active(true);
    drag(1, 10, 5);
    CHECK(result.filmNegative.areaFollowsBorder && border->get_sensitive());
    CHECK(std::abs(result.filmNegative.area[0] - .15) < 1e-12);
    CHECK(std::abs(result.filmNegative.area[2] - .95) < 1e-12);
    const auto moved = result.filmNegative.area;
    border->setValue(30.); panel.adjusterChanged(border, 30.);
    panel.write(&result);
    CHECK(std::abs(result.filmNegative.area[0] - .35) < 1e-12);
    CHECK(std::abs(result.filmNegative.area[2] - .75) < 1e-12);
    border->setValue(10.); panel.adjusterChanged(border, 10.);
    panel.write(&result);
    for (int i = 0; i < 4; ++i) CHECK(std::abs(result.filmNegative.area[i] - moved[i]) < 1e-12);
    CHECK(options.filmNegativeBorderLocked && options.filmNegativeLockedBorder == 10.);
    CHECK(!options.negativeLevelsBorderLocked);
    CHECK(result.save("/tmp/rt-native-editable-area.pp3") == 0);
    rtengine::procparams::ProcParams restored;
    ParamsEdited edits(false);
    CHECK(restored.load("/tmp/rt-native-editable-area.pp3", &edits) == 0);
    CHECK(restored.filmNegative.areaFollowsBorder && restored.filmNegative.area == result.filmNegative.area && edits.filmNegative.area);
    ParamsEdited areaOnly(false);
    areaOnly.filmNegative.area = true;
    auto partial = restored;
    partial.filmNegative.areaFollowsBorder = false;
    partial.filmNegative.refInput = {10000.f, 10000.f, 10000.f};
    areaOnly.combine(partial, restored, true);
    CHECK(partial.filmNegative.areaFollowsBorder && partial.filmNegative.refInput.g == 0.f);
    rtengine::procparams::ProcParams next;
    panel.applyLockedBorder(next);
    CHECK(next.filmNegative.border == 10. && next.filmNegative.area == pp.filmNegative.area);
    next.filmNegative.enabled = true; next.filmNegative.border = 23.;
    panel.applyLockedBorder(next); CHECK(next.filmNegative.border == 23.);
    pp.filmNegative.area = {{.2, .2, .8, .8}};
    panel.read(&pp); edit->set_active(true);
    CHECK(!eye->get_active() && outline->shadeOutside && !border->get_sensitive());
    drag(2, 10, 5, GDK_MOD1_MASK);
    const std::array<double, 4> centered{{.25, .25, .75, .75}};
    CHECK(result.filmNegative.area == centered && !result.filmNegative.areaFollowsBorder);
    panel.read(&pp); edit->set_active(true);
    drag(5, 20, 0);
    CHECK(result.filmNegative.area[0] == .2 && result.filmNegative.area[2] == .9);
    panel.read(&pp); edit->set_active(true);
    provider.setObject(1); provider.deltaImage = rtengine::Coord(10, 0);
    panel.button1Pressed(0); panel.drag1(0); panel.button3Pressed(0);
    panel.write(&result); CHECK(result.filmNegative.area == pp.filmNegative.area);
    CHECK(!outline->isVisible() && !outline->shadeOutside && !panel.isCurrentSubscriber());
    // Exercise real pointer events, including the fixed output endpoints.
    const double width = graph->get_allocated_width() - 24.;
    const double bottom = graph->get_allocated_height() - 28.;
    auto event = [&](GdkEventType type, double x, double y) {
        GdkEventButton button{};
        button.type = type; button.button = 1;
        button.x = x; button.y = y; button.window = graph->get_window()->gobj();
        gboolean handled;
        g_signal_emit_by_name(graph->gobj(), type == GDK_BUTTON_RELEASE ? "button-release-event" : "button-press-event", &button, &handled);
    };
    event(GDK_BUTTON_PRESS, 12., bottom);
    event(GDK_BUTTON_RELEASE, 12. + width * .12, bottom);
    panel.write(&result); CHECK(std::abs(result.filmNegative.levelBlack - .12) < .0002);
    const int beforeFixed = listener.edits;
    event(GDK_BUTTON_PRESS, 12., 25.); event(GDK_BUTTON_RELEASE, 12. + width * .2, 25.);
    CHECK(listener.edits == beforeFixed);
    event(GDK_BUTTON_PRESS, 12. + width * .5, 25.);
    event(GDK_BUTTON_RELEASE, 12. + width * std::sqrt(.5), 25.);
    panel.write(&result); CHECK(std::abs(result.filmNegative.levelGamma - 2.) < .001);
    event(GDK_2BUTTON_PRESS, 12. + width * .12, bottom);
    panel.write(&result); CHECK(result.filmNegative.levelBlack == .1 && filmProvider.calls == 1);
    CHECK(result.filmNegative.levelGamma == 2.);
    filmProvider.valid = false;
    const int beforeFlat = listener.edits;
    graph->resetRequested(1);
    panel.write(&restored);
    CHECK(listener.edits == beforeFlat && restored.filmNegative == result.filmNegative);
    filmProvider.valid = true;
    findButton(panel, M("TP_FILMNEGATIVE_RESET_LEVELS"))->clicked();
    panel.write(&result);
    CHECK(result.filmNegative.levelBlack == 0. && result.filmNegative.levelWhite == 1. && result.filmNegative.levelGamma == 1.);
    if (g_getenv("RT_TEST_SCREENSHOT")) {
        LUTu histogram(4096);
        for (unsigned i = 0; i < 4096; ++i) histogram[i] = 10 + 2000 * std::exp(-std::pow((double(i) - 1600.) / 650., 2.));
        panel.filmNegativeHistogramChanged(histogram, pp.filmNegative);
        for (int i = 0; i < 60; ++i) {
            while (Gtk::Main::events_pending()) Gtk::Main::iteration(false);
            g_usleep(1000);
        }
        auto screenshot = Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height());
        screenshot->save("/tmp/rt-native-interface.png", "png");
    }
    std::cout << "PASS: native editable area, hidden initial selection, eye, shade, hand, edges, Alt, cancel, percent scaling, independent keep border, PP3, levels pointer events, fixed output, linked gamma and double-click Auto\n";
}

int main(int argc, char** argv)
{
    CHECK(argc == 2);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    Gtk::Settings::get_default()->property_gtk_icon_theme_name() = "rawtherapee";
    rtengine::procparams::ProcParams current;
    current.filmNegative.enabled = true;
    current.filmNegative.refInput = {10000.f, 12000.f, 14000.f};
    current.filmNegative.refOutput = {2500.f, 2500.f, 2500.f};
    Provider provider;
    Listener listener;
    FilmNegative panel;
    panel.setEditProvider(&provider);
    panel.setListener(&listener);
    panel.read(&current);
    auto border = findBorder(panel);
    CHECK(border && border->get_visible() && border->getValue() == 20.);
    auto unchanged = current;
    panel.write(&unchanged);
    CHECK(unchanged.filmNegative.refInput == current.filmNegative.refInput);
    border->setValue(7.5);
    panel.adjusterChanged(border, 7.5);
    panel.write(&current);
    CHECK(current.filmNegative.border == 7.5);
    CHECK(current.filmNegative.refInput.g == 0.f);
    CHECK(std::abs(current.filmNegative.refOutput.g - unchanged.filmNegative.refOutput.g) < 0.1f);
    CHECK(current.filmNegative.greenExp == unchanged.filmNegative.greenExp);
    current.filmNegative.refInput = {11000.f, 13000.f, 15000.f};
    panel.read(&current);
    panel.write(&unchanged);
    CHECK(unchanged.filmNegative.refInput == current.filmNegative.refInput);
    ParamsEdited edits(false);
    edits.filmNegative.border = true;
    auto target = current;
    target.filmNegative.border = 20.;
    edits.combine(target, current, true);
    CHECK(target.filmNegative.border == 7.5 && target.filmNegative.refInput.g == 0.f);
    edits.filmNegative.border = false;
    target = current;
    target.filmNegative.border = 20.;
    edits.combine(target, current, true);
    CHECK(target.filmNegative.border == 20. && target.filmNegative.refInput == current.filmNegative.refInput);
    auto area = dynamic_cast<Gtk::ToggleButton*>(findButton(panel, M("TP_FILMNEGATIVE_AREA")));
    auto clear = findButton(panel, M("TP_RGBLEVELS_AREA_CLEAR"));
    CHECK(area && clear);
    const auto beforeArea = current;
    area->set_active(true);
    CHECK(panel.isCurrentSubscriber() && panel.getCursor(0, 0, 0) == CSCrosshair);
    provider.posImage = rtengine::Coord(160, 80);
    provider.deltaImage = rtengine::Coord(-120, -60);
    panel.button1Pressed(0);
    panel.drag1(0);
    const int editsBefore = listener.edits;
    panel.button1Released();
    CHECK(listener.edits == editsBefore + 1);
    panel.write(&current);
    const std::array<double, 4> selected{{0.2, 0.2, 0.8, 0.8}};
    CHECK(current.filmNegative.area == selected && current.filmNegative.refInput.g == 0.f);
    CHECK(!border->get_sensitive());
    CHECK(std::abs(current.filmNegative.refOutput.g - beforeArea.filmNegative.refOutput.g) < 0.1f);
    CHECK(current.filmNegative.border == beforeArea.filmNegative.border);
    // Zero-size click and canceled drag preserve the previous rectangle.
    provider.posImage = rtengine::Coord(50, 50);
    panel.button1Pressed(0); panel.button1Released();
    panel.write(&unchanged); CHECK(unchanged.filmNegative.area == selected);
    panel.button1Pressed(0); provider.deltaImage = rtengine::Coord(100, 20); panel.drag1(0);
    panel.button3Pressed(0); panel.button1Released();
    panel.write(&unchanged); CHECK(unchanged.filmNegative.area == selected);
    CHECK(!area->get_active() && !panel.isCurrentSubscriber());
    // Area and pipette modes must hand the subscription to each other.
    auto picker = dynamic_cast<Gtk::ToggleButton*>(findButton(panel, M("TP_FILMNEGATIVE_PICK")));
    CHECK(picker);
    area->set_active(true); picker->set_active(true);
    CHECK(!area->get_active() && picker->get_active() && panel.isCurrentSubscriber());
    area->set_active(true);
    CHECK(area->get_active() && !picker->get_active() && panel.isCurrentSubscriber());
    panel.read(&current); CHECK(!area->get_active() && !panel.isCurrentSubscriber());
    clear->clicked(); panel.write(&unchanged);
    const std::array<double, 4> full{{0., 0., 1., 1.}};
    CHECK(unchanged.filmNegative.area == full && border->get_sensitive());
    area->set_active(true);
    provider.posImage = rtengine::Coord(220, 110); provider.deltaImage = rtengine::Coord(-250, -140);
    panel.button1Pressed(0); panel.drag1(0); panel.button1Released();
    panel.write(&unchanged); CHECK(unchanged.filmNegative.area == full);
    edits.filmNegative.area = true;
    target = beforeArea;
    edits.combine(target, current, true);
    CHECK(target.filmNegative.area == selected && target.filmNegative.refInput.g == 0.f);
    edits.filmNegative.area = false;
    target = beforeArea;
    edits.combine(target, current, true);
    CHECK(target.filmNegative.area == full);
    FilmProvider filmProvider; panel.setFilmNegProvider(&filmProvider);
    auto autoLevels = findButton(panel, M("TP_FILMNEGATIVE_AUTO_LEVELS"));
    auto resetLevels = findButton(panel, M("TP_FILMNEGATIVE_RESET_LEVELS"));
    CHECK(autoLevels && resetLevels && autoLevels->get_sensitive());
    panel.read(&current);
    auto preserved = current;
    const int beforeAuto = listener.edits;
    autoLevels->clicked(); panel.write(&current);
    CHECK(listener.edits == beforeAuto + 1 && filmProvider.calls == 1);
    CHECK(current.filmNegative.levelBlack == 0.1 && current.filmNegative.levelWhite == 0.6 && current.filmNegative.levelGamma == 1.4);
    CHECK(current.filmNegative.refInput == preserved.filmNegative.refInput && current.filmNegative.area == preserved.filmNegative.area);
    CHECK(current.filmNegative.greenExp == preserved.filmNegative.greenExp);
    CHECK(std::abs(current.filmNegative.refOutput.g - preserved.filmNegative.refOutput.g) < 0.1f);
    autoLevels->clicked(); panel.write(&unchanged);
    CHECK(unchanged.filmNegative == current.filmNegative);
    filmProvider.valid = false;
    const int beforeFailure = listener.edits;
    autoLevels->clicked(); panel.write(&unchanged);
    CHECK(listener.edits == beforeFailure && unchanged.filmNegative == current.filmNegative);
    CHECK(current.save("/tmp/rt-native-levels.pp3") == 0);
    rtengine::procparams::ProcParams reloaded;
    ParamsEdited savedEdits(false);
    CHECK(reloaded.load("/tmp/rt-native-levels.pp3", &savedEdits) == 0);
    CHECK(savedEdits.filmNegative.levels && reloaded.filmNegative == current.filmNegative);
    resetLevels->clicked(); panel.write(&unchanged);
    CHECK(unchanged.filmNegative.levelBlack == 0. && unchanged.filmNegative.levelWhite == 1. && unchanged.filmNegative.levelGamma == 1.);
    CHECK(unchanged.filmNegative.refInput == current.filmNegative.refInput);
    edits.filmNegative.levels = true;
    edits.combine(unchanged, current, true);
    CHECK(unchanged.filmNegative.levelGamma == 1.4);
    edits.filmNegative.levels = false;
    panel.setBatchMode(true);
    CHECK(!autoLevels->get_sensitive() && !resetLevels->get_sensitive());
    CHECK(!area->get_sensitive() && !clear->get_sensitive() && !panel.isCurrentSubscriber());
    panel.read(&current, &edits);
    panel.write(&unchanged, &edits);
    CHECK(!edits.filmNegative.border);
    border->setEditedState(Edited);
    panel.write(&unchanged, &edits);
    CHECK(edits.filmNegative.border);
    checkEngineLevels();
    checkAreaAndLevelsInterface();
    std::cout << "PASS: native border widget, reference reset, preserved output, read/write, selective batch edits, area drag/cancel/clear, pipette switching, area batch flags\n";
}
