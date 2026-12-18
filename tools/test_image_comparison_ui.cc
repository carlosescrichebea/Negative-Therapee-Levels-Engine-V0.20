/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <glib/gstdio.h>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include "rtgui/options.h"
#include "rtgui/cachemanager.h"
#include "rtgui/thumbnail.h"
#include "rtgui/filepanel.h"
#include "rtgui/filecatalog.h"
#include "rtgui/filebrowser.h"
#include "rtgui/editorpanel.h"
#include "rtgui/imagearea.h"
#include "rtgui/imagecomparison.h"
#include "rtgui/pointerinteraction.h"
#include "rtgui/historygesture.h"
#include "rtgui/windows/rtwindow.h"
#include "rtgui/tools/tonecurve.h"

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__)); } while (false)
using rtengine::procparams::ProcParams;
void drain() { while (Gtk::Main::events_pending()) Gtk::Main::iteration(false); }
template<class F> void waitFor(F ready, const char* stage = "opening")
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(70);
    while (!ready() && std::chrono::steady_clock::now() < end) {
        drain(); std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    drain();
    if (!ready()) throw std::runtime_error(std::string("Timed out: ") + stage);
}
template<class T> T* find(Gtk::Container& root, const Glib::ustring& name = "")
{
    for (auto child : root.get_children()) {
        if (auto result = dynamic_cast<T*>(child)) if (name.empty() || child->get_name() == name) return result;
        if (auto box = dynamic_cast<Gtk::Container*>(child)) if (auto result = find<T>(*box, name)) return result;
    }
    return nullptr;
}
EditorPanel* editorFor(Gtk::Container& root, const Glib::ustring& identity)
{
    for (auto child : root.get_children()) {
        if (auto panel = dynamic_cast<EditorPanel*>(child)) if (panel->getIdentity() == identity) return panel;
        if (auto box = dynamic_cast<Gtk::Container*>(child)) if (auto result = editorFor(*box, identity)) return result;
    }
    return nullptr;
}
void input(Gtk::Widget& widget, GdkEventType type, double x, double y, guint state, bool global = false)
{
    auto event = gdk_event_new(type);
    event->any.window = GDK_WINDOW(g_object_ref(widget.get_window()->gobj()));
    event->any.send_event = TRUE;
    gdk_event_set_device(event, gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default())));
    if (type == GDK_MOTION_NOTIFY) {
        event->motion.x = x; event->motion.y = y; event->motion.state = state;
    } else {
        event->button.button = 1; event->button.x = x; event->button.y = y; event->button.state = state;
    }
    if (global) PointerInteraction::dispatch(event);
    else {
        const HistoryGesture::Scope scope(HistoryGesture::forEvent(*event));
        gtk_widget_event(widget.gobj(), event);
    }
    gdk_event_free(event);
}
Glib::RefPtr<Gdk::Pixbuf> capture(ImageArea& area)
{
    auto surface = Cairo::ImageSurface::create(Cairo::FORMAT_RGB24, area.get_width(), area.get_height());
    auto cr = Cairo::Context::create(surface);
    area.on_draw(cr);
    return Gdk::Pixbuf::create(surface, 0, 0, area.get_width(), area.get_height());
}
Glib::ustring centreHash(ImageArea& area, const Gdk::Rectangle& bounds)
{
    auto pixels = capture(area);
    auto region = Gdk::Pixbuf::create_subpixbuf(pixels,
        bounds.get_x() + bounds.get_width() / 4, bounds.get_y() + bounds.get_height() / 4,
        std::max(1, bounds.get_width() / 2), std::max(1, bounds.get_height() / 2));
    Glib::Checksum hash(Glib::Checksum::CHECKSUM_MD5);
    for (int y = 0; y < region->get_height(); ++y)
        hash.update(region->get_pixels() + y * region->get_rowstride(), region->get_width() * region->get_n_channels());
    return hash.get_string();
}
std::vector<size_t> historyRows(Gtk::Container& root)
{
    std::vector<size_t> result;
    for (auto child : root.get_children()) {
        if (auto view = dynamic_cast<Gtk::TreeView*>(child)) {
            if (view->get_model()) result.push_back(view->get_model()->children().size());
        }
        if (auto box = dynamic_cast<Gtk::Container*>(child)) {
            auto nested = historyRows(*box); result.insert(result.end(), nested.begin(), nested.end());
        }
    }
    return result;
}

