/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gtkmm.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <cstring>
#include <glibmm/fileutils.h>
#include "rtgui/options.h"
#include "rtgui/windows/rtwindow.h"
#include "rtgui/windows/hotfolderpanel.h"
#include "rtgui/editorpanel.h"
#include "rtgui/filepanel.h"
#include "rtgui/filebrowserentry.h"
#include "rtgui/batchqueuepanel.h"
#include "rtgui/thumbnailpreview.h"
#include "rtengine/image8.h"
#include <glibmm/keyfile.h>
#define CHECK(x)                                             \
    do {                                                     \
        if (!(x)) {                                          \
            std::cerr << #x << " line " << __LINE__ << '\n'; \
            std::abort();                                    \
        }                                                    \
    } while (false)
void drain()
{
    while (Gtk::Main::events_pending())
        Gtk::Main::iteration(false);
}
template <class F>
void waitFor(F ready)
{
    auto until = std::chrono::steady_clock::now() + std::chrono::seconds(50);
    while (!ready() && std::chrono::steady_clock::now() < until) {
        drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    drain();
    CHECK(ready());
}
template <class T>
T *find(Gtk::Container &c, const Glib::ustring &label = "")
{
    for (auto child : c.get_children()) {
        if (auto w = dynamic_cast<T *>(child))
            if (label.empty()) return w;
        if (auto b = dynamic_cast<Gtk::Button *>(child))
            if (b->get_label() == label)
                if (auto w = dynamic_cast<T *>(child)) return w;
        if (auto box = dynamic_cast<Gtk::Container *>(child))
            if (auto w = find<T>(*box, label)) return w;
    }
    return nullptr;
}
EditorPanel *editor(Gtk::Container &c, const std::string &path)
{
    for (auto child : c.get_children()) {
        if (auto e = dynamic_cast<EditorPanel *>(child))
            if (e->getFileName() == path) return e;
        if (auto sub = dynamic_cast<Gtk::Container *>(child))
            if (auto e = editor(*sub, path)) return e;
    }
    return nullptr;
}
void verifyThumbnailOrdering(RTWindow &window)
{
    window.SetMainCurrent();
    drain();
    // Tabbed mode may retain the filmstrip's scroll position. Exercise a tile
    // actually visible in the browser rather than assuming the first is shown.
    auto browser = window.fpanel->fileCatalog->fileBrowser;
    waitFor([&] {
        for (auto tile : browser->getEntries())
            if (tile->updatepriority.load() && !tile->thumbnail->isBeingEdited()) return true;
        return false;
    });
    for (auto tile : browser->getEntries())
        if (tile->thumbnail->isBeingEdited()) {
            auto open = dynamic_cast<FileBrowserEntry *>(tile);
            CHECK(open);
            open->refreshThumbnailImage();
            CHECK(!open->isPreviewLoading());
        }
    FileBrowserEntry *entry = nullptr;
    for (auto tile : browser->getEntries())
        if (tile->updatepriority.load() && !tile->thumbnail->isBeingEdited()) {
            entry = dynamic_cast<FileBrowserEntry *>(tile);
            break;
        }
    CHECK(entry);
    // Isolate delivery ordering from real renders completing during the pixel
    // assertions. The editor marker prevents another background render.
    entry->thumbnail->editorOpened();
    thumbImageUpdater->removeAllJobs();
    drain();
    const auto desired = entry->getDesiredPreviewSize();
    const auto params = std::make_shared<rtengine::procparams::ProcParams>(entry->thumbnail->snapshotProcParams());
    const auto context = ThumbnailPreview::colorKey();
    auto countColors = [&] {
        auto pixels = Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height());
        CHECK(pixels);
        std::array<unsigned, 2> count{{0, 0}};
        for (int y = 0; y < pixels->get_height(); ++y)
            for (int x = 0; x < pixels->get_width(); ++x) {
                const auto p = pixels->get_pixels() + y * pixels->get_rowstride() + x * pixels->get_n_channels();
                if (p[0] < 25 && p[1] < 25 && p[2] > 220) ++count[0];
                if (p[0] > 220 && p[1] < 25 && p[2] < 25) ++count[1];
            }
        return count;
    };
    auto settle = [&] {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
        while (std::chrono::steady_clock::now() < until) {
            drain();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    };
    auto deliver = [&](bool blue, bool accurate, unsigned long long serial) {
        auto image = new rtengine::Image8(desired.first.width * desired.second, desired.first.height * desired.second);
        for (int i = 0; i < image->getWidth() * image->getHeight(); ++i) {
            image->data[3 * i] = blue ? 5 : 240;
            image->data[3 * i + 1] = 5;
            image->data[3 * i + 2] = blue ? 240 : 5;
        }
        ThumbImageUpdateListener::ImageUpdate update(image, desired.first, desired.second, 1., params->crop, params->cropGuide, params, accurate, context);
        update.serial = serial;
        entry->updateImage(update);
        settle();
    };
    const auto baseline = countColors();
    const auto serial = entry->updateSerial.load();
    deliver(true, true, serial);
    const auto faithful = countColors();
    CHECK(!entry->needsAccuratePreview(serial));
    if (faithful[0] <= baseline[0] + 500) {
        std::cerr << "thumbnail ordering: visible=" << entry->updatepriority.load()
                  << " serial=" << serial << "/" << entry->updateSerial.load()
                  << " size=" << desired.first.width << "x" << desired.first.height
                  << " blue=" << baseline[0] << "/" << faithful[0] << '\n';
        Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height())->save(
            Glib::build_filename(Options::rtdir, "ordering-failure.png"), "png");
    }
    CHECK(faithful[0] > baseline[0] + 500);
    // An old delivery, even marked accurate, cannot replace the current frame.
    deliver(false, true, serial - 1);
    CHECK(countColors()[0] == faithful[0] && countColors()[1] == faithful[1]);
    // Neither can a late quick result using the same processing parameters.
    deliver(false, false, serial);
    CHECK(countColors()[0] == faithful[0] && countColors()[1] == faithful[1]);
    entry->thumbnail->editorClosed();

    // Exercise loading/ready/stale/error transitions without scheduling real
    // renders: this entry has browser geometry but is not in its visible list.
    {
        entry->thumbnail->increaseRef();
        FileBrowserEntry sample(entry->thumbnail, entry->filename);
        sample.setParent(browser);
        sample.resize(160);
        sample.setPosition(0, 0, sample.getMinimalWidth(), sample.getMinimalHeight());
        const auto size = sample.getDesiredPreviewSize();
        auto send = [&](bool accurate, unsigned long long generation) {
            auto pixels = new rtengine::Image8(size.first.width * size.second, size.first.height * size.second);
            for (int i = 0; i < pixels->getWidth() * pixels->getHeight(); ++i) {
                pixels->data[3 * i] = 5;
                pixels->data[3 * i + 1] = 5;
                pixels->data[3 * i + 2] = 240;
            }
            ThumbImageUpdateListener::ImageUpdate update(pixels, size.first, size.second, 1., params->crop, params->cropGuide, params, accurate, context);
            update.serial = generation;
            sample.updateImage(update);
            drain();
        };
        auto render = [&](const std::string &name) {
            auto surface = Cairo::ImageSurface::create(Cairo::FORMAT_ARGB32, sample.getEffectiveWidth(), sample.getEffectiveHeight());
            sample.draw(Cairo::Context::create(surface));
            surface->flush();
            unsigned blue = 0;
            for (int y = 0; y < surface->get_height(); ++y)
                for (int x = 0; x < surface->get_width(); ++x) {
                    std::uint32_t pixel;
                    std::memcpy(&pixel, surface->get_data() + y * surface->get_stride() + 4 * x, sizeof(pixel));
                    if (((pixel >> 16) & 255) < 25 && ((pixel >> 8) & 255) < 25 && (pixel & 255) > 220) ++blue;
                }
            surface->write_to_png(Glib::build_filename(Options::rtdir, name));
            return blue;
        };
        CHECK(sample.isPreviewLoading());
        send(false, sample.updateSerial.load());
        CHECK(sample.isPreviewLoading());
        const auto shaded = render("thumbnail-loading.png");
        sample.thumbnail->editorOpened();
        sample.refreshThumbnailImage();
        CHECK(!sample.isPreviewLoading());
        const auto editing = render("thumbnail-editing.png");
        CHECK(editing > 500);
        sample.thumbnail->editorClosed();
        CHECK(sample.isPreviewLoading());
        send(true, sample.updateSerial.load());
        CHECK(!sample.isPreviewLoading());
        const auto clear = render("thumbnail-ready.png");
        CHECK(clear > 500 && shaded < clear / 4);
        sample.refreshThumbnailImage();
        CHECK(sample.isPreviewLoading());
        send(true, sample.updateSerial.load() - 1);
        CHECK(sample.isPreviewLoading());
        sample.previewFailed(sample.updateSerial.load() - 1);
        drain();
        CHECK(sample.isPreviewLoading());
        sample.previewFailed(sample.updateSerial.load());
        drain();
        CHECK(!sample.isPreviewLoading());
        sample.previewFailed(sample.updateSerial.load() - 1);
        drain();
        CHECK(!sample.isPreviewLoading());
        sample.refreshThumbnailImage();
        CHECK(sample.isPreviewLoading());
        send(true, sample.updateSerial.load());
        CHECK(!sample.isPreviewLoading());
        send(false, sample.updateSerial.load());
        CHECK(!sample.isPreviewLoading());
    }
}
int main(int argc, char **argv)
{
    CHECK(argc == 5);
    Gtk::Main gtk(argc, argv);
    App::get().setArgv0(argv[1]);
    Options::load();
    Gtk::IconTheme::get_default()->append_search_path(Glib::build_filename(argv[1], "icons"));
    const std::string root = argv[3];
    g_mkdir_with_parents(root.c_str(), 0700);
    auto &opts = App::get().mut_options();
    opts.startupDir = STARTUPDIR_CUSTOM;
    opts.startupPath = root;
    opts.tabbedUI = std::string(argv[4]) == "tabs";
    opts.mainNBVertical = std::string(argv[4]) != "horizontal";
    opts.multiDisplayMode = 0;
    opts.negativeLevelsBorderLocked = true;
    opts.negativeLevelsLockedBorder = 7.;
    RTWindow window;
    window.show();
    drain();
    auto notebook = dynamic_cast<Gtk::Notebook *>(window.get_child());
    CHECK(notebook);
    auto hot = find<HotfolderPanel>(window);
    CHECK(hot);
    CHECK(notebook->get_nth_page(0) == hot);
    CHECK(notebook->get_nth_page(1) == window.fpanel);
    // Navigate after draining startup events: platform startup/file-open events
    // can legitimately change the initial page before a user's navigation.
    window.showHotfolder();
    CHECK(notebook->get_current_page() == 0);
    CHECK(dynamic_cast<BatchQueuePanel *>(notebook->get_nth_page(2)));
    auto tabBox = dynamic_cast<Gtk::Container *>(notebook->get_tab_label(*hot));
    CHECK(tabBox);
    auto tabLabel = find<Gtk::Label>(*tabBox);
    CHECK(tabLabel && tabLabel->get_angle() == (opts.mainNBVertical ? 90. : 0.));
    auto actions = dynamic_cast<Gtk::Container *>(notebook->get_action_widget(Gtk::PACK_END));
    CHECK(actions && !find<Gtk::Button>(*actions, M("HOTFOLDER_TITLE")));
    CHECK(hot->get_toplevel() == &window);
    // The fixed Hotfolder page must never be treated as an editor by shortcuts.
    GdkEventKey key{};
    key.keyval = GDK_KEY_w;
    key.state = GDK_CONTROL_MASK;
    const int fixedPages = notebook->get_n_pages();
    CHECK(!window.keyPressed(&key));
    CHECK(notebook->get_n_pages() == fixedPages && notebook->get_current_page() == 0);
    key.keyval = GDK_KEY_F3;
    CHECK(window.keyPressed(&key) && notebook->get_current_page() == 2);
    key.keyval = GDK_KEY_F2;
    CHECK(window.keyPressed(&key) && notebook->get_current_page() == 1);
    window.showHotfolder();
    key.keyval = GDK_KEY_space;
    key.state = 0;
    CHECK(!window.keyPressed(&key));
    auto chooser = find<Gtk::FileChooserButton>(*hot);
    auto start = find<Gtk::Button>(*hot, M("HOTFOLDER_START"));
    CHECK(chooser && start);
    CHECK(chooser->set_filename(root));
    drain();
    const std::string watched = chooser->get_filename();
    CHECK(!watched.empty());
    auto initialFollow = find<Gtk::CheckButton>(*hot, M("HOTFOLDER_FOLLOW"));
    auto initialMode = find<Gtk::ComboBoxText>(*hot);
    CHECK(initialFollow && initialMode);
    initialFollow->set_active(true);
    initialMode->set_active(0);
    auto brightness = find<Gtk::CheckButton>(*hot, M("TP_RGBLEVELS_AUTO_BRIGHTNESS"));
    auto scanner = find<Gtk::CheckButton>(*hot, M("TP_RGBLEVELS_AUTO_FRONTIER"));
    CHECK(brightness && scanner);
    brightness->set_active(true);
    scanner->set_active(true);
    std::function<void(Gtk::Container &)> setBorder = [&](Gtk::Container &box) {for(auto child:box.get_children()){
 if(auto spin=dynamic_cast<Gtk::SpinButton*>(child))if(spin->get_adjustment()->get_upper()==49.)spin->set_value(5.);
 if(auto sub=dynamic_cast<Gtk::Container*>(child))setBorder(*sub);
 } };
    setBorder(*hot);
    start->clicked();
    drain();
    const auto raw = Glib::file_get_contents(argv[2]);
    const int initialTabs = notebook->get_n_pages();
    auto path = Glib::build_filename(watched, "capture-01.dng");
    Glib::file_set_contents(path, raw);
    waitFor([&] { return editor(window, path) != nullptr; });
    auto first = editor(window, path);
    rtengine::procparams::ProcParams params;
    CHECK(first->getHotfolderParams(params));
    CHECK(params.negativeLevels.enabled && params.negativeLevels.hasAuto && params.negativeLevels.frontierEnabled);
    CHECK(params.negativeLevels.border == 5.);
    waitFor([&] { return !first->getIsProcessing(); });
    const int captureTabs = notebook->get_n_pages();
    CHECK(captureTabs == initialTabs + (opts.tabbedUI ? 1 : 0));
    auto second = Glib::build_filename(watched, "capture-02.dng");
    Glib::file_set_contents(second, raw);
    waitFor([&] { return editor(window, second) != nullptr; });
    auto latest = editor(window, second);
    waitFor([&] { return !latest->getIsProcessing(); });
    CHECK(notebook->get_n_pages() == captureTabs);
    CHECK(Glib::file_test(second + ".pp3", Glib::FILE_TEST_EXISTS));
    waitFor([&] { return window.fpanel->fileCatalog->fileBrowser->getEntries().size() == 2; });
    auto follow = find<Gtk::CheckButton>(*hot, M("HOTFOLDER_FOLLOW"));
    CHECK(follow);
    follow->set_active(false);
    auto mode = find<Gtk::ComboBoxText>(*hot);
    CHECK(mode && mode->get_active_text() == M("HOTFOLDER_COLOR"));
    mode->set_active(1);
    auto third = Glib::build_filename(watched, "capture-03.dng");
    Glib::file_set_contents(third, raw);
    waitFor([&] { return Glib::file_test(third + ".pp3", Glib::FILE_TEST_EXISTS); });
    drain();
    CHECK(editor(window, second) != nullptr && editor(window, third) == nullptr);
    rtengine::procparams::ProcParams saved;
    CHECK(saved.load(third + ".pp3") == 0);
    CHECK(saved.negativeLevels.monochrome && saved.blackwhite.enabled && !saved.negativeLevels.frontierEnabled);
    // Tethering mode keeps following/importing, without negative auto settings.
    window.showHotfolder();
    mode->set_active(2);
    CHECK(mode->get_active_text() == M("HOTFOLDER_IMPORT_ONLY"));
    CHECK(!brightness->get_parent()->get_sensitive());
    CHECK(!find<Gtk::Button>(*hot, M("HOTFOLDER_COPY"))->get_sensitive());
    opts.negativeLevelsKeepAutoSettings = true;
    opts.negativeLevelsRememberedBrightness = true;
    opts.negativeLevelsRememberedFrontier = true;
    follow->set_active(true);
    auto fourth = Glib::build_filename(watched, "capture-04.dng");
    Glib::file_set_contents(fourth, raw);
    waitFor([&] { return editor(window, fourth) != nullptr; });
    latest = editor(window, fourth);
    waitFor([&] { return !latest->getIsProcessing(); });
    CHECK(latest->getHotfolderParams(params));
    CHECK(!params.negativeLevels.enabled && !params.filmNegative.enabled && !params.blackwhite.enabled);
    CHECK(!params.negativeLevels.frontierEnabled && !params.negativeLevels.autoBrightness && !params.negativeLevels.autoFrontier);
    // Opening the editor can create its usual default profile; it must remain
    // a regular RAW profile, without the Hotfolder conversion settings.
    rtengine::procparams::ProcParams imported;
    CHECK(imported.load(fourth + ".pp3") == 0);
    CHECK(!imported.negativeLevels.enabled && !imported.filmNegative.enabled);
    CHECK(notebook->get_n_pages() == captureTabs);
    // A supplied profile is retained when importing a regular RAW capture.
    auto fifth = Glib::build_filename(watched, "capture-05.dng");
    rtengine::procparams::ProcParams supplied;
    supplied.toneCurve.expcomp = 1.25;
    CHECK(supplied.save(fifth + ".pp3") == 0);
    const auto sidecar = Glib::file_get_contents(fifth + ".pp3");
    Glib::file_set_contents(fifth, raw);
    waitFor([&] { return editor(window, fifth) != nullptr; });
    latest = editor(window, fifth);
    waitFor([&] { return !latest->getIsProcessing(); });
    CHECK(latest->getHotfolderParams(params) && params.toneCurve.expcomp == 1.25);
    CHECK(!params.negativeLevels.enabled && Glib::file_get_contents(fifth + ".pp3") == sidecar);
    waitFor([&] { return window.fpanel->fileCatalog->fileBrowser->getEntries().size() == 5; });
    Glib::KeyFile settings;
    settings.load_from_file(Glib::build_filename(Options::rtdir, "hotfolder", "settings.ini"));
    CHECK(!settings.get_boolean("Hotfolder", "AutoConvert"));
    auto stop = find<Gtk::Button>(*hot, M("HOTFOLDER_STOP"));
    CHECK(stop);
    stop->clicked();
    verifyThumbnailOrdering(window);
    {
        HotfolderPanel restored(Glib::build_filename(Options::rtdir, "hotfolder"));
        auto restoredMode = find<Gtk::ComboBoxText>(restored);
        auto restoredBrightness = find<Gtk::CheckButton>(restored, M("TP_RGBLEVELS_AUTO_BRIGHTNESS"));
        CHECK(restoredMode && restoredMode->get_active_text() == M("HOTFOLDER_IMPORT_ONLY"));
        CHECK(restoredBrightness && !restoredBrightness->get_parent()->get_sensitive());
    }
    // Optional visual artifact for reviewing the integrated page in the real UI.
    if (g_getenv("RT_TEST_SCREENSHOT")) {
        window.showHotfolder();
        drain();
        auto capture = Gdk::Pixbuf::create(window.get_window(), 0, 0, window.get_allocated_width(), window.get_allocated_height());
        if (capture) capture->save(Glib::build_filename(root, "hotfolder.png"), "png");
    }
    if (!opts.tabbedUI) {
        // Switching editor layout destroys the old single editor. Copy settings
        // from Hotfolder must not retain a pointer to that destroyed widget.
        rtengine::procparams::ProcParams copied;
        CHECK(hot->getCurrent(copied));
        window.setEditorMode(true);
        opts.tabbedUI = true;
        window.showHotfolder();
        CHECK(!hot->getCurrent(copied));
        window.setEditorMode(false);
        opts.tabbedUI = false;
        window.showHotfolder();
        CHECK(!hot->getCurrent(copied));
        CHECK(notebook->get_nth_page(0) == hot);
    }
    window.on_delete_event(nullptr);
    window.hide();
    std::cout << "PASS: integrated tab/order/shortcuts, real controls/gallery, automatic positive and RAW opening, one capture view, unchanged import profiles and follow toggle (" << argv[4] << ")\n";
}