int main(int argc, char** argv)
{
    CHECK(argc == 5); Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]); App::get().setArgv1(argv[2]); Options::load(); cacheMgr->init(); PointerInteraction::install();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    auto& options = App::get().mut_options();
    options.tabbedUI = std::string(argv[4]) == "tabs"; options.multiDisplayMode = 0;
    options.saveParamsFile = options.saveParamsCache = true;
    options.favorites.clear(); options.cloneFavoriteTools = false;
    const Glib::ustring directory = argv[3]; g_mkdir_with_parents(directory.c_str(), 0700);
    const auto raw = Glib::build_filename(directory, "Comparison.dng");
    Glib::file_set_contents(raw, Glib::file_get_contents(argv[2]));
    auto thumbnail = std::shared_ptr<Thumbnail>(cacheMgr->getEntry(raw), [](Thumbnail* t) { if (t) t->decreaseRef(); });
    CHECK(thumbnail);
    ProcParams edited;
    edited.negativeLevels.enabled = true;
    edited.negativeLevels.black = {{.01, .02, .03}};
    edited.negativeLevels.white = {{.90, .92, .95}};
    edited.toneCurve.brightness = 12;
    edited.coarse.rotate = 90;
    thumbnail->setProcParams(edited);
    options.startupDir = STARTUPDIR_CUSTOM; options.startupPath = directory;
    RTWindow window; window.show(); window.present(); drain();
    auto catalog = window.fpanel->fileCatalog;
    catalog->dirSelected(directory, "");
    waitFor([&] { return catalog->fileBrowser->getEntries().size() == 1; });
    waitFor([&] { auto startup = editorFor(window, argv[2]); return startup && !startup->getIsProcessing(); }, "startup image");
    catalog->openRequested({thumbnail.get()});
    waitFor([&] { auto e = editorFor(window, raw); return e && !e->getIsProcessing(); });
    auto editor = editorFor(window, raw); CHECK(editor);
    auto notebook = find<Gtk::Notebook>(*editor, "ToolPanelNotebook"); CHECK(notebook);
    notebook->set_current_page(1); drain();
    auto area = find<ImageArea>(*editor); CHECK(area && area->mainCropWindow);
    auto button = find<Gtk::ToggleButton>(*editor, "editor-comparison-slider"); CHECK(button);
    ProcParams initial; CHECK(editor->getHotfolderParams(initial));
    const auto initialHistory = historyRows(*find<History>(*editor));
    waitFor([&] { capture(*area); auto c = area->getComparison(); return c && c->isReady() && c->hasDetailedPreview(); }, "prewarmed hidden reference");
    auto warmed = area->getComparison(); CHECK(!warmed->isActive());
    const auto toggleStart = std::chrono::steady_clock::now();
    button->set_active(true);
    auto comparison = area->getComparison(); CHECK(comparison && comparison->isActive());
    CHECK(comparison == warmed && comparison->isReady() && comparison->hasDetailedPreview());
    capture(*area);
    std::cout << "First activation with prepared reference: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-toggleStart).count() << " ms\n";

    waitFor([&] { capture(*area); return comparison->isReady() && comparison->hasDetailedPreview() && comparison->getBounds().get_width() > 0; }, "detailed neutral reference");
    // Let the detailed neutral crop replace the low resolution fallback.
    for (int i = 0; i < 80; ++i) { drain(); g_usleep(10000); }
    auto bounds = comparison->getBounds(); CHECK(bounds.get_width() < bounds.get_height());
    ProcParams current; CHECK(editor->getHotfolderParams(current)); CHECK(current == initial);
    CHECK(historyRows(*find<History>(*editor)) == initialHistory);
    auto neutral = ImageComparison::neutralParams(initial);
    CHECK(!neutral.negativeLevels.enabled && !neutral.filmNegative.enabled);
    CHECK(neutral.toneCurve.curve == ProcParams().toneCurve.curve && neutral.wb.method == "Camera");
    auto exifOnly = initial;
    exifOnly.perspective.camera_focal_length = 60.;
    exifOnly.perspective.control_line_values = {1, 2, 3, 4};
    CHECK(ImageComparison::neutralParams(exifOnly) == neutral);
    exifOnly.perspective.method = "camera_based"; exifOnly.perspective.camera_pitch = 5.;
    CHECK(ImageComparison::neutralParams(exifOnly) != neutral);
    const auto correctedPerspective = ImageComparison::neutralParams(exifOnly);
    exifOnly.perspective.camera_focal_length = 85.;
    CHECK(ImageComparison::neutralParams(exifOnly) != correctedPerspective);
    CHECK(neutral.coarse == initial.coarse && neutral.crop.enabled == initial.crop.enabled);
    CHECK(!initial.crop.enabled || neutral.crop == initial.crop);
    comparison->setPosition(1); const auto before = centreHash(*area, bounds);
    comparison->setPosition(0); const auto after = centreHash(*area, bounds); CHECK(before != after);
    comparison->setPosition(.5); capture(*area);
    const double y = bounds.get_y() + bounds.get_height() / 2.;
    const auto x = [&](double value) { return bounds.get_x() + bounds.get_width() * value; };
    input(*area, GDK_BUTTON_PRESS, x(.5), y, 0);
    input(*area, GDK_MOTION_NOTIFY, x(.8), y, GDK_BUTTON1_MASK); CHECK(std::abs(comparison->getPosition() - .8) < .01);
    input(*area, GDK_BUTTON_RELEASE, x(.8), y, GDK_BUTTON1_MASK);
    input(*area, GDK_MOTION_NOTIFY, x(.2), y, 0); CHECK(std::abs(comparison->getPosition() - .8) < .01);
    input(*area, GDK_2BUTTON_PRESS, x(.8), y, 0); CHECK(comparison->getPosition() == .5);
    // Recovery for a release delivered outside the image widget.
    input(*area, GDK_BUTTON_PRESS, x(.5), y, 0);
    input(*area, GDK_MOTION_NOTIFY, x(.6), y, GDK_BUTTON1_MASK);
    input(window, GDK_BUTTON_RELEASE, 0, 0, GDK_BUTTON1_MASK, true);
    input(*area, GDK_MOTION_NOTIFY, x(.9), y, GDK_BUTTON1_MASK); CHECK(std::abs(comparison->getPosition() - .6) < .01);
    // Missing button state and focus loss must also end the interaction.
    input(*area, GDK_BUTTON_PRESS, x(.6), y, 0);
    input(*area, GDK_MOTION_NOTIFY, x(.1), y, 0);
    input(*area, GDK_MOTION_NOTIFY, x(.9), y, GDK_BUTTON1_MASK); CHECK(std::abs(comparison->getPosition() - .6) < .01);
    input(*area, GDK_BUTTON_PRESS, x(.6), y, 0);
    auto focus = gdk_event_new(GDK_FOCUS_CHANGE);
    focus->focus_change.window = GDK_WINDOW(g_object_ref(window.get_window()->gobj())); focus->focus_change.in = FALSE;
    gdk_event_set_device(focus, gdk_seat_get_keyboard(gdk_display_get_default_seat(gdk_display_get_default())));
    PointerInteraction::dispatch(focus); gdk_event_free(focus);
    input(*area, GDK_MOTION_NOTIFY, x(.9), y, GDK_BUTTON1_MASK); CHECK(std::abs(comparison->getPosition() - .6) < .01);
    for (int i = 0; i < 100; ++i) { comparison->setPosition(i / 99.); capture(*area); CHECK(comparison->isReady()); }
    CHECK(editor->getHotfolderParams(current) && current == initial);
    CHECK(historyRows(*find<History>(*editor)) == initialHistory);
    std::cout << "PASS: neutral negative/reference pixels, original parameters/history unchanged, endpoints, drag/release/double-click, outside release, missing buttons and focus loss\n" << std::flush;

    auto tone = find<::ToneCurve>(*editor); CHECK(tone); tone->setPrintTone(31, -8, true);
    comparison->setPosition(0);
    waitFor([&] { return centreHash(*area, bounds) != after; }, "live tone pixels");
    comparison->setPosition(1);
    CHECK(centreHash(*area, bounds) == before);
    comparison->setPosition(0); CHECK(centreHash(*area, bounds) != after);
    CHECK(editor->getHotfolderParams(current)); const auto changed = current;
    button->set_active(false);
    // Hidden tone edits leave the cached neutral reference intact.
    area->updateComparison(current); CHECK(comparison->isReady() && comparison->hasDetailedPreview());
    button->set_active(true);
    CHECK(area->getComparison() == comparison && comparison->getPosition() == .5 && comparison->isReady());
    CHECK(editor->getHotfolderParams(current) && current == changed);

    // Use real geometry updates on the same display processor; no alignment
    // correction is simulated in this fixture.
    auto processor = area->getImProcCoordinator();
    current.coarse.rotate = 0; current.coarse.hflip = true;
    current.crop.enabled = true; current.crop.x = 15; current.crop.y = 12;
    current.crop.w = 180; current.crop.h = 120;
    area->updateComparison(current);
    *processor->beginUpdateParams() = current; processor->endUpdateParams(rtengine::EvProfileChanged);
    waitFor([&] { capture(*area); return comparison->isReady() && area->mainCropWindow->cropHandler.getFullImageSize().width > area->mainCropWindow->cropHandler.getFullImageSize().height; }, "geometry update");
    area->mainCropWindow->zoomFit(); drain(); capture(*area);
    bounds = comparison->getBounds(); CHECK(bounds.get_width() > bounds.get_height());
    area->setZoom(1.); drain(); capture(*area);
    area->setScrollPosition(80, 60); drain(); capture(*area);
    area->mainCropWindow->zoomFit(); drain(); capture(*area);
    CHECK(editor->getHotfolderParams(edited) && edited == current);
    comparison->setPosition(.5);
    if (const auto screenshot = g_getenv("RT_COMPARISON_SCREENSHOT")) {
        window.present();
        for (int i = 0; i < 80; ++i) { drain(); g_usleep(10000); }
        Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_width(), window.get_height())->save(screenshot, "png");
    }
    std::cout << "PASS: live editing and cached reference, toggle reuse, rotation/flip/crop, zoom/pan, unchanged export parameters (" << argv[4] << ")\n" << std::flush;
    // With an unedited RAW on the right, the two complete rasters must line
    // up pixel for pixel, including rotation, flips, cropping and magnification.
    current = ImageComparison::neutralParams(current);
    *processor->beginUpdateParams() = current; processor->endUpdateParams(rtengine::EvProfileChanged);
    const auto equalSides = [&]() {
        capture(*area); const auto rectangle = comparison->getBounds();
        comparison->setPosition(1); const auto left = centreHash(*area, rectangle);
        comparison->setPosition(0); return left == centreHash(*area, rectangle);
    };
    waitFor(equalSides, "aligned plain RAW at fit");
    button->set_active(false);
    area->setZoom(2.); drain();
    waitFor([&] { capture(*area); return comparison->isReady() && comparison->hasDetailedPreview(); }, "hidden 200% cache");
    button->set_active(true); CHECK(comparison->hasDetailedPreview());
    waitFor(equalSides, "aligned plain RAW at 200%");
    area->setScrollPosition(80, 60); drain(); waitFor(equalSides, "aligned plain RAW after pan");
    std::cout << "PASS: normal RAW with exactly equal reference/result pixels at fit, 200% zoom and pan\n" << std::flush;
    CHECK(editor->getHotfolderParams(current)); // Include resolved Camera WB.
    auto traditional = find<Gtk::ToggleButton>(*editor, "editor-comparison-history"); CHECK(traditional);
    traditional->set_active(true);
    CHECK(!button->get_active() && !area->getComparison());
    traditional->set_active(false);
    button->set_active(true); comparison = area->getComparison(); CHECK(comparison);
    waitFor([&] { capture(*area); return comparison->isReady() && comparison->hasDetailedPreview(); }, "reference after traditional mode");
    CHECK(!traditional->get_active() && editor->getHotfolderParams(edited) && edited == current);
    std::cout << "PASS: original comparison preserved, mutual display switching without changing edits\n" << std::flush;
    {
        ImageComparison missing(*area);
        CHECK(missing.open(Glib::build_filename(directory, "missing.CR2"), true, current, processor));
        waitFor([&] { return missing.hasFailed(); }, "missing reference");
        CHECK(!missing.isReady());
    }
    {
        ImageComparison cancelled(*area);
        CHECK(cancelled.open(raw, true, current, processor));
    } // Never joins a disk worker or leaves a callback targeting a closed view.
    drain();
    std::cout << "PASS: asynchronous failure and close during load\n";
    // Exercise close while a geometry update may still be in flight.
    window.fpanel->fileCatalog->openRequested({thumbnail.get()});
    drain();
}
